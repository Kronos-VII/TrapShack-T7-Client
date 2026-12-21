#include "settings_file.hpp"

#include <fstream>
#include <iterator>

#include <rapidjson/document.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <windows.h>

namespace trapshack {
namespace {
enum class read_result { ok, missing, busy, damaged };

read_result read_settings(const std::filesystem::path &file,
                          rapidjson::Document &settings) {
  settings.SetObject();
  std::ifstream stream(file, std::ios::binary);
  if (!stream) {
    std::error_code error;
    return std::filesystem::exists(file, error) || error ? read_result::busy
                                                         : read_result::missing;
  }
  std::string text{std::istreambuf_iterator<char>(stream), {}};
  if (stream.bad())
    return read_result::busy;
  if (text.starts_with("\xEF\xBB\xBF"))
    text.erase(0, 3);

  rapidjson::Document found;
  if (found.Parse(text.data(), text.size()).HasParseError() ||
      !found.IsObject())
    return read_result::damaged;
  settings.Swap(found);
  return read_result::ok;
}

std::filesystem::path with_ending(std::filesystem::path file,
                                  const wchar_t *ending) {
  file += ending;
  return file;
}

rapidjson::Value::StringRefType text_ref(const std::string_view text) {
  return {text.data(), static_cast<rapidjson::SizeType>(text.size())};
}
} // namespace

std::optional<std::string> load_setting(const std::filesystem::path &file,
                                        const std::string_view name) {
  rapidjson::Document settings;
  read_settings(file, settings);
  const auto entry = settings.FindMember(rapidjson::Value(text_ref(name)));
  if (entry == settings.MemberEnd() || !entry->value.IsString())
    return std::nullopt;
  return std::string{entry->value.GetString(), entry->value.GetStringLength()};
}

bool store_setting(const std::filesystem::path &file,
                   const std::string_view name, const std::string_view value) {
  rapidjson::Document settings;
  const read_result before = read_settings(file, settings);
  // Writing now would throw away every other setting.
  if (before == read_result::busy)
    return false;
  if (before == read_result::damaged &&
      !CopyFileW(file.c_str(), with_ending(file, L".damaged").c_str(), FALSE))
    return false;

  settings.EraseMember(rapidjson::Value(text_ref(name)));
  settings.AddMember(
      rapidjson::Value(text_ref(name), settings.GetAllocator()),
      rapidjson::Value(text_ref(value), settings.GetAllocator()),
      settings.GetAllocator());
  rapidjson::StringBuffer text;
  rapidjson::Writer writer(text);
  settings.Accept(writer);

  std::error_code error;
  if (file.has_parent_path())
    std::filesystem::create_directories(file.parent_path(), error);
  const std::filesystem::path fresh = with_ending(file, L".new");
  {
    std::ofstream stream(fresh, std::ios::binary | std::ios::trunc);
    stream.write(text.GetString(), static_cast<std::streamsize>(text.GetSize()));
    stream.close();
    if (!stream) {
      std::filesystem::remove(fresh, error);
      return false;
    }
  }
  if (!MoveFileExW(fresh.c_str(), file.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    std::filesystem::remove(fresh, error);
    return false;
  }
  return true;
}
} // namespace trapshack
