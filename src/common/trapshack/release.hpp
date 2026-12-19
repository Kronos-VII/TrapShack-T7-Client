#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace trapshack {
// A published version of TrapShack, as GitHub describes it.
struct release {
  std::string version; // "1.0.5"
  std::string url;     // the program itself
  std::string sha256;  // lowercase hex
  uint64_t size{};
};

// Reads GitHub's "latest release" answer. Only a program from our own release
// page that comes with a checksum counts.
std::optional<release> parse_release(std::string_view json);

// Both are three numbers, like 1.0.5. Anything else is never newer.
bool is_newer_version(std::string_view version, std::string_view than);

// Puts `fresh` where `program` is. A running program cannot be overwritten but
// can be renamed, so the old one stays beside it until the next start. When
// this fails, the old program is back in its place.
bool replace_program(const std::filesystem::path &program,
                     const std::filesystem::path &fresh);

// Deletes what replace_program() left. False while one is still in use.
bool remove_replaced_programs(const std::filesystem::path &program);
} // namespace trapshack
