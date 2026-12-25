#include <std_include.hpp>

#include "menu_scene.hpp"
#include "menu_tint.hpp"

#include <game/game.hpp>

#include <d3d11_1.h>
#include <d3dcompiler.h>

#pragma comment(lib, "d3dcompiler.lib")

namespace menu_tint {
namespace {
constexpr const char SHADER[] = R"(
Texture2D<float4> picture : register(t0);
Texture2D<float4> scene : register(t1);
SamplerState between : register(s0);

float4 corner(uint id : SV_VertexID) : SV_Position {
  // Clockwise, or it is culled as a back face.
  return float4(id == 2 ? 3 : -1, id == 1 ? 3 : -1, 0, 1);
}

float4 tint(float4 position : SV_Position) : SV_Target {
  float4 color = picture.Load(int3(position.xy, 0));
  float high = max(color.r, max(color.g, color.b));
  float low = min(color.r, min(color.g, color.b));
  float range = high - low;
  // Orange: red leads, green follows, blue is last.
  if (range < 0.02 || color.r < high || color.b > color.g)
    return color;
  float2 size;
  scene.GetDimensions(size.x, size.y);
  if (size.x > 0) {
    float2 full;
    picture.GetDimensions(full.x, full.y);
    float3 behind = scene.SampleLevel(between, position.xy / full, 0).rgb;
    if (all(abs(behind - color.rgb) < 0.05))
      return color;
  }
  float hue = 60 * (color.g - color.b) / range;
  float amount = smoothstep(3, 10, hue) * (1 - smoothstep(44, 57, hue)) *
                 smoothstep(0.3, 0.65, range / high);
  // The same brightness and strength at the hue of #E50914.
  float3 red = float3(high, low, low + range * 0.05);
  return float4(lerp(color.rgb, red, amount), color.a);
}
)";

struct resources {
  CComPtr<ID3D11Device> device;
  CComPtr<ID3D11DeviceContext1> context;
  CComPtr<ID3DDeviceContextState> own_state;
  CComPtr<ID3D11VertexShader> vertex_shader;
  CComPtr<ID3D11PixelShader> pixel_shader;
  CComPtr<ID3D11Texture2D> copy;
  CComPtr<ID3D11ShaderResourceView> copy_view;
  D3D11_TEXTURE2D_DESC copy_desc{};
};
resources gpu;
bool failed = false;

CComPtr<ID3DBlob> compile(const char *entry, const char *target) {
  CComPtr<ID3DBlob> code;
  D3DCompile(SHADER, sizeof(SHADER) - 1, nullptr, nullptr, nullptr, entry,
             target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, nullptr);
  return code;
}

bool prepare(IDXGISwapChain *swap_chain) {
  if (gpu.pixel_shader)
    return true;
  CComPtr<ID3D11Device1> device;
  CComPtr<ID3D11DeviceContext> context;
  if (FAILED(swap_chain->GetDevice(IID_PPV_ARGS(&gpu.device))) ||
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
  const auto vertex = compile("corner", "vs_5_0");
  const auto pixel = compile("tint", "ps_5_0");
  return vertex && pixel &&
         SUCCEEDED(device->CreateDeviceContextState(
             flags, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device),
             nullptr, &gpu.own_state)) &&
         SUCCEEDED(device->CreateVertexShader(vertex->GetBufferPointer(),
                                              vertex->GetBufferSize(), nullptr,
                                              &gpu.vertex_shader)) &&
         SUCCEEDED(device->CreatePixelShader(pixel->GetBufferPointer(),
                                             pixel->GetBufferSize(), nullptr,
                                             &gpu.pixel_shader));
}

bool prepare_copy(ID3D11Texture2D *picture) {
  D3D11_TEXTURE2D_DESC desc{};
  picture->GetDesc(&desc);
  if (desc.SampleDesc.Count != 1)
    return false;
  if (gpu.copy_view && desc.Width == gpu.copy_desc.Width &&
      desc.Height == gpu.copy_desc.Height &&
      desc.Format == gpu.copy_desc.Format)
    return true;
  gpu.copy_view.Release();
  gpu.copy.Release();
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Usage = D3D11_USAGE_DEFAULT;
  desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
  desc.CPUAccessFlags = 0;
  desc.MiscFlags = 0;
  gpu.copy_desc = desc;
  return SUCCEEDED(gpu.device->CreateTexture2D(&desc, nullptr, &gpu.copy)) &&
         SUCCEEDED(gpu.device->CreateShaderResourceView(gpu.copy, nullptr,
                                                        &gpu.copy_view));
}
} // namespace

void draw(IDXGISwapChain *swap_chain, ID3D11ShaderResourceView *scene) {
  // During a match only while a page covers it.
  if (failed ||
      (!game::com::Com_IsRunningUILevel() && !menu_scene::page_open()))
    return;

  // Taken anew each frame: a kept reference would block resizing.
  CComPtr<ID3D11Texture2D> picture;
  CComPtr<ID3D11RenderTargetView> target;
  if (!prepare(swap_chain) ||
      FAILED(swap_chain->GetBuffer(0, IID_PPV_ARGS(&picture))) ||
      !prepare_copy(picture) ||
      FAILED(gpu.device->CreateRenderTargetView(picture, nullptr, &target))) {
    failed = true;
    game::com::Com_Printf(game::consoleChannel_e::CHANNEL_DONT_FILTER,
                          game::consoleLabel_e::DEFAULT,
                          "Menu tint unavailable (%d%d%d%d%d%d%d)\n",
                          !!gpu.device, !!gpu.context, !!gpu.own_state,
                          !!gpu.vertex_shader, !!gpu.pixel_shader, !!gpu.copy,
                          !!gpu.copy_view);
    release();
    return;
  }

  // The game's own state is put back untouched afterwards.
  CComPtr<ID3DDeviceContextState> game_state;
  gpu.context->SwapDeviceContextState(gpu.own_state, &game_state);
  gpu.context->CopyResource(gpu.copy, picture);

  const D3D11_VIEWPORT viewport{
      .Width = static_cast<float>(gpu.copy_desc.Width),
      .Height = static_cast<float>(gpu.copy_desc.Height),
      .MaxDepth = 1.0f};
  ID3D11RenderTargetView *targets[]{target};
  ID3D11ShaderResourceView *sources[]{gpu.copy_view, scene};
  gpu.context->OMSetRenderTargets(1, targets, nullptr);
  gpu.context->RSSetViewports(1, &viewport);
  gpu.context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  gpu.context->VSSetShader(gpu.vertex_shader, nullptr, 0);
  gpu.context->PSSetShader(gpu.pixel_shader, nullptr, 0);
  gpu.context->PSSetShaderResources(0, 2, sources);
  gpu.context->Draw(3, 0);
  gpu.context->ClearState();
  gpu.context->SwapDeviceContextState(game_state, nullptr);
}

void release() { gpu = {}; }
} // namespace menu_tint
