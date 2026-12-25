#pragma once

namespace start_mode {
// Remembers which mode was picked in the launcher for the game started next.
// Anything but "mp", "zm" or "cp" means the main menu. A map's internal name,
// such as "zm_zod", is picked in that mode's lobby.
void set(const std::string &mode, const std::string &map = {});
} // namespace start_mode
