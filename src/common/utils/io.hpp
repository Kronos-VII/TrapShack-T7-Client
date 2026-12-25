#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace utils::io {
bool remove_file(const std::filesystem::path &file);
bool remove_directory(const std::filesystem::path &directory,
                      bool recursive = false);
bool file_exists(const std::filesystem::path &file);

bool write_file_bytes(const std::filesystem::path &file, const uint8_t *data,
                      size_t size, bool append = false);

inline bool write_file_bytes(const std::filesystem::path &file,
                             const std::span<const uint8_t> data,
                             const bool append = false) {
  return write_file_bytes(file, data.data(), data.size(), append);
}

inline bool write_file(const std::filesystem::path &file,
                       const std::vector<uint8_t> &data, bool append = false) {
  return write_file_bytes(file, data.data(), data.size(), append);
}
inline bool write_file(const std::filesystem::path &file,
                       const std::string &data, bool append = false) {
  return write_file_bytes(file, reinterpret_cast<const uint8_t *>(data.data()),
                          data.size(), append);
}
// Swaps the finished file in, so a crash or a full disk leaves the old one.
bool replace_file(const std::filesystem::path &file, const std::string &data);
// Puts another folder in this one's place, or leaves both as they were.
bool replace_directory(const std::filesystem::path &directory,
                       const std::filesystem::path &replacement);
bool read_file(const std::filesystem::path &file, std::string *data);
std::string read_file(const std::filesystem::path &file);
size_t file_size(const std::filesystem::path &file);
bool create_directory(const std::filesystem::path &directory);
bool directory_exists(const std::filesystem::path &directory);

std::vector<std::filesystem::path>
list_files(const std::filesystem::path &directory, bool recursive = false,
           bool includeDirectories = true);

// Paths as UTF-8 text and back. path::string() uses the code page of Windows
// instead and throws for names it has no letters for. text_path also takes text
// in that code page, as older versions saved it.
std::string path_text(const std::filesystem::path &path);
std::filesystem::path text_path(std::string_view text);

} // namespace utils::io
