#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace trapshack {
// The game's settings files hold one entry per line, such as
//   FOV = "80" // 65 to 120      start: FOV =
//   set g_password "secret"      start: set g_password
std::optional<std::string> read_config_entry(std::string_view config,
                                             std::string_view start);

// Changes the entry, or adds it at the end. The rest stays as it is.
void write_config_entry(std::string &config, std::string_view start,
                        std::string value);
} // namespace trapshack
