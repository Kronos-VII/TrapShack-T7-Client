#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Draws the picture of the start-up window. The design is 768 by 480.
namespace splash::art {
constexpr int WIDTH = 768, HEIGHT = 480;

// The contents of the files it is put together from.
struct parts {
  std::string background, wordmark, font;
};

struct strip {
  int left, top, right, bottom;
};

struct picture {
  int width = 0, height = 0;
  float scale = 1;
  // From the top down, blue first, colours already multiplied by the alpha.
  std::vector<uint32_t> pixels;
  // Where the light runs, and what is there without it.
  strip track{};
  std::vector<uint32_t> bare;
};

// Empty when the graphics parts of Windows are not available.
picture paint(const parts &from, float scale);

// Puts the light on the track. One round is from 0 to 1.
void move_light(const picture &on, uint32_t *pixels, float round);
} // namespace splash::art
