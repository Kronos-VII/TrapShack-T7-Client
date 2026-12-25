#pragma once

#include <cstdint>

namespace trapshack {
// The game stops the match when a map needs more objects than it has room for.
// This says when to warn the host: once, and again only after there was room in
// between.
class entity_watch {
public:
  static constexpr uint32_t WARN_AT = 960;
  static constexpr uint32_t CALM_AT = 880;

  bool update(const uint32_t used) {
    if (used < CALM_AT) {
      warned = false;
    }
    if (warned || used < WARN_AT) {
      return false;
    }
    warned = true;
    return true;
  }

private:
  bool warned{false};
};
} // namespace trapshack
