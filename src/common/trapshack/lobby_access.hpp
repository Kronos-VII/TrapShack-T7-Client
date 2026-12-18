#pragma once

#include <string>
#include <string_view>

namespace trapshack {
// Who may join the lobby we host. Friends we invited always may; everyone else
// needs the party to be open and the same T7 password, when one is set.
struct lobby_door {
  // Empty while the party is closed.
  std::string open_token;
  // Empty until somebody is invited.
  std::string invite_token;
  std::string password_hash;
};

enum class lobby_answer { allowed, closed, expired, wrong_password };

lobby_answer check_door(const lobby_door &door, std::string_view token,
                        std::string_view password_hash);
} // namespace trapshack
