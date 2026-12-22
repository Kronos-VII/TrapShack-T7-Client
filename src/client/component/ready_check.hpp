#pragma once

#include "nat.hpp"

#include <trapshack/ready_check.hpp>

// Shows everybody in a private lobby who can start the picked map. The host
// asks, each guest checks its own PC and answers.
namespace ready_check {
// Host: this friend may join, but might have to download something first.
void expect(const game::net::netadr_t &guest);
// Guest: tell the host how far we are while we can't join yet.
void follow(const game::net::netadr_t &host,
            const nat::lobby_content &content);

struct view {
  // Off when there is nobody to wait for.
  bool active{};
  bool hosting{};
  uint64_t own_player{};
  trapshack::ready_sheet sheet;
  // Ours, when we are not the host.
  trapshack::ready_row own;
  bool can_ready{};
  bool can_fix{};
  bool can_stop{};
};
view get();
void toggle_ready();
// Offers to download what we are missing.
void fix();
void stop_download();
} // namespace ready_check
