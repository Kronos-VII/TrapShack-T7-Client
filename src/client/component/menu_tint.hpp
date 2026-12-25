#pragma once

namespace menu_tint {
// Turns the orange of the finished menu picture into TrapShack's red. During a
// match only the pages opened on top of it, never the match itself. Leaves
// alone what still shows the scene.
void draw(IDXGISwapChain *swap_chain, ID3D11ShaderResourceView *scene);
void release();
} // namespace menu_tint
