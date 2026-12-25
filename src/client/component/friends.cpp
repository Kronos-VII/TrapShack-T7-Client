#include <std_include.hpp>

#include "auth.hpp"
#include "friends.hpp"
#include <loader/component_loader.hpp>

#include "command.hpp"
#include "name.hpp"
#include "nat.hpp"
#include "network.hpp"
#include "scheduler.hpp"
#include "steam_transport.hpp"
#include "toast.hpp"
#include <game/utils.hpp>

#include <trapshack/steam_session.hpp>

#include <utils/concurrency.hpp>
#include <utils/io.hpp>
#include <utils/string.hpp>

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

namespace friends {
namespace {
constexpr const char *RECENT_FILE =
    "trapshack_players/user/recent_players.json";
constexpr size_t MAX_RECENT = 100;
constexpr game::XUID MIN_PLAYER_XUID = 0x100000000;
constexpr game::XUID MIN_BOT_XUID = 0xFFFFFFFFFFFF0000;
constexpr auto INVITE_LIFETIME = 5min;
constexpr int64_t RECENT_SAVE_INTERVAL = 300;

struct friend_state {
  std::vector<friend_entry> list;
};

utils::concurrency::container<friend_state> friends_data;

utils::concurrency::container<std::vector<recent_player>> recent_players;
std::mutex invites_mutex;
std::unordered_map<game::XUID, std::chrono::steady_clock::time_point>
    pending_invites;

std::mutex browser_routes_mutex;
std::unordered_map<std::string, game::XUID> browser_routes;
std::atomic<bool> presence_refreshing{};
std::atomic<bool> social_update_pending{};
std::atomic<int32_t> social_update_revision{};

void sort_by_presence(std::vector<friend_entry> &entries) {
  const auto rank = [](const friend_entry &entry) {
    return static_cast<int>(entry.state) * 2 + (entry.on_steam ? 1 : 0);
  };
  std::ranges::stable_sort(entries, std::ranges::greater{}, rank);
}

void queue_social_update() {
  if (social_update_pending.exchange(true))
    return;
  scheduler::once(
      [] {
        social_update_pending = false;
        const auto global = game::ui::UI_Model_GetGlobalModel();
        if (!global)
          return;
        const auto update = game::ui::UI_Model_GetModelFromPath(
            global, "socialRoot.friends.update");
        if (!update)
          return;
        game::ui::UI_Model_SetInt(update, ++social_update_revision);
      },
      scheduler::pipeline::main);
}

// Reads the friends list straight from Steam.
std::vector<friend_entry> read_steam_friends() {
  std::vector<friend_entry> result;
  for (auto &steam_friend : trapshack::steam_session::friends()) {
    friend_entry entry{};
    entry.steam_id = steam_friend.id;
    entry.name = std::move(steam_friend.name);
    entry.on_steam = steam_friend.online;
    if (steam_friend.in_client) {
      entry.state = status::online;
      const auto target = trapshack::parse_invite(steam_friend.connect);
      const auto address = steam_transport::address_of(steam_friend.id);
      if (target && target->host_id == steam_friend.id && address) {
        entry.state = status::in_game;
        entry.server_address = network::address_to_string(*address);
        entry.join_token = target->token;
      }
    }
    result.push_back(std::move(entry));
  }
  return result;
}

void save_recent_players(const std::vector<recent_player> &players) {
  rapidjson::StringBuffer buf;
  rapidjson::Writer<rapidjson::StringBuffer> w(buf);
  w.StartArray();
  for (const recent_player &player : players) {
    w.StartObject();
    w.Key("steam_id");
    w.Uint64(player.steam_id);
    w.Key("name");
    w.String(player.name.c_str());
    w.Key("last_seen");
    w.Int64(player.last_seen);
    w.EndObject();
  }
  w.EndArray();
  utils::io::replace_file(RECENT_FILE,
                        std::string(buf.GetString(), buf.GetSize()));
}

void load_recent_players() {
  std::string data;
  rapidjson::Document doc;
  if (!utils::io::read_file(RECENT_FILE, &data) ||
      doc.Parse(data.c_str()).HasParseError() || !doc.IsArray())
    return;

  std::vector<recent_player> loaded;
  for (const auto &item : doc.GetArray()) {
    if (!item.IsObject() || !item.HasMember("steam_id") ||
        !item["steam_id"].IsUint64())
      continue;
    recent_player player{};
    player.steam_id = item["steam_id"].GetUint64();
    if (item.HasMember("name") && item["name"].IsString())
      player.name = item["name"].GetString();
    if (item.HasMember("last_seen") && item["last_seen"].IsInt64())
      player.last_seen = item["last_seen"].GetInt64();
    loaded.push_back(std::move(player));
    if (loaded.size() == MAX_RECENT)
      break;
  }
  recent_players.access([&](std::vector<recent_player> &players) {
    players = std::move(loaded);
  });
}

__declspec(noinline) bool read_client_name(const int index, char *buffer,
                                           const int size) {
  __try {
    buffer[0] = '\0';
    return game::cl::CL_GetClientName(game::LOCAL_CLIENT_0, index, buffer, size,
                                      false) &&
           buffer[0] != '\0';
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return false;
  }
}

void record_recent_players() {
  if (!game::com::Com_IsInGame() || game::com::Com_IsRunningUILevel())
    return;

  const game::XUID own_id = auth::get_guid();
  const int64_t now = std::time(nullptr);
  std::vector<recent_player> seen;
  for (game::ClientNum_t index = game::CLIENT_INDEX_FIRST;
       index < game::get_max_client_count(); ++index) {
    const game::XUID xuid = auth::get_guid(index);
    char name[64];
    if (xuid < MIN_PLAYER_XUID || xuid >= MIN_BOT_XUID || xuid == own_id ||
        !read_client_name(static_cast<int>(index), name, sizeof(name)))
      continue;
    seen.push_back({xuid, name, now});
  }
  if (seen.empty())
    return;

  static int64_t last_save{};
  recent_players.access([&](std::vector<recent_player> &players) {
    bool changed{};
    for (recent_player &player : seen) {
      const auto existing =
          std::ranges::find(players, player.steam_id, &recent_player::steam_id);
      if (existing == players.end()) {
        players.insert(players.begin(), std::move(player));
        changed = true;
        continue;
      }
      changed |= existing->name != player.name;
      *existing = std::move(player);
      std::rotate(players.begin(), existing, existing + 1);
    }
    if (players.size() > MAX_RECENT)
      players.resize(MAX_RECENT);
    if (changed || now - last_save >= RECENT_SAVE_INTERVAL) {
      last_save = now;
      save_recent_players(players);
    }
  });
}

// Steam shows the invite itself; this adds a notice inside the game.
void receive_invite(const game::net::netadr_t &sender,
                    const network::data_view &data, game::LocalClientNum_t) {
  const auto inviter = steam_transport::steam_id_of(sender);
  const auto target = trapshack::parse_invite(
      {reinterpret_cast<const char *>(data.data()), data.size()});
  if (!inviter || !target || target->host_id != *inviter ||
      !trapshack::steam_session::is_friend(*inviter))
    return;
  {
    std::lock_guard lock(invites_mutex);
    pending_invites[*inviter] = std::chrono::steady_clock::now();
  }
  scheduler::once(
      [inviter = *inviter] {
        refresh_presence();
        toast::show("Invite",
                    get_known_name(inviter) +
                        " invited you to play. Join from Social > Friends.",
                    "uie_t7_icon_menu_invite_sent");
      },
      scheduler::pipeline::main);
}
} // namespace

std::vector<recent_player> get_recent_players() {
  std::vector<recent_player> result;
  recent_players.access(
      [&](const std::vector<recent_player> &players) { result = players; });
  return result;
}

size_t get_recent_count() {
  size_t count{};
  recent_players.access([&](const std::vector<recent_player> &players) {
    count = players.size();
  });
  return count;
}

std::string get_known_name(const game::XUID steam_id) {
  const std::optional<friend_entry> entry = find_friend(steam_id);
  std::string name = entry ? entry->name : std::string();
  if (name.empty() || name == "Unknown") {
    recent_players.access([&](const std::vector<recent_player> &players) {
      const auto found =
          std::ranges::find(players, steam_id, &recent_player::steam_id);
      if (found != players.end())
        name = found->name;
    });
  }
  return name.empty() ? "Unknown" : name;
}

bool has_invited_us(const game::XUID steam_id) {
  std::lock_guard lock(invites_mutex);
  const auto found = pending_invites.find(steam_id);
  return found != pending_invites.end() &&
         std::chrono::steady_clock::now() - found->second < INVITE_LIFETIME;
}

bool is_friend(game::XUID steam_id) {
  bool found = false;
  friends_data.access([&](const friend_state &state) {
    for (const friend_entry &e : state.list)
      if (e.steam_id == steam_id) {
        found = true;
        break;
      }
  });
  return found;
}

int32_t get_friend_count() {
  return static_cast<int32_t>(get_friends().size());
}

friend_entry get_friend_by_index(int32_t index) {
  const std::vector<friend_entry> entries = get_friends();
  return index >= 0 && index < static_cast<int32_t>(entries.size())
             ? entries[index]
             : friend_entry{};
}

std::optional<friend_entry> find_friend(const game::XUID steam_id) {
  std::optional<friend_entry> result;
  friends_data.access([&](const friend_state &state) {
    const auto found =
        std::ranges::find(state.list, steam_id, &friend_entry::steam_id);
    if (found != state.list.end())
      result = *found;
  });
  return result;
}

std::vector<friend_entry> get_friends() {
  std::vector<friend_entry> result;
  friends_data.access([&](const friend_state &state) { result = state.list; });
  const game::XUID own_id = auth::get_guid();
  if (own_id)
    std::erase_if(result, [own_id](const friend_entry &entry) {
      return entry.steam_id == own_id;
    });
  sort_by_presence(result);
  return result;
}

bool invite_to_game(const game::XUID steam_id) {
  if (!steam_id)
    return false;
  if (!trapshack::steam_session::connected()) {
    toast::error("Invite", "Steam isn't connected. Open Steam and try again.");
    return false;
  }
  if (!trapshack::steam_session::is_friend(steam_id)) {
    toast::warn("Invite", "Add this player as a friend in Steam first.");
    return false;
  }

  const std::string target_name = get_known_name(steam_id);
  const std::string invite = nat::create_invite();
  if (invite.empty()) {
    toast::warn("Invite", "Only the host of your lobby can invite players.");
    return false;
  }
  if (!trapshack::steam_session::invite(steam_id, invite)) {
    toast::error("Invite", "Steam could not send the invite to " + target_name +
                               ". Try again.");
    return false;
  }

  const std::optional<friend_entry> entry = find_friend(steam_id);
  if (entry && entry->state != status::offline) {
    if (const auto address = steam_transport::address_of(steam_id))
      network::send(*address, "friendInvite", invite);
  }
  toast::success("Invite", "Invite sent to " + target_name + ".");
  return true;
}

bool connect_to_friend(game::XUID steam_id) {
  const std::optional<friend_entry> entry = find_friend(steam_id);
  if (!entry || entry->join_token.empty()) {
    const char *reason =
        !entry ? "You can only join your Steam friends."
        : entry->state == status::online
            ? "Your friend's party is closed. Ask them to open it to friends."
        : entry->on_steam ? "Your friend doesn't have TrapShack open."
                          : "Your friend is offline.";
    scheduler::once(
        [reason] {
          game::ui::UI_OpenErrorPopupWithMessage(game::LOCAL_CLIENT_0,
                                                 game::errorCode::UI, reason);
        },
        scheduler::pipeline::main);
    return false;
  }
  nat::begin_join({.host_id = entry->steam_id, .token = entry->join_token});
  return true;
}

void notify_presence_changed() { queue_social_update(); }

void refresh_presence() {
  if (presence_refreshing.exchange(true))
    return;
  scheduler::once(
      [] {
        std::vector<friend_entry> latest = read_steam_friends();
        bool changed{};
        friends_data.access([&](friend_state &state) {
          changed = state.list != latest;
          state.list = std::move(latest);
        });
        presence_refreshing = false;
        if (changed)
          notify_presence_changed();
      },
      scheduler::pipeline::async);
}

void remember_browser_route(const game::XUID steam_id,
                            const std::string &address) {
  if (!steam_id || address.empty())
    return;
  const auto parsed = network::address_from_string(address);
  if (!network::is_ip_address(parsed))
    return;
  std::lock_guard lock(browser_routes_mutex);
  browser_routes[network::address_to_string(parsed)] = steam_id;
}

game::XUID find_browser_route(const std::string &address) {
  const game::net::netadr_t parsed = network::address_from_string(address);
  if (!network::is_ip_address(parsed))
    return 0;
  const std::string normalized = network::address_to_string(parsed);
  std::lock_guard lock(browser_routes_mutex);
  if (browser_routes.contains(normalized)) {
    return browser_routes[normalized];
  }
  return 0;
}

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("friends");

  void post_unpack() override {
    load_recent_players();
    network::on("friendInvite", receive_invite);
    scheduler::loop(refresh_presence, scheduler::pipeline::main, 3s);
    scheduler::loop(record_recent_players, scheduler::pipeline::main, 10s);

    game::register_dvar_bool("friends_open", false, game::dvarFlags_e::NONE,
                             "Let Steam friends join without an invite");
    command::add("friends_open", [](const command::params &) {
      const bool enabled = !game::get_dvar_bool("friends_open").value_or(false);
      game::Dvar_SetFromStringByName("friends_open", enabled ? "1" : "0", true);
      if (!nat::set_open_to_friends(enabled)) {
        game::Dvar_SetFromStringByName("friends_open", "0", true);
        toast::warn("Friends",
                    "Only the host of your lobby can open it to friends.");
      } else if (enabled) {
        toast::success("FRIENDS", "Friends can now join.");
      } else {
        toast::warn("FRIENDS", "Friends can no longer join.");
      }
    });
  }
};
} // namespace friends

REGISTER_COMPONENT(friends::component)
