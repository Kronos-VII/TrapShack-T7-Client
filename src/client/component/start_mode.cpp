#include <std_include.hpp>

#include "loader/component_loader.hpp"

#include <game/utils.hpp>

#include "command.hpp"
#include "scheduler.hpp"
#include "start_mode.hpp"

namespace start_mode {
namespace {
constexpr const char VARIABLE[] = "TRAPSHACK_MODE";

bool is_mode(const std::string_view mode) {
  return mode == "mp" || mode == "zm" || mode == "cp";
}

// The title screen only reacts to a real key press.
void press_enter() {
  for (HWND window = nullptr;
       (window = FindWindowExA(nullptr, window, "CoDBlackOps", nullptr));) {
    DWORD process{};
    GetWindowThreadProcessId(window, &process);
    if (process != GetCurrentProcessId())
      continue;
    constexpr LPARAM SCAN_CODE = 0x1C0001;
    PostMessageA(window, WM_KEYDOWN, VK_RETURN, SCAN_CODE);
    PostMessageA(window, WM_KEYUP, VK_RETURN, SCAN_CODE | 0xC0000000);
    return;
  }
}
} // namespace

void set(const std::string &mode) {
  SetEnvironmentVariableA(VARIABLE, is_mode(mode) ? mode.c_str() : nullptr);
}

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("start_mode");

  void post_unpack() override {
    scheduler::once(
        [] {
          char mode[8]{};
          const DWORD length =
              GetEnvironmentVariableA(VARIABLE, mode, sizeof(mode));
          // A restart of the game goes to the main menu again.
          SetEnvironmentVariableA(VARIABLE, nullptr);
          const bool known = length < sizeof(mode) && is_mode(mode);
          // Read by ui_scripts/start_mode.
          game::register_dvar_string("trapshack_mode", known ? mode : "",
                                     game::dvarFlags_e::NONE,
                                     "Mode picked in the launcher");
        },
        scheduler::pipeline::main);
    // Used by ui_scripts/start_mode.
    command::add("trapshack_skip_title", press_enter);
  }
};
} // namespace start_mode

REGISTER_COMPONENT(start_mode::component)
