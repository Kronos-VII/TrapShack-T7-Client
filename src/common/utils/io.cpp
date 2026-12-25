#include "io.hpp"
#include <fstream>
#include <windows.h>

namespace utils::io {
bool remove_file(const std::filesystem::path &file) {
  if (DeleteFileW(file.wstring().data()) != FALSE) {
    return true;
  }

  return GetLastError() == ERROR_FILE_NOT_FOUND;
}

bool remove_directory(const std::filesystem::path &directory,
                      const bool recursive) {
  std::error_code e;
  if (recursive) {
    return std::filesystem::remove_all(directory, e) !=
           static_cast<std::uintmax_t>(-1);
  }

  return std::filesystem::remove(directory, e);
}

bool file_exists(const std::filesystem::path &file) {
  return std::ifstream(file).good();
}

bool write_file_bytes(const std::filesystem::path &file, const uint8_t *data,
                      size_t size, const bool append) {
  if (file.has_parent_path()) {
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
  }

  std::ofstream stream(file, std::ios::binary | std::ofstream::out |
                                 (append ? std::ofstream::app : 0));

  // Closing writes the rest, so a full disk may only show up there.
  stream.write(reinterpret_cast<const char *>(data),
               static_cast<std::streamsize>(size));
  stream.close();
  return !stream.fail();
}

bool replace_file(const std::filesystem::path &file, const std::string &data) {
  std::filesystem::path fresh = file;
  fresh += ".new";
  if (!write_file(fresh, data)) {
    remove_file(fresh);
    return false;
  }
  // Virus scanners like to hold on to files for a moment.
  for (int attempt = 0; attempt < 5; ++attempt) {
    if (attempt) {
      Sleep(50);
    }
    if (MoveFileExW(fresh.c_str(), file.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
      return true;
    }
  }
  remove_file(fresh);
  return false;
}

bool replace_directory(const std::filesystem::path &directory,
                       const std::filesystem::path &replacement) {
  std::filesystem::path old = directory;
  old += ".old";
  std::error_code error;
  if (!std::filesystem::is_directory(replacement, error)) {
    return false;
  }
  const bool replaces = std::filesystem::exists(directory, error);
  if (replaces) {
    std::filesystem::remove_all(old, error);
    std::filesystem::rename(directory, old, error);
    if (error) {
      return false;
    }
  }
  std::filesystem::rename(replacement, directory, error);
  if (error) {
    if (replaces) {
      std::filesystem::rename(old, directory, error);
    }
    return false;
  }
  std::filesystem::remove_all(old, error);
  return true;
}

std::string read_file(const std::filesystem::path &file) {
  std::string data;
  read_file(file, &data);
  return data;
}

bool read_file(const std::filesystem::path &file, std::string *data) {
  if (data != nullptr) {
    data->clear();

    if (file_exists(file)) {
      std::ifstream stream(file, std::ios::binary);
      if (!stream.is_open()) {
        return false;
      }

      stream.seekg(0, std::ios::end);
      const std::streamsize size = stream.tellg();
      stream.seekg(0, std::ios::beg);

      if (size > -1) {
        data->resize(static_cast<std::uint32_t>(size));
        stream.read(data->data(), size);
        stream.close();
        return true;
      }
    }
  }
  return false;
}

std::size_t file_size(const std::filesystem::path &file) {
  if (file_exists(file)) {
    std::ifstream stream(file, std::ios::binary);

    if (stream.good()) {
      stream.seekg(0, std::ios::end);
      return stream.tellg();
    }
  }

  return 0;
}

bool create_directory(const std::filesystem::path &directory) {
  return std::filesystem::create_directories(directory);
}

bool directory_exists(const std::filesystem::path &directory) {
  try {
    return std::filesystem::is_directory(directory) ||
           (std::filesystem::is_symlink(directory) &&
            std::filesystem::is_directory(
                std::filesystem::read_symlink(directory)));
  } catch (...) {
  }

  return false;
}

std::vector<std::filesystem::path>
list_files(const std::filesystem::path &directory, const bool recursive,
           const bool include_directories) {
  std::error_code code{};
  std::vector<std::filesystem::path> files;

  if (recursive) {
    for (const std::filesystem::directory_entry &file :
         std::filesystem::recursive_directory_iterator(directory, code)) {
      if (include_directories || !file.is_directory()) {
        files.push_back(file.path());
      }
    }
  } else {
    for (const std::filesystem::directory_entry &file :
         std::filesystem::directory_iterator(directory, code)) {
      if (include_directories || !file.is_directory()) {
        files.push_back(file.path());
      }
    }
  }

  return files;
}

std::string path_text(const std::filesystem::path &path) {
  const std::wstring &wide = path.native();
  const int length = static_cast<int>(wide.size());
  std::string text(WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, nullptr,
                                       0, nullptr, nullptr),
                   '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, text.data(),
                      static_cast<int>(text.size()), nullptr, nullptr);
  return text;
}

std::filesystem::path text_path(const std::string_view text) {
  const auto convert = [text](const UINT code_page, const DWORD flags) {
    const int length = static_cast<int>(text.size());
    std::wstring wide(
        MultiByteToWideChar(code_page, flags, text.data(), length, nullptr, 0),
        L'\0');
    MultiByteToWideChar(code_page, flags, text.data(), length, wide.data(),
                        static_cast<int>(wide.size()));
    return wide;
  };
  std::wstring wide = convert(CP_UTF8, MB_ERR_INVALID_CHARS);
  if (wide.empty())
    wide = convert(CP_ACP, 0);
  return wide;
}

} // namespace utils::io
