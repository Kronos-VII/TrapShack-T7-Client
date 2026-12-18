#include "party_status.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <vector>

namespace trapshack {
namespace {
constexpr size_t MAX_MAP_NAME = 64;
constexpr uint32_t MAX_PLAYERS = 18;

std::optional<uint32_t> number(const std::string_view text) {
  uint32_t value{};
  const auto [end, error] =
      std::from_chars(text.data(), text.data() + text.size(), value);
  if (text.empty() || error != std::errc{} || end != text.data() + text.size())
    return std::nullopt;
  return value;
}

bool is_map_name(const std::string_view text) {
  return !text.empty() && text.size() <= MAX_MAP_NAME &&
         std::ranges::all_of(text, [](const char c) {
           return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-';
         });
}
} // namespace

std::string make_party_status(const party_status &value) {
  return std::format("{}|{}|{}|{}|{}", value.mode, value.map, value.players,
                     value.max_players, value.in_match ? 1 : 0);
}

std::optional<party_status> parse_party_status(std::string_view text) {
  std::vector<std::string_view> parts;
  while (parts.size() < 5) {
    const size_t end = text.find('|');
    parts.push_back(text.substr(0, end));
    if (end == std::string_view::npos)
      break;
    text.remove_prefix(end + 1);
    if (parts.size() == 5)
      return std::nullopt;
  }
  if (parts.size() != 5 ||
      (parts[0] != "mp" && parts[0] != "zm" && parts[0] != "cp") ||
      !is_map_name(parts[1]) || (parts[4] != "0" && parts[4] != "1"))
    return std::nullopt;
  const auto players = number(parts[2]);
  const auto max_players = number(parts[3]);
  if (!players || !max_players || *max_players > MAX_PLAYERS ||
      *players > *max_players)
    return std::nullopt;
  return party_status{.mode = std::string(parts[0]),
                      .map = std::string(parts[1]),
                      .players = *players,
                      .max_players = *max_players,
                      .in_match = parts[4] == "1"};
}
} // namespace trapshack
