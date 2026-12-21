#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace trapshack {
// Settings kept as text values in one JSON file. Only one caller at a time.
std::optional<std::string> load_setting(const std::filesystem::path &file,
                                        std::string_view name);

// The old file stays in place until the new one is completely written.
bool store_setting(const std::filesystem::path &file, std::string_view name,
                   std::string_view value);
} // namespace trapshack
