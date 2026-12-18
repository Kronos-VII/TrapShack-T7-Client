#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

namespace trapshack {
// Raise this whenever two builds can no longer play together.
inline constexpr uint32_t PROTOCOL_VERSION = 1;

struct invite {
  uint64_t host_id{};
  std::string token;
};

enum class invite_error { malformed, version_mismatch };

std::string make_invite(const invite &value);
std::expected<invite, invite_error> parse_invite(std::string_view text);
} // namespace trapshack
