#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <vector>

namespace trapshack {
struct packet {
  uint64_t from{};
  std::vector<uint8_t> data;
};

class packet_queue {
public:
  static constexpr size_t MAX_PACKETS = 1024;
  static constexpr size_t MAX_PACKET_SIZE = 65535;

  void push(uint64_t from, const uint8_t *data, size_t size);
  // Skips packets that don't fit, as a UDP socket would.
  std::optional<packet> pop(size_t capacity);
  void clear();

private:
  std::mutex mutex_;
  std::deque<packet> packets_;
};
} // namespace trapshack
