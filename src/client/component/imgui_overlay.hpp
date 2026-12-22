#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace imgui_overlay {
struct download_state {
  bool active{false};
  bool hidden{false};
  std::string item_name; // e.g. "Map: zm_cosmodrome"
  std::size_t downloaded_bytes{0};
  std::size_t total_bytes{0}; // 0 = unknown (indeterminate bar)
  float speed_bps{0.0f};      // bytes/sec
  int eta_seconds{-1};        // -1 = unknown
  std::string status_line;    // secondary info, e.g. "File 3/12: map.xpak"
  std::function<void()> on_cancel{nullptr}; // nullptr = hide Stop button
};

void update(const download_state &state);
void clear();
download_state get_state();

struct confirmation_labels {
  std::string yes{"Yes"};
  std::string no{"No"};
};
// Returns a number to close it with.
uint32_t show_confirmation(const std::string &title, const std::string &message,
                           std::function<void()> on_yes,
                           std::function<void()> on_no = {},
                           const confirmation_labels &labels = {});
// Takes the question back without an answer. Does nothing when another one
// is shown by now, and returns false then.
bool close_confirmation(uint32_t number);
bool confirmation_active();
} // namespace imgui_overlay
