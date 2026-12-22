#pragma once

#include <game/game.hpp>

struct ID3D11ShaderResourceView;

// The moving pictures behind the menus. The game draws one image, and this
// repaints it every frame: the still artwork with smoke, embers and light.
namespace menu_scene {
// Pictures from data/menus as game images, "trapshack_scene" being the moving
// one.
game::gfx::GfxImage *find_image(const char *name);
// "main", "zombies" and so on. Empty when no menu shows the scene.
void show(const std::string &name);
void draw(IDXGISwapChain *swap_chain);
// What draw painted last, or nothing while the scene is hidden.
::ID3D11ShaderResourceView *current();
void release();
} // namespace menu_scene
