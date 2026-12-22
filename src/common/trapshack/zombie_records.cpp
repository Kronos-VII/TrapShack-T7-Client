#include "zombie_records.hpp"

#include <algorithm>

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

namespace trapshack {
namespace {
constexpr int VERSION = 1;
constexpr size_t MAX_RECENT = 50;

using json_writer = rapidjson::Writer<rapidjson::StringBuffer>;

void write_text(json_writer &writer, const std::string &text) {
  writer.String(text.data(), static_cast<rapidjson::SizeType>(text.size()));
}

void write_matches(json_writer &writer, const char *name,
                   const std::vector<zombie_match> &matches) {
  writer.Key(name);
  writer.StartArray();
  for (const zombie_match &match : matches) {
    writer.StartObject();
    writer.Key("started");
    writer.Int64(match.started);
    writer.Key("seconds");
    writer.Int64(match.seconds);
    writer.Key("map");
    write_text(writer, match.map);
    writer.Key("title");
    write_text(writer, match.title);
    writer.Key("round");
    writer.Uint(match.round);
    writer.Key("players");
    writer.StartArray();
    for (const std::string &player : match.players)
      write_text(writer, player);
    writer.EndArray();
    writer.Key("cheats");
    writer.Bool(match.cheats);
    writer.EndObject();
  }
  writer.EndArray();
}

int64_t number_in(const rapidjson::Value &object, const char *name) {
  const auto entry = object.FindMember(name);
  return entry != object.MemberEnd() && entry->value.IsInt64()
             ? std::max<int64_t>(0, entry->value.GetInt64())
             : 0;
}

std::string text_of(const rapidjson::Value &value) {
  return value.IsString()
             ? std::string{value.GetString(), value.GetStringLength()}
             : std::string{};
}

std::string text_in(const rapidjson::Value &object, const char *name) {
  const auto entry = object.FindMember(name);
  return entry != object.MemberEnd() ? text_of(entry->value) : std::string{};
}

std::vector<zombie_match> read_matches(const rapidjson::Value &object,
                                       const char *name) {
  std::vector<zombie_match> result;
  const auto list = object.FindMember(name);
  if (list == object.MemberEnd() || !list->value.IsArray())
    return result;
  for (const auto &entry : list->value.GetArray()) {
    if (!entry.IsObject())
      continue;
    zombie_match match{
        .started = number_in(entry, "started"),
        .seconds = number_in(entry, "seconds"),
        .map = text_in(entry, "map"),
        .title = text_in(entry, "title"),
        .round = static_cast<uint32_t>(
            std::min<int64_t>(number_in(entry, "round"), UINT32_MAX)),
    };
    const auto players = entry.FindMember("players");
    if (players != entry.MemberEnd() && players->value.IsArray())
      for (const auto &player : players->value.GetArray())
        if (std::string text = text_of(player); !text.empty())
          match.players.push_back(std::move(text));
    const auto cheats = entry.FindMember("cheats");
    match.cheats =
        cheats != entry.MemberEnd() && cheats->value.IsBool() &&
        cheats->value.GetBool();
    if (!match.map.empty() && match.round)
      result.push_back(std::move(match));
  }
  return result;
}
} // namespace

std::optional<record_book> record_book::parse(const std::string_view text) {
  rapidjson::Document document;
  if (document.Parse(text.data(), text.size()).HasParseError() ||
      !document.IsObject() || number_in(document, "version") != VERSION)
    return std::nullopt;
  record_book result;
  result.best_ = read_matches(document, "best");
  result.recent_ = read_matches(document, "recent");
  result.matches_ = static_cast<uint64_t>(number_in(document, "matches"));
  result.seconds_ = number_in(document, "seconds");
  return result;
}

std::string record_book::write() const {
  rapidjson::StringBuffer text;
  json_writer writer(text);
  writer.StartObject();
  writer.Key("version");
  writer.Int(VERSION);
  writer.Key("matches");
  writer.Uint64(matches_);
  writer.Key("seconds");
  writer.Int64(seconds_);
  write_matches(writer, "best", best_);
  write_matches(writer, "recent", recent_);
  writer.EndObject();
  return {text.GetString(), text.GetSize()};
}

void record_book::note(zombie_match match) {
  if (match.map.empty() || !match.round)
    return;
  if (!recent_.empty() && recent_.front().started == match.started &&
      recent_.front().map == match.map) {
    seconds_ += match.seconds - recent_.front().seconds;
    recent_.front() = match;
  } else {
    ++matches_;
    seconds_ += match.seconds;
    recent_.insert(recent_.begin(), match);
    if (recent_.size() > MAX_RECENT)
      recent_.pop_back();
  }

  // What was reached before cheats were turned on stays.
  if (match.cheats)
    return;
  const auto known = std::ranges::find(best_, match.map, &zombie_match::map);
  if (known == best_.end())
    best_.push_back(std::move(match));
  else if (match.round > known->round || match.started == known->started)
    *known = std::move(match);
  else
    return;
  std::ranges::stable_sort(best_, std::ranges::greater{},
                           &zombie_match::round);
}

uint32_t record_book::best_round(const std::string_view map) const {
  const auto known = std::ranges::find(best_, map, &zombie_match::map);
  return known == best_.end() ? 0 : known->round;
}
} // namespace trapshack
