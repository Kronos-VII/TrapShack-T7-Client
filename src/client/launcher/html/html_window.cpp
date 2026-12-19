#include <std_include.hpp>

#include "html_window.hpp"

#include <utils/properties.hpp>

#include <format>

namespace {
constexpr const char PLACEMENT[] = "launcherWindow";

void save_placement(const HWND window) {
  WINDOWPLACEMENT place{.length = sizeof(place)};
  if (!GetWindowPlacement(window, &place))
    return;
  const RECT &area = place.rcNormalPosition;
  utils::properties::store(
      PLACEMENT, std::format("{} {} {} {} {} {}", area.left, area.top,
                             area.right, area.bottom, IsZoomed(window) ? 1 : 0,
                             GetDpiForWindow(window)));
}

void restore_placement(const HWND window) {
  const auto saved = utils::properties::load(PLACEMENT);
  RECT area{};
  int zoomed{};
  unsigned int dpi{};
  if (!saved ||
      sscanf_s(saved->c_str(), "%ld %ld %ld %ld %d %u", &area.left, &area.top,
               &area.right, &area.bottom, &zoomed, &dpi) != 6)
    return;
  // Only if it still fits a screen that is there, at the same scaling.
  MONITORINFO monitor{.cbSize = sizeof(monitor)};
  const HMONITOR screen = MonitorFromRect(&area, MONITOR_DEFAULTTONULL);
  RECT shared{};
  if (!screen || !GetMonitorInfoW(screen, &monitor) ||
      !IntersectRect(&shared, &area, &monitor.rcMonitor) ||
      shared.right - shared.left < (area.right - area.left) / 2 ||
      shared.bottom - shared.top < (area.bottom - area.top) / 2 ||
      dpi != GetDpiForWindow(window))
    return;
  WINDOWPLACEMENT place{.length = sizeof(place)};
  GetWindowPlacement(window, &place);
  place.rcNormalPosition = area;
  place.showCmd = zoomed ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
  SetWindowPlacement(window, &place);
}
} // namespace

html_window::html_window(const std::string &title, int width, int height,
                         long flags, const bool own_frame)
    : own_frame_(own_frame), window_(
          title, width, height,
          [this](window *, const UINT message, const WPARAM w_param,
                 const LPARAM l_param) -> std::optional<LRESULT> {
            return this->processor(message, w_param, l_param);
          },
          flags) {
  if (!this->own_frame_)
    return;
  // One pixel of real frame keeps the shadow and the Windows 11 corners.
  const MARGINS frame{.cyTopHeight = 1};
  DwmExtendFrameIntoClientArea(this->window_, &frame);
  SetWindowPos(this->window_, nullptr, 0, 0, 0, 0,
               SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                   SWP_NOACTIVATE);
  // Windows 11 adds its own edge; kept dark, as the page draws the red line.
  constexpr DWORD BORDER_COLOR_ATTRIBUTE = 34;
  const COLORREF border = RGB(4, 2, 3);
  DwmSetWindowAttribute(this->window_, BORDER_COLOR_ATTRIBUTE, &border,
                        sizeof(border));
  restore_placement(this->window_);
}

void html_window::perform(const std::string &action) {
  const HWND handle = this->window_;
  // Posted, so that the page's call returns before Windows starts moving.
  const auto start = [handle](const WPARAM area) {
    ReleaseCapture();
    PostMessageW(handle, WM_NCLBUTTONDOWN, area, 0);
  };
  if (action == "drag")
    start(HTCAPTION);
  else if (action == "minimize")
    PostMessageW(handle, WM_SYSCOMMAND, SC_MINIMIZE, 0);
  else if (action == "maximize")
    PostMessageW(handle, WM_SYSCOMMAND,
                 IsZoomed(handle) ? SC_RESTORE : SC_MAXIMIZE, 0);
  else if (action == "close")
    PostMessageW(handle, WM_CLOSE, 0, 0);
  else if (!IsZoomed(handle)) {
    constexpr std::pair<std::string_view, WPARAM> EDGES[]{
        {"n", HTTOP},      {"s", HTBOTTOM},      {"w", HTLEFT},
        {"e", HTRIGHT},    {"nw", HTTOPLEFT},    {"ne", HTTOPRIGHT},
        {"sw", HTBOTTOMLEFT}, {"se", HTBOTTOMRIGHT}};
    for (const auto &[name, area] : EDGES)
      if (action == name)
        start(area);
  }
}

window *html_window::get_window() { return &this->window_; }

html_frame *html_window::get_html_frame() { return &this->frame_; }

std::optional<LRESULT> html_window::processor(const UINT message,
                                              const WPARAM w_param,
                                              const LPARAM l_param) {
  if (message == WM_ERASEBKGND) {
    return 1;
  }

  if (this->own_frame_ && message == WM_NCCALCSIZE && w_param) {
    // A maximized window hangs over the screen edges by its frame's width.
    if (IsZoomed(this->window_)) {
      auto &area = reinterpret_cast<NCCALCSIZE_PARAMS *>(l_param)->rgrc[0];
      MONITORINFO monitor{.cbSize = sizeof(monitor)};
      if (GetMonitorInfoW(MonitorFromRect(&area, MONITOR_DEFAULTTONEAREST),
                          &monitor))
        area = monitor.rcWork;
    }
    return 0;
  }

  if (message == WM_SIZE) {
    // Lets the page stop its video and animations while nobody sees it.
    this->frame_.set_visible(w_param != SIZE_MINIMIZED);
    if (w_param == SIZE_MINIMIZED)
      return 0;
    this->frame_.resize(LOWORD(l_param), HIWORD(l_param));
    return 0;
  }

  if (this->own_frame_ && message == WM_DESTROY) {
    save_placement(this->window_);
    return {};
  }

  if (message == WM_GETMINMAXINFO) {
    auto *mmi = reinterpret_cast<MINMAXINFO *>(l_param);
    const double scale = GetDpiForWindow(this->window_) / 96.0;
    mmi->ptMinTrackSize.x = static_cast<LONG>(1000 * std::max(scale, 1.0));
    mmi->ptMinTrackSize.y = static_cast<LONG>(600 * std::max(scale, 1.0));
    return 0;
  }

  if (message == WM_CREATE) {
    this->frame_.initialize(this->window_);
    return 0;
  }

  return {};
}
