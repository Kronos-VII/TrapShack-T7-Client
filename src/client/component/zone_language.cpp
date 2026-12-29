#include <std_include.hpp>

#include <loader/component_loader.hpp>

#include <trapshack/language_files.hpp>
#include <utils/hook.hpp>

namespace zone_language {
namespace {
// Returns the open file, or -1
int32_t open_zone_stub(const char *path, uint64_t *size) {
  constexpr size_t OPEN_ZONE = 0x1413F0EA0;
  const auto open = [size](const char *file) {
    return utils::hook::invoke<int32_t>(game::relocate(OPEN_ZONE), file, size);
  };

  const int32_t handle = open(path);
  if (handle != -1)
    return handle;

  for (const std::string &other : trapshack::other_language_files(path)) {
    const int32_t other_handle = open(other.c_str());
    if (other_handle != -1) {
      printf("'%s' is missing, using '%s'\n", path, other.c_str());
      return other_handle;
    }
  }
  return -1;
}
} // namespace

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("zone_language");

  void post_unpack() override {
    utils::hook::call(0x14142517D_g, open_zone_stub);
  }
};
} // namespace zone_language

REGISTER_COMPONENT(zone_language::component)
