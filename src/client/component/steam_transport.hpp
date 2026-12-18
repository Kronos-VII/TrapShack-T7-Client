#pragma once

#include <game/game.hpp>

#include <trapshack/invite.hpp>

#include <functional>
#include <optional>
#include <string>

// Carries the game's packets to Steam friends through Steam. Friends appear to
// the game as addresses in a reserved range, see trapshack/virtual_address.hpp.
namespace steam_transport {
// Safe to call more than once. The launcher starts it before the game does.
void start();
void stop();

bool owns(const sockaddr_in &address);
int send(const char *data, int size, const sockaddr_in &to);
// Returns 0 when nothing is waiting.
int receive(char *buffer, int capacity, sockaddr_in &from);

std::optional<game::net::netadr_t> address_of(uint64_t steam_id);
std::optional<uint64_t> steam_id_of(const game::net::netadr_t &address);

// An invite accepted in Steam, handed out once the caller can act on it.
std::optional<trapshack::invite> take_accepted_invite(bool ready);
bool has_accepted_invite();
// The friend whose invite is waiting, or 0.
uint64_t accepted_invite_host();
// Queues a join, the same as accepting an invite in Steam.
void join(const trapshack::invite &target);
// Set when an accepted invite could not be used, then cleared.
std::optional<trapshack::invite_error> take_invite_error();

// Runs start_child with an accepted invite in its environment, so the game it
// starts joins that friend. start_child returns whether it started.
void pass_invite_to_child(const std::function<bool()> &start_child);
} // namespace steam_transport
