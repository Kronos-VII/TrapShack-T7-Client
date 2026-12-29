#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The best Zombies round on each map and the latest matches. Kept on this PC
// only.
namespace trapshack {
struct zombie_match {
  // Seconds since 1970, which also tells matches apart.
  int64_t started{};
  int64_t seconds{};
  // The game's own map name, such as zm_zod.
  std::string map;
  // Of a Workshop map, empty for the maps that come with the game.
  std::string title;
  uint32_t round{};
  // Everybody else in the match.
  std::vector<std::string> players;
  // Cheats were on or the host changed the rules. Shown, but never a record.
  bool cheats{};

  bool operator==(const zombie_match &) const = default;
};

class record_book {
public:
  // Nothing when this is not a record book or from a newer version.
  static std::optional<record_book> parse(std::string_view text);
  std::string write() const;

  // Call again with the same start time while the match goes on.
  void note(zombie_match match);

  uint32_t best_round(std::string_view map) const;
  // One match for each map, the highest round first.
  const std::vector<zombie_match> &best() const { return best_; }
  // The newest first.
  const std::vector<zombie_match> &recent() const { return recent_; }
  uint64_t matches() const { return matches_; }
  int64_t seconds() const { return seconds_; }

private:
  std::vector<zombie_match> best_;
  std::vector<zombie_match> recent_;
  uint64_t matches_{};
  int64_t seconds_{};
};
} // namespace trapshack
