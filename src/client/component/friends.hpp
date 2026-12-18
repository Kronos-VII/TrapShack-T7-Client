#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <game/game.hpp>

namespace friends {
enum class status : int {
  offline = 0,
  online = 1,
  in_game = 2,
};

struct friend_entry {
  game::XUID steam_id{};
  std::string name;
  status state{status::offline};
  std::string server_address;
  std::string join_token;
  // Online in Steam, whether or not TrapShack is open.
  bool on_steam{};

  bool operator==(const friend_entry &) const = default;
};

struct recent_player {
  game::XUID steam_id{};
  std::string name;
  int64_t last_seen{};
};

bool is_friend(uint64_t steam_id);

int get_friend_count();
friend_entry get_friend_by_index(int index);
std::optional<friend_entry> find_friend(uint64_t steam_id);
std::vector<friend_entry> get_friends();

bool invite_to_game(uint64_t steam_id);
bool has_invited_us(uint64_t steam_id);

std::vector<recent_player> get_recent_players();
size_t get_recent_count();
std::string get_known_name(uint64_t steam_id);

bool connect_to_friend(uint64_t steam_id);
void refresh_presence();
void notify_presence_changed();

// Remembers which friend an address stands for, so reconnecting to it joins
// them again.
void remember_browser_route(uint64_t steam_id, const std::string &address);
uint64_t find_browser_route(const std::string &address);
} // namespace friends
