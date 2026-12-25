#include "config_text.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace trapshack {
namespace {
// Where the value stands between its quotes.
std::optional<std::pair<size_t, size_t>> find_value(std::string_view config,
                                                    std::string_view start) {
  const std::string opening = std::string{start} + " \"";
  for (size_t line = 0; line < config.size();) {
    const size_t line_end =
        std::min(config.find_first_of("\r\n", line), config.size());
    if (config.substr(line).starts_with(opening)) {
      const size_t value = line + opening.size();
      const size_t quote = config.find('"', value);
      if (quote < line_end)
        return std::pair{value, quote - value};
    }
    line = line_end + 1;
  }
  return std::nullopt;
}
} // namespace

std::optional<std::string> read_config_entry(const std::string_view config,
                                             const std::string_view start) {
  const auto found = find_value(config, start);
  if (!found)
    return std::nullopt;
  return std::string{config.substr(found->first, found->second)};
}

void write_config_entry(std::string &config, const std::string_view start,
                        std::string value) {
  // A quote or a line break would end the value early.
  std::erase_if(value, [](const char c) {
    return c == '"' || static_cast<uint8_t>(c) < 32;
  });
  if (const auto found = find_value(config, start)) {
    config.replace(found->first, found->second, value);
    return;
  }
  if (!config.empty() && config.back() != '\n')
    config += '\n';
  config.append(start).append(" \"").append(value).append("\"\n");
}
} // namespace trapshack
