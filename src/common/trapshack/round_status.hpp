#pragma once

#include <charconv>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace trapshack {
// What the host of a Zombies match tells friends about the round, as only the
// host's game knows it.
struct round_status {
  // Zombies left in the round, on the map and still to come.
  uint32_t left{};
  // The host changed the rules, so the round is not a record for anybody.
  bool own_rules{};

  bool operator==(const round_status &) const = default;

  std::string write() const { return std::format("{} {:d}", left, own_rules); }

  static std::optional<round_status> parse(const std::string_view text) {
    constexpr uint32_t MOST = 9999;
    round_status result;
    const char *end = text.data() + text.size();
    const auto [next, error] = std::from_chars(text.data(), end, result.left);
    if (error != std::errc{} || result.left > MOST || end - next != 2 ||
        next[0] != ' ' || (next[1] != '0' && next[1] != '1'))
      return std::nullopt;
    result.own_rules = next[1] == '1';
    return result;
  }
};
} // namespace trapshack
