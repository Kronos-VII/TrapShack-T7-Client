#include <std_include.hpp>

#include <loader/component_loader.hpp>

#include "lua_state.hpp"

#include <utils/hook.hpp>

namespace lua_state {
utils::concurrency::container<libmap_t> custom_libs;
namespace {

utils::hook::detour luaL_openlibs_hook;
void luaL_openlibs_exec_callbacks(lua_State *s) {
  luaL_openlibs_hook.invoke(s);
  custom_libs.access([s](libmap_t &map) {
    for (auto [name, lib] : map) {
      hksI_openlib(s, name, lib, 0, qtrue);
    }
  });
}
} // namespace

class component final : public generic_component {
  DEFINE_COMPONENT_NAME("lua_state");

public:
  void post_unpack() override {
    luaL_openlibs_hook.create(luaL_openlibs, luaL_openlibs_exec_callbacks);
  }
};
} // namespace lua_state

REGISTER_COMPONENT(lua_state::component)
