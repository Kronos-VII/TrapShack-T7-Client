#pragma once

#include <game/game.hpp>

#include <atlbase.h>
#include <d3d11.h>

// The moving pictures behind the menus. The game draws one image, and this
// repaints it every frame: the still artwork with smoke, embers and light.
namespace menu_scene {
// Pictures from data/menus as game images, "trapshack_scene" being the moving
// one.
game::gfx::GfxImage *find_image(const char *name);
// "trapshack_font_bold" and the others in data/fonts.
game::db::xasset::ttf::TTFDef *find_font(const char *name);
// "main", "zombies" and so on. Empty when no menu shows the scene. A page is one
// of the game's own menus, with its title and line of hints.
void show(const std::string &name, bool on_page);
void draw(IDXGISwapChain *swap_chain);
// What draw painted last, or nothing while the scene is hidden.
::ID3D11ShaderResourceView *current();
bool page_open();
void release();

// Pictures of our own as game images.
struct texture_picture {
  CComPtr<::ID3D11ShaderResourceView> view;
  uint16_t width = 0;
  uint16_t height = 0;
};
CComPtr<::ID3D11Device> game_device();
// Safe on any thread.
texture_picture read_picture(::ID3D11Device *device, const std::filesystem::path &path,
                     DXGI_FORMAT format, bool half = false);
// The image stays for as long as the game runs.
game::gfx::GfxImage *add_picture(const std::string &name, texture_picture from);
} // namespace menu_scene
