#include "steam_session.hpp"
#include "invite.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <shellapi.h>
#include <tlhelp32.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <format>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <string_view>
#include <thread>
#include <type_traits>

namespace trapshack::steam_session {
namespace {
using namespace std::chrono_literals;

// Calls a Steam interface through its vtable. Declaring the interfaces as C++
// classes is not safe here: whole-program optimisation sees that nothing in
// this program implements them and may remove the calls.
template <typename R, typename... Args>
R vcall(void *object, const size_t index, Args... args) {
  using method = R(__fastcall *)(void *, Args...);
  return reinterpret_cast<method>((*static_cast<void ***>(object))[index])(
      object, args...);
}

// Vtable positions, from the Steamworks headers for the versions below.
constexpr const char CLIENT_VERSION[] = "SteamClient017";
constexpr size_t CLIENT_CREATE_PIPE = 0;
constexpr size_t CLIENT_RELEASE_PIPE = 1;
constexpr size_t CLIENT_CONNECT_USER = 2;
constexpr size_t CLIENT_RELEASE_USER = 4;
constexpr size_t CLIENT_GET_USER = 5;
constexpr size_t CLIENT_GET_FRIENDS = 8;
constexpr size_t CLIENT_GET_UTILS = 9;
constexpr size_t CLIENT_GET_GENERIC = 12;

constexpr const char USER_VERSION[] = "SteamUser021";
constexpr size_t USER_GET_ID = 2;

constexpr const char UTILS_VERSION[] = "SteamUtils008";
constexpr size_t UTILS_IMAGE_SIZE = 5;
constexpr size_t UTILS_IMAGE_PIXELS = 6;
constexpr size_t UTILS_GET_APP_ID = 9;

constexpr const char FRIENDS_VERSION[] = "SteamFriends015";
constexpr size_t FRIENDS_OWN_NAME = 0;
constexpr size_t FRIENDS_COUNT = 3;
constexpr size_t FRIENDS_BY_INDEX = 4;
constexpr size_t FRIENDS_PERSONA_STATE = 6;
constexpr size_t FRIENDS_PERSONA_NAME = 7;
constexpr size_t FRIENDS_GAME_PLAYED = 8;
constexpr size_t FRIENDS_HAS_FRIEND = 17;
constexpr size_t FRIENDS_LARGE_AVATAR = 36;
constexpr size_t FRIENDS_REQUEST_INFO = 37;
constexpr size_t FRIENDS_SET_PRESENCE = 43;
constexpr size_t FRIENDS_GET_PRESENCE = 45;
constexpr size_t FRIENDS_REQUEST_PRESENCE = 48;
constexpr size_t FRIENDS_INVITE = 49;
constexpr int FRIEND_FLAG_IMMEDIATE = 4;

constexpr const char MESSAGES_VERSION[] = "SteamNetworkingMessages002";
constexpr size_t MESSAGES_SEND = 0;
constexpr size_t MESSAGES_RECEIVE = 1;
constexpr size_t MESSAGES_ACCEPT = 2;
constexpr int MESSAGE_CHANNEL = 0;
// Unreliable | NoNagle | AutoRestartBrokenSession
constexpr int SEND_FLAGS = 0 | 1 | 32;
constexpr int RESULT_OK = 1;

constexpr int CALLBACK_JOIN_REQUESTED = 337;
constexpr int CALLBACK_SESSION_REQUEST = 1251;

constexpr const char VERSION_KEY[] = "trapshack";
constexpr const char CONNECT_KEY[] = "connect";
constexpr const char PARTY_KEY[] = "party";

#pragma pack(push, 1)
struct network_identity {
  int32_t type{};
  int32_t size{};
  uint64_t steam_id{};
  uint8_t reserved[120]{};
};
#pragma pack(pop)
static_assert(sizeof(network_identity) == 136);

struct network_message {
  const uint8_t *data;
  int32_t size;
  uint32_t connection;
  network_identity peer;
  int64_t connection_user_data;
  int64_t time_received;
  int64_t number;
  void (*free_data)(network_message *);
  void (*release)(network_message *);
  int32_t channel;
  int32_t flags;
};
static_assert(offsetof(network_message, peer) == 16);
static_assert(offsetof(network_message, release) == 184);

struct callback_message {
  int32_t user;
  int32_t id;
  uint8_t *data;
  int32_t size;
};

struct join_requested {
  uint64_t friend_id;
  char connect[256];
};

struct game_played {
  uint64_t game_id;
  uint32_t ip;
  uint16_t port;
  uint16_t query_port;
  uint64_t lobby_id;
};

constexpr uint64_t BLACK_OPS_3_APP_ID = 311210;
constexpr int32_t IDENTITY_STEAM_ID = 16;

network_identity identity_of(const uint64_t id) {
  network_identity result{};
  result.type = IDENTITY_STEAM_ID;
  result.size = sizeof(uint64_t);
  result.steam_id = id;
  return result;
}

struct connection {
  HMODULE module{};
  void *client{};
  void *friends{};
  void *utils{};
  void *messages{};
  int32_t pipe{};
  int32_t user{};
  uint64_t own_id{};
  bool(__cdecl *get_callback)(int32_t, callback_message *){};
  void(__cdecl *free_callback)(int32_t){};
  bool(__cdecl *is_connected)(int32_t, int32_t){};
};

// Calls into Steam hold this shared; connecting and closing hold it alone.
std::shared_mutex connection_mutex;
connection steam;

// Steam answered, but without an account. Also while it is still starting.
std::atomic_bool nobody_signed_in{false};

std::mutex error_mutex;
std::string error_text;

bool fail(std::string reason) {
  const std::scoped_lock lock(error_mutex);
  error_text = std::move(reason);
  return false;
}

std::mutex presence_mutex;
std::map<std::string, std::string> presence;

handlers events;
std::jthread worker;
std::mutex control_mutex;

std::wstring steam_folder() {
  wchar_t path[MAX_PATH]{};
  DWORD size = sizeof(path);
  if (RegGetValueW(HKEY_LOCAL_MACHINE, L"Software\\WOW6432Node\\Valve\\Steam",
                   L"InstallPath", RRF_RT_REG_SZ, nullptr, path,
                   &size) != ERROR_SUCCESS)
    return {};
  return path;
}

bool is_steam_process(const DWORD pid) {
  // Windows only hands out multiples of 4. The game sees an invented Steam
  // process with another number (see arxan.cpp).
  if (!pid || pid % 4)
    return false;
  const HANDLE process =
      OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!process)
    return false;
  wchar_t path[1024]{};
  DWORD length = static_cast<DWORD>(std::size(path));
  DWORD exit_code{};
  const bool running =
      GetExitCodeProcess(process, &exit_code) && exit_code == STILL_ACTIVE &&
      QueryFullProcessImageNameW(process, 0, path, &length);
  CloseHandle(process);
  const std::wstring_view name(path, running ? length : 0);
  const size_t slash = name.find_last_of(L'\\');
  return slash != std::wstring_view::npos &&
         _wcsicmp(path + slash + 1, L"steam.exe") == 0;
}

// Steam also writes its process number to the registry, but that can be out of
// date or belong to another program while Steam runs fine. So look for Steam.
bool steam_is_running() {
  static std::atomic<DWORD> last_seen{};
  if (is_steam_process(last_seen))
    return true;

  const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snapshot == INVALID_HANDLE_VALUE)
    return false;
  DWORD session{};
  ProcessIdToSessionId(GetCurrentProcessId(), &session);
  DWORD found{};
  PROCESSENTRY32W entry{};
  entry.dwSize = sizeof(entry);
  for (BOOL more = Process32FirstW(snapshot, &entry); more && !found;
       more = Process32NextW(snapshot, &entry)) {
    DWORD owner{};
    // Another Windows user's Steam is of no use to this one.
    if (_wcsicmp(entry.szExeFile, L"steam.exe") == 0 &&
        ProcessIdToSessionId(entry.th32ProcessID, &owner) &&
        owner == session && is_steam_process(entry.th32ProcessID))
      found = entry.th32ProcessID;
  }
  CloseHandle(snapshot);
  last_seen = found;
  return found != 0;
}

// Steam takes the app from the environment when steamclient64.dll is loaded and
// uses it for the whole process. Where something else loads it first, as in the
// game, that code has to set app 480 (see steam_proxy.cpp).
class app_id_environment {
public:
  app_id_environment() {
    for (entry &item : entries_) {
      char value[64]{};
      const DWORD length =
          GetEnvironmentVariableA(item.name, value, sizeof(value));
      item.existed = length > 0 && length < sizeof(value);
      item.previous = value;
      SetEnvironmentVariableA(item.name, std::to_string(APP_ID).c_str());
    }
  }
  ~app_id_environment() {
    for (const entry &item : entries_)
      SetEnvironmentVariableA(item.name, item.existed ? item.previous.c_str()
                                                      : nullptr);
  }
  app_id_environment(const app_id_environment &) = delete;
  app_id_environment &operator=(const app_id_environment &) = delete;

private:
  struct entry {
    const char *name;
    std::string previous;
    bool existed{};
  };
  entry entries_[2]{{"SteamAppId", {}}, {"SteamGameId", {}}};
};

void release(connection &value) {
  if (value.client && value.pipe) {
    if (value.user)
      vcall<void>(value.client, CLIENT_RELEASE_USER, value.pipe, value.user);
    vcall<bool>(value.client, CLIENT_RELEASE_PIPE, value.pipe);
  }
  value = {};
}

bool open(connection &value) {
  if (!steam_is_running())
    return fail("Steam is not running");
  const std::wstring folder = steam_folder();
  if (folder.empty())
    return fail("Steam installation not found");
  const app_id_environment environment;
  value.module = LoadLibraryExW((folder + L"\\steamclient64.dll").c_str(),
                                nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
  if (!value.module)
    return fail("steamclient64.dll could not be loaded");

  const auto load = [&](auto &target, const char *name) {
    target = reinterpret_cast<std::remove_reference_t<decltype(target)>>(
        GetProcAddress(value.module, name));
    return target != nullptr;
  };
  void *(__cdecl *create_interface)(const char *, int *){};
  if (!load(create_interface, "CreateInterface") ||
      !load(value.get_callback, "Steam_BGetCallback") ||
      !load(value.free_callback, "Steam_FreeLastCallback") ||
      !load(value.is_connected, "Steam_BConnected"))
    return fail("Steam client functions are missing");

  value.client = create_interface(CLIENT_VERSION, nullptr);
  if (!value.client)
    return fail("Steam client interface is unavailable");

  value.pipe = vcall<int32_t>(value.client, CLIENT_CREATE_PIPE);
  if (!value.pipe)
    return fail("Steam refused a connection");
  value.user = vcall<int32_t>(value.client, CLIENT_CONNECT_USER, value.pipe);
  nobody_signed_in = !value.user;
  if (!value.user)
    return fail("Steam has no signed-in user");
  value.utils = vcall<void *>(value.client, CLIENT_GET_UTILS, value.pipe,
                              UTILS_VERSION);
  const uint32_t app =
      value.utils ? vcall<uint32_t>(value.utils, UTILS_GET_APP_ID) : 0;
  if (app != APP_ID)
    return fail(std::format("Steam registered the wrong app ({})", app));

  void *user = vcall<void *>(value.client, CLIENT_GET_USER, value.user,
                             value.pipe, USER_VERSION);
  value.friends = vcall<void *>(value.client, CLIENT_GET_FRIENDS, value.user,
                                value.pipe, FRIENDS_VERSION);
  value.messages = vcall<void *>(value.client, CLIENT_GET_GENERIC, value.user,
                                 value.pipe, MESSAGES_VERSION);
  if (!user || !value.friends)
    return fail("Steam friends are unavailable");
  // Steam IDs are returned through a hidden first argument.
  vcall<void *>(user, USER_GET_ID, &value.own_id);
  return value.own_id != 0 || fail("Steam did not return an account");
}

void publish(const std::string &key, const std::string &text) {
  if (steam.friends)
    vcall<bool>(steam.friends, FRIENDS_SET_PRESENCE, key.c_str(),
                text.empty() ? static_cast<const char *>(nullptr)
                             : text.c_str());
}

bool connect() {
  std::unique_lock lock(connection_mutex);
  connection next{};
  if (!open(next)) {
    release(next);
    return false;
  }
  steam = next;
  publish(VERSION_KEY, std::to_string(PROTOCOL_VERSION));
  const std::scoped_lock presence_lock(presence_mutex);
  for (const auto &[key, text] : presence)
    publish(key, text);
  return true;
}

void disconnect() {
  std::unique_lock lock(connection_mutex);
  release(steam);
}

void handle_callback(const callback_message &message) {
  if (message.id == CALLBACK_JOIN_REQUESTED &&
      message.size >= static_cast<int32_t>(sizeof(join_requested))) {
    const auto *request = reinterpret_cast<const join_requested *>(message.data);
    const std::string text(request->connect,
                           strnlen(request->connect, sizeof(request->connect)));
    if (events.invite)
      events.invite(request->friend_id, text);
  } else if (message.id == CALLBACK_SESSION_REQUEST &&
             message.size >= static_cast<int32_t>(sizeof(network_identity))) {
    network_identity peer{};
    std::memcpy(&peer, message.data, sizeof(peer));
    if (peer.type == IDENTITY_STEAM_ID && events.allow_session &&
        events.allow_session(peer.steam_id) && steam.messages)
      vcall<bool>(steam.messages, MESSAGES_ACCEPT,
                  static_cast<const network_identity *>(&peer));
  }
}

void pump() {
  callback_message message{};
  while (steam.get_callback(steam.pipe, &message)) {
    if (message.data)
      handle_callback(message);
    steam.free_callback(steam.pipe);
  }

  if (!steam.messages)
    return;
  network_message *received[32]{};
  int32_t count{};
  do {
    count = vcall<int32_t>(steam.messages, MESSAGES_RECEIVE, MESSAGE_CHANNEL,
                           static_cast<network_message **>(received),
                           static_cast<int32_t>(std::size(received)));
    for (int32_t i = 0; i < count; ++i) {
      if (events.message && received[i]->peer.type == IDENTITY_STEAM_ID &&
          received[i]->size > 0)
        events.message(received[i]->peer.steam_id, received[i]->data,
                       static_cast<size_t>(received[i]->size));
      received[i]->release(received[i]);
    }
  } while (count == static_cast<int32_t>(std::size(received)));
}

void run(const std::stop_token &stopping) {
  std::mutex wait_mutex;
  std::condition_variable_any wake;
  const auto wait = [&](const std::chrono::milliseconds time) {
    std::unique_lock lock(wait_mutex);
    wake.wait_for(lock, stopping, time, [] { return false; });
  };

  auto next_health_check = std::chrono::steady_clock::now();
  while (!stopping.stop_requested()) {
    if (!connected()) {
      if (!connect()) {
        wait(2s);
        continue;
      }
      next_health_check = std::chrono::steady_clock::now() + 1s;
    }

    bool healthy = true;
    // Only this thread ever changes the connection, so it can read it without
    // the lock. That also lets handlers call back into this session.
    pump();
    if (const auto now = std::chrono::steady_clock::now();
        now >= next_health_check) {
      next_health_check = now + 1s;
      healthy =
          steam_is_running() && steam.is_connected(steam.user, steam.pipe);
    }
    if (!healthy)
      disconnect();
    else
      wait(1ms);
  }
  disconnect();
}
} // namespace

void start(handlers callbacks) {
  const std::scoped_lock lock(control_mutex);
  if (worker.joinable())
    return;
  events = std::move(callbacks);
  worker = std::jthread([](const std::stop_token &token) { run(token); });
}

void stop() {
  const std::scoped_lock lock(control_mutex);
  if (!worker.joinable())
    return;
  worker.request_stop();
  worker.join();
  events = {};
}

client_state steam_client() {
  const std::wstring folder = steam_folder();
  if (folder.empty() || GetFileAttributesW((folder + L"\\steam.exe").c_str()) ==
                            INVALID_FILE_ATTRIBUTES)
    return client_state::missing;
  if (!steam_is_running())
    return client_state::closed;
  if (nobody_signed_in)
    return client_state::signed_out;
  return client_state::ready;
}

bool open_steam(const bool show) {
  const std::wstring folder = steam_folder();
  if (folder.empty())
    return false;
  // Starting Steam a second time brings its window to the front.
  if (!show && steam_is_running())
    return true;
  const auto result = reinterpret_cast<intptr_t>(ShellExecuteW(
      nullptr, L"open", (folder + L"\\steam.exe").c_str(),
      show ? L"steam://open/main" : L"-silent", folder.c_str(),
      show ? SW_SHOWNORMAL : SW_SHOWMINNOACTIVE));
  return result > 32;
}

bool connected() {
  std::shared_lock lock(connection_mutex);
  return steam.friends != nullptr;
}

std::string last_error() {
  const std::scoped_lock lock(error_mutex);
  return error_text;
}

bool messaging_available() {
  std::shared_lock lock(connection_mutex);
  return steam.messages != nullptr;
}

uint64_t own_id() {
  std::shared_lock lock(connection_mutex);
  return steam.own_id;
}

std::string own_name() {
  std::shared_lock lock(connection_mutex);
  const char *name = steam.friends ? vcall<const char *>(steam.friends,
                                                         FRIENDS_OWN_NAME)
                                   : nullptr;
  return name ? name : "";
}

picture avatar(const uint64_t id) {
  std::shared_lock lock(connection_mutex);
  if (!id || !steam.friends || !steam.utils)
    return {};
  // 0 means no picture is known yet, -1 that it is being downloaded.
  const int32_t image =
      vcall<int32_t>(steam.friends, FRIENDS_LARGE_AVATAR, id);
  if (image <= 0) {
    if (image == 0)
      vcall<bool>(steam.friends, FRIENDS_REQUEST_INFO, id, false);
    return {};
  }
  constexpr uint32_t LARGEST = 512;
  picture result{};
  if (!vcall<bool>(steam.utils, UTILS_IMAGE_SIZE, image, &result.width,
                   &result.height) ||
      !result.width || !result.height || result.width > LARGEST ||
      result.height > LARGEST)
    return {};
  result.pixels.resize(static_cast<size_t>(result.width) * result.height * 4);
  if (!vcall<bool>(steam.utils, UTILS_IMAGE_PIXELS, image,
                   result.pixels.data(),
                   static_cast<int32_t>(result.pixels.size())))
    return {};
  return result;
}

bool is_friend(const uint64_t id) {
  std::shared_lock lock(connection_mutex);
  return id && steam.friends &&
         vcall<bool>(steam.friends, FRIENDS_HAS_FRIEND, id,
                     FRIEND_FLAG_IMMEDIATE);
}

std::vector<friend_info> friends() {
  std::shared_lock lock(connection_mutex);
  std::vector<friend_info> result;
  if (!steam.friends)
    return result;
  const auto text = [](const char *value) {
    return std::string(value ? value : "");
  };
  const int32_t count =
      vcall<int32_t>(steam.friends, FRIENDS_COUNT, FRIEND_FLAG_IMMEDIATE);
  for (int32_t i = 0; i < count; ++i) {
    friend_info entry{};
    vcall<void *>(steam.friends, FRIENDS_BY_INDEX, &entry.id, i,
                  FRIEND_FLAG_IMMEDIATE);
    if (!entry.id)
      continue;
    entry.name =
        text(vcall<const char *>(steam.friends, FRIENDS_PERSONA_NAME, entry.id));
    entry.online =
        vcall<int32_t>(steam.friends, FRIENDS_PERSONA_STATE, entry.id) != 0;
    game_played game{};
    const bool in_game =
        vcall<bool>(steam.friends, FRIENDS_GAME_PLAYED, entry.id, &game);
    const uint64_t app = game.game_id & 0xFFFFFF;
    entry.in_bo3 = in_game && app == BLACK_OPS_3_APP_ID;
    entry.in_other_game = in_game && !entry.in_bo3 && app != APP_ID;
    if (in_game && app == APP_ID) {
      vcall<void>(steam.friends, FRIENDS_REQUEST_PRESENCE, entry.id);
      entry.in_client = !text(vcall<const char *>(steam.friends,
                                                  FRIENDS_GET_PRESENCE, entry.id,
                                                  VERSION_KEY))
                             .empty();
      if (entry.in_client) {
        entry.connect = text(vcall<const char *>(
            steam.friends, FRIENDS_GET_PRESENCE, entry.id, CONNECT_KEY));
        entry.party = text(vcall<const char *>(
            steam.friends, FRIENDS_GET_PRESENCE, entry.id, PARTY_KEY));
      }
    }
    result.push_back(std::move(entry));
  }
  return result;
}

void set_presence(const std::string &key, const std::string &value) {
  std::shared_lock lock(connection_mutex);
  const std::scoped_lock presence_lock(presence_mutex);
  if (const auto found = presence.find(key);
      found != presence.end() && found->second == value)
    return;
  presence[key] = value;
  publish(key, value);
}

bool invite(const uint64_t friend_id, const std::string &connect) {
  std::shared_lock lock(connection_mutex);
  return friend_id && steam.friends &&
         vcall<bool>(steam.friends, FRIENDS_INVITE, friend_id, connect.c_str());
}

bool send(const uint64_t id, const void *data, const uint32_t size) {
  std::shared_lock lock(connection_mutex);
  if (!id || !steam.messages)
    return false;
  const network_identity peer = identity_of(id);
  return vcall<int32_t>(steam.messages, MESSAGES_SEND, &peer, data, size,
                        SEND_FLAGS, MESSAGE_CHANNEL) == RESULT_OK;
}
} // namespace trapshack::steam_session
