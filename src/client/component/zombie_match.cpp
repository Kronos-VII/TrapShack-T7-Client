#include <std_include.hpp>

#include <loader/component_loader.hpp>

#include "game/utils.hpp"

#include "nat.hpp"
#include "network.hpp"
#include "scheduler.hpp"
#include "steam_transport.hpp"
#include "zombie_match.hpp"

#include <steam/steam.hpp>
#include <trapshack/round_status.hpp>

// The host's rules for Zombies, and how many zombies are left for everybody's
// screen. The rules themselves are in custom_scripts/zm/trapshack_zombies.gsc.
namespace zombie_match {
namespace {
constexpr int UNKNOWN = -1;

game::EngineDependentDvarMut zombies_left;
game::EngineDependentDvarMut rules_in_use;

bool playing() {
  return game::com::Com_IsInGame() && !game::com::Com_IsRunningUILevel() &&
         game::com::Com_SessionMode_IsMode(game::eModes::ZOMBIES);
}

void show(const int left, const bool own) {
  if (zombies_left.get_int() != left)
    zombies_left.set(left);
  if (rules_in_use.get_bool() != own)
    rules_in_use.set(own);
}

void tell_friends() {
  const auto *session =
      game::lobby::client::LobbyClient_GetSession(game::lobby::LobbyType::GAME);
  if (!session)
    return;
  const std::string message =
      trapshack::round_status{
          .left = static_cast<uint32_t>(zombies_left.get_int()),
          .own_rules = rules_in_use.get_bool()}
          .write();
  const uint64_t self = steam::SteamUser()->GetSteamID().bits;
  for (const auto &client : session->client) {
    if (!client.xuid || client.xuid == self || !client.activeClient)
      continue;
    if (const auto address = steam_transport::address_of(client.xuid))
      network::send(*address, "zombieRound", message);
  }
}

void update() {
  if (!playing()) {
    show(UNKNOWN, false);
    return;
  }
  // The script keeps both up to date while we host.
  if (game::server_running() && zombies_left.get_int() >= 0)
    tell_friends();
}

void receive(const game::net::netadr_t &sender, const std::string &text) {
  if (game::server_running() || !playing() || !nat::is_joined_host(sender))
    return;
  if (const auto status = trapshack::round_status::parse(text))
    show(static_cast<int>(status->left), status->own_rules);
}
} // namespace

bool own_rules() { return rules_in_use && rules_in_use.get_bool(); }

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("zombie_match");

  void post_unpack() override {
    using enum game::dvarFlags_e;
    game::register_dvar_bool("trapshack_zombieInfo", true, ARCHIVE,
                             "Show the zombies left and the time in Zombies");
    game::register_dvar_int("trapshack_zombiePerkLimit", 0, 0, 99, ARCHIVE,
                            "Most perks at once in Zombies matches you host, "
                            "0 = as the map has it");
    game::register_dvar_int("trapshack_zombieExtraPoints", 0, 0, 100000,
                            ARCHIVE,
                            "Extra points for everyone at the start of Zombies "
                            "matches you host");
    game::register_dvar_bool("trapshack_zombieMaxAmmoClip", false, ARCHIVE,
                             "Max Ammo also fills the magazine in Zombies "
                             "matches you host");
    zombies_left = game::register_dvar_int("trapshack_zombiesLeft", UNKNOWN,
                                           UNKNOWN, 9999, NONE,
                                           "Zombies left in this round");
    rules_in_use = game::register_dvar_bool("trapshack_zombieOwnRules", false,
                                            NONE, "This match has own rules");

    network::on("zombieRound", [](const game::net::netadr_t &sender,
                                  const network::data_view &data,
                                  game::LocalClientNum_t) {
      if (!steam_transport::steam_id_of(sender))
        return;
      scheduler::once(
          [sender, text = std::string(reinterpret_cast<const char *>(
                                          data.data()),
                                      data.size())] { receive(sender, text); },
          scheduler::pipeline::main);
    });
    scheduler::loop(update, scheduler::pipeline::main, 1s);
  }
};
} // namespace zombie_match

REGISTER_COMPONENT(zombie_match::component)
