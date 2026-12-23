#include <std_include.hpp>

#include <loader/component_loader.hpp>

#include "resource.hpp"
#include "splash.hpp"
#include "splash_art.hpp"

#include <utils/nt.hpp>

namespace splash {
namespace {
HWND window{};
std::thread window_thread{};

void destroy_window() {
  if (window && IsWindow(window)) {
    ShowWindow(window, SW_HIDE);
    DestroyWindow(window);
    window = nullptr;

    if (window_thread.joinable()) {
      window_thread.join();
    }

    window = nullptr;
  } else if (window_thread.joinable()) {
    window_thread.detach();
  }
}

// The bitmap behind the window. It shows what is put into it as it is, with
// corners that are really see-through.
struct surface {
  surface() = default;
  surface(const surface &) = delete;
  surface &operator=(const surface &) = delete;
  ~surface() {
    if (context) {
      SelectObject(context, before);
      DeleteDC(context);
    }
    if (bitmap)
      DeleteObject(bitmap);
  }

  bool make(const int width, const int height) {
    BITMAPINFO info{};
    info.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                      .biWidth = width,
                      .biHeight = -height,
                      .biPlanes = 1,
                      .biBitCount = 32};
    context = CreateCompatibleDC(nullptr);
    if (!context)
      return false;
    void *bits{};
    bitmap = CreateDIBSection(context, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    pixels = static_cast<uint32_t *>(bits);
    if (bitmap)
      before = SelectObject(context, bitmap);
    return bitmap != nullptr;
  }

  HDC context{};
  HBITMAP bitmap{};
  HGDIOBJ before{};
  uint32_t *pixels{};
};

struct startup_window {
  art::picture picture;
  surface shown;
  bool moves = true;
  std::chrono::steady_clock::time_point since{};

  void present(const RECT *changed) {
    SIZE size{picture.width, picture.height};
    POINT origin{};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UPDATELAYEREDWINDOWINFO info{.cbSize = sizeof(info),
                                 .psize = &size,
                                 .hdcSrc = shown.context,
                                 .pptSrc = &origin,
                                 .pblend = &blend,
                                 .dwFlags = ULW_ALPHA,
                                 .prcDirty = changed};
    if (const HWND to = window)
      UpdateLayeredWindowIndirect(to, &info);
  }

  void step() {
    if (!moves || !shown.pixels)
      return;
    constexpr float ROUND = 1.9f;
    const std::chrono::duration<float> passed =
        std::chrono::steady_clock::now() - since;
    art::move_light(picture, shown.pixels,
                    std::fmod(passed.count(), ROUND) / ROUND);
    const auto &track = picture.track;
    const RECT changed{track.left, track.top, track.right, track.bottom};
    present(&changed);
  }
};

constexpr auto CLASS_NAME = "Black Ops III Splash Screen";

UINT dpi_of(const HMONITOR monitor) {
  UINT dpi = USER_DEFAULT_SCREEN_DPI, same = dpi;
  // Not there before Windows 8.1.
  const utils::nt::library shcore{"shcore.dll"};
  if (const auto get =
          shcore ? shcore.get_proc<decltype(&GetDpiForMonitor)>(
                       "GetDpiForMonitor")
                 : nullptr)
    get(monitor, MDT_EFFECTIVE_DPI, &dpi, &same);
  return dpi;
}

// On the screen somebody is working on, at the size its scaling asks for.
void show(startup_window &made) {
  POINT cursor{};
  GetCursorPos(&cursor);
  const HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
  MONITORINFO screen{.cbSize = sizeof(screen)};
  GetMonitorInfoA(monitor, &screen);
  const auto room = screen.rcWork;
  float scale = static_cast<float>(dpi_of(monitor)) / USER_DEFAULT_SCREEN_DPI;
  if (room.right > room.left && room.bottom > room.top)
    scale = std::min({scale,
                      static_cast<float>(room.right - room.left) / art::WIDTH,
                      static_cast<float>(room.bottom - room.top) /
                          art::HEIGHT});

  made.picture = art::paint({.background = utils::nt::load_resource(SPLASH_BACKGROUND),
                             .wordmark = utils::nt::load_resource(SPLASH_WORDMARK),
                             .font = utils::nt::load_resource(SPLASH_FONT)},
                            scale);
  const auto &picture = made.picture;
  if (picture.pixels.empty() ||
      !made.shown.make(picture.width, picture.height))
    return;
  std::ranges::copy(picture.pixels, made.shown.pixels);
  // Where the light rests when nothing is to move.
  art::move_light(picture, made.shown.pixels, 0.364f);

  const auto self = utils::nt::library::get_by_address(show);
  WNDCLASSA wnd_class{};
  wnd_class.lpfnWndProc = DefWindowProcA;
  wnd_class.hInstance = self;
  wnd_class.hIcon = LoadIconA(self, MAKEINTRESOURCEA(ID_ICON));
  wnd_class.hCursor = LoadCursorA(nullptr, IDC_APPSTARTING);
  wnd_class.lpszClassName = CLASS_NAME;
  if (!RegisterClassA(&wnd_class))
    return;

  window = CreateWindowExA(
      WS_EX_APPWINDOW | WS_EX_LAYERED, CLASS_NAME, "TrapShack T7",
      WS_POPUP | WS_SYSMENU,
      room.left + (room.right - room.left - picture.width) / 2,
      room.top + (room.bottom - room.top - picture.height) / 2, picture.width,
      picture.height, nullptr, nullptr, self, nullptr);
  if (!window)
    return;

  // Stands still for whoever has turned off animations in Windows.
  BOOL animations = TRUE;
  SystemParametersInfoA(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0);
  made.moves = animations != FALSE;
  made.since = std::chrono::steady_clock::now();
  made.present(nullptr);
  ShowWindow(window, SW_SHOW);
}

bool draw_frame() {
  if (!window) {
    return false;
  }

  MSG msg{};
  bool success = true;

  while (PeekMessageW(&msg, nullptr, NULL, NULL, PM_REMOVE)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);

    if (msg.message == WM_DESTROY && msg.hwnd == window) {
      PostQuitMessage(0);
    }

    if (msg.message == WM_QUIT) {
      success = false;
    }
  }
  return success;
}

// Set once the game is unpacked and about to open its own window.
std::atomic_bool game_is_starting{false};

HWND visible_game_window() {
  for (HWND found{};
       (found = FindWindowExA(nullptr, found, "CoDBlackOps", nullptr));) {
    DWORD owner{};
    GetWindowThreadProcessId(found, &owner);
    if (owner == GetCurrentProcessId() && IsWindowVisible(found))
      return found;
  }
  return nullptr;
}

// Stays until the game's window is there. Closing earlier would leave a gap in
// which Windows brings the launcher back to the front, above the game.
bool hand_over_to_game() {
  static const auto since = std::chrono::steady_clock::now();
  const HWND game_window = visible_game_window();
  if (!game_window && std::chrono::steady_clock::now() - since < 30s)
    return false;
  // Only when we are in front: somebody may have moved on to something else.
  if (game_window && GetForegroundWindow() == window)
    SetForegroundWindow(game_window);
  DestroyWindow(window);
  return true;
}

void draw() {
  startup_window made;
  show(made);
  while (draw_frame()) {
    if (game_is_starting && hand_over_to_game())
      break;
    made.step();
    std::this_thread::sleep_for(12ms);
  }

  window = nullptr;
  UnregisterClassA(CLASS_NAME, utils::nt::library{});
}
} // namespace

struct component final : client_component {
  DEFINE_COMPONENT_NAME("splash");

  component() {
    window_thread = std::thread([] { draw(); });
  }

  void pre_destroy() override {
    destroy_window();
    if (window_thread.joinable()) {
      window_thread.detach();
    }
  }

  void post_unpack() override { game_is_starting = true; }
};

void hide() {
  if (window && IsWindow(window)) {
    ShowWindow(window, SW_HIDE);
    UpdateWindow(window);
  }

  destroy_window();
}

HWND get_window() { return window; }
} // namespace splash

REGISTER_COMPONENT(splash::component)
