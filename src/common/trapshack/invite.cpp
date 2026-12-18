#include "invite.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>

namespace trapshack {
namespace {
constexpr std::string_view PREFIX = "trapshack";
constexpr size_t TOKEN_LENGTH = 16;

template <typename T>
bool parse_number(const std::string_view text, T &value) {
  const char *end = text.data() + text.size();
  const auto [stopped, error] = std::from_chars(text.data(), end, value);
  return !text.empty() && error == std::errc{} && stopped == end;
}

bool valid_token(const std::string_view token) {
  return token.size() == TOKEN_LENGTH &&
         std::ranges::all_of(token, [](const char c) {
           return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
         });
}
} // namespace

std::string make_invite(const invite &value) {
  return std::format("{}:{}:{}:{}", PREFIX, PROTOCOL_VERSION, value.host_id,
                     value.token);
}

std::expected<invite, invite_error> parse_invite(std::string_view text) {
  std::array<std::string_view, 4> parts;
  for (size_t i = 0; i < parts.size(); ++i) {
    const size_t separator = text.find(':');
    const bool last = i + 1 == parts.size();
    if ((separator == std::string_view::npos) != last)
      return std::unexpected(invite_error::malformed);
    parts[i] = text.substr(0, separator);
    if (!last)
      text.remove_prefix(separator + 1);
  }

  uint32_t version{};
  if (parts[0] != PREFIX || !parse_number(parts[1], version))
    return std::unexpected(invite_error::malformed);
  if (version != PROTOCOL_VERSION)
    return std::unexpected(invite_error::version_mismatch);

  invite result{};
  if (!parse_number(parts[2], result.host_id) || !result.host_id ||
      !valid_token(parts[3]))
    return std::unexpected(invite_error::malformed);
  result.token = parts[3];
  return result;
}
} // namespace trapshack
