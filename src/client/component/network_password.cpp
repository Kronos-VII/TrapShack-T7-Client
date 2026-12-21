#include <std_include.hpp>

#include <game/utils.hpp>
#include <loader/component_loader.hpp>

#include "hash.hpp"
#include "network_password.hpp"
#include "scheduler.hpp"

#include <utils/hook.hpp>
#include <utils/properties.hpp>
#include <utils/string.hpp>

namespace network_password {
namespace {
game::EngineDependentDvar net_password_dvar;

// The game rewrites its config file without this setting, so it is kept with
// the launcher's own settings instead.
constexpr std::string_view STORED_NAME = "netPassword";

std::string stored_password() {
  return utils::properties::load(STORED_NAME).value_or("");
}

void keep_changes() {
  static std::string last = stored_password();
  const std::string current{net_password_dvar.get_string().value_or("")};
  if (current != last) {
    last = current;
    utils::properties::store(STORED_NAME, current);
  }
}
} // namespace

// FNV1a-64 hash
uint64_t hash_password(const std::string_view &password) {

  return ::fnv1a64<14695981039346656037ULL, 1099511628211ULL>(password.data()) &
         0x7FFFFFFFFFFFFFFFULL;
}

std::string get_password_hash_string() {
  // TODO: Replace FNV1a hash with a salted challenge-response scheme.
  if (!is_password_set()) {
    return "0";
  }

  const std::string_view password = net_password_dvar.get_string().value_or("");
  const uint64_t hash = hash_password(password);
  return utils::string::va("%llu", hash);
}

bool is_password_set() {
  const std::string_view password = net_password_dvar.get_string().value_or("");
  return !password.empty();
}

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("network_password");

  void post_unpack() override {
    scheduler::once(
        [] {
          const std::string saved = stored_password();
          net_password_dvar = game::register_dvar_string(
              "net_password", saved.c_str(), game::dvarFlags_e::NONE,
              "Network password for private server isolation");
          scheduler::loop(keep_changes, scheduler::pipeline::main, 2s);
        },
        scheduler::pipeline::main);
  }
};
} // namespace network_password

REGISTER_COMPONENT(network_password::component)
