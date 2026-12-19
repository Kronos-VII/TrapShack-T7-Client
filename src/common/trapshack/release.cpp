#include "release.hpp"

#include <array>
#include <charconv>

#include <rapidjson/document.h>

namespace trapshack {
namespace {
constexpr std::string_view DOWNLOADS =
    "https://github.com/Kronos-VII/TrapShack-T7-Client/releases/download/";
constexpr std::string_view DIGEST_PREFIX = "sha256:";

std::optional<std::array<uint32_t, 3>> parse_version(std::string_view text) {
  std::array<uint32_t, 3> result{};
  for (size_t i = 0; i < result.size(); ++i) {
    const auto [end, error] =
        std::from_chars(text.data(), text.data() + text.size(), result[i]);
    if (error != std::errc{})
      return {};
    text.remove_prefix(end - text.data());
    if (i + 1 < result.size()) {
      if (!text.starts_with('.'))
        return {};
      text.remove_prefix(1);
    }
  }
  return text.empty() ? std::optional(result) : std::nullopt;
}

std::string text_of(const rapidjson::Value &object, const char *name) {
  const auto member = object.FindMember(name);
  return member != object.MemberEnd() && member->value.IsString()
             ? std::string(member->value.GetString(),
                           member->value.GetStringLength())
             : std::string();
}

bool is_set(const rapidjson::Value &object, const char *name) {
  const auto member = object.FindMember(name);
  return member != object.MemberEnd() && member->value.IsBool() &&
         member->value.GetBool();
}

constexpr int MOST_LEFTOVERS = 20;

std::filesystem::path leftover(const std::filesystem::path &program,
                               const int number) {
  std::filesystem::path result = program;
  result += L".old" + std::to_wstring(number);
  return result;
}
} // namespace

std::optional<release> parse_release(const std::string_view json) {
  rapidjson::Document document;
  document.Parse(json.data(), json.size());
  if (document.HasParseError() || !document.IsObject() ||
      is_set(document, "draft") || is_set(document, "prerelease"))
    return {};

  release result;
  result.version = text_of(document, "tag_name");
  if (result.version.starts_with('v'))
    result.version.erase(0, 1);
  const auto assets = document.FindMember("assets");
  if (!parse_version(result.version) || assets == document.MemberEnd() ||
      !assets->value.IsArray())
    return {};

  for (const auto &asset : assets->value.GetArray()) {
    if (!asset.IsObject() || !text_of(asset, "name").ends_with(".exe"))
      continue;
    result.url = text_of(asset, "browser_download_url");
    std::string digest = text_of(asset, "digest");
    const auto size = asset.FindMember("size");
    if (!result.url.starts_with(DOWNLOADS) ||
        !digest.starts_with(DIGEST_PREFIX) || size == asset.MemberEnd() ||
        !size->value.IsUint64())
      return {};
    result.sha256 = digest.substr(DIGEST_PREFIX.size());
    result.size = size->value.GetUint64();
    if (result.sha256.size() != 64 ||
        result.sha256.find_first_not_of("0123456789abcdef") !=
            std::string::npos)
      return {};
    return result;
  }
  return {};
}

bool is_newer_version(const std::string_view version,
                      const std::string_view than) {
  const auto left = parse_version(version);
  const auto right = parse_version(than);
  return left && right && *left > *right;
}

bool replace_program(const std::filesystem::path &program,
                     const std::filesystem::path &fresh) {
  std::error_code error;
  if (!std::filesystem::is_regular_file(fresh, error))
    return false;

  // Another launcher may still run from an earlier leftover.
  for (int i = 0; i < MOST_LEFTOVERS; ++i) {
    const std::filesystem::path old = leftover(program, i);
    if (std::filesystem::exists(old, error))
      continue;
    std::filesystem::rename(program, old, error);
    if (error)
      return false;
    std::filesystem::rename(fresh, program, error);
    if (!error)
      return true;
    std::filesystem::rename(old, program, error);
    return false;
  }
  return false;
}

bool remove_replaced_programs(const std::filesystem::path &program) {
  bool all_gone = true;
  for (int i = 0; i < MOST_LEFTOVERS; ++i) {
    std::error_code error;
    std::filesystem::remove(leftover(program, i), error);
    all_gone = all_gone && !error;
  }
  return all_gone;
}
} // namespace trapshack
