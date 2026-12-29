#pragma once

#include <algorithm>
#include <cmath>

namespace trapshack {
// The game cuts a player's speed down to whole numbers after every frame. At 60
// frames per second that is hardly noticeable. With more frames each one adds
// less speed, until weak gravity as on Moon is cut away completely and players
// hang in the air after a jump.
//
// This takes away as much per second as 60 frames do, however many there are. A
// frame that long is cut exactly like the original.
inline float snap_velocity(const float speed, const float frame_seconds) {
  // The game counts in whole milliseconds, so this is its frame at 60.
  constexpr float ORIGINAL_FRAME = 0.016f;
  constexpr float STILL = 0.01f;
  const float whole = std::trunc(speed);
  if (!(frame_seconds < ORIGINAL_FRAME))
    return whole;
  const float share = std::max(frame_seconds, 0.0f) / ORIGINAL_FRAME;
  const float result = speed - (speed - whole) * share;
  return std::abs(result) < STILL ? 0.0f : result;
}
} // namespace trapshack
