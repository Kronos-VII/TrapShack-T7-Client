#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// TrapShack's own connection to the running Steam client. It registers as
// Spacewar (app 480), separate from the game's Steam connection, and provides
// friends, invites and relayed messages between friends.
namespace trapshack::steam_session {
inline constexpr uint32_t APP_ID = 480;

struct friend_info {
  uint64_t id{};
  std::string name;
  bool online{};
  // Running TrapShack right now.
  bool in_client{};
  // Playing Black Ops III without TrapShack, or some other game.
  bool in_bo3{};
  bool in_other_game{};
  // What the friend published for others to join, empty when closed.
  std::string connect;
  // What the friend published about their party, see party_status.hpp.
  std::string party;
};

struct picture {
  uint32_t width{};
  uint32_t height{};
  // Four bytes per pixel: red, green, blue, alpha.
  std::vector<uint8_t> pixels;
};

struct handlers {
  // All of these run on the session's own thread.
  std::function<void(uint64_t from, const std::string &connect)> invite;
  std::function<bool(uint64_t id)> allow_session;
  std::function<void(uint64_t id, const uint8_t *data, size_t size)> message;
};

// Starts the worker thread, which connects and reconnects by itself.
void start(handlers callbacks);
void stop();

// How far the Steam client on this PC is, whether or not we are connected.
enum class client_state { missing, closed, signed_out, ready };
client_state steam_client();
// Starts Steam. Hidden in the notification area, or with its window in front,
// which is also where somebody who is signed out can sign in.
bool open_steam(bool show);

bool connected();
// Why the last attempt to connect failed, for logs and the launcher.
std::string last_error();
bool messaging_available();
uint64_t own_id();
std::string own_name();

bool is_friend(uint64_t id);
std::vector<friend_info> friends();
// Steam profile picture of us or a friend. Empty while Steam is still fetching
// it, so ask again later.
picture avatar(uint64_t id);

// Remembered and published again after a reconnect. An empty value clears it.
void set_presence(const std::string &key, const std::string &value);
bool invite(uint64_t friend_id, const std::string &connect);
bool send(uint64_t id, const void *data, uint32_t size);
} // namespace trapshack::steam_session
