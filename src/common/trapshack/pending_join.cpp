#include "pending_join.hpp"

#include <utility>

namespace trapshack {
void pending_join::set(invite value) {
  const std::scoped_lock lock(mutex_);
  value_ = std::move(value);
}

std::optional<invite> pending_join::take_if_ready(const bool menus_ready) {
  const std::scoped_lock lock(mutex_);
  return menus_ready ? std::exchange(value_, std::nullopt) : std::nullopt;
}

void pending_join::clear() {
  const std::scoped_lock lock(mutex_);
  value_.reset();
}
} // namespace trapshack
