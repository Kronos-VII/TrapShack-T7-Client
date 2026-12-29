#include <std_include.hpp>

#include <loader/component_loader.hpp>

#include <utils/hook.hpp>

// The menus and the HUD keep their states (positions, colors, animations) in a
// list of 18000. Very long Zombies matches fill it up, and then the match ends
// with "Failed to allocate from state pool". This gives it a bigger list.
//
// A place in the list is a 16 bit number, and the numbers above the size count
// how often a place was used again. 40000 leaves enough of them.
namespace menu_states {
namespace {
constexpr uint32_t STATE_SIZE = 0xE8;
constexpr uint32_t OLD_COUNT = 18000;
constexpr uint32_t NEW_COUNT = 40000;

struct number {
  size_t address;
  uint32_t before;
  uint32_t after;
};

constexpr std::array NUMBERS{
    // How many there are
    number{0x142688B9B, OLD_COUNT, NEW_COUNT},
    number{0x14268BF6F, OLD_COUNT, NEW_COUNT},
    number{0x14268C709, OLD_COUNT, NEW_COUNT},
    number{0x14268E0A8, OLD_COUNT, NEW_COUNT},
    number{0x14268FFC5, OLD_COUNT, NEW_COUNT},
    number{0x142693F3B, OLD_COUNT, NEW_COUNT},
    number{0x14268C754, OLD_COUNT - 1, NEW_COUNT - 1},
    number{0x14268BF96, (OLD_COUNT + 1) << 16, (NEW_COUNT + 1) << 16},
    // Where the numbers behind the states start
    number{0x142688BE1, OLD_COUNT * STATE_SIZE, NEW_COUNT *STATE_SIZE},
    number{0x142688BF8, OLD_COUNT * STATE_SIZE, NEW_COUNT *STATE_SIZE},
    number{0x14268BF4B, OLD_COUNT * STATE_SIZE, NEW_COUNT *STATE_SIZE},
    number{0x14268C71A, OLD_COUNT * STATE_SIZE, NEW_COUNT *STATE_SIZE},
    number{0x14268C76C, OLD_COUNT * STATE_SIZE, NEW_COUNT *STATE_SIZE},
    number{0x14268E0C0, OLD_COUNT * STATE_SIZE, NEW_COUNT *STATE_SIZE},
    number{0x14268FFDF, OLD_COUNT * STATE_SIZE, NEW_COUNT *STATE_SIZE},
};

constexpr size_t OLD_LIST = 0x15A3F1890;
struct reference {
  size_t address; // of the 4 byte distance in the instruction
  size_t offset;  // from the start of the list, in the old and the new one
  size_t new_offset;
};
constexpr std::array REFERENCES{
    reference{0x142688BA7, 0, 0},
    reference{0x14268BF43, 0, 0},
    reference{0x14268C6D4, 0, 0},
    reference{0x14268E0B4, 0, 0},
    reference{0x14268FFD2, 0, 0},
    reference{0x14268BF6A, OLD_COUNT *STATE_SIZE, NEW_COUNT *STATE_SIZE},
};

template <typename T> T read(const size_t address) {
  T value;
  std::memcpy(&value, reinterpret_cast<const void *>(game::relocate(address)),
              sizeof(value));
  return value;
}

bool is_expected_code() {
  for (const number &entry : NUMBERS) {
    if (read<uint32_t>(entry.address) != entry.before)
      return false;
  }
  for (const reference &entry : REFERENCES) {
    if (entry.address + 4 + read<int32_t>(entry.address) !=
        OLD_LIST + entry.offset)
      return false;
  }
  return true;
}

// The code can only point to memory less than 2 GB away
uint8_t *allocate_below_the_game(const size_t size) {
  constexpr size_t STEP = 0x10000;
  constexpr size_t REACH = 0x70000000;
  const size_t game_start = game::relocate(0x140000000) & ~(STEP - 1);
  for (size_t distance = (size + STEP) & ~(STEP - 1);
       distance < REACH && distance < game_start; distance += STEP) {
    void *memory =
        VirtualAlloc(reinterpret_cast<void *>(game_start - distance), size,
                     MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (memory)
      return static_cast<uint8_t *>(memory);
  }
  return nullptr;
}
} // namespace

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("menu_states");

  void post_unpack() override {
    if (!is_expected_code())
      return;
    uint8_t *list =
        allocate_below_the_game(NEW_COUNT * (STATE_SIZE + sizeof(uint16_t)));
    if (!list)
      return;

    for (const number &entry : NUMBERS)
      utils::hook::set<uint32_t>(game::relocate(entry.address), entry.after);
    for (const reference &entry : REFERENCES) {
      const size_t next = game::relocate(entry.address) + 4;
      utils::hook::set<int32_t>(
          game::relocate(entry.address),
          static_cast<int32_t>(reinterpret_cast<int64_t>(list) +
                               static_cast<int64_t>(entry.new_offset) -
                               static_cast<int64_t>(next)));
    }
  }
};
} // namespace menu_states

REGISTER_COMPONENT(menu_states::component)
