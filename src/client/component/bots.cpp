#include <std_include.hpp>

#include <game/utils.hpp>

#include <component/command.hpp>
#include <component/getinfo.hpp>
#include <component/scheduler.hpp>
#include <loader/component_loader.hpp>

#include <utils/hook.hpp>
#include <utils/io.hpp>
#include <utils/nt.hpp>
#include <utils/string.hpp>

#include <str.hpp>

namespace bots {
namespace {
constexpr const char BOT_CONNECT_PACKET_INFOSTRING_FMT[] =
    "connect "
    "\"\\invited\\1\\cg_predictItems\\1"
    "\\cl_anonymous\\0\\color\\4\\head\\default"
    "\\model\\multi\\snaps\\20\\rate\\5000\\name\\%s"
    "\\clanAbbrev\\%s\\xuid\\%s\\xnaddr\\%s\\natType\\2\\protocol"
    "\\%d\\netfieldchk\\%d\\sessionmode\\%s\\qport\\%d\"";
constexpr char DEFAULT_BOT_CLAN_ABBREV[] = "3arc";

struct BotName {
  game::playerName_t name;
  game::clanAbbrev_t clan_abbrev;
};

std::vector<BotName> load_bots_names() {
  constexpr const BotName DEFAULT_BOT_NAMES[] = {
      {.name = "Ember", .clan_abbrev = "TTU"},
      {.name = "Smokey", .clan_abbrev = "TTU"},
      {.name = "Cinder", .clan_abbrev = "TTU"},
      {.name = "Ashtray", .clan_abbrev = "TTU"},
      {.name = "Redleaf", .clan_abbrev = "TTU"},
      {.name = "Haze", .clan_abbrev = "TTU"},
      {.name = "Blaze", .clan_abbrev = "TTU"},
      {.name = "Kindle", .clan_abbrev = "TTU"},

      {.name = "Trapdoor", .clan_abbrev = "TS"},
      {.name = "Shackle", .clan_abbrev = "TS"},
      {.name = "Padlock", .clan_abbrev = "TS"},
      {.name = "Bricks", .clan_abbrev = "TS"},
      {.name = "Backdoor", .clan_abbrev = "TS"},
      {.name = "Nightcap", .clan_abbrev = "TS"},
      {.name = "Crowbar", .clan_abbrev = "TS"},
      {.name = "Rusty", .clan_abbrev = "TS"},

      {.name = "Richtofen", .clan_abbrev = "ZMB"},
      {.name = "Dempsey", .clan_abbrev = "ZMB"},
      {.name = "Samantha", .clan_abbrev = "ZMB"},
      {.name = "Takeo", .clan_abbrev = "ZMB"},
      {.name = "Nikolai", .clan_abbrev = "ZMB"},
      {.name = "Crawler", .clan_abbrev = "ZMB"},
      {.name = "Shadowman", .clan_abbrev = "ZMB"},

      {.name = "Bolts", .clan_abbrev = "BOT"},
      {.name = "Gizmo", .clan_abbrev = "BOT"},
      {.name = "Tinman", .clan_abbrev = "BOT"},
      {.name = "Sprocket", .clan_abbrev = "BOT"},
      {.name = "Static", .clan_abbrev = "BOT"},
      {.name = "Reboot", .clan_abbrev = "BOT"},
      {.name = "Lagspike", .clan_abbrev = "BOT"},
      {.name = "Overclock", .clan_abbrev = "BOT"},
  };

  std::string buffer;
  std::vector<BotName> bot_names;
  if (utils::io::read_file(
          utils::nt::library{}.get_folder() / "trapshack/bots.txt", &buffer) &&
      !buffer.empty()) {
    std::vector<std::string> data = utils::string::split(buffer, '\n');
    for (std::string &entry : data) {
      utils::string::replace(entry, "\r", "");
      utils::string::trim(entry);

      if (!entry.empty()) {
        std::string clan_abbrev;
        // Check if there is a clan tag
        const size_t pos = entry.find(',');
        if (pos != std::string::npos) {
          // Only start copying over from non-null characters (otherwise it can
          // be
          // "<=")
          if ((pos + 1) < entry.size()) {
            clan_abbrev = entry.substr(pos + 1);
            utils::string::trim(clan_abbrev);
          }

          entry = entry.substr(0, pos);
        }

        BotName name;
        strscpy(name.name, entry);
        strscpy(name.clan_abbrev, clan_abbrev);

        bot_names.emplace_back(name);
      }
    }
  }

  return bot_names.empty() ? std::vector(std::begin(DEFAULT_BOT_NAMES),
                                         std::end(DEFAULT_BOT_NAMES))
                           : bot_names;
}

const std::vector<BotName> &get_bot_names() {
  static const std::vector<BotName> bot_names = [] {
    std::vector<BotName> names = load_bots_names();

    std::random_device rd;
    std::mt19937 gen(rd());
    std::ranges::shuffle(names, gen);
    return names;
  }();

  return bot_names;
}

const char *get_bot_name() {
  static std::atomic<size_t> current = 0;
  const std::vector<BotName> &names = get_bot_names();

  current.store((current.load(std::memory_order_acquire) + 1) % names.size(),
                std::memory_order_release);
  const char *result = names.at(current).name;
  game::trace(
      "[Bot][get_bot_name] returning result \"{}\" for current bot index {}",
      result, current.load(std::memory_order_acquire));
  return result;
}
const char *find_clan_name(const std::string &needle) {
  for (const BotName &entry : get_bot_names()) {
    if (entry.name == needle) {
      return entry.clan_abbrev;
    }
  }

  return DEFAULT_BOT_CLAN_ABBREV;
}

int format_bot_string(char *buffer, [[maybe_unused]] const char *format,
                      const char *name, const char *xuid, const char *xnaddr,
                      int protocol, int net_field_chk, const char *session_mode,
                      int qport) {

  game::trace("[Bot][format_bot_string] Called with name: \"{}\", xuid: "
              "\"{}\", xnaddr: \"{}\", protocol: {}, net_field_chk: {}, "
              "session_mode: \"{}\", qport: {}",
              name, xuid, xnaddr, protocol, net_field_chk, session_mode, qport);
  return sprintf_s(buffer, 0x400, BOT_CONNECT_PACKET_INFOSTRING_FMT, name,
                   find_clan_name(name), xuid, xnaddr, protocol, net_field_chk,
                   session_mode, qport);
}
} // namespace

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("bots");

  void post_unpack() override {
    utils::hook::jump(0x141653B90_g, get_bot_name);
    utils::hook::call(0x1421EC547_g, format_bot_string);

    utils::hook::jump(0x1416542A0_g,
                      get_bot_name); // SV_ZombieNameRandom

    command::add("spawnBot", [](const command::params &params) {
      game::trace("[Bot][spawnBot] called with argc: {}, getinfo::is_host: {}",
                  params.size(), getinfo::is_host() ? "true" : "false");
      if (getinfo::is_host()) {
        game::ClientNum_t count = game::ClientNum_t::CLIENT_INDEX_1;
        if (params.size() > 1) {
          if (params[1] == "all"s) {
            count = game::get_com_maxclients();
          } else {
            count = static_cast<game::ClientNum_t>(atoi(params[1]));
          }
        }

        count =
            std::min<game::ClientNum_t>(count, game::available_client_count());
        game::trace("[Bot] spawnBot command parsed argument count: {}. "
                    "available_client_count: {}",
                    game::serialize(count),
                    game::serialize(game::available_client_count()));

        if (count > game::lobby::MIN_PLAYERS &&
            count < game::lobby::MAX_PLAYERS) {
          scheduler::once(
              [count] {
                for (game::ClientNum_t i =
                         game::ClientNum_t::CLIENT_INDEX_FIRST;
                     i < count && game::sv::SV_AddTestClient(); ++i) {
                  game::trace("[Bot][spawnBot] Successfully spawned bot {}/{}.",
                              +i + 1, static_cast<size_t>(count));
                }
              },
              scheduler::pipeline::server);
        }
      }
    });
  }
};
} // namespace bots

REGISTER_COMPONENT(bots::component)
