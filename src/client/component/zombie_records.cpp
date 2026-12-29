#include <std_include.hpp>

#include <loader/component_loader.hpp>

#include "game/impl/ugc/ugc.hpp"
#include "game/utils.hpp"

#include "name.hpp"
#include "scheduler.hpp"
#include "toast.hpp"
#include "zombie_match.hpp"

#include <trapshack/settings_file.hpp>
#include <trapshack/zombie_records.hpp>

// Keeps the best round on each Zombies map and the latest matches, for the
// launcher to show.
namespace zombie_records {
namespace {
const std::filesystem::path FILE_PATH{"trapshack_players/zombies_records.json"};
// Leaving in the first round is not worth remembering.
constexpr uint32_t FIRST_KEPT_ROUND = 2;
constexpr auto SAVE_INTERVAL = 60s;
constexpr int MAX_READ_TRIES = 5;

using steady = std::chrono::steady_clock;

// Only the main thread uses these.
std::optional<trapshack::record_book> book;
int read_tries{};

struct running_match {
  trapshack::zombie_match match;
  steady::time_point begun;
  steady::time_point saved;
  uint32_t best_before{};
  bool announced{};
};
std::optional<running_match> running;

bool open_book() {
  if (book)
    return true;
  std::error_code error;
  if (!std::filesystem::exists(FILE_PATH, error) && !error) {
    book.emplace();
    return true;
  }
  if (const auto text = trapshack::load_setting(FILE_PATH, "records"))
    book = trapshack::record_book::parse(*text);
  if (book)
    return true;
  // Another program may have it open for a moment.
  if (++read_tries < MAX_READ_TRIES)
    return false;
  // Never overwrite records we can't read.
  std::filesystem::path aside = FILE_PATH;
  aside += ".old";
  std::filesystem::rename(FILE_PATH, aside, error);
  if (error) {
    read_tries = 0;
    return false;
  }
  book.emplace();
  return true;
}

// The game's menus count one more than the round on the screen, for hosts and
// guests alike.
game::ui::UIModelIndex round_model() {
  const auto menus =
      game::ui::UI_Model_GetModelForController(game::CONTROLLER_INDEX_0);
  return menus ? game::ui::UI_Model_GetModelFromPath(menus,
                                                     "GameScore.roundsPlayed")
               : game::ui::UIModelIndex{};
}

int read_round() {
  const auto model = round_model();
  return model ? game::ui::UI_Model_GetInt(model) - 1 : 0;
}

// The last round would still be there while the next match loads.
void clear_round() {
  const auto model = round_model();
  if (model && game::ui::UI_Model_GetInt(model))
    game::ui::UI_Model_SetInt(model, 0);
}

bool playing_zombies() {
  return game::com::Com_IsInGame() && !game::com::Com_IsRunningUILevel() &&
         game::com::Com_SessionMode_IsMode(game::eModes::ZOMBIES);
}

void add_players(std::vector<std::string> &players) {
  const std::string_view own = name::get_player_name();
  for (int i = 0; i < 18; ++i) {
    char buffer[64]{};
    if (!game::cl::CL_GetClientName(game::LOCAL_CLIENT_0, i, buffer,
                                    sizeof(buffer), false))
      continue;
    const std::string_view player = buffer;
    if (!player.empty() && player != own &&
        !std::ranges::contains(players, player))
      players.emplace_back(player);
  }
}

void save() {
  if (!running || running->match.round < FIRST_KEPT_ROUND || !open_book())
    return;
  running->saved = steady::now();
  book->note(running->match);
  scheduler::once(
      [text = book->write()] {
        trapshack::store_setting(FILE_PATH, "records", text);
      },
      scheduler::pipeline::async);
}

void finish() {
  if (!running)
    return;
  save();
  running.reset();
}

void begin(const std::string &map) {
  running.emplace();
  running->begun = running->saved = steady::now();
  running->match.started =
      std::chrono::duration_cast<std::chrono::seconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count();
  running->match.map = map;
  if (const auto item = game::ugc::UGC_GetUsermapByInternalName(map);
      item.has_value())
    running->match.title = item->get().title;
  if (open_book())
    running->best_before = book->best_round(map);
}

void update() {
  if (!playing_zombies()) {
    finish();
    clear_round();
    return;
  }
  const int round = read_round();
  const std::string map(game::get_dvar_string("mapname").value_or(""));
  if (round <= 0 || map.empty())
    return;
  const auto reached = static_cast<uint32_t>(round);
  // A restart keeps the map loaded but begins at the first round again.
  if (running && (running->match.map != map || reached < running->match.round))
    finish();
  if (!running)
    begin(map);

  trapshack::zombie_match &match = running->match;
  const bool advanced = std::exchange(match.round, reached) != reached;
  match.seconds = std::chrono::duration_cast<std::chrono::seconds>(
                      steady::now() - running->begun)
                      .count();
  match.cheats |= game::cheats() || zombie_match::own_rules();
  add_players(match.players);
  if (advanced || steady::now() - running->saved >= SAVE_INTERVAL)
    save();
  if (running->best_before && reached > running->best_before && !match.cheats &&
      !std::exchange(running->announced, true))
    toast::success("New record",
                   std::format("Round {} is your best on this map. It was {}.",
                               reached, running->best_before));
}
} // namespace

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("zombie_records");

  void post_unpack() override {
    scheduler::loop(update, scheduler::pipeline::main, 1s);
  }
};
} // namespace zombie_records

REGISTER_COMPONENT(zombie_records::component)
