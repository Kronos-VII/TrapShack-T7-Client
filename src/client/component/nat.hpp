#pragma once

#include <game/game.hpp>

#include <trapshack/invite.hpp>

#include <functional>
#include <string>
#include <vector>

namespace nat {
// What the lobby we host is set to play. The ids are empty without a mod and
// for the maps that come with the game.
struct lobby_content {
  std::string mod;
  std::string map;
  std::string usermap_id;
};
lobby_content current_lobby_content();
void refresh_lobby_buttons();
// What an invited friend needs to join us, empty when we are not the host.
std::string create_invite();
void begin_join(const trapshack::invite &target);
// Joins again after a mod or map was loaded, with the invite used before.
bool rejoin_friend(uint64_t steam_id);
// Whether this is the friend whose party or match we last asked to join.
bool is_joined_host(const game::net::netadr_t &address);
bool set_open_to_friends(bool enabled);
// Called by the launcher: the game started next invites these Steam IDs,
// separated by commas, once its lobby is open.
void invite_after_start(const std::string &friends);
std::string joinable_lobby();
void join_match_lobby(const game::net::netadr_t &host,
                      std::function<void()> fallback);
bool is_lobby_peer(const game::net::netadr_t &address);
std::vector<game::net::netadr_t> get_lobby_peers();
bool has_party_lobby();
bool in_game_lobby_of(const game::net::netadr_t &host);
void join_server_lobby(const game::net::netadr_t &server);
void leave_server_lobby();
bool has_party_members();
void send_party_to_server(const game::net::netadr_t &server);
} // namespace nat
