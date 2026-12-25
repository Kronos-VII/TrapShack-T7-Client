#include <std_include.hpp>

#include "loader/component_loader.hpp"

#include <game/utils.hpp>

#include "command.hpp"
#include "scheduler.hpp"
#include "start_mode.hpp"

namespace start_mode {
namespace {
constexpr const char MODE_VARIABLE[] = "TRAPSHACK_MODE";
constexpr const char MAP_VARIABLE[] = "TRAPSHACK_MAP";

bool is_mode(const std::string_view mode) {
  return mode == "mp" || mode == "zm" || mode == "cp";
}

bool is_map(const std::string_view map) {
  return !map.empty() && map.size() < 64 &&
         std::ranges::all_of(map, [](const unsigned char c) {
           return std::isalnum(c) || c == '_' || c == '-';
         });
}

// A restart of the game goes to the main menu again, so it is read only once.
std::string take(const char *variable) {
  char value[64]{};
  const DWORD length = GetEnvironmentVariableA(variable, value, sizeof(value));
  SetEnvironmentVariableA(variable, nullptr);
  return length < sizeof(value) ? value : "";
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

void set(const std::string &mode, const std::string &map) {
  const bool known = is_mode(mode);
  SetEnvironmentVariableA(MODE_VARIABLE, known ? mode.c_str() : nullptr);
  SetEnvironmentVariableA(MAP_VARIABLE,
                          known && is_map(map) ? map.c_str() : nullptr);
}

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("start_mode");

  void post_unpack() override {
    scheduler::once(
        [] {
          const std::string mode = take(MODE_VARIABLE);
          const std::string map = take(MAP_VARIABLE);
          const bool known = is_mode(mode);
          // Read by ui_scripts/start_mode.
          game::register_dvar_string("trapshack_mode",
                                     known ? mode.c_str() : "",
                                     game::dvarFlags_e::NONE,
                                     "Mode picked in the launcher");
          game::register_dvar_string("trapshack_map",
                                     known && is_map(map) ? map.c_str() : "",
                                     game::dvarFlags_e::NONE,
                                     "Map picked in the launcher");
        },
        scheduler::pipeline::main);
    // Used by ui_scripts/start_mode.
    command::add("trapshack_skip_title", press_enter);
  }
};
} // namespace start_mode

REGISTER_COMPONENT(start_mode::component)
