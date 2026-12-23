#pragma once

#include <std_include.hpp>

#include "component_interface.hpp"

namespace component_loader {
using registration_functor =
    std::function<std::unique_ptr<generic_component>()>;

void register_component(registration_functor functor);

bool activate();
bool post_load();
void post_unpack();
void pre_destroy();

template <BasedOn<generic_component> T> class installer final {
public:
  installer() {
    register_component([] { return std::make_unique<T>(); });
  }
};
}; // namespace component_loader

#define REGISTER_COMPONENT(name)                                               \
  namespace {                                                                  \
  component_loader::installer<name> __component;                               \
  }
