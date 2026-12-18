#include <std_include.hpp>

#include "client_data.hpp"
#include "resource.hpp"

#include <game/game.hpp>

#include <utils/compression.hpp>
#include <utils/cryptography.hpp>
#include <utils/io.hpp>
#include <utils/nt.hpp>

namespace client_data {
void install() {
  const std::filesystem::path target = game::get_data_path();
  const std::filesystem::path stamp = target / ".version";
  const std::string archive = utils::nt::load_resource(CLIENT_DATA);
  const std::string version = utils::cryptography::sha1::compute(archive, true);

  std::string installed;
  if (utils::io::read_file(stamp, &installed) && installed == version)
    return;

  const auto files = utils::compression::zip::extract(archive);
  if (files.empty())
    throw std::runtime_error("TrapShack's built-in files are damaged. Download "
                             "TrapShack again.");

  // The stamp goes last, so an interrupted install is done again next time.
  std::error_code error;
  std::filesystem::remove_all(target, error);
  for (const auto &[name, contents] : files) {
    if (name.empty() || name.back() == '/')
      continue;
    const std::filesystem::path file = (target / name).lexically_normal();
    std::filesystem::create_directories(file.parent_path(), error);
    if (!utils::io::write_file(
            file, std::string(reinterpret_cast<const char *>(contents.data()),
                              contents.size())))
      throw std::runtime_error("TrapShack could not write its files to " +
                               target.string() +
                               ". Close any other copy of TrapShack and try "
                               "again.");
  }
  utils::io::write_file(stamp, version);
}
} // namespace client_data
