#include "lobby_access.hpp"

namespace trapshack {
lobby_answer check_door(const lobby_door &door, const std::string_view token,
                        const std::string_view password_hash) {
  if (door.open_token.empty() && door.invite_token.empty())
    return lobby_answer::closed;
  if (token.empty())
    return lobby_answer::expired;
  if (token == door.invite_token)
    return lobby_answer::allowed;
  if (token != door.open_token)
    return lobby_answer::expired;
  const bool locked = !door.password_hash.empty() && door.password_hash != "0";
  return locked && password_hash != door.password_hash
             ? lobby_answer::wrong_password
             : lobby_answer::allowed;
}
} // namespace trapshack
