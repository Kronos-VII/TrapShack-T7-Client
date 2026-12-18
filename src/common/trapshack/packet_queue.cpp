#include "packet_queue.hpp"

namespace trapshack {
void packet_queue::push(const uint64_t from, const uint8_t *data,
                        const size_t size) {
  if (size > MAX_PACKET_SIZE)
    return;
  packet next{from, {data, data + size}};
  const std::scoped_lock lock(mutex_);
  if (packets_.size() >= MAX_PACKETS)
    packets_.pop_front();
  packets_.push_back(std::move(next));
}

std::optional<packet> packet_queue::pop(const size_t capacity) {
  const std::scoped_lock lock(mutex_);
  while (!packets_.empty()) {
    packet next = std::move(packets_.front());
    packets_.pop_front();
    if (next.data.size() <= capacity)
      return next;
  }
  return std::nullopt;
}

void packet_queue::clear() {
  const std::scoped_lock lock(mutex_);
  packets_.clear();
}
} // namespace trapshack
