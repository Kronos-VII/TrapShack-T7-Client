#include <std_include.hpp>

#include "../imgui_overlay.hpp"
#include "../scheduler.hpp"
#include "../toast.hpp"
#include "workshop.hpp"

#include <game/utils.hpp>

namespace workshop {
namespace {
std::atomic<uint32_t> latest_offer{};

struct open_question {
  uint32_t offer{};
  uint32_t confirmation{};
};
// Only the main thread uses these.
open_question question{};
uint32_t last_decided{};

std::vector<trapshack::download_item>
look_up(std::vector<offer_item> &items) {
  std::vector<std::string> ids;
  for (const offer_item &item : items)
    ids.push_back(item.id);
  const std::vector<item_details> details = get_details(ids);

  std::vector<trapshack::download_item> result;
  for (offer_item &item : items) {
    uint64_t size{};
    const auto found = std::ranges::find(details, item.id, &item_details::id);
    if (found != details.end()) {
      size = found->file_size;
      if (!found->title.empty())
        item.title = found->title;
    }
    if (!size)
      size = scrape_workshop_file_size_bytes(item.id);
    if (item.title.empty())
      item.title = "Workshop item " + item.id;
    result.push_back(
        {item.title, size ? std::optional<uint64_t>{size} : std::nullopt});
  }
  return result;
}

std::optional<uint64_t> free_space() {
  ULARGE_INTEGER bytes{};
  if (!GetDiskFreeSpaceExW(game::get_game_path().c_str(), &bytes, nullptr,
                           nullptr))
    return std::nullopt;
  return bytes.QuadPart;
}

void start(const std::vector<offer_item> &items,
           const std::vector<trapshack::download_item> &sizes,
           const bool show_overlay) {
  std::string titles;
  uint64_t total{};
  for (size_t i = 0; i < items.size(); ++i) {
    const uint64_t size = sizes[i].size.value_or(0);
    if (!queue::add(items[i].id, items[i].type, items[i].title, size,
                    show_overlay))
      continue;
    titles += (titles.empty() ? "" : " and ") + items[i].title;
    total += size;
  }
  if (!titles.empty() && !show_overlay)
    toast::info("Downloading",
                titles + (total ? " (" + trapshack::describe_size(total) + ")"
                                : std::string{}));
}

void decide(const offer_request &request, const uint32_t number,
            const std::vector<trapshack::download_item> &sizes,
            const std::optional<uint64_t> space) {
  if (number != latest_offer ||
      (request.still_wanted && !request.still_wanted()))
    return;
  last_decided = number;
  switch (judge_download(request.choice, sizes, space)) {
  case trapshack::download_verdict::no_space:
    game::ui::UI_OpenErrorPopupWithMessage(
        game::LOCAL_CLIENT_0, game::errorCode::UI,
        describe_no_space(sizes, *space).c_str());
    break;
  case trapshack::download_verdict::start:
    start(request.items, sizes, request.show_overlay);
    break;
  case trapshack::download_verdict::ask:
    question = {number,
                imgui_overlay::show_confirmation(
                    "Download from the Workshop?",
                    request.reason + "\n\n" + describe_download(sizes, space),
                    [items = request.items, sizes,
                     show_overlay = request.show_overlay] {
                      start(items, sizes, show_overlay);
                    },
                    {}, {"Download", "Not now"})};
    break;
  }
}
} // namespace

uint32_t offer(offer_request request) {
  const uint32_t number = ++latest_offer;
  // Steam can take seconds to answer, which must not stop the game.
  std::thread([number, request = std::move(request)]() mutable {
    std::vector<trapshack::download_item> sizes;
    try {
      sizes = look_up(request.items);
    } catch (const std::exception &e) {
      printf("[ Workshop ] Could not look up a download: %s\n", e.what());
      return;
    }
    scheduler::once(
        [number, sizes, space = free_space(), request = std::move(request)] {
          decide(request, number, sizes, space);
        },
        scheduler::pipeline::main);
  }).detach();
  return number;
}

bool withdraw_offer(const uint32_t number) {
  uint32_t expected = number;
  if (latest_offer.compare_exchange_strong(expected, number + 1) &&
      last_decided != number)
    return true;
  return question.offer == number &&
         imgui_overlay::close_confirmation(
             std::exchange(question, {}).confirmation);
}
} // namespace workshop
