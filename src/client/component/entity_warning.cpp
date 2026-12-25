#include <std_include.hpp>

#include <loader/component_loader.hpp>

#include "command.hpp"
#include "game/symbols/level.hpp"
#include "game/utils.hpp"

#include "scheduler.hpp"
#include "toast.hpp"

#include <trapshack/entity_watch.hpp>

// Tells the host before a crowded map runs out of objects and ends the match
// for everyone.
namespace entity_warning {
namespace {
// G_Spawn stops the match when all of these are taken. The rest of the pool is
// for clones and other things that never run out this way.
constexpr uint32_t LAST_SPAWNED = 1022;

uint32_t count_used() {
  uint32_t used = 0;
  for (uint32_t index = 0; index < LAST_SPAWNED; ++index) {
    const game::level::gentity_t *entity = game::level::entity(index);
    if (entity && entity->r.inuse) {
      ++used;
    }
  }
  return used;
}

void watch() {
  static trapshack::entity_watch state;
  if (!game::server_running() || !game::com::Com_IsInGame()) {
    state = {};
    return;
  }
  if (state.update(count_used())) {
    toast::warn("The map is almost full",
                "Too many objects at once can end the match. Finish the round "
                "and clear what is left.");
  }
}
} // namespace

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("entity_warning");

  void post_unpack() override {
    scheduler::loop(watch, scheduler::pipeline::main, 2s);
    command::add("entity_count", [] {
      printf("%u of %u objects in use\n",
             game::server_running() ? count_used() : 0, LAST_SPAWNED);
    });
  }
};
} // namespace entity_warning

REGISTER_COMPONENT(entity_warning::component)
