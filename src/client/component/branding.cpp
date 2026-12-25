#include <std_include.hpp>

#include <loader/component_loader.hpp>

// In case of clangd compilation
#if __has_include("version.hpp")
#include "version.hpp" // IWYU pragma: keep
#else
#ifndef VERSION
#define VERSION "0"
#endif
#ifndef SHORTVERSION
#define SHORTVERSION "0"
#endif
#endif

#include "menu_scene.hpp"
#include "scheduler.hpp"

#include <utils/flags.hpp>
#include <utils/hook.hpp>

namespace branding {
namespace {
void draw_branding() {
  if (game::com::Com_IsInGame()) {
    return;
  }
  std::string text = "TrapShack T7 " VERSION;
  constexpr float MARGIN = 4.0f;
  constexpr float SCALE = 0.45f;
  constexpr game::vec4_t COLOR = {
      .r = 0.666f, .g = 0.666f, .b = 0.666f, .a = 0.666f};

  static const uint32_t *font =
      reinterpret_cast<const uint32_t *>(0x1432D2918_g);

  float x = MARGIN;
  float y = static_cast<float>(font[2]) * SCALE;
  float scale = SCALE;
  // Our menu pictures have a frame and a line of hints at the bottom, where
  // this is the last thing on the right.
  if (menu_scene::current()) {
    const auto width = static_cast<float>(game::r::vidConfig->displayWidth);
    const auto height = static_cast<float>(game::r::vidConfig->displayHeight);
    const float unit = std::min(width / 1920.0f, height / 1080.0f);
    scale = 0.40f * unit;
    if (game::ugc::UGC_ActiveMod_Loaded()) {
      const std::string mod(game::ugc::active_mod->title,
                            strnlen(game::ugc::active_mod->title,
                                    sizeof(game::ugc::active_mod->title)));
      // The game loads this one by itself for every Workshop map.
      if (mod != "usermaps")
        text = "Mod: " + mod.substr(0, 40) + "   " + text;
    }
    x = width / 2 + 900 * unit -
        static_cast<float>(game::render::R_TextWidth(
            game::LOCAL_CLIENT_0, text.c_str(),
            std::numeric_limits<int32_t>::max(), font)) *
            scale;
    // The game's own pages have their line of hints a little lower.
    y = height / 2 + (menu_scene::page_open() ? 518 : 491) * unit;
  }

  game::render::R_AddCmdDrawText(text.c_str(), std::numeric_limits<int>::max(),
                                 font, x, y, scale, scale, 0.0f, &COLOR,
                                 game::itemTextStyle::NORMAL);
}

// The game's build number and the name of the loaded mod are in the other
// corner of the frame. Ours has the mod as well.
utils::hook::detour UI_DrawBuildNumber_hook;
void draw_build_number_stub(const game::LocalClientNum_t local_client,
                            const int32_t context) {
  if (!menu_scene::current()) {
    UI_DrawBuildNumber_hook.invoke<void>(local_client, context);
  }
}

utils::hook::detour UI_DrawLoadedMod_hook;
void draw_loaded_mod_stub(const game::LocalClientNum_t local_client,
                          const int32_t context) {
  if (!menu_scene::current()) {
    UI_DrawLoadedMod_hook.invoke<void>(local_client, context);
  }
}

const char *get_ingame_console_prefix_stub() { return "TrapShack> "; }
} // namespace

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("branding");

  void post_unpack() override {
    if (!utils::flags::has_flag("nobranding")) {

      scheduler::loop(draw_branding, scheduler::pipeline::renderer);
      UI_DrawBuildNumber_hook.create(game::ui::UI_DrawBuildNumber.get(),
                                     draw_build_number_stub);
      UI_DrawLoadedMod_hook.create(game::ui::UI_DrawLoadedMod.get(),
                                   draw_loaded_mod_stub);

      // Change window title prefix
      utils::hook::copy_string(0x142FC02D8_g, "T7");

      // Change ingame console prefix
      utils::hook::call(game::con::Con_DrawInput.offset(0x90),
                        get_ingame_console_prefix_stub);
    }
  }
};
} // namespace branding

REGISTER_COMPONENT(branding::component)
