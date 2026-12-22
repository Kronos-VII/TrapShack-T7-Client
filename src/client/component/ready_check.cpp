#include <std_include.hpp>

#include "loader/component_loader.hpp"

#include "game/impl/ugc/ugc.hpp"
#include "game/utils.hpp"

#include "friends.hpp"
#include "imgui_overlay.hpp"
#include "network.hpp"
#include "ready_check.hpp"
#include "scheduler.hpp"
#include "steam_transport.hpp"
#include "toast.hpp"
#include "workshop/workshop.hpp"

#include <steam/steam.hpp>

#include <utils/string.hpp>

// In case of clangd compilation
#if __has_include("version.hpp")
#include "version.hpp" // IWYU pragma: keep
#else
#ifndef SHORTVERSION
#define SHORTVERSION "0"
#endif
#endif

namespace ready_check {
namespace {
using trapshack::ready_content;
using trapshack::ready_state;

constexpr auto INTERVAL = 2s;
constexpr int64_t SHEET_LIFETIME = 10'000;
constexpr int64_t FOLLOW_LIFETIME = 2 * 60 * 60 * 1000;

int64_t now() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

uint64_t own_player() { return steam::SteamUser()->GetSteamID().bits; }

// Reading the files of a large mod takes a moment, so it happens in the
// background. Everything else in here only runs on the main thread.
struct file_hashes {
  std::string mod;
  std::string map;
};

struct {
  std::mutex mutex;
  // What the hashes below belong to, empty before the first time.
  std::string key;
  file_hashes result;
  std::string running;
} hashing;

std::optional<file_hashes> hashes_of(const std::string &mod,
                                     const std::string &map,
                                     const std::string &map_id) {
  // A finished download may have replaced the files.
  const std::string key = std::format("{}|{}|{}", mod, map,
                                      workshop::queue::generation());
  std::scoped_lock lock(hashing.mutex);
  if (hashing.key == key)
    return hashing.result;
  if (hashing.running.empty()) {
    hashing.running = key;
    scheduler::once(
        [key, mod, map = map_id.empty() ? std::string{} : map] {
          file_hashes result{workshop::mod_content(mod).hash,
                             map.empty() ? std::string{}
                                         : workshop::usermap_content(map).hash};
          std::scoped_lock done(hashing.mutex);
          hashing.key = key;
          hashing.result = std::move(result);
          hashing.running.clear();
        },
        scheduler::pipeline::async);
  }
  return std::nullopt;
}

/* Host */

trapshack::ready_desk desk;
bool announced{};

const game::lobby::session::LobbySession *game_lobby() {
  const auto *session = game::lobby::client::LobbyClient_GetSession(
      game::lobby::LobbyType::GAME);
  return session && session->active !=
                        game::lobby::session::SessionActive::INACTIVE &&
                 game::com::Com_IsRunningUILevel()
             ? session
             : nullptr;
}

bool hosting() {
  return game_lobby() &&
         game::lobby::LobbyHost_IsHost(game::lobby::LobbyType::GAME);
}

std::vector<trapshack::ready_member> lobby_members() {
  std::vector<trapshack::ready_member> result;
  const uint64_t self = own_player();
  for (const auto &client : game_lobby()->client) {
    if (!client.xuid || client.xuid == self || !client.activeClient ||
        client.clientType != game::lobby::LobbyClientType::REMOTE)
      continue;
    const auto &tag = client.activeClient->fixedClientInfo.gamertag;
    result.push_back(
        {client.xuid, std::string(tag, strnlen(tag, sizeof(tag)))});
  }
  return result;
}

std::string map_title(const std::string &map) {
  const auto item = game::ugc::UGC_GetUsermapByInternalName(map);
  return item.has_value() ? std::string(item->get().title) : std::string{};
}

void update_host() {
  static bool was_hosting{};
  if (!hosting()) {
    // Starting a match keeps everybody, but not what they were ready for.
    if (std::exchange(was_hosting, false))
      announced = false;
    return;
  }
  was_hosting = true;

  desk.set_members(lobby_members(), now());
  if (desk.audience(now()).empty())
    return;
  const nat::lobby_content picked = nat::current_lobby_content();
  // Sent once the files are read, or the late hash would clear every Ready.
  const auto hashes = hashes_of(picked.mod, picked.map, picked.usermap_id);
  if (!hashes)
    return;
  if (desk.set_content({
          .version = SHORTVERSION,
          .mod = picked.mod,
          .mod_title =
              picked.mod.empty() ? "" : workshop::get_mod_resized_name(),
          .mod_hash = hashes->mod,
          .map = picked.map,
          .map_id = picked.usermap_id,
          .map_title = map_title(picked.map),
          .map_hash = hashes->map,
      }))
    announced = false;

  const trapshack::ready_sheet sheet = desk.sheet(now());
  const std::string message = trapshack::make_ready_sheet(sheet);
  for (const uint64_t id : desk.audience(now()))
    if (const auto address = steam_transport::address_of(id))
      network::send(*address, "readySheet", message);

  const bool complete = !sheet.rows.empty() &&
                        trapshack::list_unready(sheet.rows).empty();
  if (complete && !std::exchange(announced, true))
    toast::success("Ready check", "Everybody is ready. Start when you like.");
}

/* Guest */

struct guest_state {
  std::optional<game::net::netadr_t> host;
  std::optional<trapshack::ready_sheet> sheet;
  int64_t received{};
  // Known from the join until the host's first sheet arrives.
  std::optional<nat::lobby_content> followed;
  int64_t follow_until{};
  bool ready{};
  ready_state state{};
  uint32_t progress{};
};
guest_state guest;

bool sheet_is_fresh() {
  return guest.sheet && now() - guest.received <= SHEET_LIFETIME;
}

bool in_their_lobby() { return game_lobby() && !hosting(); }

ready_content wanted_content() {
  if (guest.sheet)
    return guest.sheet->content;
  if (guest.followed)
    return {.version = SHORTVERSION,
            .mod = guest.followed->mod,
            .map = guest.followed->map,
            .map_id = guest.followed->usermap_id};
  return {};
}

bool is_queued(const std::string &id) {
  return !id.empty() && workshop::queue::position(id) >= 0;
}

void examine_own_copy() {
  const ready_content wanted = wanted_content();
  const auto hashes = hashes_of(wanted.mod, wanted.map, wanted.map_id);
  if (!hashes) {
    guest.state = ready_state::checking;
    return;
  }
  guest.state = judge_copy(
      wanted, {
                  .version = SHORTVERSION,
                  .has_mod = wanted.mod.empty() || workshop::has_mod(wanted.mod),
                  .mod_hash = hashes->mod,
                  .has_map = wanted.map.empty() || workshop::has_map(wanted.map),
                  .map_hash = hashes->map,
                  .downloading =
                      is_queued(wanted.mod) || is_queued(wanted.map_id),
              });
  guest.progress = 0;
  const std::string current = workshop::queue::current_id();
  if (guest.state == ready_state::downloading &&
      (current == wanted.mod || current == wanted.map_id)) {
    const auto download = imgui_overlay::get_state();
    if (download.active && download.total_bytes)
      guest.progress = static_cast<uint32_t>(std::min<uint64_t>(
          100, download.downloaded_bytes * 100 / download.total_bytes));
  }
}

void answer() {
  if (!guest.host)
    return;
  examine_own_copy();
  network::send(*guest.host, "readyAnswer",
                trapshack::make_ready_answer({
                    .player = own_player(),
                    .round = guest.sheet ? guest.sheet->round : 0,
                    .state = guest.state,
                    .progress = guest.progress,
                    .ready = guest.ready && guest.state == ready_state::fine,
                    .version = SHORTVERSION,
                }));
}

void receive_sheet(const game::net::netadr_t &sender,
                   const std::string &text) {
  // Only from the host we joined or are trying to join.
  if (hosting() || !nat::is_joined_host(sender) ||
      !game::com::Com_IsRunningUILevel())
    return;
  if (in_their_lobby())
    guest.followed.reset();
  else if (!guest.followed)
    return; // We left.
  auto sheet = trapshack::parse_ready_sheet(text);
  if (!sheet)
    return;
  const bool changed = !guest.sheet || !guest.host ||
                       !network::are_addresses_equal(*guest.host, sender) ||
                       guest.sheet->round != sheet->round ||
                       guest.sheet->content != sheet->content;
  if (changed && std::exchange(guest.ready, false))
    toast::info("Ready check", "The host picked something else. Get ready "
                               "again when you want to play it.");
  guest.host = sender;
  guest.sheet = std::move(sheet);
  guest.received = now();
  answer();
}

void update_guest() {
  if (hosting() || !game::com::Com_IsRunningUILevel()) {
    guest = {};
    return;
  }
  // The host's sheets keep the answers going from here on.
  if (sheet_is_fresh())
    return;
  if (guest.sheet) {
    guest.sheet.reset();
    guest.ready = false;
  }
  if (!guest.followed)
    return;
  if (now() > guest.follow_until || !guest.host ||
      !nat::is_joined_host(*guest.host)) {
    guest = {};
    return;
  }
  answer();
}

// Building the lobby's buttons again drops the selected one, so only do it when
// a guest gets a different button, not when it just changes its label.
void refresh_buttons() {
  static std::pair<bool, bool> last;
  const view current = get();
  const std::pair shown{current.can_ready, current.can_fix};
  if (std::exchange(last, shown) != shown)
    nat::refresh_lobby_buttons();
}

void on_main_thread(const std::string &command,
                    void (*handler)(const game::net::netadr_t &,
                                    const std::string &)) {
  network::on(command, [handler](const game::net::netadr_t &sender,
                                 const network::data_view &data,
                                 game::LocalClientNum_t) {
    // Only friends and players in our lobby can reach us through Steam.
    if (!steam_transport::steam_id_of(sender))
      return;
    scheduler::once(
        [handler, sender,
         text = std::string(reinterpret_cast<const char *>(data.data()),
                            data.size())] { handler(sender, text); },
        scheduler::pipeline::main);
  });
}

void receive_answer(const game::net::netadr_t &sender,
                    const std::string &text) {
  const auto steam_id = steam_transport::steam_id_of(sender);
  const auto value = trapshack::parse_ready_answer(text);
  if (steam_id && value)
    desk.receive(*steam_id, *value, now());
}
} // namespace

void expect(const game::net::netadr_t &address) {
  const auto steam_id = steam_transport::steam_id_of(address);
  if (!steam_id)
    return;
  scheduler::once(
      [id = *steam_id] {
        desk.expect(id, friends::get_known_name(id), now());
      },
      scheduler::pipeline::main);
}

void follow(const game::net::netadr_t &host,
            const nat::lobby_content &content) {
  if (!steam_transport::steam_id_of(host))
    return;
  guest = {.host = host,
           .followed = content,
           .follow_until = now() + FOLLOW_LIFETIME};
}

view get() {
  view result;
  result.own_player = own_player();
  if (hosting()) {
    result.hosting = true;
    result.sheet = desk.sheet(now());
    result.active = result.sheet.round && !result.sheet.rows.empty();
    return result;
  }
  if (!sheet_is_fresh() || !in_their_lobby())
    return result;
  result.active = true;
  result.sheet = *guest.sheet;
  result.own = {.player = result.own_player,
                .state = guest.state,
                .progress = guest.progress,
                .ready = guest.ready && guest.state == ready_state::fine};
  // Ours is newer than what the host sent back.
  for (auto &row : result.sheet.rows)
    if (row.player == result.own_player) {
      result.own.name = row.name;
      row = result.own;
    }
  // Checking only takes a moment, so the button stays.
  result.can_ready = guest.state == ready_state::fine ||
                     guest.state == ready_state::checking;
  const ready_content &wanted = result.sheet.content;
  const bool needs_mod = guest.state == ready_state::missing_mod ||
                         guest.state == ready_state::other_mod;
  const bool needs_map = guest.state == ready_state::missing_map ||
                         guest.state == ready_state::other_map;
  const std::string &id = needs_mod ? wanted.mod : wanted.map_id;
  result.can_fix = (needs_mod || needs_map) && !id.empty() &&
                   utils::string::is_numeric(id);
  return result;
}

void toggle_ready() {
  if (!sheet_is_fresh() || guest.state != ready_state::fine)
    return;
  guest.ready = !guest.ready;
  answer();
}

void fix() {
  const view current = get();
  if (!current.can_fix)
    return;
  const ready_content &wanted = current.sheet.content;
  const bool mod = current.own.state == ready_state::missing_mod ||
                   current.own.state == ready_state::other_mod;
  const std::string &id = mod ? wanted.mod : wanted.map_id;
  const std::string &title = mod ? wanted.mod_title : wanted.map_title;
  if (workshop::queue::add(id, mod ? game::ZoneType::MOD
                                   : game::ZoneType::USERMAP,
                           title, 0, false))
    toast::info("Workshop", "Downloading " + (title.empty() ? id : title));
  answer();
  refresh_buttons();
}

struct component final : client_component {
  DEFINE_COMPONENT_NAME("ready_check");

  void post_unpack() override {
    on_main_thread("readySheet", receive_sheet);
    on_main_thread("readyAnswer", receive_answer);
    scheduler::loop(
        [] {
          update_host();
          update_guest();
        },
        scheduler::pipeline::main, INTERVAL);
    scheduler::loop(refresh_buttons, scheduler::pipeline::main, 500ms);
  }
};
} // namespace ready_check

REGISTER_COMPONENT(ready_check::component)
