#include "download_offer.hpp"

#include <algorithm>
#include <charconv>
#include <format>

namespace trapshack {
namespace {
constexpr uint64_t MB = 1ull << 20;
constexpr uint64_t GB = 1ull << 30;
constexpr uint64_t MAX_LIMIT_GB = 1000;
// Unpacking and the game itself need some room as well.
constexpr uint64_t RESERVE = 512 * MB;
// Nothing starts by itself when it would leave less than this.
constexpr uint64_t COMFORTABLE = 10 * GB;

struct total {
  uint64_t bytes{};
  bool complete{true};
};

total add_up(const std::vector<download_item> &items) {
  total result;
  for (const download_item &item : items) {
    if (item.size)
      result.bytes += *item.size;
    else
      result.complete = false;
  }
  return result;
}

std::string list_titles(const std::vector<download_item> &items) {
  std::string result;
  for (const download_item &item : items)
    result += (result.empty() ? "" : " and ") + item.title;
  return result;
}
} // namespace

download_choice parse_download_choice(const std::string_view setting) {
  using enum download_choice::kind;
  if (setting == "off")
    return {off};
  if (setting == "any")
    return {automatic};
  uint64_t number{};
  const char *end = setting.data() + setting.size();
  const auto [stopped, error] = std::from_chars(setting.data(), end, number);
  if (error != std::errc{} || stopped != end || !number ||
      number > MAX_LIMIT_GB)
    return {ask};
  return {automatic, number * GB};
}

download_verdict judge_download(const download_choice &choice,
                                const std::vector<download_item> &items,
                                const std::optional<uint64_t> free_space) {
  const total size = add_up(items);
  if (free_space && size.bytes && *free_space < size.bytes + RESERVE)
    return download_verdict::no_space;
  if (choice.mode != download_choice::kind::automatic || items.empty() ||
      !size.complete || !free_space ||
      (choice.limit && size.bytes > choice.limit) ||
      *free_space < size.bytes + COMFORTABLE)
    return download_verdict::ask;
  return download_verdict::start;
}

std::string describe_size(const uint64_t bytes) {
  if (bytes >= GB)
    return std::format("{:.1f} GB", static_cast<double>(bytes) / GB);
  return std::format("{} MB", std::max<uint64_t>(1, (bytes + MB / 2) / MB));
}

std::string describe_download(const std::vector<download_item> &items,
                              const std::optional<uint64_t> free_space) {
  const total size = add_up(items);
  std::string result = list_titles(items) + "\n\nDownload: ";
  if (size.complete)
    result += describe_size(size.bytes);
  else if (size.bytes)
    result += "more than " + describe_size(size.bytes);
  else
    result += "size unknown";
  if (free_space) {
    result += "\nFree space: " + describe_size(*free_space);
    if (size.complete && *free_space > size.bytes)
      result +=
          ", " + describe_size(*free_space - size.bytes) + " left afterwards";
  }
  return result;
}

std::string describe_no_space(const std::vector<download_item> &items,
                              const uint64_t free_space) {
  const uint64_t needed = add_up(items).bytes + RESERVE;
  return std::format(
      "{} needs {}, but only {} is free. Free up {} first. You can remove "
      "maps and mods in the Library of the launcher.",
      list_titles(items), describe_size(needed), describe_size(free_space),
      describe_size(needed > free_space ? needed - free_space : 0));
}
} // namespace trapshack
