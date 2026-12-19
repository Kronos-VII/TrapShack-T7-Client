#include "page_data.hpp"

#include <charconv>
#include <cstdint>

namespace trapshack {
namespace {
void append_utf8(std::string &out, const uint32_t code) {
  if (code < 0x80) {
    out += static_cast<char>(code);
  } else if (code < 0x800) {
    out += static_cast<char>(0xC0 | code >> 6);
    out += static_cast<char>(0x80 | (code & 0x3F));
  } else if (code < 0x10000) {
    out += static_cast<char>(0xE0 | code >> 12);
    out += static_cast<char>(0x80 | (code >> 6 & 0x3F));
    out += static_cast<char>(0x80 | (code & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | code >> 18);
    out += static_cast<char>(0x80 | (code >> 12 & 0x3F));
    out += static_cast<char>(0x80 | (code >> 6 & 0x3F));
    out += static_cast<char>(0x80 | (code & 0x3F));
  }
}

bool read_hex(const std::string_view text, const size_t at, uint32_t &value) {
  if (at + 4 > text.size())
    return false;
  const char *end = text.data() + at + 4;
  const auto [stop, error] =
      std::from_chars(text.data() + at, end, value, 16);
  return error == std::errc{} && stop == end;
}
} // namespace

std::string embedded_list(const std::string_view page,
                          const std::string_view name) {
  const std::string start = "\\\"" + std::string(name) + "\\\":[";
  size_t at = page.find(start);
  if (at == std::string_view::npos)
    return {};
  at += start.size() - 1;

  std::string out;
  size_t checked = 0;
  int depth = 0;
  bool in_text = false;
  while (at < page.size()) {
    if (page[at] == '"')
      return {}; // The script's own string ended before the list did.
    if (page[at] != '\\') {
      out += page[at++];
    } else {
      if (at + 1 >= page.size())
        return {};
      const char kind = page[at + 1];
      at += 2;
      if (kind == 'u') {
        uint32_t code{};
        if (!read_hex(page, at, code))
          return {};
        at += 4;
        uint32_t low{};
        if (code >= 0xD800 && code < 0xDC00 && page.substr(at, 2) == "\\u" &&
            read_hex(page, at + 2, low) && low >= 0xDC00 && low < 0xE000) {
          code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
          at += 6;
        }
        append_utf8(out, code);
      } else {
        out += kind == 'n' ? '\n' : kind == 't' ? '\t' : kind == 'r' ? '\r'
                                                                     : kind;
      }
    }
    // Follow the decoded JSON to the bracket that closes the list.
    while (checked < out.size()) {
      const char c = out[checked];
      if (in_text && c == '\\') {
        if (checked + 1 >= out.size())
          break;
        checked += 2;
        continue;
      }
      ++checked;
      if (c == '"')
        in_text = !in_text;
      else if (!in_text && (c == '[' || c == '{'))
        ++depth;
      else if (!in_text && (c == ']' || c == '}') && --depth == 0)
        return out;
    }
  }
  return {};
}
} // namespace trapshack
