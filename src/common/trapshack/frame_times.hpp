#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <vector>

namespace trapshack {
struct frame_summary {
  float average_fps{};
  // The average of the slowest hundredth of the frames.
  float low_fps{};
  float worst_ms{};
  // Frames long enough to be seen as a stutter.
  uint32_t stutters{};
};

// `times` are milliseconds, one for each frame.
inline frame_summary summarize_frames(std::vector<float> times) {
  frame_summary result{};
  if (times.empty()) {
    return result;
  }
  std::ranges::sort(times);
  const float total = std::accumulate(times.begin(), times.end(), 0.0f);
  if (total <= 0.0f) {
    return result;
  }
  const size_t count = times.size();
  result.average_fps = 1000.0f * static_cast<float>(count) / total;
  const size_t slow = std::max<size_t>(1, count / 100);
  const float slow_total = std::accumulate(
      times.end() - static_cast<std::ptrdiff_t>(slow), times.end(), 0.0f);
  result.low_fps = 1000.0f * static_cast<float>(slow) / slow_total;
  result.worst_ms = times.back();
  const float limit = std::max(25.0f, times[count / 2] * 2.5f);
  result.stutters = static_cast<uint32_t>(std::ranges::count_if(
      times, [limit](const float time) { return time > limit; }));
  return result;
}
} // namespace trapshack
