#pragma once
#include "../window.hpp"
#include "html_frame.hpp"

class html_window final {
public:
  html_window(const std::string &title, int width, int height,
              long flags = WS_OVERLAPPEDWINDOW, bool own_frame = false);

  ~html_window() = default;

  // Moves, resizes, minimizes, maximizes or closes the window. Used by pages
  // that draw their own title bar.
  void perform(const std::string &action);

  window *get_window();
  html_frame *get_html_frame();

private:
  // The page covers the whole window, title bar included.
  bool own_frame_{};
  html_frame frame_{};
  window window_;

  std::optional<LRESULT> processor(UINT message, WPARAM w_param,
                                   LPARAM l_param);
};
