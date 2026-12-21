#pragma once

#include <cstdint>

namespace trapshack {
// A controller as SDL reports it: sticks from -32768 to 32767 with down being
// positive, triggers from 0 to 32767.
struct pad_reading {
  bool south, east, west, north;
  bool back, start, left_stick, right_stick;
  bool left_shoulder, right_shoulder;
  bool up, down, left, right;
  bool touchpad;
  int16_t left_x, left_y, right_x, right_y;
  int16_t left_trigger, right_trigger;
};

// What the game reads, laid out like XINPUT_GAMEPAD.
struct xinput_pad {
  uint16_t buttons;
  uint8_t left_trigger, right_trigger;
  int16_t left_x, left_y, right_x, right_y;
};

// Cross is A, Circle is B, Square is X and Triangle is Y, by position. The
// touchpad opens the scoreboard, like Share.
xinput_pad to_xinput(const pad_reading &pad);
} // namespace trapshack
