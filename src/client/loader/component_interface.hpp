#pragma once

#include "macros.hpp"
#include <string_view>

enum class component_priority {
  min = 0,
  // must run after the steam_proxy
  name,
  // must run after the updater
  steam_proxy,
  updater,
#ifndef NDEBUG
  // Logger thread startup
  log,
#endif
  // must have the highest priority
  arxan,
};

struct generic_component {
#ifndef NDEBUG
  virtual const std::string_view &name() {
    static constexpr std::string_view name = "generic";
    return name;
  }
#endif

  virtual ~generic_component() = default;

  virtual void post_load() {}

  virtual void pre_destroy() {}

  virtual void post_unpack() {}

  [[nodiscard]] virtual component_priority priority() const {
    return component_priority::min;
  }
};
