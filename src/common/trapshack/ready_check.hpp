#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Whether everybody in the lobby can play what the host picked. The host sends
// its sheet to every guest, and each guest answers with its own state.
namespace trapshack {
enum class ready_state : uint8_t {
  checking,
  fine,
  // Never answered, so this friend's TrapShack is older than the ready check.
  silent,
  other_version,
  // Nothing to download, such as a map from a DLC this friend does not own.
  missing_dlc,
  missing_map,
  missing_mod,
  // Installed, but not the same files as the host has.
  other_map,
  other_mod,
  downloading,
  last = downloading,
};

struct ready_content {
  std::string version;
  // Workshop id or folder name, empty without a mod.
  std::string mod;
  std::string mod_title;
  std::string mod_hash;
  // The game's own map name, such as zm_zod.
  std::string map;
  // Workshop id, empty for the maps that come with the game.
  std::string map_id;
  std::string map_title;
  std::string map_hash;

  bool operator==(const ready_content &) const = default;
};

// What this PC has of the content the host picked.
struct ready_copy {
  std::string version;
  bool has_mod{};
  std::string mod_hash;
  bool has_map{};
  std::string map_hash;
  bool downloading{};
};

ready_state judge_copy(const ready_content &wanted, const ready_copy &own);

struct ready_answer {
  // This guest's id in the game's lobby, which is not their Steam id.
  uint64_t player{};
  uint32_t round{};
  ready_state state{};
  // Of a download, 0 to 100.
  uint32_t progress{};
  bool ready{};
  std::string version;
};

struct ready_row {
  // The id in the game's lobby.
  uint64_t player{};
  std::string name;
  ready_state state{};
  uint32_t progress{};
  bool ready{};
  // Invited and getting the content, but not in the lobby yet.
  bool arriving{};

  bool operator==(const ready_row &) const = default;
};

struct ready_sheet {
  // Goes up when the host picks something else, which clears every Ready.
  uint32_t round{};
  ready_content content;
  // Everybody but the host.
  std::vector<ready_row> rows;
};

std::string make_ready_answer(const ready_answer &value);
std::string make_ready_sheet(const ready_sheet &value);
// These come from other PCs, so whatever does not look right is refused.
std::optional<ready_answer> parse_ready_answer(std::string_view text);
std::optional<ready_sheet> parse_ready_sheet(std::string_view text);

// What to show next to the name, such as "Map missing".
std::string describe_ready(const ready_row &row);
// The names of everybody who is not ready, such as "Ann, Bo and 2 more".
// Empty when the match can start.
std::string list_unready(const std::vector<ready_row> &rows);

struct ready_member {
  uint64_t player{};
  std::string name;
};

// The host's side. Knows the Steam friends it let in, who are in the game's
// lobby under another id. Times are in milliseconds and only have to go up.
class ready_desk {
public:
  // Returns true when this is something else than before.
  bool set_content(const ready_content &content);
  // A friend we let in, who may still have to download something first.
  void expect(uint64_t steam_id, const std::string &name, int64_t now);
  void receive(uint64_t steam_id, const ready_answer &answer, int64_t now);
  // Who is in the lobby right now, without the host.
  void set_members(const std::vector<ready_member> &members, int64_t now);
  ready_sheet sheet(int64_t now) const;
  // The Steam friends the sheet has to be sent to.
  std::vector<uint64_t> audience(int64_t now) const;
  void clear();

private:
  struct guest {
    std::string name;
    int64_t expected{};
    std::optional<ready_answer> answer;
    int64_t answered{};
  };
  struct seat {
    std::string name;
    int64_t since{};
  };
  void judge(const guest &value, ready_row &row, int64_t now) const;

  uint32_t round_{};
  ready_content content_;
  std::map<uint64_t, guest> guests_;
  std::map<uint64_t, seat> seats_;
};
} // namespace trapshack
