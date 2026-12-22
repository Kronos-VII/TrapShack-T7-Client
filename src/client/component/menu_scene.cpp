#include <std_include.hpp>

#include "menu_scene.hpp"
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
constexpr float FADE_SECONDS = 0.35f;
// Smoother than any eye can tell, however fast the menu itself runs.
constexpr auto FRAME = std::chrono::microseconds(8000);
constexpr auto KEEP_HIDDEN = std::chrono::seconds(4);
constexpr UINT MAX_HEIGHT = 2160;

constexpr const char SHADER[] = R"(
cbuffer scene : register(b0) {
  float4 mood_old;   // smoke, red, embers, light
  float4 mood_new;
  float2 size;
  float time;
  float fade;
  float detail;      // 0 still, 1 low, 2 high
  float3 unused;
};
Texture2D<float4> plate_old : register(t0);
Texture2D<float4> mask_old : register(t1);
Texture2D<float4> plate_new : register(t2);
Texture2D<float4> mask_new : register(t3);
Texture2D<float4> smoke_map : register(t4);
SamplerState smooth_clamp : register(s0);

float4 corner(uint id : SV_VertexID) : SV_Position {
  return float4(id == 2 ? 3 : -1, id == 1 ? 3 : -1, 0, 1);
}

float hash(float3 p) {
  p = frac(p * float3(0.1031, 0.1030, 0.0973));
  p += dot(p, p.yxz + 33.33);
  return frac((p.x + p.y) * p.z);
}
float2 hash2(float2 p) {
  return float2(hash(float3(p, 7.3)), hash(float3(p, 19.7)));
}
float noise(float3 p) {
  float3 i = floor(p), f = frac(p);
  f = f * f * f * (f * (f * 6 - 15) + 10);
  float2 e = float2(0, 1);
  return lerp(
      lerp(lerp(hash(i), hash(i + e.yxx), f.x),
           lerp(hash(i + e.xyx), hash(i + e.yyx), f.x), f.y),
      lerp(lerp(hash(i + e.xxy), hash(i + e.yxy), f.x),
           lerp(hash(i + e.xyy), hash(i + e.yyy), f.x), f.y), f.z);
}
float cloud(float3 p, int octaves) {
  float sum = 0, scale = 0.5, total = 0;
  for (int i = 0; i < octaves; i++) {
    sum += scale * noise(p);
    total += scale;
    // Turned each time, so that no grid shows.
    p = float3(1.62 * p.x + 1.18 * p.y, 1.62 * p.y - 1.18 * p.x, p.z * 1.35) + 17.1;
    scale *= 0.5;
  }
  return sum / total;
}

// Small on purpose: smoke has no sharp edges to lose.
float4 smoke(float4 position : SV_Position) : SV_Target {
  float2 p = position.xy / size * float2(size.x / size.y, 1);
  int octaves = detail > 1.5 ? 5 : 3;
  float t = time;
  // The air itself, slowly turning. It bends everything that drifts in it.
  float2 air = float2(cloud(float3(p * 1.5 + float2(t * 0.010, t * 0.022), t * 0.026), 3),
                      cloud(float3(p * 1.5 + float2(5.2 - t * 0.012, t * 0.018 + 1.3), t * 0.022), 3)) - 0.5;
  float2 bend = p + air * 0.95;
  float2 curl = float2(cloud(float3(bend * 2.7 + float2(t * 0.012, t * 0.045), t * 0.040), 3),
                       cloud(float3(bend * 2.7 + float2(9.1, t * 0.040 + 2.8), t * 0.036), 3)) - 0.5;
  float2 near = p + air * 0.55 + curl * 0.62;

  float fog = cloud(float3(bend * float2(1.1, 1.7) + float2(t * 0.014, t * 0.010), t * 0.018), 3);
  float dark = cloud(float3(near * float2(2.0, 2.4) + float2(-t * 0.016, t * 0.042), t * 0.030), octaves);
  float red = cloud(float3(near * float2(2.5, 2.9) + float2(t * 0.020 + 3.7, t * 0.055), t * 0.038 + 40), octaves);
  // Thin wisps along the folds.
  float wisp = 1 - abs(2 * cloud(float3(near * 3.4 + float2(t * 0.018, t * 0.060), t * 0.044 + 80), octaves) - 1);
  return float4(smoothstep(0.34, 0.78, fog), smoothstep(0.44, 0.80, dark),
                smoothstep(0.47, 0.82, red), pow(saturate(wisp), 7));
}

float embers(float2 pixel, float amount) {
  float sum = 0, unit = size.y / 1080;
  int layers = detail > 1.5 ? 3 : 1;
  for (int i = 0; i < layers; i++) {
    float cell = (190 + 70 * i) * unit;
    float2 p = pixel / cell;
    p.y += time * (0.075 + 0.028 * i);
    p.x += sin(time * 0.11 + i * 2.1) * 0.22 + i * 0.37;
    float2 id = floor(p);
    float2 a = hash2(id + i * 57), b = hash2(id + 31.7 + i * 91);
    if (a.x > 0.42 * amount)
      continue;
    float phase = b.x * 6.283;
    float2 at = 0.3 + 0.4 * b +
                0.13 * float2(sin(time * (0.35 + a.y * 0.3) + phase), cos(time * (0.27 + b.y * 0.25) + phase));
    float2 away = (frac(p) - at) * cell / unit;
    float grain = lerp(0.8, 1.9, a.y * a.y);
    float r = length(away * float2(1.15, 0.85));
    float life = 0.5 + 0.5 * sin(time * (0.22 + 0.22 * b.y) + phase * 3);
    float spark = 1.4 * smoothstep(grain + 0.9, grain - 0.5, r) + 0.30 * exp(-r * r / (grain * grain * 16));
    sum += spark * life * life * (0.45 + 0.55 * b.x);
  }
  return sum;
}

float3 paint(Texture2D<float4> plate, Texture2D<float4> guide, float4 mood, float2 uv, float2 pixel, float4 s) {
  float2 inside = saturate(uv);
  float outside = saturate(max(abs(uv.x - inside.x), abs(uv.y - inside.y)) * 90);
  float2 full;
  plate.GetDimensions(full.x, full.y);
  // The version of the picture closest to the size of the screen, so that it
  // neither shimmers nor blurs.
  float sharp = max(0, log2(full.x / min(size.x, size.y * 16 / 9)));
  float wide = log2(full.x / 2560);
  float3 still = plate.SampleLevel(smooth_clamp, inside, sharp).rgb;
  // Wider or taller screens carry on with the edge of the picture, out of focus.
  still = lerp(still, plate.SampleLevel(smooth_clamp, inside, 6 + wide).rgb * 0.6, outside);
  if (detail < 0.5)
    return still;

  float3 m = guide.SampleLevel(smooth_clamp, inside, 0).rgb;
  m = lerp(m, float3(0.5 * inside.y, 0, 0), outside);
  // The light around each spot, which is what makes smoke belong there.
  float3 light = plate.SampleLevel(smooth_clamp, inside, 5.5 + wide).rgb * 0.65 +
                 plate.SampleLevel(smooth_clamp, inside, 7.5 + wide).rgb * 0.55;
  float level = dot(light, float3(0.35, 0.45, 0.2));
  float dark_part = 1 - smoothstep(0.10, 0.55, max(still.r, max(still.g, still.b)));

  float veil = m.r * mood.x;
  // Smoke already in the picture thickens and thins instead of standing still.
  float3 color = still * (1 + (s.y - 0.42) * 0.55 * m.r * (0.35 + 0.65 * dark_part));

  float body = saturate(s.x * 0.34 + s.y * 0.72) * veil;
  float3 charcoal = float3(0.105, 0.098, 0.104) * (0.55 + 2.6 * level) + light * 0.42;
  color = lerp(color, color * 0.72 + charcoal, body * 0.72);
  float low = smoothstep(0.35, 1.0, inside.y);
  float glowing = (s.z * 0.75 + s.w * 0.42 * s.y) * veil * mood.y;
  color += (float3(0.36, 0.017, 0.026) * (0.30 + 0.70 * low) + light * float3(0.75, 0.30, 0.32)) * glowing * 0.62;
  color += float3(0.17, 0.155, 0.16) * s.w * s.x * veil * 0.30;

  // Light breathes over many seconds, never in step.
  float breath = noise(float3(time * 0.33, 3.1, 0)) - 0.5;
  float flutter = noise(float3(time * 0.8, 9.4, 0)) - 0.5;
  color += color * m.g * breath * 0.42 * mood.w;
  color += color * m.b * (flutter * 0.38 + 0.05) * mood.w;
  float halo = guide.SampleLevel(smooth_clamp, inside, 4).g;
  color += float3(0.30, 0.014, 0.022) * halo * (0.30 + breath * 0.55) * (0.5 + 0.8 * s.x) * mood.w;

  float spark = embers(pixel, mood.z) * saturate(0.25 + m.r * 1.6) * saturate(0.25 + 1.1 * inside.y);
  color += spark * float3(1.0, 0.13, 0.07);
  return color;
}

float4 compose(float4 position : SV_Position) : SV_Target {
  float2 uv = position.xy / size;
  float4 s = smoke_map.SampleLevel(smooth_clamp, uv, 0);
  // The whole picture always fits, whatever the shape of the screen.
  float shape = size.x / size.y / (16.0 / 9.0);
  uv = (uv - 0.5) * float2(max(shape, 1), max(1 / shape, 1)) + 0.5;
  float3 color = paint(plate_new, mask_new, mood_new, uv, position.xy, s);
  if (fade < 1)
    color = lerp(paint(plate_old, mask_old, mood_old, uv, position.xy, s), color, fade);
  // Breaks up steps between nearly black tones.
  color += (hash(float3(position.xy, frac(time) * 61)) - 0.5) / 255;
  return float4(color, 1);
}
)";

struct mood {
  float smoke, red, embers, light;
};
struct constants {
  mood old_mood, new_mood;
  float width, height, time, fade, detail, unused[3];
};
static_assert(sizeof(constants) % 16 == 0);

mood mood_of(const std::string &name) {
  if (name == "zombies")
    return {.smoke = 1.25f, .red = 1.0f, .embers = 0.8f, .light = 1.0f};
  if (name == "multiplayer")
    return {.smoke = 0.8f, .red = 0.85f, .embers = 0.6f, .light = 0.7f};
  if (name == "campaign")
    return {.smoke = 1.1f, .red = 0.7f, .embers = 0.45f, .light = 0.7f};
  if (name == "backdrop")
    return {.smoke = 0.9f, .red = 0.7f, .embers = 0.35f, .light = 0.0f};
  return {.smoke = 1.0f, .red = 1.0f, .embers = 0.8f, .light = 0.9f};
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
  CComPtr<ID3D11PixelShader> smoke, compose;
  CComPtr<ID3D11Buffer> constants;
  CComPtr<ID3D11SamplerState> sampler;
  target smoke_map;
  picture from, to;
};

struct decoded {
  std::string name;
  utils::image::image plate, mask;
};

// Drawing happens on one thread, scripts and lookups on others.
std::mutex mutex;
std::string wanted;
std::string loading;
std::optional<decoded> loaded;
std::unordered_set<std::string> broken;
std::unordered_map<std::string, game::gfx::GfxImage *> images;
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
  CComPtr<ID3DBlob> corner, smoke, compose;
};
std::shared_future<shader_code> shaders;

bool make_target(ID3D11Device *device, const UINT width, const UINT height,
                 target &result) {
  target made{.width = width, .height = height};
  const D3D11_TEXTURE2D_DESC desc{
      .Width = width,
      .Height = height,
      .MipLevels = 1,
      .ArraySize = 1,
      .Format = DXGI_FORMAT_R8G8B8A8_UNORM,
      .SampleDesc = {.Count = 1},
      .Usage = D3D11_USAGE_DEFAULT,
      .BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE};
  const std::vector<uint32_t> black(static_cast<size_t>(width) * height,
                                    0xFF000000);
  const D3D11_SUBRESOURCE_DATA data{.pSysMem = black.data(),
                                    .SysMemPitch = width * 4};
  if (FAILED(device->CreateTexture2D(&desc, &data, &made.texture)) ||
      FAILED(device->CreateRenderTargetView(made.texture, nullptr,
                                            &made.view)) ||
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
        reinterpret_cast<game::gfx::ID3D11ShaderResourceView *>(
            scene.source.p);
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
  if (!code.corner || !code.smoke || !code.compose ||
      FAILED(swap_chain->GetDevice(IID_PPV_ARGS(&gpu.device))) ||
      FAILED(gpu.device.QueryInterface(&device)))
    return false;
  gpu.device->GetImmediateContext(&context);
  if (FAILED(context.QueryInterface(&gpu.context)))
    return false;

  const D3D_FEATURE_LEVEL level = device->GetFeatureLevel();
  const UINT flags = (device->GetCreationFlags() &
                      D3D11_CREATE_DEVICE_SINGLETHREADED)
                         ? D3D11_1_CREATE_DEVICE_CONTEXT_STATE_SINGLETHREADED
                         : 0;
  const D3D11_BUFFER_DESC buffer{.ByteWidth = sizeof(constants),
                                 .Usage = D3D11_USAGE_DEFAULT,
                                 .BindFlags = D3D11_BIND_CONSTANT_BUFFER};
  const D3D11_SAMPLER_DESC sampler{
      .Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR,
      .AddressU = D3D11_TEXTURE_ADDRESS_CLAMP,
      .AddressV = D3D11_TEXTURE_ADDRESS_CLAMP,
      .AddressW = D3D11_TEXTURE_ADDRESS_CLAMP,
      .ComparisonFunc = D3D11_COMPARISON_NEVER,
      .MaxLOD = D3D11_FLOAT32_MAX};
  return SUCCEEDED(device->CreateDeviceContextState(
             flags, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device),
             nullptr, &gpu.own_state)) &&
         SUCCEEDED(gpu.device->CreateBuffer(&buffer, nullptr,
                                            &gpu.constants)) &&
         SUCCEEDED(gpu.device->CreateSamplerState(&sampler, &gpu.sampler)) &&
         SUCCEEDED(gpu.device->CreateVertexShader(
             code.corner->GetBufferPointer(), code.corner->GetBufferSize(),
             nullptr, &gpu.corner)) &&
         SUCCEEDED(gpu.device->CreatePixelShader(
             code.smoke->GetBufferPointer(), code.smoke->GetBufferSize(),
             nullptr, &gpu.smoke)) &&
         SUCCEEDED(gpu.device->CreatePixelShader(
             code.compose->GetBufferPointer(), code.compose->GetBufferSize(),
             nullptr, &gpu.compose));
}

CComPtr<ID3D11ShaderResourceView> upload(const utils::image::image &image) {
  const D3D11_TEXTURE2D_DESC desc{
      .Width = static_cast<UINT>(image.width),
      .Height = static_cast<UINT>(image.height),
      .ArraySize = 1,
      .Format = DXGI_FORMAT_R8G8B8A8_UNORM,
      .SampleDesc = {.Count = 1},
      .Usage = D3D11_USAGE_DEFAULT,
      .BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET,
      .MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS};
  CComPtr<ID3D11Texture2D> texture;
  CComPtr<ID3D11ShaderResourceView> view;
  if (FAILED(gpu.device->CreateTexture2D(&desc, nullptr, &texture)) ||
      FAILED(gpu.device->CreateShaderResourceView(texture, nullptr, &view)))
    return {};
  gpu.context->UpdateSubresource(texture, 0, nullptr, image.data.data(),
                                 static_cast<UINT>(image.width * 4), 0);
  gpu.context->GenerateMips(view);
  return view;
}

// Reading a picture takes a moment, so the old one stays up meanwhile.
void load(const std::string &name) {
  loading = name;
  std::thread([name] {
    std::optional<decoded> result;
    try {
      std::string plate, mask;
      if (utils::io::read_file(file(name + ".jpg"), &plate) &&
          utils::io::read_file(file(name + "_mask.png"), &mask))
        result = decoded{.name = name,
                         .plate = utils::image::load_image(plate),
                         .mask = utils::image::load_image(mask)};
    } catch (const std::exception &) {
      result.reset();
    }
    std::scoped_lock lock(mutex);
    if (!result) {
      printf("[Menu scene] No picture for %s\n", name.c_str());
      broken.insert(name);
    }
    loaded = std::move(result);
    loading.clear();
  }).detach();
}

void pass(ID3D11PixelShader *shader, const target &into,
          const std::array<ID3D11ShaderResourceView *, 5> &sources,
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

void let_go() {
  gpu.from = {};
  gpu.to = {};
  gpu.smoke_map = {};
  loaded.reset();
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
      game::db::xasset::DB_FindXAssetHeader(
          game::db::xasset::XAssetType::IMAGE, "img_t7_mod_preview", false, 0)
          .image;
  CComPtr<ID3D11Device> device;
  if (base && base->texture.basemap)
    reinterpret_cast<::ID3D11ShaderResourceView *>(base->texture.basemap)
        ->GetDevice(&device);
  return device;
}

// With its smaller versions, so that it stays smooth when it is drawn small.
texture_picture read_picture(ID3D11Device *device, const std::filesystem::path &path,
                     const DXGI_FORMAT format) {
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
    sources.push_back(
        {levels.back().data(), static_cast<UINT>(width * 4), 0});
  }

  const D3D11_TEXTURE2D_DESC desc{
      .Width = static_cast<UINT>(image.width),
      .Height = static_cast<UINT>(image.height),
      .MipLevels = static_cast<UINT>(levels.size()),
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

game::gfx::GfxImage *add_picture(const std::string &name, texture_picture from) {
  auto *made = make_image(
      name,
      {.basemap = reinterpret_cast<game::gfx::ID3D11ShaderResourceView *>(
           from.view.p)});
  if (made) {
    made->width = from.width;
    made->height = from.height;
    // Kept by the image from here on.
    from.view.Detach();
  }
  return made;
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

void show(const std::string &name) {
  std::scoped_lock lock(mutex);
  if (name.empty() && !wanted.empty())
    hidden_since = clock::now();
  wanted = name;
}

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
  const UINT width =
      std::max(16u, desc.BufferDesc.Width * height /
                        std::max(1u, desc.BufferDesc.Height));
  if (scene.width != width || scene.height != height) {
    target made;
    if (!make_target(gpu.device, width, height, made))
      return;
    use_scene(std::move(made));
  }

  const int detail = std::clamp(quality.get_int(), 0, 2);
  if (scene_name != wanted && loading.empty() && !broken.contains(wanted)) {
    if (!loaded || loaded->name != wanted)
      load(wanted);
  }
  if (loaded && loaded->name == wanted && scene_name != wanted) {
    picture next{.name = loaded->name,
                 .plate = upload(loaded->plate),
                 .mask = upload(loaded->mask)};
    loaded.reset();
    if (!next.plate || !next.mask) {
      broken.insert(wanted);
      return;
    }
    gpu.from = std::move(gpu.to);
    gpu.to = std::move(next);
    fade = gpu.from.plate ? 0.0f : 1.0f;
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
    fade = std::min(1.0f, fade + step / FADE_SECONDS);
  } else if (gpu.from.plate) {
    gpu.from = {};
  }

  const UINT smoke_height = detail > 1 ? 288 : 180;
  if (detail > 0 && gpu.smoke_map.height != smoke_height) {
    gpu.smoke_map = {};
    if (!make_target(gpu.device, smoke_height * width / height, smoke_height,
                     gpu.smoke_map))
      return;
  }

  const float eased = fade * fade * (3 - 2 * fade);
  const constants values{.old_mood = mood_of(gpu.from.name),
                         .new_mood = mood_of(gpu.to.name),
                         .time = static_cast<float>(seconds) + 100,
                         .fade = eased,
                         .detail = static_cast<float>(detail)};
  CComPtr<ID3DDeviceContextState> game_state;
  gpu.context->SwapDeviceContextState(gpu.own_state, &game_state);
  if (detail > 0)
    pass(gpu.smoke, gpu.smoke_map, {}, values);
  pass(gpu.compose, scene,
       {gpu.from.plate, gpu.from.mask, gpu.to.plate, gpu.to.mask,
        gpu.smoke_map.source},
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

struct component final : client_component {
  DEFINE_COMPONENT_NAME("menu_scene");

  void post_unpack() override {
    shaders = std::async(std::launch::async, [] {
                return shader_code{.corner = compile("corner", "vs_5_0"),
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
