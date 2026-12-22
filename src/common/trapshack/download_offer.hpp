#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Decides what happens when the host picks something this PC does not have.
// Workshop content can be many gigabytes, so the player stays in control.
namespace trapshack {
struct download_choice {
  enum class kind : uint8_t { ask, automatic, off };
  kind mode{kind::ask};
  // Larger downloads are asked about, 0 means any size.
  uint64_t limit{};

  bool operator==(const download_choice &) const = default;
};
// The setting is "ask", "off", "any" or a number of gigabytes. Anything else
// means asking.
download_choice parse_download_choice(std::string_view setting);

struct download_item {
  std::string title;
  // Unknown when Steam does not tell.
  std::optional<uint64_t> size;
};

enum class download_verdict : uint8_t { ask, start, no_space };
download_verdict judge_download(const download_choice &choice,
                                const std::vector<download_item> &items,
                                std::optional<uint64_t> free_space);

// Such as "2.4 GB".
std::string describe_size(uint64_t bytes);
// The size, the free space and what is left of it afterwards.
std::string describe_download(const std::vector<download_item> &items,
                              std::optional<uint64_t> free_space);
// How much to free up first.
std::string describe_no_space(const std::vector<download_item> &items,
                              uint64_t free_space);
} // namespace trapshack
