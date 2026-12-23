#include <std_include.hpp>

#include <loader/component_loader.hpp>

#include <utils/hook.hpp>
#include <utils/io.hpp>
#include <utils/string.hpp>

namespace gamesettings {
namespace {
// <name, path>
std::unordered_map<std::string, std::string> game_settings_files;

std::string
get_game_settings_name(const std::vector<std::string_view> &sub_strings) {
  if (sub_strings.size() > 2) {
    return std::string(sub_strings[sub_strings.size() - 2]) + '/' +
           std::string(sub_strings[sub_strings.size() - 1]);
  }

  return {};
}

std::string get_game_settings_path(const std::string &name) {
  const std::unordered_map<std::string, std::string>::iterator itr =
      game_settings_files.find(name);
  return (itr == game_settings_files.end()) ? std::string() : itr->second;
}

void search_game_settings_folder(const std::string &game_settings_dir) {
  if (!utils::io::directory_exists(game_settings_dir)) {
    return;
  }

  const std::vector<std::filesystem::path> files =
      utils::io::list_files(game_settings_dir, true);

  for (const std::filesystem::path &path : files) {
    if (!std::filesystem::is_directory(path)) {
      const std::string path_str = path.generic_string();
      const std::vector<std::string_view> sub_strings =
          utils::string::split(std::string_view(path_str), '/');
      game_settings_files.insert_or_assign(get_game_settings_name(sub_strings),
                                           path.generic_string());
    }
  }
}

bool has_game_settings_file_on_disk(const char *path) {
  if (!path) {
    return false;
  }

  const std::vector<std::string_view> sub_strings =
      utils::string::split(std::string_view(path), '/');
  const std::string game_settings_name = get_game_settings_name(sub_strings);

  return !get_game_settings_path(game_settings_name).empty();
}

void cmd_exec_stub(utils::hook::assembler &a) {
  const asmjit::Label exec_from_fastfile = a.get().new_label();
  const asmjit::Label exec_from_disk = a.get().new_label();

  a.pushad64();

  a.get().mov(rcx, r10);
  a.call_aligned(has_game_settings_file_on_disk);
  // A C++ bool return is in AL; the upper bits of RAX aren't the result
  a.get().test(al, al);
  a.popad64();

  a.get().jz(exec_from_fastfile);

  a.get().bind(exec_from_disk);
  a.jmp(0x1420e0907_g);

  a.get().bind(exec_from_fastfile);
  a.get().lea(rdx, ptr(rsp, 0x40));
  a.jmp(0x1420e0887_g);
}

int read_file_stub(const char *qpath, void **buffer) {
  const std::vector<std::string_view> sub_strings =
      utils::string::split(std::string_view(qpath), '/');
  const std::string game_settings_name = get_game_settings_name(sub_strings);

  std::string gamesettings_data;
  utils::io::read_file(get_game_settings_path(game_settings_name),
                       &gamesettings_data);

  if (!gamesettings_data.empty()) {
    ++(*game::fs::fs_loadStack);

    int32_t len = static_cast<int32_t>(gamesettings_data.length());
    char *buf = game::fs::FS_AllocMem(len + 1);

    *buffer = buf;
    gamesettings_data.copy(reinterpret_cast<char *>(*buffer), len);
    buf[len] = '\0';

    return len;
  }

  return utils::hook::invoke<int>(0x142247DB0_g, qpath, buffer);
}

void search_gamesettings_files_on_disk() {
  const utils::nt::library host{};

  search_game_settings_folder(
      (game::get_data_path() / "gamesettings").string());
  search_game_settings_folder(
      (host.get_folder() / "trapshack/gamesettings").string());
}
} // namespace

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("game_settings");

  void post_unpack() override {
    search_gamesettings_files_on_disk();

    utils::hook::call(0x1420E0921_g, read_file_stub);
    utils::hook::jump(0x1420e0882_g, utils::hook::assemble(cmd_exec_stub));
  }
};
}; // namespace gamesettings

REGISTER_COMPONENT(gamesettings::component)
