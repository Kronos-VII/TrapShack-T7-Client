#include <std_include.hpp>

#include "scheduler.hpp"
#include <loader/component_loader.hpp>

#include "gamepad.hpp"
#include "gpu.hpp"
#include "imgui_overlay.hpp"
#include "menu_scene.hpp"
#include "menu_tint.hpp"
#include "workshop/workshop.hpp"

#include <utils/concurrency.hpp>
#include <utils/hook.hpp>

#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>

#include <Xinput.h>

#include <utils/io.hpp>

// Declared in imgui_impl_win32.cpp but guarded by #if 0 in the header
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg,
                                              WPARAM wParam, LPARAM lParam);

namespace imgui_overlay {
namespace {
utils::concurrency::container<download_state> state_{};
utils::hook::detour present_hook{};
bool imgui_initialized{false};
HWND game_hwnd{nullptr};
WNDPROC original_wndproc{nullptr};

// Confirmation dialog state
struct confirm_state {
  bool active{false};
  uint32_t number{};
  confirmation_labels labels;
  std::string title;
  std::string message;
  std::function<void()> on_yes;
  std::function<void()> on_no;
};
utils::concurrency::container<confirm_state> confirm_{};

// Forward declaration
LRESULT CALLBACK wndproc_stub(HWND hwnd, UINT msg, WPARAM wparam,
                              LPARAM lparam);

void apply_cod_theme() {
  auto &style = ImGui::GetStyle();

  // Rounding & spacing
  style.WindowRounding = 4.0f;
  style.FrameRounding = 3.0f;
  style.GrabRounding = 2.0f;
  style.WindowPadding = ImVec2(16.f, 12.f);
  style.FramePadding = ImVec2(8.f, 5.f);
  style.ItemSpacing = ImVec2(10.f, 8.f);
  style.WindowBorderSize = 1.0f;
  style.FrameBorderSize = 0.0f;
  style.WindowTitleAlign = ImVec2(0.5f, 0.5f);

  // The red of the launcher
  constexpr auto red_hi = ImVec4(0.96f, 0.08f, 0.13f, 1.00f);
  constexpr auto red_mid = ImVec4(0.80f, 0.03f, 0.07f, 1.00f);
  constexpr auto red_lo = ImVec4(0.62f, 0.03f, 0.06f, 1.00f);
  constexpr auto red_dim = ImVec4(0.36f, 0.03f, 0.05f, 1.00f);

  constexpr auto bg_dark = ImVec4(0.06f, 0.06f, 0.07f, 0.94f);
  constexpr auto bg_panel = ImVec4(0.09f, 0.09f, 0.10f, 1.00f);
  constexpr auto bg_frame = ImVec4(0.12f, 0.12f, 0.14f, 1.00f);
  constexpr auto border_col = ImVec4(0.50f, 0.05f, 0.08f, 0.60f);

  constexpr auto text_main = ImVec4(0.93f, 0.93f, 0.93f, 1.00f);
  constexpr auto text_dim = ImVec4(0.55f, 0.55f, 0.55f, 1.00f);

  auto *c = style.Colors;

  // Backgrounds
  c[ImGuiCol_WindowBg] = bg_dark;
  c[ImGuiCol_PopupBg] = bg_panel;
  c[ImGuiCol_ChildBg] = ImVec4(0.f, 0.f, 0.f, 0.f);

  // Title bar
  c[ImGuiCol_TitleBg] = ImVec4(0.08f, 0.05f, 0.06f, 1.00f);
  c[ImGuiCol_TitleBgActive] = ImVec4(0.20f, 0.03f, 0.05f, 1.00f);
  c[ImGuiCol_TitleBgCollapsed] = ImVec4(0.06f, 0.06f, 0.06f, 0.80f);

  // Borders
  c[ImGuiCol_Border] = border_col;
  c[ImGuiCol_BorderShadow] = ImVec4(0.f, 0.f, 0.f, 0.f);

  // Text
  c[ImGuiCol_Text] = text_main;
  c[ImGuiCol_TextDisabled] = text_dim;

  // Frames (input boxes, progress bar bg)
  c[ImGuiCol_FrameBg] = bg_frame;
  c[ImGuiCol_FrameBgHovered] = ImVec4(0.16f, 0.12f, 0.13f, 1.00f);
  c[ImGuiCol_FrameBgActive] = ImVec4(0.22f, 0.10f, 0.12f, 1.00f);

  // Buttons
  c[ImGuiCol_Button] = red_lo;
  c[ImGuiCol_ButtonHovered] = red_mid;
  c[ImGuiCol_ButtonActive] = red_hi;

  // Headers (collapsing, selectable)
  c[ImGuiCol_Header] = red_dim;
  c[ImGuiCol_HeaderHovered] = red_lo;
  c[ImGuiCol_HeaderActive] = red_mid;

  // Scroll bar
  c[ImGuiCol_ScrollbarBg] = ImVec4(0.05f, 0.05f, 0.05f, 0.60f);
  c[ImGuiCol_ScrollbarGrab] = red_dim;
  c[ImGuiCol_ScrollbarGrabHovered] = red_lo;
  c[ImGuiCol_ScrollbarGrabActive] = red_mid;

  // Separator
  c[ImGuiCol_Separator] = ImVec4(0.40f, 0.06f, 0.09f, 0.50f);
  c[ImGuiCol_SeparatorHovered] = red_lo;
  c[ImGuiCol_SeparatorActive] = red_mid;

  // Check / slider
  c[ImGuiCol_CheckMark] = red_hi;
  c[ImGuiCol_SliderGrab] = red_mid;
  c[ImGuiCol_SliderGrabActive] = red_hi;

  // Progress bar fill uses PlotHistogram
  c[ImGuiCol_PlotHistogram] = red_hi;
  c[ImGuiCol_PlotHistogramHovered] = ImVec4(1.00f, 0.25f, 0.29f, 1.00f);

  // Resize grip
  c[ImGuiCol_ResizeGrip] = red_dim;
  c[ImGuiCol_ResizeGripHovered] = red_lo;
  c[ImGuiCol_ResizeGripActive] = red_mid;

  // Tabs (override default blue)
  c[ImGuiCol_Tab] = ImVec4(0.14f, 0.08f, 0.09f, 1.00f);
  c[ImGuiCol_TabHovered] = red_mid;
  c[ImGuiCol_TabSelected] = red_lo;
  c[ImGuiCol_TabDimmed] = ImVec4(0.08f, 0.05f, 0.06f, 1.00f);
  c[ImGuiCol_TabDimmedSelected] = ImVec4(0.18f, 0.08f, 0.10f, 1.00f);

  // Nav / selection highlight
  c[ImGuiCol_NavHighlight] = red_hi;
  c[ImGuiCol_NavWindowingHighlight] = ImVec4(1.00f, 1.00f, 1.00f, 0.70f);
  c[ImGuiCol_NavWindowingDimBg] = ImVec4(0.80f, 0.80f, 0.80f, 0.20f);

  // Modal dim
  c[ImGuiCol_ModalWindowDimBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.55f);

  // Plot lines
  c[ImGuiCol_PlotLines] = red_mid;
  c[ImGuiCol_PlotLinesHovered] = red_hi;

  // Drag/drop target
  c[ImGuiCol_DragDropTarget] = red_hi;
  c[ImGuiCol_TextSelectedBg] = ImVec4(0.96f, 0.08f, 0.13f, 0.35f);
}

void answer_confirmation(const confirm_state &question, const bool yes) {
  confirm_.access([&](confirm_state &state) {
    if (state.number == question.number)
      state = {};
  });
  if (const auto &answer = yes ? question.on_yes : question.on_no)
    answer();
}

// Missing on some systems, then the built-in one is used.
ImFont *prompt_font{};

// A and B, or Cross and Circle. The box can appear in the middle of a press,
// so they only count after everything was let go for a moment.
std::optional<bool> read_controller_answer(const uint32_t question) {
  static uint32_t last_question{};
  static std::chrono::steady_clock::time_point armed_at{};
  static bool armed{};
  const auto now = std::chrono::steady_clock::now();
  const uint16_t buttons = gamepad::pressed_buttons();
  if (std::exchange(last_question, question) != question) {
    armed = false;
    armed_at = now + 600ms;
  }
  if (!buttons)
    armed = now >= armed_at;
  else if (armed && buttons & (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B))
    return (buttons & XINPUT_GAMEPAD_B) == 0;
  return std::nullopt;
}

void render_confirmation() {
  const auto cstate = confirm_.copy();
  gamepad::hold(cstate.active);
  if (!cstate.active)
    return;
  const bool controller = gamepad::is_connected();
  if (controller) {
    if (const auto answer = read_controller_answer(cstate.number)) {
      answer_confirmation(cstate, *answer);
      return;
    }
  }

  const auto &io = ImGui::GetIO();
  if (io.DisplaySize.x <= 0.f || io.DisplaySize.y <= 0.f)
    return;

  // The game may run at anything from 720p to 4K.
  const float scale = std::max(1.f, io.DisplaySize.y / 720.f);
  ImGui::SetNextWindowPos(
      ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
      ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(480.f * scale, 0.f), ImGuiCond_Always);

  constexpr ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoTitleBar |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
      ImGuiWindowFlags_AlwaysAutoResize;

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      ImVec2(22.f * scale, 20.f * scale));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,
                      ImVec2(10.f * scale, 8.f * scale));
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.03f, 0.03f, 0.04f, 0.97f));
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.90f, 0.04f, 0.08f, 0.70f));
  if (ImGui::Begin("##confirmation", nullptr, flags)) {
    ImGui::PushFont(prompt_font, 22.f * scale);
    ImGui::TextWrapped("%s", cstate.title.c_str());
    ImGui::PopFont();
    ImGui::PushFont(prompt_font, 16.f * scale);
    ImGui::Spacing();
    ImGui::TextWrapped("%s", cstate.message.c_str());
    ImGui::Dummy(ImVec2(0.f, 6.f * scale));

    const ImVec2 button_size{
        (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) *
            0.5f,
        34.f * scale};
    const auto button = [&](const std::string &label, const char *hint,
                            const ImVec4 &color, const ImVec4 &hovered) {
      ImGui::PushStyleColor(ImGuiCol_Button, color);
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, hovered);
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, color);
      const bool pressed = ImGui::Button(
          (label + (controller ? hint : "") + "##" + hint).c_str(),
          button_size);
      ImGui::PopStyleColor(3);
      return pressed;
    };
    if (button(cstate.labels.yes, "  (A / Cross)",
               ImVec4(0.80f, 0.03f, 0.07f, 1.f),
               ImVec4(0.96f, 0.08f, 0.13f, 1.f)))
      answer_confirmation(cstate, true);
    ImGui::SameLine();
    if (button(cstate.labels.no, "  (B / Circle)",
               ImVec4(0.15f, 0.15f, 0.17f, 1.f),
               ImVec4(0.25f, 0.25f, 0.28f, 1.f)))
      answer_confirmation(cstate, false);
    ImGui::PopFont();
  }
  ImGui::End();
  ImGui::PopStyleColor(2);
  ImGui::PopStyleVar(2);
}

void render() {
  const auto s = state_.copy();
  if (!s.active || s.hidden)
    return;

  const auto &io = ImGui::GetIO();
  if (io.DisplaySize.x <= 0.f || io.DisplaySize.y <= 0.f)
    return;

  ImGui::SetNextWindowPos(
      ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
      ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(620.f, 0.f), ImGuiCond_Always);

  constexpr ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
      ImGuiWindowFlags_AlwaysAutoResize;

  if (!ImGui::Begin("Downloading Content", nullptr, flags)) {
    ImGui::End();
    return;
  }

  // Title line
  ImGui::TextUnformatted(s.item_name.c_str());

  // Secondary info (file name / file count)
  if (!s.status_line.empty()) {
    ImGui::TextDisabled("%s", s.status_line.c_str());
  }

  ImGui::Spacing();

  // Progress bar
  if (s.total_bytes > 0) {
    float pct = static_cast<float>(s.downloaded_bytes) /
                static_cast<float>(s.total_bytes);
    if (pct > 0.99f)
      pct = 0.99f;
    char overlay[32];
    snprintf(overlay, sizeof(overlay), "%.1f%%", pct * 100.f);
    ImGui::ProgressBar(pct, ImVec2(-1.f, 0.f), overlay);

    ImGui::Text("%.2f MB / %.2f MB", s.downloaded_bytes / 1048576.f,
                s.total_bytes / 1048576.f);
  } else if (s.downloaded_bytes > 0) {
    const double mb =
        static_cast<double>(s.downloaded_bytes) / (1024.0 * 1024.0);
    float pct = static_cast<float>((mb / (mb + 2000.0)) * 0.95);
    if (pct > 0.99f)
      pct = 0.99f;
    if (pct < 0.001f)
      pct = 0.001f;
    char overlay[32];
    snprintf(overlay, sizeof(overlay), "%.1f%%", pct * 100.f);
    ImGui::ProgressBar(pct, ImVec2(-1.f, 0.f), overlay);
    ImGui::Text("%.2f MB downloaded", s.downloaded_bytes / 1048576.f);
  } else {
    // Indeterminate — show "Preparing" or pulsing bar
    const float t = static_cast<float>(ImGui::GetTime());
    const char *label = s.status_line.find("Preparing") != std::string::npos
                            ? "Preparing..."
                            : "Starting download...";
    ImGui::ProgressBar(-1.f * (t - floorf(t)), ImVec2(-1.f, 0.f), label);
  }

  ImGui::Spacing();

  // Speed and ETA on same row when both available
  const bool has_speed = s.speed_bps > 1024.f;
  const bool has_eta = s.eta_seconds >= 0;

  if (has_speed) {
    const auto speed_str =
        workshop::human_readable_size(static_cast<std::uint64_t>(s.speed_bps)) +
        "/s";
    ImGui::Text("Speed: %s", speed_str.c_str());
    if (has_eta)
      ImGui::SameLine(0.f, 24.f);
  }
  if (has_eta) {
    if (s.eta_seconds >= 3600)
      ImGui::Text("ETA: %dh %dm", s.eta_seconds / 3600,
                  (s.eta_seconds % 3600) / 60);
    else if (s.eta_seconds >= 60)
      ImGui::Text("ETA: %dm %ds", s.eta_seconds / 60, s.eta_seconds % 60);
    else
      ImGui::Text("ETA: %ds", s.eta_seconds);
  }

  // Stop button
  if (s.on_cancel) {
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.12f, 0.12f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                          ImVec4(0.72f, 0.18f, 0.18f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                          ImVec4(0.42f, 0.08f, 0.08f, 1.f));
    if (ImGui::Button("Stop Download", ImVec2(-1.f, 30.f))) {
      const auto cb = s.on_cancel;
      clear();
      if (cb)
        cb();
    }
    ImGui::PopStyleColor(3);
  }

  ImGui::End();
}

LRESULT CALLBACK wndproc_stub(HWND hwnd, UINT msg, WPARAM wparam,
                              LPARAM lparam) {
  if (imgui_initialized) {
    const auto s = state_.copy();
    const auto c = confirm_.copy();

    if ((s.active && !s.hidden) || c.active) {
      if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) {
        return TRUE;
      }
    }
  }
  return CallWindowProcA(original_wndproc, hwnd, msg, wparam, lparam);
}

HRESULT __stdcall present_stub(IDXGISwapChain *swap_chain, UINT sync_interval,
                               UINT flags) {
  if (!imgui_initialized) {
    ID3D11Device *device = nullptr;
    if (SUCCEEDED(swap_chain->GetDevice(IID_PPV_ARGS(&device)))) {
      ID3D11DeviceContext *context = nullptr;
      device->GetImmediateContext(&context);
      gpu::check_device(device);

      DXGI_SWAP_CHAIN_DESC desc{};
      swap_chain->GetDesc(&desc);

      ImGui::CreateContext();
      ImGui::GetIO().IniFilename = nullptr;
      ImGui::GetIO().LogFilename = nullptr;
      ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

      apply_cod_theme();
      // The built-in font first, which everything else uses.
      ImGui::GetIO().Fonts->AddFontDefault();
      char windows[MAX_PATH]{};
      GetWindowsDirectoryA(windows, sizeof(windows));
      const std::string font = std::string(windows) + "\\Fonts\\segoeui.ttf";
      if (utils::io::file_exists(font))
        prompt_font = ImGui::GetIO().Fonts->AddFontFromFileTTF(font.c_str());

      ImGui_ImplWin32_Init(desc.OutputWindow);
      ImGui_ImplDX11_Init(device, context);

      // Hook WndProc so mouse/keyboard reach ImGui (needed for the Stop button)
      game_hwnd = desc.OutputWindow;
      original_wndproc = reinterpret_cast<WNDPROC>(SetWindowLongPtrA(
          game_hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(wndproc_stub)));

      device->Release();
      context->Release();
      imgui_initialized = true;
    }
  }

  if (imgui_initialized) {
    menu_tint::draw(swap_chain, menu_scene::current());
    menu_scene::draw(swap_chain);

    // Ensure DisplaySize is always correct by reading from the swap chain
    DXGI_SWAP_CHAIN_DESC sc_desc{};
    if (SUCCEEDED(swap_chain->GetDesc(&sc_desc))) {
      ImGui::GetIO().DisplaySize =
          ImVec2(static_cast<float>(sc_desc.BufferDesc.Width),
                 static_cast<float>(sc_desc.BufferDesc.Height));
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    render_confirmation();
    render();
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
  }

  return present_hook.invoke<HRESULT>(swap_chain, sync_interval, flags);
}

void setup_present_hook() {
  // Create a tiny invisible window just for vtable theft —
  // GetDesktopWindow() is not a valid swap chain output.
  WNDCLASSEXA wc{};
  wc.cbSize = sizeof(wc);
  wc.lpfnWndProc = DefWindowProcA;
  wc.hInstance = GetModuleHandleA(nullptr);
  wc.lpszClassName = "DX11Dummy_DO";
  RegisterClassExA(&wc);

  HWND dummy_hwnd =
      CreateWindowExA(0, wc.lpszClassName, nullptr, WS_OVERLAPPED, 0, 0, 1, 1,
                      nullptr, nullptr, wc.hInstance, nullptr);
  if (!dummy_hwnd) {
    UnregisterClassA(wc.lpszClassName, wc.hInstance);
    return;
  }

  DXGI_SWAP_CHAIN_DESC sd{};
  sd.BufferCount = 1;
  sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
  sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
  sd.OutputWindow = dummy_hwnd;
  sd.SampleDesc.Count = 1;
  sd.Windowed = TRUE;
  sd.SwapEffect = DXGI_SWAP_EFFECT_SEQUENTIAL;

  ID3D11Device *dummy_device = nullptr;
  ID3D11DeviceContext *dummy_context = nullptr;
  IDXGISwapChain *dummy_chain = nullptr;
  D3D_FEATURE_LEVEL fl{};

  const HRESULT hr = D3D11CreateDeviceAndSwapChain(
      nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
      &sd, &dummy_chain, &dummy_device, &fl, &dummy_context);

  DestroyWindow(dummy_hwnd);
  UnregisterClassA(wc.lpszClassName, wc.hInstance);

  if (FAILED(hr))
    return;

  // vtable index 8 = IDXGISwapChain::Present
  void **vtable = *reinterpret_cast<void ***>(dummy_chain);
  present_hook.create(vtable[8], present_stub);

  dummy_chain->Release();
  dummy_device->Release();
  dummy_context->Release();
}
} // namespace

void update(const download_state &s) {
  state_.access([&](download_state &st) { st = s; });
}

void clear() {
  state_.access([](download_state &st) { st = {}; });
}

download_state get_state() { return state_.copy(); }

uint32_t show_confirmation(const std::string &title, const std::string &message,
                           std::function<void()> on_yes,
                           std::function<void()> on_no,
                           const confirmation_labels &labels) {
  static std::atomic<uint32_t> last_number{};
  const uint32_t number = ++last_number;
  std::function<void()> replaced{};
  confirm_.access([&](confirm_state &cstate) {
    if (cstate.active) {
      replaced = std::move(cstate.on_no);
    }
    cstate.active = true;
    cstate.number = number;
    cstate.labels = labels;
    cstate.title = title;
    cstate.message = message;
    cstate.on_yes = std::move(on_yes);
    cstate.on_no = std::move(on_no);
  });
  if (replaced) {
    replaced();
  }
  return number;
}

bool close_confirmation(const uint32_t number) {
  bool closed = false;
  confirm_.access([&](confirm_state &state) {
    closed = state.active && state.number == number;
    if (closed)
      state = {};
  });
  return closed;
}

bool confirmation_active() {
  return confirm_.access<bool>(
      [](const confirm_state &cstate) { return cstate.active; });
}

struct component final : generic_component {
  DEFINE_COMPONENT_NAME("imgui_overlay");

  void post_unpack() override {
    scheduler::once(setup_present_hook, scheduler::pipeline::async);
  }

  void pre_destroy() override {
    if (imgui_initialized) {
      // Restore original WndProc before shutting down
      if (game_hwnd && original_wndproc)
        SetWindowLongPtrA(game_hwnd, GWLP_WNDPROC,
                          reinterpret_cast<LONG_PTR>(original_wndproc));

      imgui_initialized = false;
      present_hook.disable();
      menu_tint::release();
      menu_scene::release();

      ImGui_ImplDX11_Shutdown();
      ImGui_ImplWin32_Shutdown();
      ImGui::DestroyContext();
    }
  }
};
} // namespace imgui_overlay

REGISTER_COMPONENT(imgui_overlay::component)
