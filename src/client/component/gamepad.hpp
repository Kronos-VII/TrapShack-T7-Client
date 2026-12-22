#pragma once

#include <cstdint>

namespace gamepad {
// While held, the game sees no buttons or sticks, so a box on top of its menus
// can use them. Buttons still down on release stay hidden until let go.
void hold(bool enabled);
// What is pressed on any controller, as XInput buttons.
uint16_t pressed_buttons();
bool is_connected();
} // namespace gamepad
