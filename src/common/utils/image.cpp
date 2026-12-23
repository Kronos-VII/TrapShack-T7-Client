#include "image.hpp"
#include <stdexcept>

#pragma warning(push)
#pragma warning(disable : 4100)
#pragma warning(disable : 4244)
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
// Some workshop previews are GIFs
#define STBI_ONLY_GIF
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#pragma warning(pop)

#include <gsl-lite/gsl-lite.hpp>

namespace utils::image {
image load_image(const std::string &data) {
  stbi_uc *buffer{};
  const auto _ = gsl_lite::finally([&] {
    if (buffer) {
      stbi_image_free(buffer);
    }
  });

  constexpr int channels = 4;
  int x, y, channels_in_file;
  buffer = stbi_load_from_memory(reinterpret_cast<const uint8_t *>(data.data()),
                                 static_cast<int>(data.size()), &x, &y,
                                 &channels_in_file, channels);
  if (!buffer) {
    throw std::runtime_error("Failed to load image");
  }

  image res{};
  res.width = static_cast<size_t>(x);
  res.height = static_cast<size_t>(y);
  res.data.assign(reinterpret_cast<const char *>(buffer),
                  res.width * res.height * channels);

  return res;
}
} // namespace utils::image
