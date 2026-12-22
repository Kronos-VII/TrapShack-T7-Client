#pragma once

namespace menu_tint {
// Turns the orange of the finished menu picture into TrapShack's red. Does
// nothing during a match, and leaves alone what still shows the scene.
void draw(IDXGISwapChain *swap_chain, ID3D11ShaderResourceView *scene);
void release();
} // namespace menu_tint
