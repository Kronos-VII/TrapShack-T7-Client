#pragma once

#include "invite.hpp"

#include <mutex>
#include <optional>

namespace trapshack {
// Holds an accepted invite until the game menus are ready to act on it.
class pending_join {
public:
  void set(invite value);
  std::optional<invite> take_if_ready(bool menus_ready);
  void clear();

private:
  std::mutex mutex_;
  std::optional<invite> value_;
};
} // namespace trapshack
