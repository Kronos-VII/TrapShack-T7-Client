#include "ready_check.hpp"

#include <algorithm>
#include <charconv>
#include <format>
#include <iterator>
#include <limits>

namespace trapshack {
namespace {
constexpr std::string_view FORMAT = "1";
constexpr char FIELD = '|';
constexpr char ROW = ';';

constexpr size_t MAX_NAME = 24;
constexpr size_t MAX_TITLE = 48;
constexpr size_t MAX_ID = 64;
constexpr size_t MAX_SHORT = 32;
// The largest lobby has 18 players and the host is not on the list. With this
// a full sheet still fits in one packet.
constexpr size_t MAX_ROWS = 17;

// Guests answer every two seconds.
constexpr int64_t ANSWER_LIFETIME = 10'000;
constexpr int64_t SILENT_AFTER = 10'000;
// How long after we last heard from a friend we forget about them.
constexpr int64_t EXPECT_LIFETIME = 5 * 60 * 1000;
constexpr int64_t KEEP_LIFETIME = 24 * 60 * 60 * 1000;

// Without what separates the fields or colours text in the game's menus.
std::string clean(const std::string_view text, const size_t limit) {
  std::string result;
  for (const char c : text) {
    const auto byte = static_cast<unsigned char>(c);
    if (byte >= 0x20 && byte != 0x7F && c != FIELD && c != ROW && c != '^')
      result += c;
  }
  if (result.size() > limit) {
    size_t end = limit;
    // Not in the middle of a letter that takes several bytes.
    while (end > 0 && (static_cast<unsigned char>(result[end]) & 0xC0) == 0x80)
      --end;
    result.resize(end);
  }
  return result;
}

bool is_clean(const std::string_view text, const size_t limit) {
  return text.size() <= limit && clean(text, limit) == text;
}

bool is_plain(const std::string_view text, const size_t limit) {
  return text.size() <= limit && std::ranges::all_of(text, [](const char c) {
           return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
         });
}

bool is_map_name(const std::string_view text) {
  return is_plain(text, MAX_ID) && text.find('.') == std::string_view::npos;
}

bool is_number(const std::string_view text) {
  return text.size() <= 20 && std::ranges::all_of(text, [](const char c) {
           return c >= '0' && c <= '9';
         });
}

std::vector<std::string_view> split(std::string_view text, const char by) {
  std::vector<std::string_view> parts;
  for (;;) {
    const size_t end = text.find(by);
    parts.push_back(text.substr(0, end));
    if (end == std::string_view::npos)
      return parts;
    text.remove_prefix(end + 1);
  }
}

template <typename T>
bool read(const std::string_view text, T &value,
          const uint64_t limit = UINT64_MAX) {
  uint64_t number{};
  const char *end = text.data() + text.size();
  const auto [stopped, error] = std::from_chars(text.data(), end, number);
  if (text.empty() || error != std::errc{} || stopped != end ||
      number > limit || number > std::numeric_limits<T>::max())
    return false;
  value = static_cast<T>(number);
  return true;
}

bool read(const std::string_view text, bool &value) {
  value = text == "1";
  return value || text == "0";
}

bool read(const std::string_view text, ready_state &value) {
  uint8_t number{};
  if (!read(text, number, static_cast<uint64_t>(ready_state::last)))
    return false;
  value = static_cast<ready_state>(number);
  return true;
}
} // namespace

ready_state judge_copy(const ready_content &wanted, const ready_copy &own) {
  const auto differs = [](const std::string &a, const std::string &b) {
    return !a.empty() && !b.empty() && a != b;
  };
  if (wanted.version != own.version)
    return ready_state::other_version;
  if (!wanted.mod.empty()) {
    if (!own.has_mod)
      return own.downloading ? ready_state::downloading
                             : ready_state::missing_mod;
    if (differs(wanted.mod_hash, own.mod_hash))
      return own.downloading ? ready_state::downloading
                             : ready_state::other_mod;
  }
  if (!own.has_map) {
    if (wanted.map_id.empty())
      return ready_state::missing_dlc;
    return own.downloading ? ready_state::downloading
                           : ready_state::missing_map;
  }
  if (differs(wanted.map_hash, own.map_hash))
    return own.downloading ? ready_state::downloading : ready_state::other_map;
  return ready_state::fine;
}

std::string make_ready_answer(const ready_answer &value) {
  return std::format("{}|{}|{}|{}|{}|{}|{}", FORMAT, value.player,
                     value.round, static_cast<int>(value.state),
                     std::min(value.progress, 100u), value.ready ? 1 : 0,
                     clean(value.version, MAX_SHORT));
}

std::optional<ready_answer> parse_ready_answer(const std::string_view text) {
  const auto parts = split(text, FIELD);
  ready_answer result;
  if (parts.size() != 7 || parts[0] != FORMAT ||
      !read(parts[1], result.player) || !result.player ||
      !read(parts[2], result.round) || !read(parts[3], result.state) ||
      !read(parts[4], result.progress, 100) || !read(parts[5], result.ready) ||
      !is_plain(parts[6], MAX_SHORT))
    return std::nullopt;
  result.version = parts[6];
  return result;
}

std::string make_ready_sheet(const ready_sheet &value) {
  const ready_content &content = value.content;
  std::string result = std::format(
      "{}|{}|{}|{}|{}|{}|{}|{}|{}|{}", FORMAT, value.round,
      clean(content.version, MAX_SHORT), clean(content.mod, MAX_ID),
      clean(content.mod_title, MAX_TITLE), clean(content.mod_hash, MAX_SHORT),
      clean(content.map, MAX_ID), clean(content.map_id, MAX_SHORT),
      clean(content.map_title, MAX_TITLE), clean(content.map_hash, MAX_SHORT));
  for (size_t i = 0; i < std::min(value.rows.size(), MAX_ROWS); ++i) {
    const ready_row &row = value.rows[i];
    std::format_to(std::back_inserter(result), ";{}|{}|{}|{}|{}|{}", row.player,
                   clean(row.name, MAX_NAME), static_cast<int>(row.state),
                   std::min(row.progress, 100u), row.ready ? 1 : 0,
                   row.arriving ? 1 : 0);
  }
  return result;
}

std::optional<ready_sheet> parse_ready_sheet(const std::string_view text) {
  const auto lines = split(text, ROW);
  const auto parts = split(lines[0], FIELD);
  ready_sheet result;
  if (lines.size() > MAX_ROWS + 1 || parts.size() != 10 ||
      parts[0] != FORMAT || !read(parts[1], result.round) ||
      !is_plain(parts[2], MAX_SHORT) || !is_clean(parts[3], MAX_ID) ||
      !is_clean(parts[4], MAX_TITLE) || !is_plain(parts[5], MAX_SHORT) ||
      !is_map_name(parts[6]) || !is_number(parts[7]) ||
      !is_clean(parts[8], MAX_TITLE) || !is_plain(parts[9], MAX_SHORT))
    return std::nullopt;
  result.content = {
      .version = std::string(parts[2]),
      .mod = std::string(parts[3]),
      .mod_title = std::string(parts[4]),
      .mod_hash = std::string(parts[5]),
      .map = std::string(parts[6]),
      .map_id = std::string(parts[7]),
      .map_title = std::string(parts[8]),
      .map_hash = std::string(parts[9]),
  };
  for (size_t i = 1; i < lines.size(); ++i) {
    const auto cells = split(lines[i], FIELD);
    ready_row row;
    if (cells.size() != 6 || !read(cells[0], row.player) || !row.player ||
        !is_clean(cells[1], MAX_NAME) || !read(cells[2], row.state) ||
        !read(cells[3], row.progress, 100) || !read(cells[4], row.ready) ||
        !read(cells[5], row.arriving))
      return std::nullopt;
    row.name = cells[1];
    result.rows.push_back(std::move(row));
  }
  return result;
}

std::string describe_ready(const ready_row &row) {
  switch (row.state) {
  case ready_state::checking:
    return "Checking...";
  case ready_state::fine:
    return row.arriving ? "Joining..." : row.ready ? "Ready" : "Not ready";
  case ready_state::silent:
    return "Older TrapShack";
  case ready_state::other_version:
    return "Other TrapShack version";
  case ready_state::missing_dlc:
    return "Doesn't have this map";
  case ready_state::missing_map:
    return "Map missing";
  case ready_state::missing_mod:
    return "Mod missing";
  case ready_state::other_map:
    return "Different map files";
  case ready_state::other_mod:
    return "Different mod files";
  case ready_state::downloading:
    return std::format("Downloading {}%", row.progress);
  }
  return {};
}

std::string list_unready(const std::vector<ready_row> &rows) {
  constexpr size_t NAMED = 2;
  std::vector<std::string> names;
  for (const ready_row &row : rows)
    if (!row.ready)
      names.push_back(row.name.empty() ? "a friend" : row.name);
  if (names.empty())
    return {};
  if (names.size() == 1)
    return names[0];
  if (names.size() == NAMED)
    return names[0] + " and " + names[1];
  return std::format("{}, {} and {} more", names[0], names[1],
                     names.size() - NAMED);
}

bool ready_desk::set_content(const ready_content &content) {
  if (round_ && content == content_)
    return false;
  content_ = content;
  ++round_;
  return true;
}

void ready_desk::expect(const uint64_t steam_id, const std::string &name,
                        const int64_t now) {
  guest &value = guests_[steam_id];
  value.name = clean(name, MAX_NAME);
  value.expected = now;
}

void ready_desk::receive(const uint64_t steam_id, const ready_answer &answer,
                         const int64_t now) {
  const auto found = guests_.find(steam_id);
  if (found == guests_.end())
    return;
  found->second.answer = answer;
  found->second.answered = now;
}

void ready_desk::set_members(const std::vector<ready_member> &members,
                             const int64_t now) {
  std::erase_if(seats_, [&](const auto &item) {
    if (std::ranges::contains(members, item.first, &ready_member::player))
      return false;
    // Left, so do not show them as somebody on their way.
    for (auto &[id, value] : guests_)
      if (value.answer && value.answer->player == item.first)
        value.answer.reset();
    return true;
  });
  for (const ready_member &member : members)
    seats_.try_emplace(member.player, seat{{}, now}).first->second.name =
        clean(member.name, MAX_NAME);
  std::erase_if(guests_, [now](const auto &item) {
    return now - std::max(item.second.expected, item.second.answered) >
           KEEP_LIFETIME;
  });
}

void ready_desk::judge(const guest &value, ready_row &row,
                       const int64_t now) const {
  const ready_answer &answer = *value.answer;
  if (answer.version != content_.version) {
    row.state = ready_state::other_version;
  } else if (row.arriving ||
             (answer.round == round_ &&
              now - value.answered <= ANSWER_LIFETIME)) {
    row.state = answer.state;
    if (answer.state == ready_state::downloading)
      row.progress = answer.progress;
    row.ready =
        !row.arriving && answer.ready && answer.state == ready_state::fine;
  }
}

ready_sheet ready_desk::sheet(const int64_t now) const {
  ready_sheet result{.round = round_, .content = content_, .rows = {}};
  for (const auto &[player, place] : seats_) {
    ready_row row{.player = player, .name = place.name};
    const auto found = std::ranges::find_if(guests_, [&](const auto &item) {
      return item.second.answer && item.second.answer->player == player;
    });
    if (found != guests_.end())
      judge(found->second, row, now);
    else if (now - place.since > SILENT_AFTER)
      row.state = ready_state::silent;
    result.rows.push_back(std::move(row));
  }
  for (const auto &[id, value] : guests_) {
    if (!value.answer || now - value.answered > ANSWER_LIFETIME ||
        seats_.contains(value.answer->player))
      continue;
    ready_row row{.player = value.answer->player,
                  .name = value.name,
                  .arriving = true};
    judge(value, row, now);
    result.rows.push_back(std::move(row));
  }
  return result;
}

std::vector<uint64_t> ready_desk::audience(const int64_t now) const {
  // Nobody answers during a match, so afterwards ask everybody we let in until
  // each player in the lobby is accounted for.
  const bool somebody_missing =
      std::ranges::any_of(seats_, [&](const auto &item) {
        return std::ranges::none_of(guests_, [&](const auto &other) {
          const guest &value = other.second;
          return value.answer && value.answer->player == item.first &&
                 now - value.answered <= ANSWER_LIFETIME;
        });
      });
  std::vector<uint64_t> result;
  for (const auto &[id, value] : guests_)
    if (somebody_missing ||
        now - std::max(value.expected, value.answered) <= EXPECT_LIFETIME)
      result.push_back(id);
  return result;
}

void ready_desk::clear() {
  guests_.clear();
  seats_.clear();
  content_ = {};
}
} // namespace trapshack
