#include <std_include.hpp>

#include <loader/component_loader.hpp>

#include "gamepad.hpp"

#include <trapshack/gamepad_map.hpp>
#include <utils/hook.hpp>
#include <utils/nt.hpp>

#include <SDL3/SDL.h>

#include <Xinput.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <thread>

// The game only understands Xbox controllers, through XInput. SDL reads every
// common controller, PlayStation 4 and 5 included, over USB and Bluetooth, so
// the game's XInput calls are answered from SDL instead.
namespace gamepad {
namespace {
constexpr size_t SLOTS = XUSER_MAX_COUNT;

using get_state_t = DWORD(WINAPI *)(DWORD, XINPUT_STATE *);
using set_state_t = DWORD(WINAPI *)(DWORD, XINPUT_VIBRATION *);
get_state_t original_get_state{};
set_state_t original_set_state{};

struct slot {
  SDL_JoystickID id{};
  SDL_Gamepad *pad{};
  XINPUT_GAMEPAD state{};
  DWORD packet{};
  // What the game asked for, until the reader thread passes it on.
  uint16_t low{}, high{};
  bool rumble_changed{};
  uint64_t rumble_sent{}; // only the reader thread uses this
};

std::mutex mutex;
std::array<slot, SLOTS> slots{};
// Until SDL works, the game keeps using XInput itself.
std::atomic<bool> ready{false};
std::atomic<bool> held{false};
std::atomic<bool> releasing{false};

// Needs the lock.
uint16_t buttons_down() {
  uint16_t result = 0;
  for (const slot &entry : slots)
    if (entry.pad)
      result |= entry.state.wButtons;
  return result;
}

trapshack::pad_reading read(SDL_Gamepad *pad) {
  const auto pressed = [pad](const SDL_GamepadButton button) {
    return SDL_GetGamepadButton(pad, button);
  };
  const auto axis = [pad](const SDL_GamepadAxis which) {
    return SDL_GetGamepadAxis(pad, which);
  };
  return {
      .south = pressed(SDL_GAMEPAD_BUTTON_SOUTH),
      .east = pressed(SDL_GAMEPAD_BUTTON_EAST),
      .west = pressed(SDL_GAMEPAD_BUTTON_WEST),
      .north = pressed(SDL_GAMEPAD_BUTTON_NORTH),
      .back = pressed(SDL_GAMEPAD_BUTTON_BACK),
      .start = pressed(SDL_GAMEPAD_BUTTON_START),
      .left_stick = pressed(SDL_GAMEPAD_BUTTON_LEFT_STICK),
      .right_stick = pressed(SDL_GAMEPAD_BUTTON_RIGHT_STICK),
      .left_shoulder = pressed(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER),
      .right_shoulder = pressed(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER),
      .up = pressed(SDL_GAMEPAD_BUTTON_DPAD_UP),
      .down = pressed(SDL_GAMEPAD_BUTTON_DPAD_DOWN),
      .left = pressed(SDL_GAMEPAD_BUTTON_DPAD_LEFT),
      .right = pressed(SDL_GAMEPAD_BUTTON_DPAD_RIGHT),
      .touchpad = pressed(SDL_GAMEPAD_BUTTON_TOUCHPAD),
      .left_x = axis(SDL_GAMEPAD_AXIS_LEFTX),
      .left_y = axis(SDL_GAMEPAD_AXIS_LEFTY),
      .right_x = axis(SDL_GAMEPAD_AXIS_RIGHTX),
      .right_y = axis(SDL_GAMEPAD_AXIS_RIGHTY),
      .left_trigger = axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER),
      .right_trigger = axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER),
  };
}

// Gives each new controller the first free slot and keeps it there while it
// stays connected, so players do not swap places.
void assign_slots() {
  int count = 0;
  SDL_JoystickID *ids = SDL_GetGamepads(&count);
  for (slot &entry : slots) {
    if (entry.pad && !SDL_GamepadConnected(entry.pad)) {
      SDL_CloseGamepad(entry.pad);
      std::scoped_lock lock(mutex);
      entry = {};
    }
  }
  for (int i = 0; ids && i < count; ++i) {
    const bool known = std::ranges::any_of(
        slots, [id = ids[i]](const slot &entry) { return entry.id == id; });
    if (known)
      continue;
    const auto free = std::ranges::find_if(
        slots, [](const slot &entry) { return !entry.pad; });
    if (free == slots.end())
      break;
    SDL_Gamepad *pad = SDL_OpenGamepad(ids[i]);
    if (!pad)
      continue;
    const int index = static_cast<int>(free - slots.begin());
    SDL_SetGamepadPlayerIndex(pad, index);
    // The TrapShack red, on controllers with a light bar.
    SDL_SetGamepadLED(pad, 229, 9, 20);
    std::scoped_lock lock(mutex);
    free->id = ids[i];
    free->pad = pad;
    free->state = {};
  }
  SDL_free(ids);
}

void update() {
  SDL_UpdateGamepads();
  for (slot &entry : slots) {
    if (!entry.pad)
      continue;
    const trapshack::xinput_pad out = trapshack::to_xinput(read(entry.pad));
    const XINPUT_GAMEPAD state{out.buttons, out.left_trigger, out.right_trigger,
                               out.left_x,  out.left_y,       out.right_x,
                               out.right_y};
    uint16_t low, high;
    bool rumble;
    {
      std::scoped_lock lock(mutex);
      if (std::memcmp(&state, &entry.state, sizeof(state)) != 0) {
        entry.state = state;
        ++entry.packet;
      }
      low = entry.low;
      high = entry.high;
      rumble = std::exchange(entry.rumble_changed, false);
    }
    // The game repeats a rumble while it wants it; SDL needs it renewed
    // before its time runs out.
    const uint64_t now = SDL_GetTicks();
    if (rumble || ((low || high) && now - entry.rumble_sent > 2000)) {
      SDL_RumbleGamepad(entry.pad, low, high, low || high ? 3000 : 0);
      entry.rumble_sent = now;
    }
  }
}

void run() {
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
  SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4, "1");
  SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5, "1");
  // Rumble and the light bar over Bluetooth.
  SDL_SetHint(SDL_HINT_JOYSTICK_ENHANCED_REPORTS, "1");
  // These need a window or Windows' app runtime; XInput, HID and DirectInput
  // cover the same controllers.
  SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
  SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "0");
  SDL_SetHint(SDL_HINT_JOYSTICK_GAMEINPUT, "0");
  if (!SDL_Init(SDL_INIT_GAMEPAD))
    return;
  // This thread reads the controllers itself, so nothing needs queueing.
  SDL_SetGamepadEventsEnabled(false);
  SDL_SetJoystickEventsEnabled(false);

  uint64_t next_scan = 0;
  while (true) {
    if (SDL_GetTicks() >= next_scan) {
      assign_slots();
      next_scan = SDL_GetTicks() + 500;
    }
    update();
    ready = true;
    // Nothing to read without a controller, only new ones to look for.
    SDL_Delay(is_connected() ? 2 : 50);
  }
}

DWORD WINAPI get_state_stub(const DWORD index, XINPUT_STATE *state) {
  if (!ready)
    return original_get_state(index, state);
  if (index >= SLOTS || !state)
    return ERROR_BAD_ARGUMENTS;
  std::scoped_lock lock(mutex);
  const slot &entry = slots[index];
  if (!entry.pad)
    return ERROR_DEVICE_NOT_CONNECTED;
  state->dwPacketNumber = entry.packet;
  state->Gamepad = entry.state;
  if (releasing && !buttons_down())
    releasing = false;
  if (held || releasing)
    state->Gamepad = {};
  return ERROR_SUCCESS;
}

DWORD WINAPI set_state_stub(const DWORD index, XINPUT_VIBRATION *vibration) {
  if (!ready)
    return original_set_state(index, vibration);
  if (index >= SLOTS || !vibration)
    return ERROR_BAD_ARGUMENTS;
  std::scoped_lock lock(mutex);
  slot &entry = slots[index];
  if (!entry.pad)
    return ERROR_DEVICE_NOT_CONNECTED;
  if (entry.low != vibration->wLeftMotorSpeed ||
      entry.high != vibration->wRightMotorSpeed) {
    entry.low = vibration->wLeftMotorSpeed;
    entry.high = vibration->wRightMotorSpeed;
    entry.rumble_changed = true;
  }
  return ERROR_SUCCESS;
}

template <typename T> bool redirect(const char *name, T stub, T &original) {
  void *const entry =
      utils::nt::library{}.get_iat_entry("xinput9_1_0.dll", name);
  if (!entry)
    return false;
  original = *static_cast<T *>(entry);
  utils::hook::set(entry, stub);
  return true;
}
} // namespace

void hold(const bool enabled) {
  if (held.exchange(enabled) && !enabled)
    releasing = true;
}

uint16_t pressed_buttons() {
  std::scoped_lock lock(mutex);
  return buttons_down();
}

bool is_connected() {
  std::scoped_lock lock(mutex);
  return std::ranges::any_of(slots,
                             [](const slot &entry) { return entry.pad; });
}

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("gamepad");

  void post_load() override {
    if (!redirect("XInputGetState", get_state_stub, original_get_state) ||
        !redirect("XInputSetState", set_state_stub, original_set_state))
      return;
    std::thread(run).detach();
  }
};
} // namespace gamepad

REGISTER_COMPONENT(gamepad::component)
