#include "properties.hpp"

#include "io.hpp"

#include <trapshack/settings_file.hpp>

#include <windows.h>

#include <knownfolders.h>
#include <shlobj_core.h>

namespace utils::properties {
namespace {
const std::filesystem::path &get_properties_folder() {
  static const std::filesystem::path props = get_appdata_path() / "user";
  return props;
}

const std::filesystem::path &get_properties_file() {
  static const std::filesystem::path props = [] {
    const std::filesystem::path path =
        std::filesystem::path("trapshack_players/properties.json");
    const std::filesystem::path legacy_path =
        get_properties_folder() / "properties.json";

    if (io::file_exists(legacy_path) && !io::file_exists(path)) {
      std::error_code e;
      std::filesystem::create_directories(path.parent_path(), e);
      std::filesystem::copy(legacy_path, path,
                            std::filesystem::copy_options::skip_existing, e);
    }

    return path;
  }();
  return props;
}

} // namespace

const std::filesystem::path &get_appdata_path() {
  static const std::filesystem::path result = []() {
    PWSTR path;
    if (!SUCCEEDED(
            SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) {
      throw std::runtime_error("Failed to read APPDATA path!");
    }

    const std::filesystem::path result = std::filesystem::path(path) / "TrapShack T7";
    CoTaskMemFree(path);
    return result;
  }();
  return result;
}

const std::filesystem::path &get_key_path() {
  static const std::filesystem::path result = get_appdata_path() / "user";
  return result;
}

std::unique_lock<named_mutex> lock() {
  static named_mutex mutex{"trapshack-properties-lock"};
  return std::unique_lock{mutex};
}

std::optional<std::string> load(const std::string_view &name) {
  const std::unique_lock<named_mutex> _ = lock();
  return trapshack::load_setting(get_properties_file(), name);
}

void store(const std::string_view &name, const std::string_view &value) {
  const std::unique_lock<named_mutex> _ = lock();
  // A virus scanner or a backup can hold the file for a moment.
  for (int attempt = 0; attempt < 5; ++attempt) {
    if (trapshack::store_setting(get_properties_file(), name, value))
      return;
    Sleep(20);
  }
}
} // namespace utils::properties
