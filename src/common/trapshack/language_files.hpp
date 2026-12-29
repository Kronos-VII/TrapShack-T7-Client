#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace trapshack {
// The game's languages as its file names start, English first
constexpr std::array<std::string_view, 12> LANGUAGE_PREFIXES{
    "en", "bp", "ea", "es", "fr", "ge", "it", "ja", "po", "ru", "sc", "tc"};

constexpr bool is_language_prefix(const std::string_view text) {
  for (const std::string_view prefix : LANGUAGE_PREFIXES) {
    if (text == prefix)
      return true;
  }
  return false;
}

// Some Workshop maps and mods only come with the text of one language, and the
// game refuses to load them in any other. Gives the files to try in place of a
// missing one, best first. The game's own files are left alone.
inline std::vector<std::string>
other_language_files(const std::string_view path) {
  if (path.find("workshop") == std::string_view::npos &&
      path.find("usermaps") == std::string_view::npos &&
      path.find("mods") == std::string_view::npos)
    return {};

  const size_t slash = path.find_last_of("/\\");
  const size_t start = slash == std::string_view::npos ? 0 : slash + 1;
  const std::string_view file = path.substr(start);
  if (file.size() < 4 || file[2] != '_' ||
      !is_language_prefix(file.substr(0, 2)))
    return {};

  std::vector<std::string> result;
  for (const std::string_view prefix : LANGUAGE_PREFIXES) {
    if (prefix == file.substr(0, 2))
      continue;
    std::string other(path);
    other.replace(start, 2, prefix);
    result.push_back(std::move(other));
  }
  return result;
}
} // namespace trapshack
