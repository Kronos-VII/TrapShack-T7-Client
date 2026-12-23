#include <std_include.hpp>

#include "splash_art.hpp"

#include <objidl.h>
#include <shlwapi.h>

namespace Gdiplus {
using std::max;
using std::min;
} // namespace Gdiplus
#include <gdiplus.h>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shlwapi.lib")

namespace splash::art {
namespace {
using namespace Gdiplus;

const Color RED{0xFFE50914};

struct gdiplus {
  gdiplus() {
    const GdiplusStartupInput input;
    ready = GdiplusStartup(&token, &input, nullptr) == Ok;
  }
  ~gdiplus() {
    if (ready)
      GdiplusShutdown(token);
  }
  gdiplus(const gdiplus &) = delete;
  gdiplus &operator=(const gdiplus &) = delete;

  ULONG_PTR token{};
  bool ready{};
};

std::unique_ptr<Bitmap> read(const std::string &file) {
  CComPtr<IStream> stream;
  stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE *>(file.data()),
                                  static_cast<UINT>(file.size())));
  auto image = stream ? std::make_unique<Bitmap>(stream) : nullptr;
  return image && image->GetLastStatus() == Ok ? std::move(image) : nullptr;
}

Color faint(const Color colour, const float opacity) {
  return {static_cast<BYTE>(std::lround(opacity * 255)), colour.GetR(),
          colour.GetG(), colour.GetB()};
}

float between(const float value, const float from, const float to) {
  return std::clamp((value - from) / (to - from), 0.0f, 1.0f);
}

uint32_t mix(const uint32_t from, const Color to, const float amount) {
  const auto part = [&](const int shift, const BYTE value) {
    const auto old = static_cast<float>(from >> shift & 0xFF);
    return static_cast<uint32_t>(std::lround(old + (value - old) * amount))
           << shift;
  };
  return 0xFF000000 | part(16, to.GetR()) | part(8, to.GetG()) |
         part(0, to.GetB());
}

// Darkens the left and the lower end, for the words there.
void shade(picture &made) {
  const Color dark{0xFF050507};
  std::vector<float> across(made.width);
  for (int x = 0; x < made.width; ++x) {
    const float at = (x + 0.5f) / made.width;
    across[x] = at < 0.39f ? 0.94f - 0.25f * between(at, 0, 0.39f)
                           : 0.69f * (1 - between(at, 0.39f, 0.66f));
  }
  for (int y = 0; y < made.height; ++y) {
    const float down = 0.94f * between((y + 0.5f) / made.height, 0.69f, 1);
    for (int x = 0; x < made.width; ++x) {
      auto &pixel = made.pixels[static_cast<size_t>(y) * made.width + x];
      pixel = mix(pixel, dark, 1 - (1 - across[x]) * (1 - down));
    }
  }
}

void round_corners(picture &made) {
  const float radius = 10 * made.scale;
  const int size = static_cast<int>(std::ceil(radius));
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      const float away = std::hypot(radius - x - 0.5f, radius - y - 0.5f);
      const float inside = std::clamp(radius - away + 0.5f, 0.0f, 1.0f);
      for (const int row : {y, made.height - 1 - y}) {
        for (const int column : {x, made.width - 1 - x}) {
          auto &pixel =
              made.pixels[static_cast<size_t>(row) * made.width + column];
          uint32_t cut = 0;
          for (int shift = 0; shift < 32; shift += 8)
            cut |= static_cast<uint32_t>(
                       std::lround((pixel >> shift & 0xFF) * inside))
                   << shift;
          pixel = cut;
        }
      }
    }
  }
}

void write_status(Graphics &to, const std::string &font_file) {
  PrivateFontCollection fonts;
  fonts.AddMemoryFont(font_file.data(), static_cast<INT>(font_file.size()));
  FontFamily inter;
  INT found = 0;
  fonts.GetFamilies(1, &inter, &found);
  const FontFamily fallback(L"Segoe UI");
  const FontFamily &family = found == 1 ? inter : fallback;

  constexpr float SIZE = 12.5f, BASELINE = 421;
  const Font font(&family, SIZE, FontStyleRegular, UnitPixel);
  const float ascent = SIZE * family.GetCellAscent(FontStyleRegular) /
                       family.GetEmHeight(FontStyleRegular);
  const SolidBrush brush(Color(0xFFD9D9DC));
  to.SetTextRenderingHint(TextRenderingHintAntiAlias);
  to.DrawString(L"Starting TrapShack T7\u2026", -1, &font,
                PointF(56.4f, BASELINE - ascent), StringFormat::GenericTypographic(),
                &brush);
}

void draw_lines(Graphics &to) {
  const Pen corner(Color(0xFF35252A), 1);
  to.DrawLine(&corner, 0.0f, 10.0f, 0.0f, 0.0f);
  to.DrawLine(&corner, 0, 0, WIDTH, 0);

  const Pen accent(faint(RED, 0.75f), 1.2f);
  const PointF bend[]{{32, 34}, {118, 34}, {126, 42}, {157, 42}};
  to.DrawLines(&accent, bend, 4);

  const SolidBrush red(RED), track(faint(Color(0xFF4A252B), 0.9f));
  to.FillRectangle(&red, RectF(42, 416, 5, 5));
  to.FillRectangle(&track, RectF(42, 440, 684, 2));

  const SolidBrush edge(faint(RED, 0.85f));
  to.FillRectangle(&edge, RectF(0, 476.9f, WIDTH, 1.2f));
}

void draw_border(Graphics &to) {
  constexpr float TURN = 20, RIGHT = WIDTH - 0.5f, LOW = HEIGHT - 0.5f;
  GraphicsPath path;
  path.AddArc(0.5f, 0.5f, TURN, TURN, 180, 90);
  path.AddArc(RIGHT - TURN, 0.5f, TURN, TURN, 270, 90);
  path.AddArc(RIGHT - TURN, LOW - TURN, TURN, TURN, 0, 90);
  path.AddArc(0.5f, LOW - TURN, TURN, TURN, 90, 90);
  path.CloseFigure();
  const Pen pen(faint(Color(0xFF79333C), 0.52f), 1);
  to.DrawPath(&pen, &path);
}
} // namespace

picture paint(const parts &from, const float scale) {
  const gdiplus library;
  if (!library.ready)
    return {};
  const auto background = read(from.background);
  const auto wordmark = read(from.wordmark);
  if (!background || !wordmark)
    return {};

  picture made;
  made.scale = scale;
  made.width = static_cast<int>(std::lround(WIDTH * scale));
  made.height = static_cast<int>(std::lround(HEIGHT * scale));
  made.pixels.resize(static_cast<size_t>(made.width) * made.height);
  {
    Bitmap canvas(made.width, made.height, made.width * 4,
                  PixelFormat32bppPARGB,
                  reinterpret_cast<BYTE *>(made.pixels.data()));
    Graphics to(&canvas);
    to.SetPixelOffsetMode(PixelOffsetModeHalf);
    to.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    to.SetSmoothingMode(SmoothingModeAntiAlias);
    // Without this the edges would run into nothing.
    ImageAttributes whole;
    whole.SetWrapMode(WrapModeTileFlipXY);
    to.DrawImage(background.get(), Rect(0, 0, made.width, made.height), 0, 0,
                 background->GetWidth(), background->GetHeight(), UnitPixel,
                 &whole);
    to.Flush(FlushIntentionSync);
    shade(made);

    to.ScaleTransform(scale, scale);
    // As large as fits into 365 by 144, in the middle of it.
    const auto width = static_cast<float>(wordmark->GetWidth());
    const auto height = static_cast<float>(wordmark->GetHeight());
    const float fit = std::min(365 / width, 144 / height);
    to.DrawImage(wordmark.get(), RectF(34 + (365 - width * fit) / 2,
                                       143 + (144 - height * fit) / 2,
                                       width * fit, height * fit));
    draw_lines(to);
    write_status(to, from.font);
    draw_border(to);
    to.Flush(FlushIntentionSync);
  }
  round_corners(made);

  const auto place = [&](const int at) {
    return static_cast<int>(std::lround(at * scale));
  };
  made.track = {place(42), place(440), place(726),
                std::max(place(442), place(440) + 1)};
  for (int y = made.track.top; y < made.track.bottom; ++y) {
    const auto row = made.pixels.begin() + static_cast<ptrdiff_t>(y) * made.width;
    made.bare.insert(made.bare.end(), row + made.track.left,
                     row + made.track.right);
  }
  return made;
}

void move_light(const picture &on, uint32_t *pixels, const float round) {
  const auto &[left, top, right, bottom] = on.track;
  const int length = right - left;
  const float light = 125 * on.scale;
  // Slow at both ends, where it comes in and leaves.
  const float eased = round * round * (3 - 2 * round);
  const float start = -light + (length + light) * eased;
  const Color bright{0xFFFF3C47};
  for (int x = 0; x < length; ++x) {
    const float at = (x + 0.5f - start) / light;
    // Its ends lie between pixels, so that it glides and does not step.
    const float cover = std::clamp(x + 1 - start, 0.0f, 1.0f) *
                        std::clamp(start + light - x, 0.0f, 1.0f);
    const float opacity = cover * (0.12f + 0.88f * between(at, 0, 0.78f));
    const auto part = static_cast<uint32_t>(std::lround(
        255 * between(at, 0.78f, 1)));
    const Color colour = mix(RED.GetValue(), bright, part / 255.0f);
    for (int y = top; y < bottom; ++y)
      pixels[static_cast<size_t>(y) * on.width + left + x] =
          mix(on.bare[static_cast<size_t>(y - top) * length + x], colour,
              opacity);
  }
}
} // namespace splash::art
