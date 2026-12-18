#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace trapshack {
// What a host tells Steam friends about their party, for the friends list.
struct party_status {
  // "mp", "zm" or "cp".
  std::string mode;
  // The game's own map name, such as mp_nuketown_x.
  std::string map;
  uint32_t players{};
  uint32_t max_players{};
  bool in_match{};
};

std::string make_party_status(const party_status &value);
// Friends can publish anything, so whatever is not a sane status is refused.
std::optional<party_status> parse_party_status(std::string_view text);
} // namespace trapshack
