#pragma once

namespace menu_tint {
// Turns the orange of the finished menu picture into TrapShack's red. Does
// nothing during a match.
void draw(IDXGISwapChain *swap_chain);
void release();
} // namespace menu_tint
