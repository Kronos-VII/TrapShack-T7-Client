#include <std_include.hpp>

#include "armory.hpp"
#include "localized_strings.hpp"
#include "menu_scene.hpp"
#include "scheduler.hpp"

#include <game/utils.hpp>
#include <loader/component_loader.hpp>

#include <utils/io.hpp>

#include <d3d11_1.h>
#include <rapidjson/document.h>

#include <future>
#include <list>

namespace armory {
namespace {
using game::db::xasset::XAssetHeader;
using game::db::xasset::XAssetType;
using game::gfx::GfxImage;

// The parts of the game's material that matter here. The rest is copied as is.
struct material {
  static constexpr size_t SIZE = 672;
  static constexpr size_t KEY = 16; // Its place in the renderer's order.
  static constexpr size_t PASSES = 48;
  static constexpr size_t PASSES_END = 624;
  static constexpr size_t TEXTURE_COUNT = 624;
  static constexpr size_t TEXTURES = 640;
  std::array<uint8_t, SIZE> bytes;

  template <typename T> T &at(const size_t offset) {
    return *reinterpret_cast<T *>(bytes.data() + offset);
  }
  const char *name() { return at<const char *>(0); }
};
static_assert(sizeof(material) == material::SIZE);

// What one drawing pass is given: its settings on the graphics card, and the
// same settings in memory.
struct pass {
  ::ID3D11Buffer *buffer;
  void *unused[2];
  const float *values;
  uint64_t size;
  const float *values_again;
  uint64_t size_again;
  void *layout;
  void *unused_again[2];
};
static_assert(sizeof(pass) == 80);

struct texture_slot {
  GfxImage *image;
  uint8_t rest[24];
};
static_assert(sizeof(texture_slot) == 32);

struct camo {
  camo() = default;
  camo(const camo &) = delete;

  size_t slot = 0;  // The game's number for it.
  std::string host; // A material left over from an older game.
  std::string base; // The camo whose surface it borrows,
  size_t like = 0;  // and that one's number.
  std::map<size_t, std::string> textures;
  std::map<size_t, std::vector<float>> values;
  std::vector<float> scale;

  // Made once, then used for as long as the game runs.
  std::map<size_t, GfxImage *> images;
  std::array<texture_slot, 24> table{};
  std::array<pass, 72> passes{};
  std::vector<std::unique_ptr<float[]>> settings;
  std::vector<CComPtr<::ID3D11Buffer>> buffers;
  material *placed = nullptr;
};

// The game's own copy of a camo's row in the attachment table. It makes these
// when it starts, before our rows are in the table.
struct camo_entry {
  static constexpr size_t FIRST = 0x159BEB970;
  int16_t id;
  int16_t id_again;
  uint32_t unknown;
  uint64_t unknown_again;
  const char *name;
  const char *reference;
  const char *type;
  const char *picture;
  const char *description;
  const char *description_again;
  void *unused;
  const char *category;
  int32_t pack; // What has to be bought for it.
  uint32_t hash;
  uint8_t rest[24];
};
static_assert(sizeof(camo_entry) == 0x70);

// A picture of the emblem editor, in the list the game made when it started.
struct emblem_picture {
  static constexpr size_t LIST = 0x159B804B0;
  static constexpr size_t COUNT = 0x728;
  static constexpr size_t FIRST = 0x730;
  static constexpr int ROOM = 511; // An emblem has nine bits for the number.
  static constexpr uint16_t ICONS = 0x8; // The first page, free for everybody.
  static constexpr uint16_t HIDDEN = 0x4000; // On no page of the editor.
  GfxImage *image;
  const char *name;
  float outline;
  int32_t price;
  uint32_t unknown[3];
  int32_t id;
  uint16_t kind;
  uint16_t page;
  uint32_t unknown_again;
};
static_assert(sizeof(emblem_picture) == 48);

// A picture that can fill a layer of an emblem instead of a colour. This list
// is just as old.
struct emblem_material {
  static constexpr size_t FIRST = 0x159B99A30;
  GfxImage *swatch; // In the editor.
  void *on_guns;
  GfxImage *image;
  const char *name;
  const char *description;
  uint8_t unknown[16];
  int32_t id;
  uint32_t unknown_again;
  uint64_t page;
};
static_assert(sizeof(emblem_material) == 0x48);

struct table_row {
  std::string table;
  size_t type_column = 0;
  std::string type;
  size_t id_column = 0;
  std::string id;
  std::map<size_t, std::string> cells;
};

struct loading_picture {
  std::string name;
  std::future<menu_scene::texture_picture> picture;
};

// The game keeps pointers into these, so they must not move.
std::list<camo> camos;
// Never changed once read, as the game keeps pointers to the texts.
std::list<table_row> rows;

// A part of our ready-made emblems that the editor does not offer on its own.
struct numbered_picture {
  int id;
  std::string image;
};
std::vector<numbered_picture> shapes;
std::vector<numbered_picture> materials;
std::list<loading_picture> pictures;
std::unordered_set<int> cards;
std::unordered_map<std::string, GfxImage *> ready;
std::array<int32_t, 2> last_counts{-1, -1};

std::filesystem::path folder() {
  return game::get_appdata_path() / "data" / "armory";
}

std::vector<float> floats(const rapidjson::Value &from) {
  std::vector<float> result;
  for (const auto &value : from.GetArray())
    result.push_back(value.GetFloat());
  return result;
}

void read_camos(const rapidjson::Document &list) {
  camos.clear();
  for (const auto &entry : list["camos"].GetArray()) {
    camo &made = camos.emplace_back();
    made.slot = entry["slot"].GetUint();
    made.host = entry["host"].GetString();
    made.base = entry["base"].GetString();
    made.like = entry["like"].GetUint();
    if (entry.HasMember("textures"))
      for (const auto &texture : entry["textures"].GetObj())
        made.textures[std::stoul(texture.name.GetString())] =
            texture.value.GetString();
    if (entry.HasMember("values"))
      for (const auto &value : entry["values"].GetObj())
        made.values[std::stoul(value.name.GetString())] = floats(value.value);
    if (entry.HasMember("scale"))
      made.scale = floats(entry["scale"]);
  }
}

std::vector<numbered_picture> read_numbered(const rapidjson::Value &list) {
  std::vector<numbered_picture> result;
  for (const auto &entry : list.GetArray())
    result.push_back({entry["id"].GetInt(), entry["image"].GetString()});
  return result;
}

void read_rows(const rapidjson::Document &list) {
  for (const auto &entry : list["rows"].GetArray()) {
    table_row &made = rows.emplace_back();
    made.table = entry["table"].GetString();
    made.type_column = entry["type_column"].GetUint();
    made.type = entry["type"].GetString();
    made.id_column = entry["id_column"].GetUint();
    made.id = entry["id"].GetString();
    for (const auto &cell : entry["cells"].GetObj())
      made.cells[std::stoul(cell.name.GetString())] = cell.value.GetString();
    if (made.type == "background" && !entry.HasMember("hidden"))
      cards.insert(std::stoi(made.id));
  }
  for (const auto &text : list["texts"].GetObj())
    localized_strings::override(text.name.GetString(), text.value.GetString());
}

bool read_list(rapidjson::Document &list) {
  std::string data;
  return utils::io::read_file(folder() / "armory.json", &data) &&
         !list.Parse(data.data(), data.size()).HasParseError() &&
         list.IsObject() && list.HasMember("camos") && list.HasMember("rows") &&
         list.HasMember("shapes") && list.HasMember("materials") &&
         list.HasMember("texts");
}

// Colours look right only when the game knows they are colours. Shine and
// height are plain numbers.
DXGI_FORMAT format_of(const std::string &name) {
  return name.ends_with("_n.png") || name.ends_with("_g.png")
             ? DXGI_FORMAT_R8G8B8A8_UNORM
             : DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
}

void start_pictures() {
  const auto device = menu_scene::game_device();
  if (!device)
    return;
  for (const auto &camo : camos) {
    for (const auto &[index, name] : camo.textures) {
      if (name.starts_with("$") || ready.contains(name) ||
          std::ranges::contains(pictures, name, &loading_picture::name))
        continue;
      auto &entry = pictures.emplace_back();
      entry.name = name;
      entry.picture = std::async(std::launch::async, [device, name] {
        return menu_scene::read_picture(device, folder() / name,
                                        format_of(name));
      });
    }
  }
}

void finish_pictures() {
  pictures.remove_if([](loading_picture &entry) {
    if (entry.picture.wait_for(std::chrono::seconds(0)) !=
        std::future_status::ready)
      return false;
    auto picture = entry.picture.get();
    ready[entry.name] =
        picture.view ? menu_scene::add_picture("trapshack_camo_" + entry.name,
                                               std::move(picture))
                     : nullptr;
    if (!ready[entry.name])
      printf("[Armory] Could not read %s\n", entry.name.data());
    return true;
  });
}

template <typename T>
std::unordered_map<std::string_view, T *> find_all(const XAssetType type) {
  std::unordered_map<std::string_view, T *> found;
  game::db::xasset::DB_EnumXAssets(
      type,
      [](const XAssetHeader header, void *data) {
        auto *item = static_cast<T *>(header.data);
        if (const char *name = item ? *reinterpret_cast<const char **>(item)
                                    : nullptr;
            nonnull(name) && name)
          (*static_cast<std::unordered_map<std::string_view, T *> *>(
              data))[name] = item;
      },
      &found, false);
  return found;
}

// Copies the settings of the borrowed surface with our changes in them.
bool make_passes(camo &camo, material &base, ::ID3D11Device *device) {
  camo.settings.clear();
  camo.buffers.clear();
  for (size_t i = 0; i < camo.passes.size(); ++i) {
    const auto *from = base.at<pass *>(material::PASSES + i * sizeof(void *));
    if (!from)
      continue;
    pass made = *from;
    if (from->values && from->size && from->buffer) {
      auto values = std::make_unique<float[]>(from->size / sizeof(float));
      std::memcpy(values.get(), from->values, from->size);
      for (const auto &[index, change] : camo.values) {
        if (from->size > 0xC0 && (index + 1) * 16 <= from->size)
          std::ranges::copy(change, values.get() + index * 4);
      }
      D3D11_BUFFER_DESC desc;
      from->buffer->GetDesc(&desc);
      desc.ByteWidth = std::min(desc.ByteWidth, static_cast<UINT>(from->size));
      const D3D11_SUBRESOURCE_DATA data{.pSysMem = values.get()};
      CComPtr<::ID3D11Buffer> buffer;
      if (FAILED(device->CreateBuffer(&desc, &data, &buffer)))
        return false;
      made.buffer = buffer;
      made.values = made.values_again = values.get();
      camo.settings.push_back(std::move(values));
      camo.buffers.push_back(std::move(buffer));
    }
    camo.passes[i] = made;
  }
  return true;
}

bool place(camo &camo, material &host, material &base,
           ::ID3D11Device *device) {
  if (host.at<void *>(material::TEXTURES) == camo.table.data())
    return true;
  camo.placed = nullptr;
  for (const auto &[index, name] : camo.textures) {
    if (name.starts_with("$"))
      camo.images[index] = game::db::xasset::DB_FindXAssetHeader(
                               XAssetType::IMAGE, name.data(), false, 0)
                               .image;
    else if (const auto found = ready.find(name); found != ready.end())
      camo.images[index] = found->second;
    if (!camo.images[index])
      return false;
  }
  const size_t count = base.at<uint8_t>(material::TEXTURE_COUNT);
  const auto *from = base.at<texture_slot *>(material::TEXTURES);
  if (!from || count > camo.table.size() || !make_passes(camo, base, device))
    return false;
  std::copy_n(from, count, camo.table.begin());
  for (const auto &[index, image] : camo.images)
    if (index < count)
      camo.table[index].image = image;

  material made = base;
  std::memcpy(made.bytes.data(), host.bytes.data(), sizeof(void *));
  std::memcpy(&made.at<uint64_t>(material::KEY),
              &host.at<uint64_t>(material::KEY), sizeof(uint64_t));
  made.at<void *>(material::TEXTURES) = camo.table.data();
  for (size_t i = 0; i < camo.passes.size(); ++i) {
    auto &to = made.at<pass *>(material::PASSES + i * sizeof(void *));
    if (to)
      to = &camo.passes[i];
  }
  // The game lets go of these when it unloads the material.
  for (auto &buffer : camo.buffers)
    buffer.p->AddRef();
  host = made;
  camo.placed = &host;
  return true;
}

void put_on_guns(
    const camo &camo,
    const std::unordered_map<std::string_view, game::weapon::WeaponCamo *>
        &guns) {
  for (const auto &[name, gun] : guns) {
    if (gun->numCamoMaterials <= std::max(camo.slot, camo.like) ||
        !gun->camoMaterials)
      continue;
    auto &to = gun->camoMaterials[camo.slot];
    const auto &from = gun->camoMaterials[camo.like];
    for (uint32_t i = 0; i < std::min(to.numMaterials, from.numMaterials);
         ++i) {
      to.materials[i].activeChannels = from.materials[i].activeChannels;
      for (size_t c = 0; c < 4; ++c) {
        auto channel = from.materials[i].camoMaterialChannels[c];
        if (channel.camoMaterial)
          channel.camoMaterial =
              reinterpret_cast<game::db::xasset::Material *>(camo.placed);
        if (camo.scale.size() == 2) {
          channel.scaleX = camo.scale[0];
          channel.scaleY = camo.scale[1];
        }
        to.materials[i].camoMaterialChannels[c] = channel;
      }
    }
  }
}

// What the camo menus show. They ask the game, not the table.
void name_camos() {
  auto *entries =
      reinterpret_cast<camo_entry *>(game::relocate(camo_entry::FIRST));
  for (const auto &row : rows) {
    if (!row.table.ends_with("/attachmenttable.csv"))
      continue;
    const auto id = std::stoul(row.id);
    auto &entry = entries[id];
    const auto *name = row.cells.at(3).data();
    if (entry.name == name || std::cmp_not_equal(entry.id, id) ||
        !nonnull(entry.type) || !entry.type || row.type != entry.type)
      continue;
    entry.name = entry.description = entry.description_again = name;
    entry.picture = row.cells.at(6).data();
    entry.pack = -1;
  }
}

// The game keeps some tables from before we could see them, so they are asked
// for again whenever something was loaded.
void fill_tables() {
  static int32_t last_count = -1;
  const auto count = game::db::xasset::pool::s_assetPools
                         ->pools[+XAssetType::STRINGTABLE]
                         .itemAllocCount;
  if (count == last_count)
    return;
  last_count = count;
  std::string_view last;
  for (const auto &row : rows) {
    if (row.table == last)
      continue;
    last = row.table;
    // This goes by way of add_rows.
    game::db::xasset::DB_FindXAssetHeader(XAssetType::STRINGTABLE,
                                          row.table.data(), false, 0);
  }
}

// The emblem editor's pictures. The game left these empty, as it could not find
// ours when it made its list.
void fill_emblem_pictures() {
  auto *list =
      reinterpret_cast<uint8_t *>(game::relocate(emblem_picture::LIST));
  const auto count = *reinterpret_cast<int32_t *>(list + emblem_picture::COUNT);
  auto *entries =
      reinterpret_cast<emblem_picture *>(list + emblem_picture::FIRST);
  const auto fill = [&](const int id, const std::string &picture,
                        const char *name, const uint16_t page) {
    auto &entry = entries[id];
    if (entry.image && entry.name == name)
      return false;
    auto *image = menu_scene::find_image(picture.c_str());
    if (!image)
      return false;
    entry = {.image = image,
             .name = name,
             .outline = entries[1].outline,
             .price = entries[1].price,
             .unknown = {},
             .id = id,
             .kind = entries[1].kind,
             .page = page,
             .unknown_again = 0};
    return true;
  };
  // The one after the first shows that this is the list we know.
  if (count < 2 || entries[1].id != 1)
    return;

  // One at a time, so that reading the pictures is never felt.
  for (const auto &row : rows) {
    if (!row.table.ends_with("/emblemicons.csv"))
      continue;
    const auto id = std::stoi(row.id);
    if (id > 1 && id < count &&
        fill(id, row.cells.at(3), row.cells.at(4).data(),
             emblem_picture::ICONS))
      return;
  }
  // Most come after the game's own, each once the one before it is in.
  static constexpr auto NAMELESS = "";
  for (const auto &shape : shapes) {
    if (shape.id > count || shape.id >= emblem_picture::ROOM)
      return;
    if (fill(shape.id, shape.image, NAMELESS, emblem_picture::HIDDEN)) {
      if (shape.id == count)
        *reinterpret_cast<int32_t *>(list + emblem_picture::COUNT) = count + 1;
      return;
    }
  }
}

void fill_emblem_materials() {
  auto *entries = reinterpret_cast<emblem_material *>(
      game::relocate(emblem_material::FIRST));
  for (const auto &material : materials) {
    auto &entry = entries[material.id];
    // Its number shows that this is the list we know, and that it is ready.
    if (entry.id != material.id || !entry.name)
      continue;
    if (auto *image = menu_scene::find_image(material.image.c_str()))
      entry.image = image;
  }
}

void update() {
  if (camos.empty())
    return;
  fill_tables();
  name_camos();
  fill_emblem_pictures();
  fill_emblem_materials();
  if (ready.empty() && pictures.empty())
    start_pictures();
  finish_pictures();
  if (!pictures.empty())
    return;

  // Anything loaded or unloaded shows in these numbers.
  const auto &pools = game::db::xasset::pool::s_assetPools->pools;
  const std::array counts{pools[+XAssetType::MATERIAL].itemAllocCount,
                          pools[+XAssetType::WEAPON_CAMO].itemAllocCount};
  const bool in_place = std::ranges::all_of(camos, [](camo &camo) {
    return camo.placed && camo.placed->at<void *>(material::TEXTURES) ==
                              camo.table.data();
  });
  if (in_place && counts == last_counts)
    return;
  static std::chrono::steady_clock::time_point last_try;
  const auto now = std::chrono::steady_clock::now();
  if (counts == last_counts && now - last_try < std::chrono::seconds(3))
    return;
  last_try = now;
  last_counts = counts;

  const auto device = menu_scene::game_device();
  if (!device)
    return;
  const auto materials = find_all<material>(XAssetType::MATERIAL);
  const auto guns =
      find_all<game::weapon::WeaponCamo>(XAssetType::WEAPON_CAMO);
  for (auto &camo : camos) {
    const auto host = materials.find(camo.host);
    const auto base = materials.find(camo.base);
    camo.placed = nullptr;
    if (host != materials.end() && base != materials.end() &&
        place(camo, *host->second, *base->second, device)) {
      camo.placed = host->second;
      put_on_guns(camo, guns);
    }
  }
}
} // namespace

void add_rows(game::ddl::StringTable &table) {
  if (!table.name || table.empty() || !table.cellIndex)
    return;
  const std::string_view name = table.name;
  bool changed = false;
  for (const auto &row : rows) {
    if (name != row.table)
      continue;
    for (int32_t r = 0; r < table.rowCount; ++r) {
      auto *cells = table.values + static_cast<size_t>(r) * table.columnCount;
      if (!cells[row.id_column].string || !cells[row.type_column].string ||
          row.id != cells[row.id_column].string ||
          row.type != cells[row.type_column].string)
        continue;
      for (const auto &[column, text] : row.cells) {
        if (std::cmp_less(column, table.columnCount) &&
            cells[column].string != text.data()) {
          cells[column].set_string(text.data());
          changed = true;
        }
      }
      break;
    }
  }
  // The game searches the cells by their hash.
  if (changed)
    std::sort(table.cellIndex,
              table.cellIndex +
                  static_cast<size_t>(table.rowCount) * table.columnCount,
              [&](const auto a, const auto b) {
                const auto x = static_cast<int32_t>(table.values[a].hash);
                const auto y = static_cast<int32_t>(table.values[b].hash);
                return x != y ? x < y : a < b;
              });
}

bool is_camo(const int id) {
  return std::ranges::any_of(
      camos, [&](const camo &camo) { return std::cmp_equal(camo.slot, id); });
}

bool is_blank_card(const int id) {
  // The game's own list has nothing for these numbers.
  constexpr std::array BLANK{684, 685, 687, 693, 695, 701, 703, 707, 708};
  return std::ranges::contains(BLANK, id);
}

bool is_card(const int id) { return cards.contains(id); }

struct component final : client_component {
  DEFINE_COMPONENT_NAME("armory");

  void post_unpack() override {
    if (rapidjson::Document list; read_list(list)) {
      read_camos(list);
      read_rows(list);
      shapes = read_numbered(list["shapes"]);
      materials = read_numbered(list["materials"]);
    }
    scheduler::loop(update, scheduler::pipeline::main,
                    std::chrono::milliseconds(200));
  }
};
} // namespace armory

REGISTER_COMPONENT(armory::component)
