#pragma once

#include <cstdint>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

namespace trapshack {
// Gives each Steam account a stand-in IPv4 address from 198.18.0.0/15, a range
// reserved for testing that is never used on the internet. The game only
// understands IP addresses, so this is how it refers to a Steam friend.
class address_table {
public:
  // Addresses are in host byte order.
  std::optional<uint32_t> address_for(uint64_t steam_id);
  std::optional<uint64_t> steam_id_for(uint32_t address) const;
  static bool is_virtual(uint32_t address);

private:
  mutable std::mutex mutex_;
  std::unordered_map<uint64_t, uint32_t> by_id_;
  std::vector<uint64_t> ids_;
};
} // namespace trapshack
