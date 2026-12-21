#include "gamepad_map.hpp"

namespace trapshack {
namespace {
// XINPUT_GAMEPAD_* values.
enum : uint16_t {
  DPAD_UP = 0x0001,
  DPAD_DOWN = 0x0002,
  DPAD_LEFT = 0x0004,
  DPAD_RIGHT = 0x0008,
  START = 0x0010,
  BACK = 0x0020,
  LEFT_THUMB = 0x0040,
  RIGHT_THUMB = 0x0080,
  LEFT_SHOULDER = 0x0100,
  RIGHT_SHOULDER = 0x0200,
  A = 0x1000,
  B = 0x2000,
  X = 0x4000,
  Y = 0x8000,
};

// XInput counts up as positive, SDL down.
int16_t flip(const int16_t value) {
  return value == -32768 ? int16_t{32767} : static_cast<int16_t>(-value);
}

uint8_t trigger(const int16_t value) {
  if (value <= 0)
    return 0;
  return static_cast<uint8_t>((value * 255 + 16383) / 32767);
}
} // namespace

xinput_pad to_xinput(const pad_reading &pad) {
  xinput_pad out{};
  const struct {
    bool pressed;
    uint16_t bit;
  } buttons[] = {
      {pad.up, DPAD_UP},
      {pad.down, DPAD_DOWN},
      {pad.left, DPAD_LEFT},
      {pad.right, DPAD_RIGHT},
      {pad.start, START},
      {pad.back || pad.touchpad, BACK},
      {pad.left_stick, LEFT_THUMB},
      {pad.right_stick, RIGHT_THUMB},
      {pad.left_shoulder, LEFT_SHOULDER},
      {pad.right_shoulder, RIGHT_SHOULDER},
      {pad.south, A},
      {pad.east, B},
      {pad.west, X},
      {pad.north, Y},
  };
  for (const auto &button : buttons)
    if (button.pressed)
      out.buttons |= button.bit;

  out.left_trigger = trigger(pad.left_trigger);
  out.right_trigger = trigger(pad.right_trigger);
  out.left_x = pad.left_x;
  out.left_y = flip(pad.left_y);
  out.right_x = pad.right_x;
  out.right_y = flip(pad.right_y);
  return out;
}
} // namespace trapshack
