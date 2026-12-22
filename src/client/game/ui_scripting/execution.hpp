#pragma once
#include "script_value.hpp"
#include "types.hpp"
#include <game/game.hpp>

namespace ui_scripting {
// The game cleans up the menus' Lua memory on another thread between frames,
// and takes this lock while it does. Whoever runs Lua outside of the game's own
// calls has to hold it too, or both change the same memory and the game crashes.
class lua_lock {
  game::sys::ScopedCriticalSection lock_{
      game::sys::CriticalSection::UI,
      game::sys::ScopedCriticalSection::ScopedCriticalSectionType::NORMAL};
};

using namespace game::lua::hks;
void push_value(const script_value &value);
void push_value(const HksObject &value);

script_value get_return_value(std::int64_t offset);
arguments get_return_values();
arguments get_return_values(HksObject *base);

bool notify(const std::string &name, const event_arguments &arguments);

arguments call_script_function(const function &function,
                               const arguments &arguments);

script_value get_field(const userdata &self, const script_value &key);
script_value get_field(const table &self, const script_value &key);
void set_field(const userdata &self, const script_value &key,
               const script_value &value);
void set_field(const table &self, const script_value &key,
               const script_value &value);
} // namespace ui_scripting
