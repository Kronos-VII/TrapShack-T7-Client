#include "virtual_address.hpp"

namespace trapshack {
namespace {
constexpr uint32_t BASE = 0xC6120000; // 198.18.0.0
constexpr uint32_t MASK = 0xFFFE0000; // /15
constexpr size_t MAX_IDS = 0xFFFE;
} // namespace

std::optional<uint32_t> address_table::address_for(const uint64_t steam_id) {
  if (!steam_id)
    return std::nullopt;
  const std::scoped_lock lock(mutex_);
  if (const auto found = by_id_.find(steam_id); found != by_id_.end())
    return found->second;
  if (ids_.size() >= MAX_IDS)
    return std::nullopt;
  ids_.push_back(steam_id);
  const uint32_t address = BASE + static_cast<uint32_t>(ids_.size());
  by_id_.emplace(steam_id, address);
  return address;
}

std::optional<uint64_t>
address_table::steam_id_for(const uint32_t address) const {
  if (!is_virtual(address) || address == BASE)
    return std::nullopt;
  const std::scoped_lock lock(mutex_);
  const size_t index = address - BASE - 1;
  return index < ids_.size() ? std::optional(ids_[index]) : std::nullopt;
}

bool address_table::is_virtual(const uint32_t address) {
  return (address & MASK) == BASE;
}
} // namespace trapshack
