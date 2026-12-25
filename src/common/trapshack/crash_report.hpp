#pragma once

#include <cctype>
#include <string>
#include <string_view>

namespace trapshack {
// Takes the Windows account name out of every path in the text, so that a
// report can be sent to someone else.
inline std::string without_account_name(const std::string_view text) {
  constexpr std::string_view FOLDER = "users";
  const auto is_slash = [](const char c) { return c == '\\' || c == '/'; };
  std::string result;
  result.reserve(text.size());
  for (size_t i = 0; i < text.size();) {
    bool found = is_slash(text[i]) && i + FOLDER.size() + 1 < text.size() &&
                 is_slash(text[i + FOLDER.size() + 1]);
    for (size_t k = 0; found && k < FOLDER.size(); ++k) {
      found = std::tolower(static_cast<unsigned char>(text[i + 1 + k])) ==
              FOLDER[k];
    }
    if (!found) {
      result += text[i++];
      continue;
    }
    const size_t name = i + FOLDER.size() + 2;
    result.append(text.substr(i, name - i));
    result += "...";
    i = name;
    while (i < text.size() && !is_slash(text[i]) && text[i] != '\r' &&
           text[i] != '\n') {
      ++i;
    }
  }
  return result;
}
} // namespace trapshack
