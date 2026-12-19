#pragma once

#include <string>
#include <string_view>

namespace trapshack {
// Steam's Workshop pages carry their data as JSON inside a JavaScript string.
// Returns the list stored under this name as plain JSON, or an empty string.
std::string embedded_list(std::string_view page, std::string_view name);
} // namespace trapshack
