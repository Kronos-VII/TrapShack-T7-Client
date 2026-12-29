#include <std_include.hpp>

#include <trapshack/config_text.hpp>
#include <trapshack/party_status.hpp>
#include <trapshack/settings_file.hpp>
#include <trapshack/steam_session.hpp>
#include <utils/compression.hpp>
#include <utils/cryptography.hpp>
#include <utils/http.hpp>
#include <utils/io.hpp>
#include <utils/nt.hpp>
#include <utils/properties.hpp>
#include <utils/string.hpp>

#include "component/auth.hpp"
#include "component/nat.hpp"
#include "component/start_mode.hpp"
#include "component/steam_transport.hpp"
#include "component/workshop/workshop.hpp"
#include "html/html_window.hpp"
#include "launcher.hpp"
#include "launcher_workshop.hpp"
#include "updater.hpp"

// In case of clangd compilation
#if __has_include(<version.h>)
#include "version.h"
#else
#ifndef VERSION
#define VERSION "0"
#endif
#ifndef SHORTVERSION
#define SHORTVERSION "0"
#endif
#endif

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <atomic>
#include <map>
#include <mutex>
#include <set>
#include <shlobj.h>
#include <shlwapi.h>
#include <thread>
#include <tlhelp32.h>

// XXH3 via single-header xxhash library (must be at file scope)
#define XXH_INLINE_ALL
#include "xxhash.h"

namespace launcher {
namespace {
// The game ignores anything faster in its settings.
constexpr DWORD FASTEST_REFRESH = 240;

using display_mode_map =
    std::map<std::pair<DWORD, DWORD>, std::set<DWORD, std::greater<>>,
             std::greater<>>;

// What the main monitor can show and the game can use.
display_mode_map display_modes() {
  display_mode_map modes{};
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); ++i) {
    if (mode.dmBitsPerPel == 32 && mode.dmPelsWidth >= 1024 &&
        mode.dmPelsHeight >= 720 && mode.dmDisplayFrequency >= 50 &&
        mode.dmDisplayFrequency <= FASTEST_REFRESH) {
      modes[{mode.dmPelsWidth, mode.dmPelsHeight}].insert(
          mode.dmDisplayFrequency);
    }
  }
  return modes;
}

DWORD config_number(const std::string &config, const std::string &key) {
  return static_cast<DWORD>(std::strtoul(
      trapshack::read_config_entry(config, key + " =").value_or("0").c_str(),
      nullptr, 10));
}

// The fastest rate for the resolution in the game's settings, 0 if unknown.
DWORD best_refresh_rate(const std::string &config) {
  const std::string size =
      trapshack::read_config_entry(config, "WindowSize =").value_or("");
  for (const auto &[mode, rates] : display_modes())
    if (size == std::format("{}x{}", mode.first, mode.second))
      return *rates.begin();
  return 0;
}

struct screen_check {
  std::string details;
  const char *fix = "";
  bool good = true;
};

// Many people play at 60 on a fast screen without knowing it.
screen_check check_screen(const std::string &config) {
  DEVMODEW now{};
  now.dmSize = sizeof(now);
  EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &now);
  DWORD fastest = now.dmDisplayFrequency;
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); ++i)
    if (mode.dmPelsWidth == now.dmPelsWidth &&
        mode.dmPelsHeight == now.dmPelsHeight)
      fastest = std::max(fastest, mode.dmDisplayFrequency);

  const bool fullscreen = config_number(config, "FullScreenMode") == 1;
  const DWORD set = config_number(config, "RefreshRate");
  const DWORD best = best_refresh_rate(config);
  // 59 and 60 are the same thing.
  if (fullscreen && best > set + 5)
    return {std::format("The game runs your screen at {} Hz, but it can do {}.",
                        set, best),
            "refreshRate", false};
  if (!fullscreen && fastest > now.dmDisplayFrequency + 5)
    return {std::format("Windows runs your screen at {} Hz, but it can do {}. "
                        "Change it in Windows under Display, Advanced display.",
                        now.dmDisplayFrequency, fastest),
            "", false};
  const DWORD rate = fullscreen ? set : now.dmDisplayFrequency;
  return {std::format("Your screen runs at {} Hz.", rate)};
}

const std::filesystem::path &get_steam_workshop_path();

std::string sanitize_player_name(const std::string &name) {
  std::string result;
  for (const char c : name) {
    const uint8_t uc = static_cast<uint8_t>(c);
    if (uc >= 32 && uc <= 126)
      result += c;
  }
  return result;
}

const std::filesystem::path &get_binds_file() {
  static const std::filesystem::path result =
      game::get_game_path() / "trapshack_players" / "user" / "binds.cfg";
  return result;
}

std::map<std::string, std::string> read_launcher_binds() {
  std::map<std::string, std::string> binds;
  std::string data;
  if (!utils::io::read_file(get_binds_file(), &data))
    return binds;

  std::istringstream stream(data);
  std::string line;
  while (std::getline(stream, line)) {
    utils::string::trim(line);
    if (line.size() < 7 || _strnicmp(line.c_str(), "bind ", 5) != 0)
      continue;
    std::string rest = line.substr(5);
    const size_t separator = rest.find(' ');
    if (separator == std::string::npos)
      continue;
    std::string key = utils::string::to_lower(rest.substr(0, separator));
    std::string command = rest.substr(separator + 1);
    utils::string::trim(key);
    utils::string::trim(command);
    if (command.size() >= 2 && command.front() == '"' && command.back() == '"')
      command = command.substr(1, command.size() - 2);
    if (!key.empty() && !command.empty())
      binds[key] = command;
  }
  return binds;
}

bool valid_bind_key(const std::string &key) {
  if (key.empty() || key.size() > 32)
    return false;
  return std::none_of(key.begin(), key.end(), [](const uint8_t c) {
    return std::isspace(c) || c == '"' || c == ';';
  });
}

bool valid_bind_command(const std::string &command) {
  return !command.empty() && command.size() <= 512 &&
         command.find_first_of("\r\n\"") == std::string::npos;
}

bool write_launcher_binds(const std::map<std::string, std::string> &binds) {
  std::error_code ec;
  std::filesystem::create_directories(get_binds_file().parent_path(), ec);
  if (ec)
    return false;
  std::string data;
  for (const auto &[key, command] : binds)
    data += "bind " + key + " \"" + command + "\"\n";
  return utils::io::replace_file(get_binds_file(), data);
}

std::string launcher_binds_json() {
  rapidjson::StringBuffer buffer;
  rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
  writer.StartArray();
  for (const auto &[key, command] : read_launcher_binds()) {
    writer.StartObject();
    writer.Key("key");
    writer.String(key.c_str());
    writer.Key("command");
    writer.String(command.c_str());
    writer.EndObject();
  }
  writer.EndArray();
  return {buffer.GetString(), buffer.GetSize()};
}

std::mutex library_list_mutex;
std::string library_list_cache;
std::atomic<bool> library_list_loading{false};

std::mutex folder_picker_mutex;
std::string folder_picker_result;
std::atomic<bool> folder_picker_busy{false};
std::atomic<bool> folder_picker_done{false};

std::mutex remove_status_mutex;
std::string remove_status_message;
double remove_progress_percent = 0.0;
std::string remove_progress_details;
std::atomic<bool> remove_running{false};

void set_remove_status(const std::string &msg, double pct,
                       const std::string &details = "") {
  std::lock_guard lock(remove_status_mutex);
  remove_status_message = msg;
  remove_progress_percent = pct;
  remove_progress_details = details;
}

void reset_remove_status() {
  std::lock_guard lock(remove_status_mutex);
  remove_status_message.clear();
  remove_progress_percent = 0.0;
  remove_progress_details.clear();
}

std::mutex verify_mutex;
std::string verify_status_message;
double verify_progress_percent = 0.0;
std::string verify_progress_details;
std::vector<std::string> verify_changed_files;
std::atomic<bool> verify_running{false};
std::atomic<bool> verify_cancel_requested{false};

void set_verify_status(const std::string &msg, double pct,
                       const std::string &details) {
  std::lock_guard lock(verify_mutex);
  verify_status_message = msg;
  verify_progress_percent = pct;
  verify_progress_details = details;
}

void reset_verify_status() {
  std::lock_guard lock(verify_mutex);
  verify_status_message.clear();
  verify_progress_percent = 0.0;
  verify_progress_details.clear();
  verify_changed_files.clear();
}

std::string compute_file_xxh3(const std::filesystem::path &file_path) {
  std::ifstream file_stream(file_path, std::ios::binary);
  if (!file_stream.is_open())
    return {};

  file_stream.seekg(0, std::ios::end);
  const size_t file_size = static_cast<std::size_t>(file_stream.tellg());
  file_stream.seekg(0, std::ios::beg);

  if (file_size == 0)
    return {};

  XXH3_state_t *state = XXH3_createState();
  if (!state)
    return {};

  XXH3_64bits_reset(state);

  constexpr std::size_t read_buffer_size = 16ull * 1024ull * 1024ull; // 16MB
  std::string buffer;
  buffer.resize(read_buffer_size);

  size_t bytes_to_read = file_size;
  while (bytes_to_read > 0) {
    const size_t read_size = std::min(bytes_to_read, read_buffer_size);
    file_stream.read(buffer.data(), read_size);
    XXH3_64bits_update(state, buffer.data(), read_size);
    bytes_to_read -= read_size;
  }

  const XXH64_hash_t hash_value = XXH3_64bits_digest(state);
  XXH3_freeState(state);

  // Output as uppercase hex in native (little-endian) byte order
  static const char hex[] = "0123456789ABCDEF";
  std::string result;
  result.reserve(16);
  const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&hash_value);
  for (int i = 0; i < 8; i++) {
    result += hex[bytes[i] >> 4];
    result += hex[bytes[i] & 0x0F];
  }
  return result;
}

void verify_game_thread(const std::string &modes_csv) {
  verify_cancel_requested = false;
  set_verify_status("Preparing verification...", 0.0, "");

  try {

    std::vector<std::string> prefixes = utils::string::split(modes_csv, ',');
    for (std::string &p : prefixes)
      utils::string::trim(p);

    if (prefixes.size() == 1 && prefixes[0] == "all") {
      prefixes = {"cp_", "mp_", "zm_"};
    }

    bool want_cp = false, want_mp = false, want_zm = false;
    for (const std::string &p : prefixes) {
      if (p == "cp_")
        want_cp = true;
      else if (p == "mp_")
        want_mp = true;
      else if (p == "zm_")
        want_zm = true;
    }
    bool want_all = want_cp && want_mp && want_zm;

    std::string mode_label;
    if (want_all)
      mode_label = "All";
    else {
      if (want_zm)
        mode_label += "Zombies ";
      if (want_mp)
        mode_label += "Multiplayer ";
      if (want_cp)
        mode_label += "Campaign ";
      utils::string::trim(mode_label);
    }

    const std::filesystem::path base = std::filesystem::current_path();

    const std::filesystem::path manifest_path =
        game::get_data_path() / "launcher" / "verification.json";
    if (!std::filesystem::exists(manifest_path)) {
      set_verify_status(
          "verification.json not found in " +
              utils::io::path_text(manifest_path), 0.0, "");
      verify_running = false;
      return;
    }

    set_verify_status("Loading manifest...", 0.0, "Mode: " + mode_label);
    std::ifstream mf(manifest_path, std::ios::binary);
    std::string manifest_str((std::istreambuf_iterator<char>(mf)),
                             std::istreambuf_iterator<char>());
    mf.close();

    rapidjson::Document manifest;
    if (manifest.Parse(manifest_str.c_str()).HasParseError() ||
        !manifest.IsObject()) {
      set_verify_status("Failed to parse verification.json manifest", 0.0, "");
      verify_running = false;
      return;
    }

    const rapidjson::Document::ConstMemberIterator files_it =
        manifest.FindMember("files");
    if (files_it == manifest.MemberEnd() || !files_it->value.IsArray()) {
      set_verify_status("Invalid manifest: no files array", 0.0, "");
      verify_running = false;
      return;
    }

    auto should_include_component = [&](const std::string &comp) -> bool {
      if (comp == "redist")
        return false; // skip redistributables
      if (comp == "base")
        return true;
      if (comp == "sp")
        return want_cp;
      if (comp == "zc")
        return want_zm;
      if (comp == "dlc")
        return want_mp || want_zm;
      return want_all;
    };

    std::vector<std::string> exclude_prefixes;
    if (!want_cp) {
      exclude_prefixes.push_back("cp_");
      exclude_prefixes.push_back("en_cp_");
    }
    if (!want_mp) {
      exclude_prefixes.push_back("mp_");
      exclude_prefixes.push_back("en_mp_");
    }
    if (!want_zm) {
      exclude_prefixes.push_back("zm_");
      exclude_prefixes.push_back("en_zm_");
    }

    auto should_exclude_file = [&](const std::string &filepath) -> bool {
      if (want_all)
        return false;
      std::string fname = filepath;
      const size_t slash = fname.rfind('/');
      if (slash != std::string::npos)
        fname = fname.substr(slash + 1);
      fname = utils::string::to_lower(fname);
      for (const std::string &ex : exclude_prefixes) {
        if (fname.rfind(ex, 0) == 0)
          return true;
      }
      return false;
    };

    struct manifest_entry {
      std::string path;
      std::uint64_t expected_size;
      std::string expected_hash;
      std::string component;
    };
    std::vector<manifest_entry> files_to_check;

    set_verify_status("Filtering manifest files...", 0.0,
                      "Mode: " + mode_label);

    const rapidjson::Value &files_array = files_it->value;
    for (rapidjson::SizeType i = 0; i < files_array.Size(); i++) {
      const rapidjson::Value &entry = files_array[i];
      if (!entry.IsArray() || entry.Size() < 4)
        continue;
      if (!entry[0].IsString() || !entry[3].IsString())
        continue;

      std::string path = entry[0].GetString();
      std::uint64_t size = 0;
      if (entry[1].IsUint64())
        size = entry[1].GetUint64();
      else if (entry[1].IsInt64())
        size = static_cast<std::uint64_t>(entry[1].GetInt64());
      else if (entry[1].IsUint())
        size = entry[1].GetUint();
      std::string hash_str;
      if (entry.Size() >= 3 && entry[2].IsString())
        hash_str = entry[2].GetString();
      std::string comp = entry[3].GetString();

      if (!should_include_component(comp))
        continue;
      if (should_exclude_file(path))
        continue;

      files_to_check.push_back({path, size, hash_str, comp});
    }

    struct component_stats {
      std::string display_name;
      std::uint32_t total = 0;
      std::uint32_t ok = 0;
      std::uint32_t missing = 0;
      std::uint32_t size_mismatch = 0;
      std::uint32_t hash_mismatch = 0;
      std::vector<std::string> missing_files;
    };
    std::map<std::string, component_stats> comp_stats;

    auto friendly_comp_name = [&](const std::string &key) -> std::string {
      if (key == "base")
        return "Base Game";
      if (key == "sp")
        return "Campaign";
      if (key == "zc")
        return "Zombie Chronicles";
      if (key == "dlc") {
        if (want_mp && !want_zm)
          return "MP DLC";
        if (want_zm && !want_mp)
          return "ZM DLC";
        return "DLC";
      }
      return key;
    };
    const rapidjson::Document::ConstMemberIterator comps_it =
        manifest.FindMember("components");
    if (comps_it != manifest.MemberEnd() && comps_it->value.IsObject()) {
      for (auto it = comps_it->value.MemberBegin();
           it != comps_it->value.MemberEnd(); ++it) {
        std::string key(it->name.GetString(), it->name.GetStringLength());
        comp_stats[key].display_name = friendly_comp_name(key);
      }
    }

    // Verify each file against disk
    std::uint32_t total = static_cast<std::uint32_t>(files_to_check.size());
    std::uint32_t ok_count = 0;
    std::uint32_t missing_count = 0;
    std::uint32_t size_mismatch_count = 0;
    std::uint32_t hash_mismatch_count = 0;
    std::uint32_t warn_missing_count = 0;
    std::uint32_t warn_size_count = 0;
    std::uint32_t warn_hash_count = 0;
    std::vector<std::string> problematic_files;

    for (std::uint32_t i = 0; i < total; i++) {
      if (verify_cancel_requested) {
        set_verify_status("Cancelled", 0.0, "");
        verify_running = false;
        return;
      }

      const manifest_entry &fe = files_to_check[i];
      double pct = static_cast<double>(i) / static_cast<double>(total) * 100.0;

      std::string fname = fe.path;
      const size_t slash = fname.rfind('/');
      if (slash != std::string::npos)
        fname = fname.substr(slash + 1);
      set_verify_status("Verifying (" + mode_label + ")...", pct,
                        fname + " (" + std::to_string(i + 1) + "/" +
                            std::to_string(total) + ")");

      component_stats &cs = comp_stats[fe.component];
      if (cs.display_name.empty())
        cs.display_name = fe.component;
      cs.total++;

      std::filesystem::path full_path = base / fe.path;
      std::error_code ec;

      bool is_dlc_or_zc = (fe.component == "dlc" || fe.component == "zc");
      std::string severity = is_dlc_or_zc ? "warning" : "error";

      if (!std::filesystem::exists(full_path, ec)) {
        if (is_dlc_or_zc) {
          warn_missing_count++;
        } else {
          missing_count++;
        }
        cs.missing++;
        cs.missing_files.push_back(fe.path);
        problematic_files.push_back("[" + severity + "] " + fe.path +
                                    " (missing - " + cs.display_name + ")");
      } else {
        const size_t actual_size = std::filesystem::file_size(full_path, ec);
        if (actual_size != fe.expected_size) {
          if (is_dlc_or_zc) {
            warn_size_count++;
          } else {
            size_mismatch_count++;
          }
          cs.size_mismatch++;
          problematic_files.push_back("[" + severity + "] " + fe.path +
                                      " (wrong size - " + cs.display_name +
                                      ")");
        } else if (!fe.expected_hash.empty()) {
          const std::string actual_hash = compute_file_xxh3(full_path);
          if (actual_hash.empty()) {
            // hash computation failed (IO error) -- size matched, treat as ok
            ok_count++;
            cs.ok++;
          } else if (actual_hash != fe.expected_hash) {
            if (is_dlc_or_zc) {
              warn_hash_count++;
            } else {
              hash_mismatch_count++;
            }
            cs.hash_mismatch++;
            problematic_files.push_back("[" + severity + "] " + fe.path +
                                        " (corrupt - " + cs.display_name + ")");
          } else {
            ok_count++;
            cs.ok++;
          }
        } else {
          ok_count++;
          cs.ok++;
        }
      }
    }

    const std::uint32_t error_total =
        missing_count + size_mismatch_count + hash_mismatch_count;
    const std::uint32_t warn_total =
        warn_missing_count + warn_size_count + warn_hash_count;

    std::string result_msg = mode_label + ": Verified " +
                             std::to_string(total) +
                             " files: " + std::to_string(ok_count) + " OK";
    if (error_total > 0) {
      result_msg += " | ERRORS:";
      if (missing_count > 0)
        result_msg += " " + std::to_string(missing_count) + " missing";
      if (size_mismatch_count > 0)
        result_msg += " " + std::to_string(size_mismatch_count) + " wrong size";
      if (hash_mismatch_count > 0)
        result_msg += " " + std::to_string(hash_mismatch_count) + " corrupt";
    }
    if (warn_total > 0) {
      result_msg += " | Optional (DLC):";
      if (warn_missing_count > 0)
        result_msg += " " + std::to_string(warn_missing_count) + " missing";
      if (warn_size_count > 0)
        result_msg += " " + std::to_string(warn_size_count) + " wrong size";
      if (warn_hash_count > 0)
        result_msg += " " + std::to_string(warn_hash_count) + " corrupt";
    }
    if (error_total == 0 && warn_total == 0)
      result_msg += " - all good!";

    std::vector<std::string> comp_issues;
    for (const auto &[comp_key, cs] : comp_stats) {
      if (cs.missing > 0 || cs.size_mismatch > 0 || cs.hash_mismatch > 0) {
        std::string issue = cs.display_name + ": ";
        std::vector<std::string> parts;
        if (cs.missing > 0)
          parts.push_back(std::to_string(cs.missing) + " missing");
        if (cs.size_mismatch > 0)
          parts.push_back(std::to_string(cs.size_mismatch) + " wrong size");
        if (cs.hash_mismatch > 0)
          parts.push_back(std::to_string(cs.hash_mismatch) + " corrupt");
        for (size_t j = 0; j < parts.size(); j++) {
          if (j > 0)
            issue += ", ";
          issue += parts[j];
        }
        comp_issues.push_back(issue);
      }
    }
    if (!comp_issues.empty()) {
      result_msg += " | ";
      for (size_t i = 0; i < comp_issues.size(); i++) {
        if (i > 0)
          result_msg += " ; ";
        result_msg += comp_issues[i];
      }
    }

    {
      std::lock_guard lock(verify_mutex);
      verify_changed_files = std::move(problematic_files);
    }
    set_verify_status(result_msg, 100.0, "Done");

  } catch (...) {
    set_verify_status("Verification failed (try again)", 0.0, "");
  }
  verify_running = false;
}

bool is_safe_workshop_item_path(const std::filesystem::path &target) {
  if (!target.is_absolute())
    return false;

  std::error_code ec;
  const std::filesystem::path normalized_target =
      std::filesystem::weakly_canonical(target, ec);
  if (ec)
    return false;

  std::vector<std::filesystem::path> roots = {
      game::get_game_path() / "mods", game::get_game_path() / "usermaps"};
  const std::filesystem::path &steam_workshop = get_steam_workshop_path();
  if (!steam_workshop.empty())
    roots.push_back(steam_workshop);

  const auto lower_path = [](const std::filesystem::path &path) {
    std::wstring value = path.wstring();
    std::ranges::transform(
        value.begin(), value.end(), value.begin(),
        [](const wchar_t c) { return static_cast<wchar_t>(::towlower(c)); });
    return value;
  };

  const std::wstring target_value = lower_path(normalized_target);
  for (const std::filesystem::path &root : roots) {
    ec.clear();
    const std::filesystem::path normalized_root =
        std::filesystem::weakly_canonical(root, ec);
    if (ec)
      continue;
    std::wstring root_value = lower_path(normalized_root);
    if (!root_value.empty() && root_value.back() != L'\\' &&
        root_value.back() != L'/')
      root_value.push_back(L'\\');
    if (target_value.starts_with(root_value))
      return true;
  }
  return false;
}

} // namespace

bool workshop_remove_by_path(const std::string &path_str, std::string &error) {
  std::string p = path_str;
  utils::string::trim(p);
  if (p.empty()) {
    error = "The installation path is empty.";
    return false;
  }
  const std::filesystem::path target = utils::io::text_path(p);
  if (!is_safe_workshop_item_path(target)) {
    error = "The installation path is outside the allowed Workshop folders.";
    return false;
  }
  std::error_code ec;
  if (!std::filesystem::exists(target, ec)) {
    if (ec) {
      error = ec.message();
      return false;
    }
    launcher::workshop::try_refresh_workshop_content();
    return true;
  }
  if (!std::filesystem::is_directory(target, ec) || ec) {
    error = ec ? ec.message() : "The installation path is not a folder.";
    return false;
  }
  std::filesystem::remove_all(target, ec);
  if (ec) {
    error = ec.message();
    return false;
  }
  if (std::filesystem::exists(target, ec)) {
    error = ec ? ec.message() : "The folder still exists after removal.";
    return false;
  }
  launcher::workshop::try_refresh_workshop_content();
  return true;
}

namespace {
// The game runs inside our own program, so its file name says nothing: people
// rename downloads, and a second launcher has the same name.
constexpr const wchar_t GAME_MUTEX[] = L"Local\\TrapShackT7Game";
// The game this launcher started, until it has made the mutex.
std::atomic<HANDLE> started_game{nullptr};

bool is_our_game_running() {
  if (const HANDLE mutex = OpenMutexW(SYNCHRONIZE, FALSE, GAME_MUTEX)) {
    CloseHandle(mutex);
    return true;
  }
  const HANDLE process = started_game.load();
  return process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
}

constexpr std::string_view IMAGE_EXTENSIONS[] = {".jpg",  ".jpeg", ".png",
                                                 ".webp", ".gif",  ".bmp"};

bool path_starts_with_ignore_case(const std::string &stem,
                                  const std::string &prefix) {
  if (prefix.size() > stem.size())
    return false;
  for (size_t i = 0; i < prefix.size(); ++i) {
    if (std::tolower(static_cast<uint8_t>(stem[i])) !=
        std::tolower(static_cast<uint8_t>(prefix[i])))
      return false;
  }
  return true;
}

bool has_image_extension(const std::filesystem::path &p) {
  const std::string ext =
      utils::string::to_lower(utils::io::path_text(p.extension()));
  for (const std::string_view &e : IMAGE_EXTENSIONS)
    if (ext == e)
      return true;
  return false;
}

std::filesystem::path
find_mod_image_path(const std::filesystem::path &mod_root) {
  std::filesystem::path zone_dir = mod_root / "zone";
  std::vector<std::filesystem::path> dirs_to_scan = {mod_root};
  if (std::filesystem::exists(zone_dir))
    dirs_to_scan.push_back(zone_dir);

  std::filesystem::path found_preview, found_loading, found_any;
  for (const std::filesystem::path &dir : dirs_to_scan) {
    std::error_code ec;
    for (const std::filesystem::directory_entry &entry :
         std::filesystem::directory_iterator(dir, ec)) {
      if (!entry.is_regular_file(ec))
        continue;
      const std::u8string stem = entry.path().stem().u8string();
      const std::string stem_lower =
          utils::string::to_lower(std::string(stem.begin(), stem.end()));
      if (!has_image_extension(entry.path()))
        continue;
      std::filesystem::path abs_path =
          std::filesystem::absolute(entry.path(), ec);
      if (path_starts_with_ignore_case(stem_lower, "previewimage")) {
        if (found_preview.empty())
          found_preview = std::move(abs_path);
      } else if (path_starts_with_ignore_case(stem_lower, "loadingimage")) {
        if (found_loading.empty())
          found_loading = std::move(abs_path);
      } else if (found_any.empty())
        found_any = std::move(abs_path);
    }
  }
  if (!found_preview.empty())
    return found_preview;
  if (!found_loading.empty())
    return found_loading;
  return found_any;
}

// Encodes as UTF-8 and percent-escapes everything else, so user folders with
// accents, other scripts, spaces or '#' still resolve
std::string path_to_file_url(const std::filesystem::path &path) {
  if (path.empty())
    return {};
  std::string url = "file:///";
  for (const char8_t chr : path.generic_u8string()) {
    const unsigned char byte = static_cast<unsigned char>(chr);
    if ((byte < 0x80 && std::isalnum(byte)) || std::strchr("-._~/:", byte)) {
      url.push_back(static_cast<char>(byte));
    } else {
      url += std::format("%{:02X}", byte);
    }
  }
  return url;
}

struct mode_info {
  const char *prefix;
  const char *key;
  std::uint64_t total_size = 0;
  std::uint32_t file_count = 0;
};
constexpr std::string_view SCAN_DIRECTORIES[] = {"zone", "video"};
std::string get_mode_files_info() {
  const std::filesystem::path base = std::filesystem::current_path();

  mode_info modes[] = {{"cp_", "campaign", 0, 0},
                       {"mp_", "multiplayer", 0, 0},
                       {"zm_", "zombies", 0, 0}};
  for (const std::string_view &dir_name : SCAN_DIRECTORIES) {
    std::filesystem::path dir = base / dir_name;
    if (!std::filesystem::exists(dir))
      continue;

    std::error_code ec;
    for (const std::filesystem::directory_entry &entry :
         std::filesystem::recursive_directory_iterator(dir, ec)) {
      if (!entry.is_regular_file(ec))
        continue;
      const std::string filename =
          utils::string::to_lower(utils::io::path_text(entry.path().filename()));

      for (mode_info &m : modes) {
        if (filename.rfind(m.prefix, 0) == 0) {
          const std::uintmax_t size = entry.file_size(ec);
          m.total_size += ec ? 0 : size;
          m.file_count++;
          break;
        }
      }
    }
  }

  rapidjson::StringBuffer buf;
  rapidjson::Writer<rapidjson::StringBuffer> w(buf);
  w.StartObject();
  for (const mode_info &m : modes) {
    w.Key(m.key);
    w.StartObject();
    w.Key("count");
    w.Uint(m.file_count);
    w.Key("size");
    w.Uint64(m.total_size);
    w.Key("sizeHuman");
    w.String(::workshop::human_readable_size(m.total_size).c_str());
    w.EndObject();
  }
  w.EndObject();
  return std::string(buf.GetString(), buf.GetSize());
}

std::string remove_mode_files(const std::string &prefixes_csv) {
  const std::filesystem::path base = std::filesystem::current_path();

  std::vector<std::string> prefixes = utils::string::split(prefixes_csv, ',');
  for (std::string &p : prefixes)
    utils::string::trim(p);
  std::vector<std::filesystem::path> to_delete;
  for (const std::string_view &dir_name : SCAN_DIRECTORIES) {
    std::filesystem::path dir = base / dir_name;
    if (!std::filesystem::exists(dir))
      continue;

    std::error_code ec;
    for (const std::filesystem::directory_entry &entry :
         std::filesystem::recursive_directory_iterator(dir, ec)) {
      if (!entry.is_regular_file(ec))
        continue;
      const std::string filename =
          utils::string::to_lower(utils::io::path_text(entry.path().filename()));

      for (const std::string &prefix : prefixes) {
        if (!prefix.empty() && filename.rfind(prefix, 0) == 0) {
          to_delete.push_back(entry.path());
          break;
        }
      }
    }
  }

  std::uint64_t removed_size = 0;
  std::uint32_t removed_count = 0;
  std::uint32_t failed_count = 0;

  for (const std::filesystem::path &file : to_delete) {
    std::error_code ec;
    uintmax_t fsize = std::filesystem::file_size(file, ec);
    if (std::filesystem::remove(file, ec)) {
      removed_size += fsize;
      removed_count++;
    } else {
      failed_count++;
    }
  }

  rapidjson::StringBuffer buf;
  rapidjson::Writer<rapidjson::StringBuffer> w(buf);
  w.StartObject();
  w.Key("removedCount");
  w.Uint(removed_count);
  w.Key("removedSize");
  w.String(::workshop::human_readable_size(removed_size).c_str());
  w.Key("failedCount");
  w.Uint(failed_count);
  w.EndObject();
  return std::string(buf.GetString(), buf.GetSize());
}

const std::filesystem::path &get_steam_workshop_path() {
  static const std::filesystem::path result = []() {
    const std::filesystem::path &base = game::get_game_path();

    const std::filesystem::path steamapps = base.parent_path().parent_path();
    const std::filesystem::path workshop_path =
        steamapps / "workshop" / "content" / game::APP_ID_STR;
    return std::filesystem::exists(workshop_path) ? workshop_path
                                                  : std::filesystem::path();
  }();
  return result;
}

std::uint64_t get_folder_mtime_epoch(const std::filesystem::path &folder) {
  try {
    std::error_code ec;
    std::filesystem::file_time_type lwt =
        std::filesystem::last_write_time(folder, ec);
    if (ec)
      return 0;
    std::chrono::system_clock::time_point sctp =
        std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            lwt - std::filesystem::file_time_type::clock::now() +
            std::chrono::system_clock::now());
    return static_cast<std::uint64_t>(
        std::chrono::system_clock::to_time_t(sctp));
  } catch (...) {
    return 0;
  }
}

struct mod_item_info {
  std::string name;
  std::string folder;
  std::string internal_name; // what the game calls it
  std::string type;
  std::string id;
  std::string image;
  std::string source;
  std::string description;
  std::filesystem::path dir_path;
  std::uint64_t local_size = 0;
};

bool folder_has_zone_content(const std::filesystem::path &dir) {
  std::error_code ec;
  const std::filesystem::path zone_dir = dir / "zone";
  if (std::filesystem::exists(zone_dir, ec)) {
    for (const std::filesystem::directory_entry &f :
         std::filesystem::directory_iterator(zone_dir, ec)) {
      if (f.is_regular_file(ec) && f.path().extension() == ".ff")
        return true;
    }
  }
  for (const std::filesystem::directory_entry &f :
       std::filesystem::directory_iterator(dir, ec)) {
    if (f.is_regular_file(ec) && f.path().extension() == ".ff")
      return true;
  }
  return false;
}

bool try_parse_workshop_json(const std::filesystem::path &dir,
                             mod_item_info &item) {
  // Steam keeps the file next to the map, our own downloads in "zone".
  std::filesystem::path zone_json = dir / "zone" / "workshop.json";
  if (!utils::io::file_exists(zone_json))
    zone_json = dir / "workshop.json";
  if (!utils::io::file_exists(zone_json))
    return false;
  std::string data;
  if (!utils::io::read_file(zone_json, &data))
    return false;
  rapidjson::Document doc;
  if (doc.Parse(data.c_str()).HasParseError() || !doc.IsObject())
    return false;
  if (!doc.HasMember("Title") || !doc["Title"].IsString() ||
      !doc.HasMember("FolderName"))
    return false;
  // Titles may carry the game's color codes, such as ^1.
  item.name.clear();
  const std::string_view title = doc["Title"].GetString();
  for (size_t i = 0; i < title.size(); ++i) {
    if (title[i] == '^' && i + 1 < title.size() && title[i + 1] >= '0' &&
        title[i + 1] <= '9')
      ++i;
    else
      item.name += title[i];
  }
  if (doc["FolderName"].IsString())
    item.internal_name = doc["FolderName"].GetString();
  if (doc.HasMember("Type") && doc["Type"].IsString()) {
    item.type = utils::string::to_lower(doc["Type"].GetString()) == "map"
                    ? "map"
                    : "mod";
  }
  if (doc.HasMember("Description") && doc["Description"].IsString()) {
    item.description = doc["Description"].GetString();
    item.description = utils::string::shorten(item.description, 8000);
  }
  if (doc.HasMember("PublisherID")) {
    const rapidjson::Value &pid = doc["PublisherID"];
    if (pid.IsString())
      item.id = pid.GetString();
    else if (pid.IsInt64())
      item.id = std::to_string(pid.GetInt64());
    else if (pid.IsUint64())
      item.id = std::to_string(pid.GetUint64());
  }
  return true;
}

std::string workshop_list_json() {
  const std::filesystem::path &base = game::get_game_path();

  std::vector<mod_item_info> items;
  std::set<std::filesystem::path> seen_paths;

  const auto add_item = [&](const std::filesystem::path &dir, const char *type,
                            const bool from_steam) {
    std::error_code ec;
    if (!seen_paths.insert(std::filesystem::absolute(dir, ec)).second) {
      return true;
    }
    mod_item_info item;
    item.folder = utils::io::path_text(dir.filename());
    item.internal_name = item.folder;
    item.type = type;
    item.dir_path = dir;
    if (from_steam) {
      item.source = "steam";
    }
    if (!try_parse_workshop_json(dir, item)) {
      if (!folder_has_zone_content(dir)) {
        return false;
      }
      item.name = item.folder;
      if (utils::string::is_numeric(item.folder)) {
        item.id = item.folder;
      }
    }
    item.local_size = ::workshop::compute_folder_size_bytes(dir);
    const std::filesystem::path image_path = find_mod_image_path(dir);
    if (!image_path.empty()) {
      item.image = path_to_file_url(image_path);
    }
    items.push_back(std::move(item));
    return true;
  };

  const auto scan = [&](const std::filesystem::path &parent, const char *type,
                        const bool from_steam) {
    std::error_code ec;
    for (const std::filesystem::directory_entry &entry :
         std::filesystem::directory_iterator(parent, ec)) {
      if (!entry.is_directory(ec) || add_item(entry.path(), type, from_steam) ||
          !from_steam) {
        continue;
      }
      for (const std::filesystem::directory_entry &child :
           std::filesystem::directory_iterator(entry.path(), ec)) {
        if (child.is_directory(ec)) {
          add_item(child.path(), type, from_steam);
        }
      }
    }
  };

  scan(base / "usermaps", "map", false);
  scan(base / "mods", "mod", false);
  const std::filesystem::path &steam_ws = get_steam_workshop_path();
  if (!steam_ws.empty()) {
    scan(steam_ws, "mod", true);
  }

  std::vector<std::string> all_ids;
  for (const mod_item_info &it : items) {
    if (!it.id.empty())
      all_ids.push_back(it.id);
  }
  std::map<std::string, workshop::workshop_item_meta> meta_map =
      workshop::batch_get_workshop_meta(all_ids);

  rapidjson::StringBuffer buf;
  rapidjson::Writer<rapidjson::StringBuffer> w(buf);
  w.StartArray();
  for (const mod_item_info &it : items) {
    w.StartObject();
    w.Key("name");
    w.String(it.name.c_str());
    w.Key("folder");
    w.String(it.folder.c_str());
    w.Key("internalName");
    w.String(it.internal_name.c_str());
    w.Key("type");
    w.String(it.type.c_str());
    w.Key("id");
    w.String(it.id.c_str());
    if (!it.image.empty()) {
      w.Key("image");
      w.String(it.image.c_str());
    }
    if (!it.source.empty()) {
      w.Key("source");
      w.String(it.source.c_str());
    }
    w.Key("path");
    w.String(utils::io::path_text(it.dir_path).c_str());

    w.Key("localSize");
    w.Uint64(it.local_size);
    if (!it.description.empty()) {
      w.Key("description");
      w.String(it.description.c_str());
    }

    if (!it.id.empty()) {
      std::map<std::string, workshop::workshop_item_meta>::iterator mi =
          meta_map.find(it.id);
      if (mi != meta_map.end()) {
        const workshop::workshop_item_meta &m = mi->second;
        if (m.time_updated > 0) {
          uint64_t local_mtime = get_folder_mtime_epoch(it.dir_path);
          if (local_mtime > 0 && m.time_updated > local_mtime) {
            w.Key("needsUpdate");
            w.Bool(true);
          }
        }
        if (m.file_size > 0) {
          w.Key("file_size");
          w.Uint64(m.file_size);
        }
        if (m.subs > 0) {
          w.Key("subs");
          w.Int64(m.subs);
        }
        if (m.favorites > 0) {
          w.Key("favorites");
          w.Int64(m.favorites);
        }
        if (m.star_rating > 0) {
          w.Key("starRating");
          w.Int(m.star_rating);
        }
        if (!m.description.empty() && it.description.empty()) {
          w.Key("description");
          w.String(m.description.c_str());
        }
        if (it.image.empty() && !m.preview_url.empty()) {
          w.Key("image");
          w.String(m.preview_url.c_str());
        }
      }
    }
    w.EndObject();
  }
  w.EndArray();
  return std::string(buf.GetString(), buf.GetSize());
}

std::string normalize_option_token(std::string token) {
  utils::string::trim(token);

  if (token.empty()) {
    return {};
  }

  while (!token.empty() && token.front() == '-') {
    token.erase(token.begin());
  }

  token = utils::string::to_lower(std::move(token));

  if (token == "safe-mode") {
    token = "safe";
  }
  return token;
}

bool has_launch_option(const std::vector<std::string> &options,
                       const std::string_view wanted) {
  return std::ranges::any_of(options, [wanted](const std::string &option) {
    return normalize_option_token(option) == wanted;
  });
}

bool relaunch_with_launch_options(const std::vector<std::string> &options) {
  const utils::nt::library self =
      utils::nt::library::get_by_address(relaunch_with_launch_options);
  const std::wstring exe_path = self.get_path().wstring();

  STARTUPINFOW startup_info{};
  PROCESS_INFORMATION process_info{};
  startup_info.cb = sizeof(startup_info);
  std::wstring console_title =
      utils::string::convert(std::string("TrapShack T7 " SHORTVERSION));
  startup_info.lpTitle = console_title.data();

  std::wstring command_line = L"\"" + exe_path + L"\"";

  int num_args = 0;
  LPWSTR *const argv = CommandLineToArgvW(GetCommandLineW(), &num_args);
  if (argv) {
    for (int i = 1; i < num_args; ++i) {
      const std::wstring_view arg = argv[i];
      if (_wcsicmp(argv[i], L"norelaunch") == 0 ||
          _wcsicmp(argv[i], L"update") == 0) {
        continue;
      }
      command_line.append(L" \"").append(arg).append(L"\"");
    }
    LocalFree(argv);
  }

  command_line += L" \"-launch\"";
  for (const std::string &raw : options) {
    const std::string token = normalize_option_token(raw);
    if (token.empty()) {
      continue;
    }

    command_line +=
        L" \"-" + utils::io::text_path(token).native() + L"\"";
  }

  const DWORD creation_flags =
      has_launch_option(options, "noconsole") ? 0 : CREATE_NEW_CONSOLE;
  if (CreateProcessW(exe_path.c_str(), command_line.data(), nullptr, nullptr,
                     false, creation_flags, nullptr, nullptr, &startup_info,
                     &process_info)) {
    if (process_info.hThread && process_info.hThread != INVALID_HANDLE_VALUE) {
      CloseHandle(process_info.hThread);
    }

    if (process_info.hProcess &&
        process_info.hProcess != INVALID_HANDLE_VALUE) {
      if (const HANDLE previous = started_game.exchange(process_info.hProcess))
        CloseHandle(previous);
    }

    return true;
  }

  return false;
}

std::filesystem::path profile_path() {
  return game::get_game_path() / "trapshack_players";
}

std::filesystem::path backups_path() {
  return game::get_appdata_path() / "backups";
}

std::filesystem::path crash_reports_path() {
  return game::get_appdata_path() / "minidumps";
}

std::string timestamp_for_file() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
  localtime_s(&local, &now);
  char buffer[32]{};
  std::strftime(buffer, sizeof(buffer), "%Y%m%d-%H%M%S", &local);
  return buffer;
}

std::string strip_color_codes(const std::string &text) {
  std::string result;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '^' && i + 1 < text.size() &&
        std::isdigit(static_cast<unsigned char>(text[i + 1]))) {
      ++i;
      continue;
    }
    result += text[i];
  }
  return result;
}

// Zips trapshack_players into the backups folder. Returns the backup, an empty
// path if there was nothing to back up, or nothing if it could not be saved.
std::optional<std::filesystem::path>
back_up_profile(const std::string &suffix = {}) {
  const std::filesystem::path profile = profile_path();
  std::error_code ec;
  if (!std::filesystem::is_directory(profile, ec))
    return std::filesystem::path{};

  utils::compression::zip::archive archive;
  size_t files = 0;
  for (const std::filesystem::directory_entry &entry :
       std::filesystem::recursive_directory_iterator(profile, ec)) {
    if (!entry.is_regular_file(ec))
      continue;
    std::string data;
    if (!utils::io::read_file(entry.path(), &data))
      return std::nullopt;
    std::string name =
        utils::io::path_text(entry.path().lexically_relative(profile));
    std::ranges::replace(name, '\\', '/');
    archive.add(std::move(name), std::move(data));
    ++files;
  }
  if (ec)
    return std::nullopt;
  if (!files)
    return std::filesystem::path{};

  std::filesystem::create_directories(backups_path(), ec);
  const std::filesystem::path file =
      backups_path() / ("profile-" + timestamp_for_file() + suffix + ".zip");
  if (!archive.write(file))
    return std::nullopt;
  return file;
}

// Replaces trapshack_players with the contents of a backup. Extracts to a
// temporary folder first so a broken backup leaves the profile untouched.
bool restore_profile(const std::filesystem::path &backup) {
  std::string data;
  if (!utils::io::read_file(backup, &data))
    return false;
  const std::unordered_map<std::string, std::vector<uint8_t>> files =
      utils::compression::zip::extract(data);
  if (files.empty())
    return false;

  const std::filesystem::path profile = profile_path();
  const std::filesystem::path staging =
      profile.parent_path() / "trapshack_players.restore";
  std::error_code ec;
  std::filesystem::remove_all(staging, ec);
  const auto clean_up =
      gsl_lite::finally([&] { std::filesystem::remove_all(staging, ec); });
  for (const auto &[name, contents] : files) {
    const std::filesystem::path relative =
        utils::io::text_path(name).lexically_normal();
    // Reject entries that would land outside the profile folder
    if (relative.empty() || relative.is_absolute() ||
        relative.has_root_name() || *relative.begin() == "..")
      return false;
    if (!utils::io::write_file(staging / relative, contents))
      return false;
  }
  return utils::io::replace_directory(profile, staging);
}
} // namespace

constexpr const char *STEAM_WORKSHOP_API =
    "https://api.steampowered.com/ISteamRemoteStorage/GetPublishedFileDetails/"
    "v1/";
constexpr int BO3_APP_ID = 311210;

std::string get_steam_workshop_preview_url(const std::string &workshop_id) {
  if (workshop_id.empty())
    return {};
  try {
    std::string body = "itemcount=1&publishedfileids[0]=" + workshop_id;
    std::optional<std::string> resp =
        utils::http::post_data(STEAM_WORKSHOP_API, body, 3);
    if (!resp || resp->empty())
      return {};

    rapidjson::Document doc;
    if (doc.Parse(resp->c_str()).HasParseError() || !doc.IsObject())
      return {};
    const rapidjson::Document::ConstMemberIterator resp_it =
        doc.FindMember("response");
    if (resp_it == doc.MemberEnd() || !resp_it->value.IsObject())
      return {};
    const rapidjson::Document::ConstMemberIterator details_it =
        resp_it->value.FindMember("publishedfiledetails");
    if (details_it == resp_it->value.MemberEnd() ||
        !details_it->value.IsArray() || details_it->value.Empty())
      return {};

    const rapidjson::Value &first = details_it->value[0];
    if (!first.IsObject())
      return {};
    const rapidjson::Value::ConstMemberIterator consumer_it =
        first.FindMember("consumer_app_id");
    if (consumer_it == first.MemberEnd())
      return {};
    int app_id = 0;
    if (consumer_it->value.IsInt())
      app_id = consumer_it->value.GetInt();
    else if (consumer_it->value.IsInt64())
      app_id = static_cast<int>(consumer_it->value.GetInt64());
    else if (consumer_it->value.IsString())
      app_id = std::atoi(consumer_it->value.GetString());
    if (app_id != BO3_APP_ID)
      return {};

    const rapidjson::Value::ConstMemberIterator preview_it =
        first.FindMember("preview_url");
    if (preview_it == first.MemberEnd() || !preview_it->value.IsString())
      return {};
    return std::string(preview_it->value.GetString(),
                       preview_it->value.GetStringLength());
  } catch (...) {
    return {};
  }
}

// Windows lets go of it when the process ends, however it ends.
void mark_game_running() { CreateMutexW(nullptr, FALSE, GAME_MUTEX); }

bool is_game_process_running() {
  if (is_our_game_running())
    return true;

  const DWORD self_pid = GetCurrentProcessId();
  const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE)
    return false;

  PROCESSENTRY32W pe{};
  pe.dwSize = sizeof(pe);

  if (Process32FirstW(snap, &pe)) {
    do {
      if (pe.th32ProcessID == self_pid)
        continue;

      std::wstring name(pe.szExeFile);

      // Check for game process
      if (_wcsicmp(name.c_str(), L"BlackOps3.exe") == 0) {
        CloseHandle(snap);
        return true;
      }

    } while (Process32NextW(snap, &pe));
  }

  CloseHandle(snap);
  return false;
}

std::string text_at(const std::vector<html_argument> &params,
                    const size_t index) {
  return index < params.size() && params[index].is_string()
             ? params[index].get_string()
             : "";
}

bool is_web_or_steam_link(const std::string &url) {
  const std::string lower = utils::string::to_lower(url);
  return lower.starts_with("https://") || lower.starts_with("http://") ||
         lower.starts_with("steam://");
}

// A Steam profile picture as a bitmap the page can show, at half size because
// Steam's are far larger than the launcher draws them.
std::string avatar_image(const uint64_t id) {
  const auto source = trapshack::steam_session::avatar(id);
  const uint32_t width = source.width / 2;
  const uint32_t height = source.height / 2;
  if (!width || !height)
    return {};

  constexpr size_t HEADER_SIZE =
      sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
  const size_t pixels_size = static_cast<size_t>(width) * height * 4;
  BITMAPFILEHEADER file{};
  file.bfType = 0x4D42;
  file.bfSize = static_cast<DWORD>(HEADER_SIZE + pixels_size);
  file.bfOffBits = HEADER_SIZE;
  BITMAPINFOHEADER info{};
  info.biSize = sizeof(info);
  info.biWidth = static_cast<LONG>(width);
  info.biHeight = -static_cast<LONG>(height);
  info.biPlanes = 1;
  info.biBitCount = 32;

  std::string data;
  data.reserve(HEADER_SIZE + pixels_size);
  data.append(reinterpret_cast<const char *>(&file), sizeof(file));
  data.append(reinterpret_cast<const char *>(&info), sizeof(info));
  const auto average = [&](const uint32_t x, const uint32_t y,
                           const uint32_t channel) {
    const size_t stride = static_cast<size_t>(source.width) * 4;
    const uint8_t *pixel =
        source.pixels.data() + y * 2 * stride + x * 8 + channel;
    return static_cast<char>(
        (pixel[0] + pixel[4] + pixel[stride] + pixel[stride + 4] + 2) / 4);
  };
  for (uint32_t y = 0; y < height; ++y)
    for (uint32_t x = 0; x < width; ++x)
      data.append({average(x, y, 2), average(x, y, 1), average(x, y, 0),
                   static_cast<char>(0xFF)});
  return "data:image/bmp;base64," + utils::cryptography::base64::encode(data);
}

std::string friends_state() {
  rapidjson::StringBuffer buffer;
  rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
  writer.StartObject();
  writer.Key("connected");
  writer.Bool(trapshack::steam_session::connected());

  writer.Key("steam");
  switch (trapshack::steam_session::steam_client()) {
    using enum trapshack::steam_session::client_state;
  case missing:
    writer.String("missing");
    break;
  case closed:
    writer.String("closed");
    break;
  case signed_out:
    writer.String("signedOut");
    break;
  case ready:
    writer.String("ready");
    break;
  }

  // While the game runs it handles invites itself, so leave Steam to it.
  const bool playing = is_game_process_running();
  if (playing)
    steam_transport::stop();
  else
    steam_transport::start();
  writer.Key("me");
  writer.String(std::to_string(trapshack::steam_session::own_id()).c_str());
  writer.Key("myName");
  writer.String(trapshack::steam_session::own_name().c_str());
  writer.Key("playing");
  writer.Bool(playing);

  const uint64_t inviter = steam_transport::accepted_invite_host();
  std::string inviter_name;
  writer.Key("friends");
  writer.StartArray();
  for (const auto &entry : trapshack::steam_session::friends()) {
    if (entry.id == inviter)
      inviter_name = entry.name;
    const auto target = trapshack::parse_invite(entry.connect);
    const bool open = target && target->host_id == entry.id;
    writer.StartObject();
    writer.Key("id");
    writer.String(std::to_string(entry.id).c_str());
    writer.Key("name");
    writer.String(entry.name.c_str());
    writer.Key("state");
    writer.String(entry.in_client && open ? "open"
                  : entry.in_client       ? "client"
                  : entry.online          ? "online"
                                          : "offline");
    if (entry.in_bo3 || entry.in_other_game) {
      writer.Key("game");
      writer.String(entry.in_bo3 ? "bo3" : "other");
    }
    if (const auto party = trapshack::parse_party_status(entry.party);
        party && open) {
      writer.Key("party");
      writer.StartObject();
      writer.Key("mode");
      writer.String(party->mode.c_str());
      writer.Key("map");
      writer.String(party->map.c_str());
      writer.Key("players");
      writer.Uint(party->players);
      writer.Key("max");
      writer.Uint(party->max_players);
      writer.Key("inMatch");
      writer.Bool(party->in_match);
      writer.EndObject();
    }
    writer.EndObject();
  }
  writer.EndArray();

  if (inviter) {
    writer.Key("joining");
    writer.String(inviter_name.empty() ? "your friend" : inviter_name.c_str());
  }
  if (const auto error = steam_transport::take_invite_error()) {
    writer.Key("error");
    writer.String(*error == trapshack::invite_error::version_mismatch
                      ? "You and your friend have different TrapShack "
                        "versions. Both of you should update."
                      : "That invite could not be read. Ask your friend for a "
                        "new one.");
  }
  writer.EndObject();
  return buffer.GetString();
}

bool join_friend(const uint64_t id) {
  for (const auto &entry : trapshack::steam_session::friends()) {
    if (entry.id != id || !entry.in_client)
      continue;
    const auto target = trapshack::parse_invite(entry.connect);
    if (!target || target->host_id != id)
      return false;
    steam_transport::join(*target);
    return true;
  }
  return false;
}

void remove_all_items() {
  set_remove_status("Preparing removal...", -1.0);
  std::vector<std::filesystem::path> folders;
  std::error_code ec;
  for (const std::filesystem::path &parent :
       {game::get_game_path() / "mods", game::get_game_path() / "usermaps",
        get_steam_workshop_path()})
    for (const std::filesystem::directory_entry &entry :
         std::filesystem::directory_iterator(parent, ec))
      if (entry.is_directory(ec))
        folders.push_back(entry.path());
  if (folders.empty()) {
    set_remove_status("Nothing to remove", 100.0);
    return;
  }

  size_t failed = 0;
  for (size_t i = 0; i < folders.size(); ++i) {
    set_remove_status("Removing mods...",
                      100.0 * static_cast<double>(i) /
                          static_cast<double>(folders.size()),
                      std::format("{}  ({}/{})",
                                  utils::io::path_text(folders[i].filename()),
                                  i + 1, folders.size()));
    std::filesystem::remove_all(folders[i], ec);
    failed += ec ? 1 : 0;
  }
  if (failed)
    set_remove_status("Removal failed", 0.0,
                      std::format("{} of {} items could not be removed. Close "
                                  "the game and try again.",
                                  failed, folders.size()));
  else
    set_remove_status("Removal complete", 100.0,
                      std::format("{} item{} removed", folders.size(),
                                  folders.size() == 1 ? "" : "s"));
  launcher::workshop::try_refresh_workshop_content();
}

CComVariant start_removal(std::function<void()> remove) {
  if (remove_running.exchange(true))
    return CComVariant("already_running");
  std::thread([remove = std::move(remove)] {
    try {
      remove();
    } catch (const std::exception &e) {
      set_remove_status("Removal failed", 0.0, e.what());
    }
    {
      std::lock_guard lock(library_list_mutex);
      library_list_cache.clear();
    }
    // Leaves the page time to show how it went.
    std::this_thread::sleep_for(std::chrono::milliseconds(800));
    reset_remove_status();
    remove_running = false;
  }).detach();
  return CComVariant("started");
}

bool run() {
  updater::clean_up();
  steam_transport::start();

  // Use shared pointers for results to avoid capture-by-reference crashes on
  // exit
  std::shared_ptr<bool> run_game = std::make_shared<bool>(false);
  std::shared_ptr<bool> restart = std::make_shared<bool>(false);
  std::shared_ptr<std::vector<std::string>> launch_options =
      std::make_shared<std::vector<std::string>>();
  {
    html_window window("TrapShack T7", 1672, 941, WS_OVERLAPPEDWINDOW, true);

    window.get_html_frame()->register_callback(
        "openFolder",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return {};
          const std::filesystem::path folder =
              utils::io::text_path(params[0].get_string());
          std::error_code error;
          if (folder.is_absolute() &&
              std::filesystem::is_directory(folder, error))
            ShellExecuteW(nullptr, L"explore", folder.c_str(), nullptr, nullptr,
                          SW_SHOWNORMAL);
          return {};
        });

    window.get_html_frame()->register_callback(
        "openSteam",
        [](const std::vector<html_argument> &params) -> CComVariant {
          trapshack::steam_session::open_steam(
              !params.empty() && params[0].is_bool() && params[0].get_bool());
          return {};
        });

    window.get_html_frame()->register_callback(
        "windowAction",
        [&window](const std::vector<html_argument> &params) -> CComVariant {
          if (!params.empty() && params[0].is_string())
            window.perform(params[0].get_string());
          return {};
        });

    window.get_html_frame()->register_callback(
        "avatar", [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return {};
          const std::string image = avatar_image(
              std::strtoull(params[0].get_string().c_str(), nullptr, 10));
          return page_text(image);
        });

    window.get_html_frame()->register_callback(
        "zombieRecords",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          return page_text(
              trapshack::load_setting("trapshack_players/zombies_records.json",
                                      "records")
                  .value_or(""));
        });

    window.get_html_frame()->register_callback(
        "news", [](const std::vector<html_argument> & /*params*/) {
          std::string text;
          utils::io::read_file(game::get_data_path() / "launcher" / "news.md",
                               &text);
          return page_text(text);
        });

    window.get_html_frame()->register_callback(
        "getVersion",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          return CComVariant(SHORTVERSION);
        });

    window.get_html_frame()->register_callback(
        "checkForUpdate",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          updater::check();
          return {};
        });

    window.get_html_frame()->register_callback(
        "installUpdate",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          // The game runs from the same file.
          if (is_game_process_running())
            return CComVariant("playing");
          updater::install();
          return CComVariant("ok");
        });

    window.get_html_frame()->register_callback(
        "cancelUpdate",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          updater::cancel();
          return {};
        });

    window.get_html_frame()->register_callback(
        "updateState",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          return page_text(updater::state());
        });

    window.get_html_frame()->register_callback(
        "restartToUpdate",
        [&window, restart](
            const std::vector<html_argument> & /*params*/) -> CComVariant {
          *restart = true;
          window.get_window()->close();
          return {};
        });

    window.get_html_frame()->register_callback(
        "openUrl", [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty())
            return {};

          const html_argument &param = params[0];
          if (!param.is_string())
            return {};

          const std::string url = param.get_string();
          // Workshop descriptions contain links, and Windows would happily
          // start a program for anything that is not a web address.
          if (is_web_or_steam_link(url))
            ShellExecuteA(nullptr, "open", url.data(), nullptr, nullptr,
                          SW_SHOWNORMAL);

          return {};
        });

    window.get_html_frame()->register_callback(
        "getGamePath",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          return page_text(
              utils::io::path_text(std::filesystem::current_path()));
        });

    window.get_html_frame()->register_callback(
        "openFolderPicker",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          if (folder_picker_busy.exchange(true)) {
            return CComVariant("busy");
          }
          folder_picker_done = false;
          {
            std::lock_guard lock(folder_picker_mutex);
            folder_picker_result.clear();
          }

          std::thread([]() {
            CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            std::string selected;
            try {
              IFileOpenDialog *pfd = nullptr;
              HRESULT hr =
                  CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                                   CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd));
              if (SUCCEEDED(hr) && pfd) {
                DWORD opts = 0;
                pfd->GetOptions(&opts);
                pfd->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
                pfd->SetTitle(L"Select your Black Ops 3 installation folder");

                hr = pfd->Show(nullptr);
                if (SUCCEEDED(hr)) {
                  IShellItem *psi = nullptr;
                  if (SUCCEEDED(pfd->GetResult(&psi))) {
                    LPWSTR path_buf = nullptr;
                    if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH,
                                                      &path_buf)) &&
                        path_buf) {
                      const std::wstring wp(path_buf);
                      const int len =
                          WideCharToMultiByte(CP_UTF8, 0, wp.c_str(), -1,
                                              nullptr, 0, nullptr, nullptr);
                      if (len > 0) {
                        selected.resize(len - 1);
                        WideCharToMultiByte(CP_UTF8, 0, wp.c_str(), -1,
                                            &selected[0], len, nullptr,
                                            nullptr);
                      }
                      CoTaskMemFree(path_buf);
                    }
                    psi->Release();
                  }
                }
                pfd->Release();
              }
            } catch (...) {
            }

            if (!selected.empty()) {
              const std::filesystem::path sel = utils::io::text_path(selected);
              const bool has_client =
                  utils::io::file_exists(sel / "BlackOps3.exe");
              if (!has_client) {
                std::lock_guard lock(folder_picker_mutex);
                folder_picker_result = "invalid";
              } else {
                const std::filesystem::path path_file =
                    game::get_appdata_path() / "user" / "game_path.txt";
                std::error_code ec;
                std::filesystem::create_directories(path_file.parent_path(),
                                                    ec);
                utils::io::replace_file(path_file, selected);
                SetCurrentDirectoryW(sel.c_str());

                std::lock_guard lock(folder_picker_mutex);
                folder_picker_result = selected;
              }
            } else {
              std::lock_guard lock(folder_picker_mutex);
              folder_picker_result = "cancelled";
            }

            CoUninitialize();
            folder_picker_done = true;
            folder_picker_busy = false;
          }).detach();

          return CComVariant("ok");
        });

    window.get_html_frame()->register_callback(
        "getFolderPickerResult",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          if (!folder_picker_done.load())
            return CComVariant("pending");
          std::lock_guard lock(folder_picker_mutex);
          return page_text(folder_picker_result);
        });

    window.get_html_frame()->register_callback(
        "workshopRemoveAll",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          return start_removal(remove_all_items);
        });

    window.get_html_frame()->register_callback(
        "workshopRemoveByPath",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return {};
          return start_removal([path = params[0].get_string()] {
            set_remove_status("Removing mod...", -1.0, path);
            std::string error;
            if (workshop_remove_by_path(path, error))
              set_remove_status("Removal complete", 100.0);
            else
              set_remove_status("Removal failed", 0.0, error);
          });
        });

    window.get_html_frame()->register_callback(
        "workshopList",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          std::lock_guard lock(library_list_mutex);
          if (!library_list_cache.empty())
            return launcher::workshop::utf8_variant(library_list_cache);
          return CComVariant("[]");
        });

    window.get_html_frame()->register_callback(
        "workshopListAsync",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          if (library_list_loading.load())
            return CComVariant("already_loading");
          library_list_loading = true;
          std::thread([]() {
            try {
              std::string json = workshop_list_json();
              {
                std::lock_guard lock(library_list_mutex);
                library_list_cache = std::move(json);
              }
            } catch (...) {
            }
            library_list_loading = false;
          }).detach();
          return CComVariant("started");
        });

    window.get_html_frame()->register_callback(
        "workshopListIsLoading",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          return CComVariant(library_list_loading.load() ? "true" : "false");
        });

    window.get_html_frame()->register_callback(
        "getModeFilesInfo",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          return page_text(get_mode_files_info());
        });

    window.get_html_frame()->register_callback(
        "removeModeFiles",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return CComVariant("{}");
          std::string result = remove_mode_files(params[0].get_string());
          return page_text(result);
        });

    launcher::workshop::register_callbacks(window.get_html_frame());

    window.get_html_frame()->register_callback(
        "verifyGameFiles",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return CComVariant("");
          std::string modes = params[0].get_string();
          utils::string::trim(modes);
          if (modes.empty())
            return CComVariant("");
          if (verify_running.exchange(true))
            return CComVariant("already_running");
          reset_verify_status();
          std::thread(verify_game_thread, modes).detach();
          return CComVariant("started");
        });

    window.get_html_frame()->register_callback(
        "getVerifyStatus",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          std::lock_guard lock(verify_mutex);
          rapidjson::StringBuffer buf;
          rapidjson::Writer<rapidjson::StringBuffer> w(buf);
          w.StartObject();
          w.Key("message");
          w.String(verify_status_message.c_str());
          w.Key("progress");
          w.Double(verify_progress_percent);
          w.Key("details");
          w.String(verify_progress_details.c_str());
          w.Key("running");
          w.Bool(verify_running.load());
          w.Key("changedFiles");
          w.StartArray();
          for (const std::string &f : verify_changed_files)
            w.String(f.c_str());
          w.EndArray();
          w.EndObject();
          return page_text(std::string(buf.GetString(), buf.GetSize()));
        });

    window.get_html_frame()->register_callback(
        "cancelVerify",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          verify_cancel_requested = true;
          return CComVariant("cancel_requested");
        });

    window.get_html_frame()->register_callback(
        "getRemoveStatus",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          std::lock_guard lock(remove_status_mutex);
          rapidjson::StringBuffer buf;
          rapidjson::Writer<rapidjson::StringBuffer> w(buf);
          w.StartObject();
          w.Key("message");
          w.String(remove_status_message.c_str());
          w.Key("progress");
          w.Double(remove_progress_percent);
          w.Key("details");
          w.String(remove_progress_details.c_str());
          w.Key("running");
          w.Bool(remove_running.load());
          w.EndObject();
          return page_text(std::string(buf.GetString(), buf.GetSize()));
        });

    window.get_html_frame()->register_callback(
        "readLaunchOptions",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          const std::optional<std::string> stored =
              utils::properties::load("launchOptions");
          if (!stored) {
            return CComVariant("");
          }
          return page_text(*stored);
        });

    window.get_html_frame()->register_callback(
        "saveLaunchOptions",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return CComVariant("error");
          utils::properties::store("launchOptions", params[0].get_string());
          return CComVariant("ok");
        });

    window.get_html_frame()->register_callback(
        "readLauncherSettings",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          const std::optional<std::string> stored =
              utils::properties::load("launcherUiSettings");
          return page_text(stored.value_or(""));
        });

    window.get_html_frame()->register_callback(
        "saveLauncherSettings",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return CComVariant("error");
          const std::string data = params[0].get_string();
          rapidjson::Document document;
          if (document.Parse(data.c_str()).HasParseError() ||
              !document.IsObject())
            return CComVariant("invalid_json");
          utils::properties::store("launcherUiSettings", data);
          return CComVariant("ok");
        });

    window.get_html_frame()->register_callback(
        "readBinds",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          return page_text(launcher_binds_json());
        });

    window.get_html_frame()->register_callback(
        "saveBind",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.size() < 2 || !params[0].is_string() ||
              !params[1].is_string())
            return CComVariant("error");
          std::string key = utils::string::to_lower(params[0].get_string());
          std::string command = params[1].get_string();
          utils::string::trim(key);
          utils::string::trim(command);
          if (!valid_bind_key(key))
            return CComVariant("invalid_key");
          if (!valid_bind_command(command))
            return CComVariant("invalid_command");
          std::map<std::string, std::string> binds = read_launcher_binds();
          binds[key] = command;
          return CComVariant(write_launcher_binds(binds) ? "ok"
                                                         : "write_error");
        });

    window.get_html_frame()->register_callback(
        "removeBind",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return CComVariant("error");
          std::string key = utils::string::to_lower(params[0].get_string());
          utils::string::trim(key);
          std::map<std::string, std::string> binds = read_launcher_binds();
          binds.erase(key);
          return CComVariant(write_launcher_binds(binds) ? "ok"
                                                         : "write_error");
        });

    window.get_html_frame()->register_callback(
        "readPlayerName",
        []([[maybe_unused]] const std::vector<html_argument> &params)
            -> CComVariant {
          const std::optional<std::string> stored_name =
              utils::properties::load("playerName");
          std::string name;
          if (stored_name)
            name = sanitize_player_name(*stored_name);
          if (name.empty())
            name = sanitize_player_name(utils::nt::get_user_name());
          if (name.empty())
            name = "Unknown Soldier";
          return page_text(name);
        });

    // Nobody has picked a name or started the game here yet.
    window.get_html_frame()->register_callback(
        "isNewPlayer",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          return CComVariant(!utils::properties::load("playerName"));
        });

    window.get_html_frame()->register_callback(
        "savePlayerName",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (!params.empty() && params[0].is_string()) {
            std::string name = sanitize_player_name(params[0].get_string());
            utils::string::trim(name);
            if (!name.empty()) {
              if (name.size() > 16)
                name.resize(16);
              utils::properties::store("playerName", name);
            }
          }
          return CComVariant("");
        });

    window.get_html_frame()->register_callback(
        "friendsState",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          return page_text(friends_state());
        });

    window.get_html_frame()->register_callback(
        "joinFriend",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return CComVariant(false);
          return CComVariant(join_friend(
              std::strtoull(params[0].get_string().c_str(), nullptr, 10)));
        });

    // What the main monitor can show: {"1920x1080": [144, 60], ...}
    window.get_html_frame()->register_callback(
        "displayModes",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          const auto modes = display_modes();

          rapidjson::StringBuffer buffer{};
          rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
          writer.StartObject();
          for (const auto &[size, rates] : modes) {
            writer.Key(
                std::format("{}x{}", size.first, size.second).c_str());
            writer.StartArray();
            for (const DWORD rate : rates) {
              writer.Uint(rate);
            }
            writer.EndArray();
          }
          writer.EndObject();
          return page_text(buffer.GetString());
        });

    window.get_html_frame()->register_callback(
        "getGameSettings",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          rapidjson::StringBuffer buf;
          rapidjson::Writer<rapidjson::StringBuffer> w(buf);
          w.StartObject();

          const std::filesystem::path cwd = std::filesystem::current_path();
          const std::filesystem::path config_path =
              cwd / "trapshack_players" / "config.ini";

          std::string content;
          if (utils::io::read_file(config_path, &content)) {
              constexpr std::string_view keys[] = {"MaxFPS",
                                                   "FOV",
                                                   "FullScreenMode",
                                                   "WindowSize",
                                                   "RefreshRate",
                                                   "Vsync",
                                                   "DrawFPS",
                                                   "SmoothFramerate",
                                                   "RestrictGraphicsOptions",
                                                   "MaxFrameLatency",
                                                   "SerializeRender",
                                                   "VideoMemory",
                                                   "StreamMinResident"};
              for (const std::string_view &k : keys) {
                const auto val = trapshack::read_config_entry(
                    content, std::string(k) + " =");
                if (val && !val->empty()) {
                  w.Key(k.data());
                  w.String(val->c_str());
                }
              }
          }

          // Read g_password from config.cfg (server hosting password)
          const std::filesystem::path cfg_path = cwd /
                                                 "trapshack_players" / "user" /
                                                 "config.cfg";
          std::string cfg_data;
          if (utils::io::read_file(cfg_path, &cfg_data)) {
            const auto dvar = [&](const char *name, const char *otherwise) {
              const auto value = trapshack::read_config_entry(
                  cfg_data, std::string("set ") + name);
              return value && !value->empty() ? *value : otherwise;
            };
            w.Key("networkpassword");
            w.String(dvar("g_password", "").c_str());
            w.Key("workshop_retry_attempts");
            w.String(dvar("workshop_retry_attempts", "30").c_str());
            w.Key("workshop_timeout");
            w.String(dvar("workshop_timeout", "300").c_str());
          }

          const std::filesystem::path dll_bak =
              cwd / "d3dcompiler_46.dll.bak";
          // Older versions kept it in config.cfg, which the game rewrites.
          w.Key("netpassword");
          w.String(utils::properties::load("netPassword").value_or("").c_str());
          w.Key("hostDownloads");
          w.String(
              utils::properties::load("hostDownloads").value_or("ask").c_str());

          w.Key("reduceStutter");
          w.Bool(std::filesystem::exists(dll_bak));

          const std::filesystem::path video_dir =
              cwd / "video";
          const std::filesystem::path intro_bak =
              video_dir / "BO3_Global_Logo_LogoSequence.mkv.bak";
          w.Key("skipIntro");
          w.Bool(std::filesystem::exists(intro_bak));

          bool all_skipped = false;
          if (std::filesystem::exists(video_dir)) {
            int mkv_count = 0, bak_count = 0;
            for (const std::filesystem::directory_entry &entry :
                 std::filesystem::directory_iterator(video_dir)) {
              const std::filesystem::path ext = entry.path().extension();
              const std::string fn =
                  utils::io::path_text(entry.path().filename());
              if (ext == ".mkv")
                mkv_count++;
              if (fn.size() > 8 && fn.substr(fn.size() - 8) == ".mkv.bak")
                bak_count++;
            }
            all_skipped = (bak_count > 0 && mkv_count == 0);
          }
          w.Key("skipAllIntros");
          w.Bool(all_skipped);

          const std::filesystem::path settings_file =
              std::filesystem::path("trapshack_players") / "user" /
              "launcher_settings.json";
          if (std::filesystem::exists(settings_file)) {
            std::string sdata;
            if (utils::io::read_file(settings_file, &sdata)) {
              rapidjson::Document sdoc;
              if (!sdoc.Parse(sdata.c_str()).HasParseError() &&
                  sdoc.IsObject()) {
                for (auto it = sdoc.MemberBegin(); it != sdoc.MemberEnd();
                     ++it) {
                  if (!it->value.IsString())
                    continue;

                  const std::string key = it->name.GetString();
                  if (key == "asset_limits_enabled") {
                    w.Key("assetLimits");
                  } else if (key == "disable_asset_pools" ||
                             key.starts_with("ap_")) {
                    w.Key(key.c_str());
                  } else {
                    continue;
                  }
                  w.String(it->value.GetString());
                }
              }
            }
          }

          w.EndObject();
          return page_text(std::string(buf.GetString(), buf.GetSize()));
        });

    window.get_html_frame()->register_callback(
        "setGameSetting",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.size() < 2 || !params[0].is_string() ||
              !params[1].is_string())
            return CComVariant("error");

          const std::string key = params[0].get_string();
          const std::string value = params[1].get_string();

          const std::filesystem::path cwd = std::filesystem::current_path();

          if (key == "asset_limits_enabled" || key == "disable_asset_pools" ||
              key.starts_with("ap_")) {
            const std::filesystem::path path =
                std::filesystem::path("trapshack_players") / "user" /
                "launcher_settings.json";
            return CComVariant(
                trapshack::store_setting(path, key, value) ? "ok"
                                                           : "write_error");
          }

          if (key == "hostDownloads") {
            utils::properties::store(key, value);
            return CComVariant("ok");
          }

          if (key == "netpassword") {
            std::string password = value;
            utils::string::trim(password);
            if (password.size() > 32)
              password.resize(32);
            utils::properties::store("netPassword", password);
            return CComVariant("ok");
          }

          if (key == "networkpassword" || key == "workshop_retry_attempts" ||
              key == "workshop_timeout") {
            // Map setting key to dvar name
            std::string dvar_name;
            if (key == "networkpassword")
              dvar_name = "g_password";
            else
              dvar_name = key; // workshop_retry_attempts, workshop_timeout

            const std::filesystem::path cfg_path = cwd /
                                                   "trapshack_players" /
                                                   "user" / "config.cfg";
            std::string cfg_data;
            // Writing without the old text would lose the game's settings.
            if (std::filesystem::exists(cfg_path) &&
                !utils::io::read_file(cfg_path, &cfg_data))
              return CComVariant("read_error");

            trapshack::write_config_entry(cfg_data, "set " + dvar_name, value);
            return CComVariant(
                utils::io::replace_file(cfg_path, cfg_data) ? "ok"
                                                            : "write_error");
          }

          const std::filesystem::path config_path =
              cwd / "trapshack_players" / "config.ini";
          if (!std::filesystem::exists(config_path))
            return CComVariant("no_config");

          std::string content;
          if (!utils::io::read_file(config_path, &content))
            return CComVariant("read_error");

          trapshack::write_config_entry(content, key + " =", value);
          return CComVariant(utils::io::replace_file(config_path, content)
                                 ? "ok"
                                 : "write_error");
        });

    window.get_html_frame()->register_callback(
        "toggleReduceStutter",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return CComVariant("error");
          const bool enable = params[0].get_string() == "1";

          const std::filesystem::path cwd = std::filesystem::current_path();
          const std::filesystem::path dll_file =
              cwd / "d3dcompiler_46.dll";
          const std::filesystem::path dll_bak =
              cwd / "d3dcompiler_46.dll.bak";

          try {
            if (enable) {
              if (std::filesystem::exists(dll_file))
                std::filesystem::rename(dll_file, dll_bak);
            } else {
              if (std::filesystem::exists(dll_bak))
                std::filesystem::rename(dll_bak, dll_file);
            }
            return CComVariant("ok");
          } catch (...) {
            return CComVariant("error");
          }
        });

    window.get_html_frame()->register_callback(
        "toggleSkipIntro",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return CComVariant("error");
          const bool enable = params[0].get_string() == "1";

          const std::filesystem::path cwd = std::filesystem::current_path();
          const std::filesystem::path video_dir =
              cwd / "video";
          const std::filesystem::path intro =
              video_dir / "BO3_Global_Logo_LogoSequence.mkv";
          const std::filesystem::path intro_bak =
              video_dir / "BO3_Global_Logo_LogoSequence.mkv.bak";

          try {
            if (enable) {
              if (std::filesystem::exists(intro))
                std::filesystem::rename(intro, intro_bak);
            } else {
              if (std::filesystem::exists(intro_bak))
                std::filesystem::rename(intro_bak, intro);
            }
            return CComVariant("ok");
          } catch (...) {
            return CComVariant("error");
          }
        });

    window.get_html_frame()->register_callback(
        "toggleSkipAllIntros",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return CComVariant("error");
          const bool enable = params[0].get_string() == "1";

          const std::filesystem::path cwd = std::filesystem::current_path();
          const std::filesystem::path video_dir =
              cwd / "video";

          if (!std::filesystem::exists(video_dir))
            return CComVariant("no_video_dir");

          try {
            if (enable) {
              for (const std::filesystem::directory_entry &entry :
                   std::filesystem::directory_iterator(video_dir)) {
                if (entry.path().extension() == ".mkv") {
                  std::filesystem::path bak = entry.path();
                  bak += ".bak";
                  if (!std::filesystem::exists(bak))
                    std::filesystem::rename(entry.path(), bak);
                }
              }
            } else {
              for (const std::filesystem::directory_entry &entry :
                   std::filesystem::directory_iterator(video_dir)) {
                const std::string fn =
                    utils::io::path_text(entry.path().filename());
                if (fn.size() > 8 && fn.substr(fn.size() - 8) == ".mkv.bak") {
                  std::filesystem::path restored =
                      entry.path().parent_path() / fn.substr(0, fn.size() - 4);
                  if (!std::filesystem::exists(restored))
                    std::filesystem::rename(entry.path(), restored);
                }
              }
            }
            return CComVariant("ok");
          } catch (...) {
            return CComVariant("error");
          }
        });

    window.get_html_frame()->register_callback(
        "applyGraphicsPreset",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return CComVariant("error");
          const std::string preset = params[0].get_string();

          const std::filesystem::path cwd = std::filesystem::current_path();
          const std::filesystem::path config_path =
              cwd / "trapshack_players" / "config.ini";

          if (!std::filesystem::exists(config_path))
            return CComVariant("no_config");

          std::string content;
          if (!utils::io::read_file(config_path, &content))
            return CComVariant("read_error");

          const auto set_value = [&](const std::string &k,
                                     const std::string &v) {
            trapshack::write_config_entry(content, k + " =", v);
          };

          if (const DWORD rate = best_refresh_rate(content))
            set_value("RefreshRate", std::to_string(rate));

          if (preset == "quality") {
            set_value("SmoothFramerate", "1");
            set_value("MaxFrameLatency", "2");
            set_value("SerializeRender", "0");
            set_value("VideoMemory", "0.9");
            set_value("StreamMinResident", "0");
            set_value("RestrictGraphicsOptions", "0");
            set_value("Vsync", "0");
            set_value("BackbufferCount", "3");
            set_value("DisableDynamicLightShadows", "0");
            set_value("DisableDynamicSunShadows", "0");
            set_value("VolumetricLightingEnabled", "1");
            set_value("AATechnique", "Filmic SMAA T2x");
            set_value("SSAOTechnique", "GTAO High Quality");
            set_value("MotionBlur", "Off");
            set_value("SubsurfaceScattering", "1");
            set_value("TextureQuality", "0");
            set_value("MeshQuality", "0");
          } else if (preset == "smooth") {
            set_value("SmoothFramerate", "1");
            set_value("MaxFrameLatency", "4");
            set_value("SerializeRender", "0");
            set_value("VideoMemory", "1");
            set_value("StreamMinResident", "0");
            set_value("RestrictGraphicsOptions", "0");
            set_value("Vsync", "1");
            set_value("BackbufferCount", "3");
            set_value("DisableDynamicLightShadows", "1");
            set_value("DisableDynamicSunShadows", "1");
            set_value("VolumetricLightingEnabled", "0");
            set_value("AATechnique", "FXAA");
            set_value("SSAOTechnique", "GTAO Low Quality");
            set_value("MotionBlur", "Off");
            set_value("SubsurfaceScattering", "0");
          } else if (preset == "lowlatency") {
            set_value("SmoothFramerate", "0");
            set_value("MaxFrameLatency", "1");
            // One thread for everything ("2") was a third slower and missed
            // the frame limit, which costs more time than it saves.
            set_value("SerializeRender", "0");
            set_value("VideoMemory", "0.9");
            set_value("StreamMinResident", "0");
            set_value("RestrictGraphicsOptions", "0");
            set_value("Vsync", "0");
            set_value("BackbufferCount", "2");
            set_value("DisableDynamicLightShadows", "1");
            set_value("DisableDynamicSunShadows", "1");
            set_value("VolumetricLightingEnabled", "0");
            set_value("AATechnique", "FXAA");
            set_value("SSAOTechnique", "GTAO Low Quality");
            set_value("MotionBlur", "Off");
            set_value("SubsurfaceScattering", "0");
          } else {
            return CComVariant("unknown_preset");
          }

          return CComVariant(utils::io::replace_file(config_path, content)
                                 ? "ok"
                                 : "write_error");
        });

    window.get_html_frame()->register_callback(
        "runDiagnostics",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          const std::filesystem::path &game_path = game::get_game_path();
          const std::filesystem::path &appdata_path = game::get_appdata_path();
          rapidjson::StringBuffer buffer;
          rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
          writer.StartObject();
          writer.Key("gamePath");
          writer.String(utils::io::path_text(game_path).c_str());
          writer.Key("appDataPath");
          writer.String(utils::io::path_text(appdata_path).c_str());
          writer.Key("checks");
          writer.StartArray();

          // The page has a button for every fix named here.
          const auto add_check =
              [&](const char *name, const char *status,
                  const std::string &details, const char *fix = "") {
                writer.StartObject();
                writer.Key("name");
                writer.String(name);
                writer.Key("status");
                writer.String(status);
                writer.Key("details");
                writer.String(details.c_str());
                writer.Key("fix");
                writer.String(fix);
                writer.EndObject();
              };

          std::error_code filesystem_error;
          const bool has_game = std::filesystem::is_regular_file(
              game_path / "BlackOps3.exe", filesystem_error);
          add_check("Black Ops III", has_game ? "ok" : "error",
                    has_game ? "The game is in the folder you picked."
                             : "BlackOps3.exe is not in the folder you "
                               "picked.",
                    has_game ? "" : "folder");

          using enum trapshack::steam_session::client_state;
          const auto steam = trapshack::steam_session::steam_client();
          if (steam == missing) {
            add_check("Steam", "error",
                      "Steam is not installed on this PC. The game and your "
                      "friends need it.");
          } else if (steam == closed) {
            add_check("Steam", "warning",
                      "Steam is closed. Open it before you play.", "steam");
          } else if (steam == signed_out) {
            add_check("Steam", "warning", "You are not signed in to Steam.",
                      "steam");
          } else {
            add_check("Steam", "ok", "Steam is open and you are signed in.");
          }

          std::string graphics;
          if (utils::io::read_file(game_path / "trapshack_players" /
                                       "config.ini",
                                   &graphics)) {
            const bool two_threads =
                trapshack::read_config_entry(graphics, "SerializeRender =")
                    .value_or("0") == "0";
            add_check("Drawing speed", two_threads ? "ok" : "warning",
                      two_threads ? "The game draws on two processor cores."
                                  : "The game draws on one processor core. "
                                    "That costs many frames.",
                      two_threads ? "" : "twoCores");
            const screen_check screen = check_screen(graphics);
            add_check("Screen", screen.good ? "ok" : "warning", screen.details,
                      screen.fix);
          }

          ULARGE_INTEGER available{};
          if (GetDiskFreeSpaceExW(game_path.c_str(), &available, nullptr,
                                  nullptr)) {
            const ULONGLONG free_space = available.QuadPart;
            const bool enough = free_space >= 5ULL * 1024ULL * 1024ULL * 1024ULL;
            add_check("Free disk space", enough ? "ok" : "warning",
                      ::workshop::human_readable_size(free_space) +
                          (enough ? " free."
                                  : " free. Many maps need more than that."));
          }

          if (utils::nt::is_wine())
            add_check("Wine", "warning",
                      "Workshop downloads through SteamCMD may not work.");

          writer.EndArray();
          writer.EndObject();
          return page_text(std::string(buffer.GetString(), buffer.GetSize()));
        });

    window.get_html_frame()->register_callback(
        "useBestRefreshRate",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          const std::filesystem::path path =
              game::get_game_path() / "trapshack_players" / "config.ini";
          std::string config;
          if (!utils::io::read_file(path, &config))
            return CComVariant(false);
          const DWORD rate = best_refresh_rate(config);
          if (!rate)
            return CComVariant(false);
          trapshack::write_config_entry(config, "RefreshRate =",
                                        std::to_string(rate));
          return CComVariant(utils::io::replace_file(path, config));
        });

    window.get_html_frame()->register_callback(
        "repairWorkshopFolders",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          const std::filesystem::path &game_path = game::get_game_path();
          const std::array paths = {
              game_path / "mods", game_path / "usermaps",
              game_path / "trapshack_players" / "user",
              game_path / "steamcmd" / "steamapps" / "workshop" / "downloads" /
                  game::APP_ID_STR,
              game_path / "steamcmd" / "steamapps" / "workshop" / "content" /
                  game::APP_ID_STR};
          for (const std::filesystem::path &path : paths) {
            std::error_code ec;
            std::filesystem::create_directories(path, ec);
            if (ec)
              return CComVariant("error");
          }
          return CComVariant("ok");
        });

    window.get_html_frame()->register_callback(
        "clearProfileData",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          if (is_game_process_running())
            return CComVariant("game_running");
          const std::filesystem::path profile = profile_path();
          if (profile.filename() != "trapshack_players")
            return CComVariant("invalid_path");
          std::error_code ec;
          if (std::filesystem::exists(profile, ec)) {
            if (!back_up_profile("-before-clear"))
              return CComVariant("backup_failed");
            std::filesystem::remove_all(profile, ec);
          }
          return CComVariant(ec ? "error" : "ok");
        });

    window.get_html_frame()->register_callback(
        "getStorageUsage",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          constexpr auto old_age = std::chrono::days(7);
          const auto now = std::filesystem::file_time_type::clock::now();
          std::error_code ec;

          uint64_t crash_count = 0, crash_bytes = 0, old_count = 0,
                   old_bytes = 0;
          for (const std::filesystem::directory_entry &entry :
               std::filesystem::directory_iterator(crash_reports_path(), ec)) {
            if (!entry.is_regular_file(ec))
              continue;
            const uint64_t size = entry.file_size(ec);
            ++crash_count;
            crash_bytes += size;
            if (now - entry.last_write_time(ec) > old_age) {
              ++old_count;
              old_bytes += size;
            }
          }

          rapidjson::StringBuffer buffer;
          rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
          writer.StartObject();
          writer.Key("crashCount");
          writer.Uint64(crash_count);
          writer.Key("crashSize");
          writer.String(::workshop::human_readable_size(crash_bytes).c_str());
          writer.Key("oldCrashCount");
          writer.Uint64(old_count);
          writer.Key("oldCrashSize");
          writer.String(::workshop::human_readable_size(old_bytes).c_str());
          writer.Key("logsSize");
          writer.String(::workshop::human_readable_size(
                            ::workshop::compute_folder_size_bytes(
                                game::get_game_path() / "logs"))
                            .c_str());
          writer.Key("backupsSize");
          writer.String(
              ::workshop::human_readable_size(
                  ::workshop::compute_folder_size_bytes(backups_path()))
                  .c_str());

          struct item {
            std::string name;
            uint64_t bytes;
          };
          std::vector<item> items;
          for (const char *folder : {"mods", "usermaps"}) {
            for (const std::filesystem::directory_entry &entry :
                 std::filesystem::directory_iterator(
                     game::get_game_path() / folder, ec)) {
              if (!entry.is_directory(ec))
                continue;
              mod_item_info info{};
              const std::string name = try_parse_workshop_json(entry, info)
                                           ? strip_color_codes(info.name)
                                           : utils::io::path_text(entry.path().filename());
              items.push_back(
                  {name, ::workshop::compute_folder_size_bytes(entry)});
            }
          }
          std::ranges::sort(items, [](const item &a, const item &b) {
            return a.bytes > b.bytes;
          });
          writer.Key("items");
          writer.StartArray();
          for (const item &entry : items) {
            writer.StartObject();
            writer.Key("name");
            writer.String(entry.name.c_str());
            writer.Key("size");
            writer.String(::workshop::human_readable_size(entry.bytes).c_str());
            writer.EndObject();
          }
          writer.EndArray();
          writer.EndObject();
          return page_text(std::string(buffer.GetString(), buffer.GetSize()));
        });

    window.get_html_frame()->register_callback(
        "deleteOldCrashReports",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          constexpr auto old_age = std::chrono::days(7);
          const auto now = std::filesystem::file_time_type::clock::now();
          std::error_code ec;
          uint64_t count = 0, bytes = 0;
          for (const std::filesystem::directory_entry &entry :
               std::filesystem::directory_iterator(crash_reports_path(), ec)) {
            if (!entry.is_regular_file(ec) ||
                now - entry.last_write_time(ec) <= old_age)
              continue;
            const uint64_t size = entry.file_size(ec);
            std::error_code remove_error;
            if (std::filesystem::remove(entry.path(), remove_error)) {
              ++count;
              bytes += size;
            }
          }
          return CComVariant(std::format("{} {}", count,
                                         ::workshop::human_readable_size(bytes))
                                 .c_str());
        });

    window.get_html_frame()->register_callback(
        "backUpProfile",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          const auto file = back_up_profile();
          return page_text(file ? utils::io::path_text(file->filename())
                                : "error");
        });

    window.get_html_frame()->register_callback(
        "listProfileBackups",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          std::vector<std::filesystem::directory_entry> backups;
          std::error_code ec;
          for (const std::filesystem::directory_entry &entry :
               std::filesystem::directory_iterator(backups_path(), ec)) {
            if (entry.is_regular_file(ec) && entry.path().extension() == ".zip")
              backups.push_back(entry);
          }
          std::ranges::sort(backups, [](const auto &a, const auto &b) {
            return a.path().filename() > b.path().filename();
          });

          rapidjson::StringBuffer buffer;
          rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
          writer.StartArray();
          for (const std::filesystem::directory_entry &entry : backups) {
            writer.StartObject();
            writer.Key("file");
            writer.String(
                utils::io::path_text(entry.path().filename()).c_str());
            writer.Key("size");
            writer.String(
                ::workshop::human_readable_size(entry.file_size(ec)).c_str());
            writer.EndObject();
          }
          writer.EndArray();
          return page_text(std::string(buffer.GetString(), buffer.GetSize()));
        });

    window.get_html_frame()->register_callback(
        "restoreProfileBackup",
        [](const std::vector<html_argument> &params) -> CComVariant {
          if (params.empty() || !params[0].is_string())
            return CComVariant("invalid");
          if (is_game_process_running())
            return CComVariant("game_running");
          // Only names from listProfileBackups, never a path from elsewhere
          const std::filesystem::path name =
              utils::io::text_path(params[0].get_string());
          if (name.has_parent_path() || name.extension() != ".zip")
            return CComVariant("invalid");
          const std::filesystem::path backup = backups_path() / name;
          std::error_code ec;
          if (!std::filesystem::is_regular_file(backup, ec))
            return CComVariant("invalid");
          if (!back_up_profile("-before-restore"))
            return CComVariant("backup_failed");
          return CComVariant(restore_profile(backup) ? "ok" : "error");
        });

    window.get_html_frame()->register_callback(
        "openBackupsFolder",
        [](const std::vector<html_argument> & /*params*/) -> CComVariant {
          std::error_code ec;
          std::filesystem::create_directories(backups_path(), ec);
          ShellExecuteW(nullptr, L"open", backups_path().wstring().c_str(),
                        nullptr, nullptr, SW_SHOWNORMAL);
          return {};
        });

    window.get_html_frame()->register_callback(
        "launchGame",
        [&](const std::vector<html_argument> &params) -> CComVariant {
          std::string new_name{};
          if (!params.empty() && params[0].is_string()) {
            new_name = sanitize_player_name(params[0].get_string());
            utils::string::trim(new_name);
          }

          if (new_name.empty()) {
            new_name = sanitize_player_name(utils::nt::get_user_name());
            if (new_name.empty())
              new_name = "Unknown Soldier";
          }
          if (new_name.size() > 16)
            new_name.resize(16);
          utils::properties::store("playerName", new_name);

          std::string option_list{};
          if (params.size() >= 2 && params[1].is_string()) {
            option_list = params[1].get_string();
            utils::string::trim(option_list);
          }
          utils::properties::store("launchOptions", option_list);
          start_mode::set(text_at(params, 2), text_at(params, 4));
          nat::invite_after_start(text_at(params, 3));

          std::vector<std::string> opts;
          if (!option_list.empty()) {
            for (std::string &part : utils::string::split(option_list, ' ')) {
              std::string token = normalize_option_token(std::move(part));
              if (!token.empty())
                opts.emplace_back(std::move(token));
            }
          }

          bool started = false;
          steam_transport::pass_invite_to_child(
              [&] { return started = relaunch_with_launch_options(opts); });
          if (!started)
            return CComVariant("error");
          // Two sessions would compete for friends' packets. friends_state()
          // reconnects once the game is closed.
          steam_transport::stop();
          return CComVariant("ok");
        });

    window.get_html_frame()->register_callback(
        "runGame",
        [&](const std::vector<html_argument> &params) -> CComVariant {
          std::string new_name{};
          if (!params.empty() && params[0].is_string()) {
            new_name = sanitize_player_name(params[0].get_string());
            utils::string::trim(new_name);
          }

          if (new_name.empty()) {
            new_name = sanitize_player_name(utils::nt::get_user_name());
            if (new_name.empty()) {
              new_name = "Unknown Soldier";
            }
          }

          if (new_name.size() > 16) {
            new_name.resize(16);
          }

          utils::properties::store("playerName", new_name);

          std::string option_list{};
          if (params.size() >= 2 && params[1].is_string()) {
            option_list = params[1].get_string();
            utils::string::trim(option_list);
          }

          utils::properties::store("launchOptions", option_list);
          start_mode::set(text_at(params, 2), text_at(params, 4));
          nat::invite_after_start(text_at(params, 3));

          launch_options->clear();
          if (!option_list.empty()) {
            for (std::string &part : utils::string::split(option_list, ' ')) {
              std::string token = normalize_option_token(std::move(part));
              if (!token.empty()) {
                launch_options->emplace_back(std::move(token));
              }
            }
          }

          if (!launch_options->empty()) {
            *run_game = false;
          } else {
            *run_game = true;
          }

          window.get_window()->close();
          return {};
        });

    // window.get_html_frame()->load_html(utils::nt::load_resource(MENU_MAIN));
    window.get_html_frame()->load_url(path_to_file_url(get_launcher_ui_file()));

    window::run();
  }

  if (*restart) {
    steam_transport::stop();
    updater::start_new_version();
    return false;
  }

  if (!launch_options->empty()) {
    steam_transport::pass_invite_to_child([&launch_options] {
      return relaunch_with_launch_options(*launch_options);
    });
    steam_transport::stop();
    return false;
  }
  return *run_game;
}

const std::filesystem::path &get_launcher_ui_file() {
  static const std::filesystem::path result =
      game::get_data_path() / "launcher/main.html";
  return result;
}
} // namespace launcher
