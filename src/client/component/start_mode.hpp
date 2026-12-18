#pragma once

namespace start_mode {
// Remembers which mode was picked in the launcher for the game started next.
// Anything but "mp", "zm" or "cp" means the main menu.
void set(const std::string &mode);
} // namespace start_mode
