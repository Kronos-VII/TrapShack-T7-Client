#include <std_include.hpp>

#include "menu_scene.hpp"
#include "menu_scene_shader.hpp"
#include "scheduler.hpp"

#include <game/utils.hpp>
#include <loader/component_loader.hpp>

#include <utils/image.hpp>
#include <utils/io.hpp>

#include <d3d11_1.h>
#include <d3dcompiler.h>

#include <future>

namespace menu_scene {
namespace {
using clock = std::chrono::steady_clock;

constexpr std::string_view PREFIX = "trapshack_ui_";
constexpr std::string_view ITEM_PREFIX = "trapshack_item_";
constexpr std::string_view SCENE = "trapshack_scene";
constexpr std::string_view FONT_PREFIX = "trapshack_font_";
constexpr float FADE_SECONDS = 0.22f;
// Where the game stood still the fade goes on instead of jumping to its end.
constexpr float FADE_STEP = 1 / 30.0f;
// Every scene, in the order they are likely to be opened.
constexpr std::array SCENES = {"main",     "zombies",       "multiplayer",
                               "campaign", "zombies_lobby", "backdrop"};
// Smaller graphics cards keep only the pictures in use.
constexpr SIZE_T ROOMY = 5ull << 30;
// Smoother than any eye can tell, however fast the menu itself runs.
constexpr auto FRAME = std::chrono::microseconds(8000);
constexpr auto KEEP_HIDDEN = std::chrono::seconds(4);
constexpr UINT MAX_HEIGHT = 2160;

struct mood {
  float smoke, red, embers, light;
};
struct constants {
  mood old_mood, new_mood;
  float width, height, time, fade, detail, passed, shown, unused;
};
static_assert(sizeof(constants) % 16 == 0);

mood mood_of(const std::string &name) {
  if (name == "zombies")
    return {.smoke = 0.62f, .red = 0.38f, .embers = 0.35f, .light = 0.8f};
  if (name == "zombies_lobby")
    return {.smoke = 0.60f, .red = 0.40f, .embers = 0.35f, .light = 0.8f};
  if (name == "multiplayer")
    return {.smoke = 0.52f, .red = 0.30f, .embers = 0.25f, .light = 0.6f};
  if (name == "campaign")
    return {.smoke = 0.60f, .red = 0.38f, .embers = 0.40f, .light = 0.5f};
  if (name == "press")
    return {.smoke = 0.70f, .red = 0.35f, .embers = 0.25f, .light = 0.7f};
  return {.smoke = 0.42f, .red = 0.42f, .embers = 0.0f, .light = 0.0f};
}

struct picture {
  std::string name;
  CComPtr<ID3D11ShaderResourceView> plate, mask;
};

struct target {
  CComPtr<ID3D11Texture2D> texture;
  CComPtr<ID3D11RenderTargetView> view;
  CComPtr<ID3D11ShaderResourceView> source;
  UINT width = 0, height = 0;
};

struct resources {
  CComPtr<ID3D11Device> device;
  CComPtr<ID3D11DeviceContext1> context;
  CComPtr<ID3DDeviceContextState> own_state;
  CComPtr<ID3D11VertexShader> corner;
  CComPtr<ID3D11PixelShader> flow, squeeze, pressure, settle, smoke, compose;
  CComPtr<ID3D11Buffer> constants;
  CComPtr<ID3D11SamplerState> sampler;
  // Each step reads one and writes the other.
  target smoke_map, next_smoke, air, next_air;
  picture from, to;
};

// Drawing happens on one thread, scripts and lookups on others.
std::mutex mutex;
std::string wanted;
std::atomic_bool page = false;
std::string loading;
// Ready to be shown at once.
std::vector<picture> ready;
UINT ready_height = 0;
std::unordered_set<std::string> broken;
std::unordered_map<std::string, game::gfx::GfxImage *> images;
std::unordered_map<std::string, std::unique_ptr<game::db::xasset::ttf::TTFDef>>
    fonts;
clock::time_point hidden_since{};

resources gpu;
target scene;
// The game may still be drawing with the one just replaced.
std::vector<std::pair<target, int>> retired;
game::gfx::GfxImage *scene_image = nullptr;
std::string scene_name;
bool failed = false;
bool painted = false;
float fade = 1;
clock::time_point last_frame{};
double seconds = 0;
int painted_detail = -1;
// The smoke: steps made ahead of time, time not yet used, and how visible.
int warmed = 0;
float owed = 0;
float shown = 0;
double smoke_time = 0;

game::EngineDependentDvarMut quality;

std::filesystem::path file(const std::string &name) {
  return game::get_appdata_path() / "data" / "menus" / name;
}

CComPtr<ID3DBlob> compile(const char *entry, const char *profile) {
  CComPtr<ID3DBlob> code, errors;
  D3DCompile(SHADER, sizeof(SHADER) - 1, nullptr, nullptr, nullptr, entry,
             profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
  if (errors)
    printf("[Menu scene] %s\n",
           static_cast<const char *>(errors->GetBufferPointer()));
  return code;
}

struct shader_code {
  CComPtr<ID3DBlob> corner, flow, squeeze, pressure, settle, smoke, compose;
};
std::shared_future<shader_code> shaders;

bool make_target(ID3D11Device *device, const UINT width, const UINT height,
                 target &result,
                 const DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM) {
  target made{.width = width, .height = height};
  const D3D11_TEXTURE2D_DESC desc{.Width = width,
                                  .Height = height,
                                  .MipLevels = 1,
                                  .ArraySize = 1,
                                  .Format = format,
                                  .SampleDesc = {.Count = 1},
                                  .Usage = D3D11_USAGE_DEFAULT,
                                  .BindFlags = D3D11_BIND_RENDER_TARGET |
                                               D3D11_BIND_SHADER_RESOURCE};
  // Still air and no smoke, or a black picture.
  const bool numbers = format != DXGI_FORMAT_R8G8B8A8_UNORM;
  const std::vector<uint32_t> black(static_cast<size_t>(width) * height *
                                        (numbers ? 2 : 1),
                                    numbers ? 0 : 0xFF000000);
  const D3D11_SUBRESOURCE_DATA data{.pSysMem = black.data(),
                                    .SysMemPitch = width * (numbers ? 8 : 4)};
  if (FAILED(device->CreateTexture2D(&desc, &data, &made.texture)) ||
      FAILED(
          device->CreateRenderTargetView(made.texture, nullptr, &made.view)) ||
      FAILED(device->CreateShaderResourceView(made.texture, nullptr,
                                              &made.source)))
    return false;
  result = std::move(made);
  return true;
}

// Puts a new picture into the image the game knows.
void use_scene(target made) {
  std::swap(scene, made);
  if (made.source)
    retired.emplace_back(std::move(made), 0);
  if (scene_image) {
    scene_image->texture.basemap =
        reinterpret_cast<game::gfx::ID3D11ShaderResourceView *>(scene.source.p);
    scene_image->width = static_cast<uint16_t>(scene.width);
    scene_image->height = static_cast<uint16_t>(scene.height);
  }
  painted = false;
}

bool prepare(IDXGISwapChain *swap_chain) {
  if (gpu.compose)
    return true;
  const auto &code = shaders.get();
  CComPtr<ID3D11Device1> device;
  CComPtr<ID3D11DeviceContext> context;
  const auto make = [](ID3DBlob *from, CComPtr<ID3D11PixelShader> &shader) {
    return from && SUCCEEDED(gpu.device->CreatePixelShader(
                       from->GetBufferPointer(), from->GetBufferSize(), nullptr,
                       &shader));
  };
  if (!code.corner ||
      FAILED(swap_chain->GetDevice(IID_PPV_ARGS(&gpu.device))) ||
      FAILED(gpu.device.QueryInterface(&device)))
    return false;
  gpu.device->GetImmediateContext(&context);
  if (FAILED(context.QueryInterface(&gpu.context)))
    return false;

  const D3D_FEATURE_LEVEL level = device->GetFeatureLevel();
  const UINT flags =
      (device->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED)
          ? D3D11_1_CREATE_DEVICE_CONTEXT_STATE_SINGLETHREADED
          : 0;
  const D3D11_BUFFER_DESC buffer{.ByteWidth = sizeof(constants),
                                 .Usage = D3D11_USAGE_DEFAULT,
                                 .BindFlags = D3D11_BIND_CONSTANT_BUFFER};
  const D3D11_SAMPLER_DESC sampler{.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR,
                                   .AddressU = D3D11_TEXTURE_ADDRESS_CLAMP,
                                   .AddressV = D3D11_TEXTURE_ADDRESS_CLAMP,
                                   .AddressW = D3D11_TEXTURE_ADDRESS_CLAMP,
                                   .ComparisonFunc = D3D11_COMPARISON_NEVER,
                                   .MaxLOD = D3D11_FLOAT32_MAX};
  return SUCCEEDED(device->CreateDeviceContextState(
             flags, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device),
             nullptr, &gpu.own_state)) &&
         SUCCEEDED(
             gpu.device->CreateBuffer(&buffer, nullptr, &gpu.constants)) &&
         SUCCEEDED(gpu.device->CreateSamplerState(&sampler, &gpu.sampler)) &&
         SUCCEEDED(gpu.device->CreateVertexShader(
             code.corner->GetBufferPointer(), code.corner->GetBufferSize(),
             nullptr, &gpu.corner)) &&
         make(code.flow, gpu.flow) && make(code.squeeze, gpu.squeeze) &&
         make(code.pressure, gpu.pressure) && make(code.settle, gpu.settle) &&
         make(code.smoke, gpu.smoke) && make(code.compose, gpu.compose);
}

// Reading a picture takes a moment, so it is done ahead and the old one stays
// up meanwhile. Smaller screens get one of half the size.
void load(const std::string &name, const bool half) {
  loading = name;
  std::thread([name, half, height = ready_height, device = gpu.device] {
    picture made{.name = name,
                 .plate = read_picture(device, file(name + ".jpg"),
                                       DXGI_FORMAT_R8G8B8A8_UNORM, half)
                              .view,
                 .mask = read_picture(device, file(name + "_mask.png"),
                                      DXGI_FORMAT_R8G8B8A8_UNORM)
                             .view};
    std::scoped_lock lock(mutex);
    loading.clear();
    if (!made.plate || !made.mask) {
      printf("[Menu scene] No picture for %s\n", name.c_str());
      broken.insert(name);
    } else if (height == ready_height) {
      ready.push_back(std::move(made));
    }
  }).detach();
}

picture *find_ready(const std::string &name) {
  const auto found = std::ranges::find(ready, name, &picture::name);
  return found == ready.end() ? nullptr : &*found;
}

bool roomy() {
  static const bool result = [] {
    CComPtr<IDXGIDevice> device;
    CComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC desc{};
    return SUCCEEDED(gpu.device.QueryInterface(&device)) &&
           SUCCEEDED(device->GetAdapter(&adapter)) &&
           SUCCEEDED(adapter->GetDesc(&desc)) &&
           desc.DedicatedVideoMemory > ROOMY;
  }();
  return result;
}

// The scene asked for comes first, the others follow one by one.
void load_next(const UINT height) {
  if (!loading.empty())
    return;
  const bool half = height <= 1080;
  const auto missing = [](const std::string &name) {
    return !find_ready(name) && !broken.contains(name);
  };
  if (missing(wanted)) {
    // The two on the screen stay, for the fade between them.
    if (!half && !roomy())
      std::erase_if(ready,
                    [](const picture &p) { return p.name != scene_name; });
    load(wanted, half);
    return;
  }
  if (!half && !roomy())
    return;
  for (const std::string name : SCENES)
    if (missing(name)) {
      load(name, half);
      return;
    }
}

void pass(ID3D11PixelShader *shader, const target &into,
          const std::array<ID3D11ShaderResourceView *, 6> &sources,
          constants values) {
  values.width = static_cast<float>(into.width);
  values.height = static_cast<float>(into.height);
  gpu.context->UpdateSubresource(gpu.constants, 0, nullptr, &values, 0, 0);
  const D3D11_VIEWPORT viewport{
      .Width = values.width, .Height = values.height, .MaxDepth = 1.0f};
  gpu.context->ClearState();
  gpu.context->OMSetRenderTargets(1, &into.view.p, nullptr);
  gpu.context->RSSetViewports(1, &viewport);
  gpu.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  gpu.context->VSSetShader(gpu.corner, nullptr, 0);
  gpu.context->PSSetShader(shader, nullptr, 0);
  gpu.context->PSSetConstantBuffers(0, 1, &gpu.constants.p);
  gpu.context->PSSetSamplers(0, 1, &gpu.sampler.p);
  gpu.context->PSSetShaderResources(0, static_cast<UINT>(sources.size()),
                                    sources.data());
  gpu.context->Draw(3, 0);
}

// Moves the air on by one moment, then the smoke with it.
void step_smoke(constants values, const float passed, const float at,
                const int rounds) {
  values.passed = passed;
  values.time = at;
  const auto blow = [&](ID3D11PixelShader *shader) {
    pass(shader, gpu.next_air,
         {nullptr, nullptr, nullptr, nullptr, gpu.smoke_map.source,
          gpu.air.source},
         values);
    std::swap(gpu.air, gpu.next_air);
  };
  blow(gpu.flow);
  blow(gpu.squeeze);
  for (int i = 0; i < rounds; ++i)
    blow(gpu.pressure);
  blow(gpu.settle);
  pass(gpu.smoke, gpu.next_smoke,
       {nullptr, nullptr, nullptr, nullptr, gpu.smoke_map.source,
        gpu.air.source},
       values);
  std::swap(gpu.smoke_map, gpu.next_smoke);
}

// The same speed at any frame rate: always whole steps of equal length.
void move_smoke(const constants &values, const float passed, const bool full) {
  const float length = full ? 1 / 60.0f : 1 / 30.0f;
  const int rounds = full ? 20 : 12;
  // It starts out as clear air, so the first minute goes by before it is seen.
  constexpr int QUICK = 10;
  if (const int steps = full ? 300 : 150; warmed < steps) {
    for (int i = 0; i < QUICK && warmed < steps; ++i, ++warmed) {
      smoke_time += length * 4;
      step_smoke(values, length * 4, static_cast<float>(smoke_time), rounds);
    }
    return;
  }
  shown = std::min(1.0f, shown + passed / 0.8f);
  owed = std::min(owed + passed, 4 * length);
  for (; owed >= length; owed -= length) {
    smoke_time += length;
    step_smoke(values, length, static_cast<float>(smoke_time), rounds);
  }
}

game::gfx::GfxImage *make_image(const std::string &name,
                                const game::gfx::GfxTexture texture) {
  using game::db::xasset::XAssetType;
  const game::gfx::GfxImage *base =
      game::db::xasset::DB_FindXAssetHeader(XAssetType::IMAGE,
                                            "img_t7_mod_preview", false, 0)
          .image;
  if (!base || !texture.basemap ||
      !nonnull(game::db::xasset::pool::s_assetPools->pools[+XAssetType::IMAGE]
                   .freeHead))
    return nullptr;
  auto *image = static_cast<game::gfx::GfxImage *>(
      game::db::xasset::pool::DB_AssetPoolAlloc(XAssetType::IMAGE));
  *image = *base;
  image->texture = texture;
  // Lives as long as the image, which is never given back.
  image->name = _strdup(name.c_str());
  return image;
}

game::gfx::GfxImage *load_still(const std::string &name,
                                const std::filesystem::path &path) {
  const auto device = game_device();
  if (!device)
    return nullptr;
  return add_picture(name,
                     read_picture(device, path, DXGI_FORMAT_R8G8B8A8_UNORM));
}

game::gfx::GfxImage *make_scene_image() {
  if (!scene.source) {
    const auto device = game_device();
    if (!device || !make_target(device, 16, 9, scene))
      return nullptr;
  }
  return make_image(
      std::string(SCENE),
      {.basemap = reinterpret_cast<game::gfx::ID3D11ShaderResourceView *>(
           scene.source.p)});
}

void forget_smoke() {
  gpu.smoke_map = gpu.next_smoke = gpu.air = gpu.next_air = {};
  warmed = 0;
  owed = shown = 0;
}

void let_go() {
  gpu.from = {};
  gpu.to = {};
  forget_smoke();
  ready.clear();
  scene_name.clear();
  if (scene.width > 16 && gpu.device) {
    target tiny;
    if (make_target(gpu.device, 16, 9, tiny))
      use_scene(std::move(tiny));
  }
}
} // namespace

CComPtr<ID3D11Device> game_device() {
  const game::gfx::GfxImage *base =
      game::db::xasset::DB_FindXAssetHeader(game::db::xasset::XAssetType::IMAGE,
                                            "img_t7_mod_preview", false, 0)
          .image;
  CComPtr<ID3D11Device> device;
  if (base && base->texture.basemap)
    reinterpret_cast<::ID3D11ShaderResourceView *>(base->texture.basemap)
        ->GetDevice(&device);
  return device;
}

// With its smaller versions, so that it stays smooth when it is drawn small.
texture_picture read_picture(ID3D11Device *device,
                             const std::filesystem::path &path,
                             const DXGI_FORMAT format, const bool half) {
  std::string data;
  if (!utils::io::read_file(path, &data))
    return {};
  utils::image::image image;
  try {
    image = utils::image::load_image(data);
  } catch (const std::exception &) {
    return {};
  }

  size_t width = image.width, height = image.height;
  std::vector<std::string> levels;
  std::vector<D3D11_SUBRESOURCE_DATA> sources;
  // Growing must not move the levels already pointed at.
  levels.reserve(16);
  levels.push_back(std::move(image.data));
  sources.push_back({levels[0].data(), static_cast<UINT>(width * 4), 0});
  if (half) {
    image.width = width / 2;
    image.height = height / 2;
  }
  while ((width > 1 || height > 1) && levels.size() < 16) {
    const auto &from = levels.back();
    const size_t next_width = std::max<size_t>(1, width / 2);
    const size_t next_height = std::max<size_t>(1, height / 2);
    std::string next(next_width * next_height * 4, '\0');
    for (size_t y = 0; y < next_height; ++y) {
      for (size_t x = 0; x < next_width; ++x) {
        for (size_t channel = 0; channel < 4; ++channel) {
          uint32_t sum = 0;
          for (const size_t row : {y * 2, std::min(y * 2 + 1, height - 1)})
            for (const size_t column : {x * 2, std::min(x * 2 + 1, width - 1)})
              sum += static_cast<uint8_t>(
                  from[(row * width + column) * 4 + channel]);
          next[(y * next_width + x) * 4 + channel] =
              static_cast<char>((sum + 2) / 4);
        }
      }
    }
    width = next_width;
    height = next_height;
    levels.push_back(std::move(next));
    sources.push_back({levels.back().data(), static_cast<UINT>(width * 4), 0});
  }

  if (half)
    sources.erase(sources.begin());

  const D3D11_TEXTURE2D_DESC desc{.Width = static_cast<UINT>(image.width),
                                  .Height = static_cast<UINT>(image.height),
                                  .MipLevels =
                                      static_cast<UINT>(sources.size()),
                                  .ArraySize = 1,
                                  .Format = format,
                                  .SampleDesc = {.Count = 1},
                                  .Usage = D3D11_USAGE_IMMUTABLE,
                                  .BindFlags = D3D11_BIND_SHADER_RESOURCE};
  CComPtr<ID3D11Texture2D> texture;
  CComPtr<ID3D11ShaderResourceView> view;
  if (FAILED(device->CreateTexture2D(&desc, sources.data(), &texture)) ||
      FAILED(device->CreateShaderResourceView(texture, nullptr, &view)))
    return {};
  return {.view = view,
          .width = static_cast<uint16_t>(image.width),
          .height = static_cast<uint16_t>(image.height)};
}

game::gfx::GfxImage *add_picture(const std::string &name,
                                 texture_picture from) {
  auto *made = make_image(
      name, {.basemap = reinterpret_cast<game::gfx::ID3D11ShaderResourceView *>(
                 from.view.p)});
  if (made) {
    made->width = from.width;
    made->height = from.height;
    // Kept by the image from here on.
    from.view.Detach();
  }
  return made;
}

game::db::xasset::ttf::TTFDef *find_font(const char *name) {
  const std::string_view asked = name ? name : "";
  if (!asked.starts_with(FONT_PREFIX) || asked.find("..") != asked.npos)
    return nullptr;
  std::scoped_lock lock(mutex);
  const std::string key(asked);
  if (const auto found = fonts.find(key); found != fonts.end())
    return found->second.get();
  std::string data;
  if (!utils::io::read_file(game::get_appdata_path() / "data" / "fonts" /
                                (key.substr(FONT_PREFIX.size()) + ".ttf"),
                            &data))
    return nullptr;
  // The game opens the file when it first draws with it, and never frees one it
  // did not load itself.
  auto font = std::make_unique<game::db::xasset::ttf::TTFDef>();
  font->name = _strdup(key.c_str());
  font->fileLen = static_cast<int32_t>(data.size());
  auto *copy = new char[data.size()];
  std::memcpy(copy, data.data(), data.size());
  font->file = copy;
  return fonts.emplace(key, std::move(font)).first->second.get();
}

game::gfx::GfxImage *find_image(const char *name) {
  const std::string_view asked = name ? name : "";
  if (asked != SCENE && !asked.starts_with(PREFIX) &&
      !asked.starts_with(ITEM_PREFIX))
    return nullptr;
  std::scoped_lock lock(mutex);
  const std::string key(asked);
  if (const auto found = images.find(key); found != images.end())
    return found->second;
  game::gfx::GfxImage *image = nullptr;
  if (asked == SCENE) {
    image = scene_image = make_scene_image();
  } else if (asked.starts_with(ITEM_PREFIX)) {
    image = load_still(key, game::get_appdata_path() / "data" / "armory" /
                                (key.substr(ITEM_PREFIX.size()) + ".png"));
  } else {
    image = load_still(key, file(key.substr(PREFIX.size()) + ".png"));
  }
  if (image)
    images[key] = image;
  return image;
}

void show(const std::string &name, const bool on_page) {
  std::scoped_lock lock(mutex);
  page = on_page;
  if (name.empty() && !wanted.empty())
    hidden_since = clock::now();
  wanted = name;
}

bool page_open() { return page; }

::ID3D11ShaderResourceView *current() {
  std::scoped_lock lock(mutex);
  return painted && !wanted.empty() ? scene.source.p : nullptr;
}

void draw(IDXGISwapChain *swap_chain) {
  std::scoped_lock lock(mutex);
  std::erase_if(retired, [](auto &old) { return ++old.second > 8; });
  if (failed || !scene_image)
    return;

  const auto now = clock::now();
  if (wanted.empty() || !game::com::Com_IsRunningUILevel()) {
    painted = false;
    if (gpu.to.plate && (now - hidden_since > KEEP_HIDDEN ||
                         !game::com::Com_IsRunningUILevel()))
      let_go();
    return;
  }

  if (!prepare(swap_chain)) {
    printf("[Menu scene] Not available on this graphics card\n");
    failed = true;
    return;
  }

  DXGI_SWAP_CHAIN_DESC desc{};
  swap_chain->GetDesc(&desc);
  const UINT height = std::clamp(desc.BufferDesc.Height, 16u, MAX_HEIGHT);
  const UINT width = std::max(16u, desc.BufferDesc.Width * height /
                                       std::max(1u, desc.BufferDesc.Height));
  if (scene.width != width || scene.height != height) {
    target made;
    if (!make_target(gpu.device, width, height, made))
      return;
    use_scene(std::move(made));
  }

  const int detail = std::clamp(quality.get_int(), 0, 2);
  if ((height <= 1080) != (ready_height <= 1080)) {
    ready.clear();
    scene_name.clear();
  }
  ready_height = height;
  load_next(height);
  if (const picture *next = find_ready(wanted); next && scene_name != wanted) {
    // Going back halfway through a fade turns it around instead of jumping.
    if (gpu.from.name == wanted && fade < 1) {
      std::swap(gpu.from, gpu.to);
      fade = 1 - fade;
    } else {
      gpu.from = std::move(gpu.to);
      gpu.to = *next;
      fade = gpu.from.plate ? 0.0f : 1.0f;
    }
    scene_name = wanted;
    painted = false;
  }
  if (!gpu.to.plate)
    return;

  const auto passed = now - last_frame;
  // Nothing changes in the still picture once it is there.
  if (painted && ((detail == 0 && fade >= 1 && painted_detail == 0) ||
                  passed < (detail == 1 ? 2 * FRAME : FRAME)))
    return;
  last_frame = now;
  const float step =
      std::min(std::chrono::duration<float>(passed).count(), 0.1f);
  seconds += step;
  if (fade < 1) {
    fade = std::min(1.0f, fade + std::min(step, FADE_STEP) / FADE_SECONDS);
  } else if (gpu.from.plate) {
    gpu.from = {};
  }

  const UINT smoke_height = detail > 1 ? 720 : 360;
  if (detail > 0 && (gpu.smoke_map.height != smoke_height ||
                     gpu.smoke_map.width != smoke_height * width / height)) {
    constexpr auto NUMBERS = DXGI_FORMAT_R16G16B16A16_FLOAT;
    const UINT air_height = smoke_height * 3 / 10;
    forget_smoke();
    if (!make_target(gpu.device, smoke_height * width / height, smoke_height,
                     gpu.smoke_map, NUMBERS) ||
        !make_target(gpu.device, smoke_height * width / height, smoke_height,
                     gpu.next_smoke, NUMBERS) ||
        !make_target(gpu.device, air_height * width / height, air_height,
                     gpu.air, NUMBERS) ||
        !make_target(gpu.device, air_height * width / height, air_height,
                     gpu.next_air, NUMBERS)) {
      forget_smoke();
      return;
    }
  }

  const float eased = fade * fade * (3 - 2 * fade);
  constants values{.old_mood = mood_of(gpu.from.name),
                   .new_mood = mood_of(gpu.to.name),
                   .time = static_cast<float>(seconds) + 100,
                   .fade = eased,
                   .detail = static_cast<float>(detail)};
  CComPtr<ID3DDeviceContextState> game_state;
  gpu.context->SwapDeviceContextState(gpu.own_state, &game_state);
  if (detail > 0)
    move_smoke(values, step, detail > 1);
  values.shown = shown;
  pass(gpu.compose, scene,
       {gpu.from.plate, gpu.from.mask, gpu.to.plate, gpu.to.mask,
        gpu.smoke_map.source, gpu.air.source},
       values);
  gpu.context->ClearState();
  gpu.context->SwapDeviceContextState(game_state, nullptr);
  painted = true;
  painted_detail = detail;
}

void release() {
  std::scoped_lock lock(mutex);
  failed = true;
  painted = false;
  gpu = {};
}

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("menu_scene");

  void post_unpack() override {
    shaders = std::async(std::launch::async, [] {
                return shader_code{.corner = compile("corner", "vs_5_0"),
                                   .flow = compile("flow", "ps_5_0"),
                                   .squeeze = compile("squeeze", "ps_5_0"),
                                   .pressure = compile("pressure", "ps_5_0"),
                                   .settle = compile("settle", "ps_5_0"),
                                   .smoke = compile("smoke", "ps_5_0"),
                                   .compose = compile("compose", "ps_5_0")};
              }).share();
    quality = game::register_dvar_int(
        "trapshack_menuEffects", 2, 0, 2, game::DvarFlags{.archive = 1},
        "Menu background: 0 = still, 1 = light effects, 2 = full effects");
  }
};
} // namespace menu_scene

REGISTER_COMPONENT(menu_scene::component)
