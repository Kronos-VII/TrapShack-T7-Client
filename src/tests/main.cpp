#include <trapshack/lobby_access.hpp>
#include <trapshack/party_status.hpp>
#include <trapshack/gamepad_map.hpp>
#include <trapshack/invite.hpp>
#include <trapshack/packet_queue.hpp>
#include <trapshack/page_data.hpp>
#include <trapshack/pending_join.hpp>
#include <trapshack/release.hpp>
#include <trapshack/settings_file.hpp>
#include <trapshack/virtual_address.hpp>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include <windows.h>

int steam_check();

namespace {
int failures = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);         \
      ++failures;                                                              \
    }                                                                          \
  } while (false)

using namespace trapshack;

const invite SAMPLE{76561197960265729ULL, "0123456789abcdef"};

void invites_round_trip() {
  CHECK(make_invite(SAMPLE) == "trapshack:1:76561197960265729:0123456789abcdef");
  const auto parsed = parse_invite(make_invite(SAMPLE));
  CHECK(parsed && parsed->host_id == SAMPLE.host_id &&
        parsed->token == SAMPLE.token);
}

void other_versions_are_reported() {
  const auto parsed = parse_invite("trapshack:2:76561197960265729:0123456789abcdef");
  CHECK(!parsed && parsed.error() == invite_error::version_mismatch);
}

void bad_invites_are_rejected() {
  for (const char *bad :
       {"", "trapshack:1", "other:1:76561197960265729:0123456789abcdef",
        "trapshack:1:0:0123456789abcdef",
        "trapshack:1:99999999999999999999999:0123456789abcdef",
        "trapshack:1:-5:0123456789abcdef", "trapshack::1:0123456789abcdef",
        "trapshack:1:76561197960265729:0123456789ABCDEF",
        "trapshack:1:76561197960265729:0123456789abcde;",
        "trapshack:1:76561197960265729:0123456789abcdef quit",
        "trapshack:1:76561197960265729:0123456789abcdef:x"}) {
    const auto parsed = parse_invite(bad);
    CHECK(!parsed && parsed.error() == invite_error::malformed);
  }
}

void addresses_are_stable_and_unique() {
  address_table table;
  CHECK(table.address_for(SAMPLE.host_id) == 0xC6120001u);
  CHECK(table.address_for(SAMPLE.host_id) == 0xC6120001u);
  CHECK(table.address_for(SAMPLE.host_id + 1) == 0xC6120002u);
  CHECK(table.steam_id_for(0xC6120001u) == SAMPLE.host_id);
  CHECK(table.steam_id_for(0xC6120002u) == SAMPLE.host_id + 1);
  CHECK(!table.address_for(0));
  CHECK(!table.steam_id_for(0xC6120000u));
  CHECK(!table.steam_id_for(0xC6130000u));
  CHECK(!table.steam_id_for(0x7F000001u));
}

void only_the_reserved_range_is_virtual() {
  CHECK(address_table::is_virtual(0xC6120000u));
  CHECK(address_table::is_virtual(0xC613FFFFu));
  CHECK(!address_table::is_virtual(0xC6140000u));
  CHECK(!address_table::is_virtual(0xC611FFFFu));
}

void packets_keep_their_order() {
  packet_queue queue;
  const uint8_t bytes[]{1, 2, 3};
  queue.push(10, bytes, 3);
  queue.push(11, bytes + 1, 1);
  const auto first = queue.pop(100);
  const auto second = queue.pop(100);
  CHECK(first && first->from == 10 && first->data.size() == 3 &&
        first->data[2] == 3);
  CHECK(second && second->from == 11 && second->data.size() == 1 &&
        second->data[0] == 2);
  CHECK(!queue.pop(100));
}

void packets_that_do_not_fit_are_dropped() {
  packet_queue queue;
  const std::vector<uint8_t> huge(packet_queue::MAX_PACKET_SIZE + 1);
  queue.push(1, huge.data(), huge.size());
  CHECK(!queue.pop(huge.size()));
  queue.push(2, huge.data(), 50);
  queue.push(3, huge.data(), 10);
  const auto next = queue.pop(20);
  CHECK(next && next->from == 3);
}

void a_full_queue_drops_the_oldest() {
  packet_queue queue;
  const uint8_t byte = 0;
  for (uint64_t i = 0; i <= packet_queue::MAX_PACKETS; ++i)
    queue.push(i, &byte, 1);
  const auto first = queue.pop(1);
  CHECK(first && first->from == 1);
}

void joins_wait_for_the_menus() {
  pending_join pending;
  CHECK(!pending.take_if_ready(true));
  pending.set(SAMPLE);
  CHECK(!pending.take_if_ready(false));
  const auto taken = pending.take_if_ready(true);
  CHECK(taken && taken->host_id == SAMPLE.host_id);
  CHECK(!pending.take_if_ready(true));
}

void a_newer_invite_replaces_an_older_one() {
  pending_join pending;
  pending.set(SAMPLE);
  pending.set({SAMPLE.host_id + 1, SAMPLE.token});
  const auto taken = pending.take_if_ready(true);
  CHECK(taken && taken->host_id == SAMPLE.host_id + 1);
  pending.set(SAMPLE);
  pending.clear();
  CHECK(!pending.take_if_ready(true));
}

void only_the_right_friends_get_in() {
  using enum trapshack::lobby_answer;
  using trapshack::check_door;
  CHECK(check_door({}, "", "0") == closed);
  CHECK(check_door({}, "aaaa", "0") == closed);
  const trapshack::lobby_door open{"open", "", "0"};
  CHECK(check_door(open, "open", "0") == allowed);
  CHECK(check_door(open, "open", "55") == allowed);
  CHECK(check_door(open, "older", "0") == expired);
  CHECK(check_door(open, "", "0") == expired);
  const trapshack::lobby_door locked{"open", "invited", "77"};
  CHECK(check_door(locked, "open", "77") == allowed);
  CHECK(check_door(locked, "open", "0") == wrong_password);
  CHECK(check_door(locked, "open", "78") == wrong_password);
  CHECK(check_door(locked, "invited", "0") == allowed);
  const trapshack::lobby_door invited_only{"", "invited", "0"};
  CHECK(check_door(invited_only, "invited", "0") == allowed);
  CHECK(check_door(invited_only, "open", "0") == expired);
}

void party_status_round_trips() {
  const trapshack::party_status sent{"zm", "zm_zod", 3, 4, true};
  const std::string text = trapshack::make_party_status(sent);
  CHECK(!text.empty() && text.size() < 256);
  const auto got = trapshack::parse_party_status(text);
  CHECK(got && got->mode == "zm" && got->map == "zm_zod");
  CHECK(got && got->players == 3 && got->max_players == 4 && got->in_match);
}

void bad_party_status_is_refused() {
  using trapshack::parse_party_status;
  for (const char *text :
       {"", "zm", "xx|zm_zod|1|4|0", "zm|<b>|1|4|0", "zm|zm_zod|x|4|0",
        "zm|zm_zod|5|4|0", "zm|zm_zod|1|400|0", "zm|zm_zod|1|4|2",
        "zm|zm_zod|1|4|0|9", "zm|zm_zod|-1|4|0", "zm||1|4|0"})
    CHECK(!parse_party_status(text));
}

void workshop_pages_give_their_lists() {
  using trapshack::embedded_list;
  const char page[] =
      R"(x="{\"results\":[{\"title\":\"A \\\"b\\\" ] \\u00e9\",\"children\":[1,2]}],\"next\":[3]}";)";
  CHECK(embedded_list(page, "results") ==
        R"([{"title":"A \"b\" ] \u00e9","children":[1,2]}])");
  CHECK(embedded_list(page, "next") == "[3]");
  CHECK(embedded_list(page, "missing").empty());
  CHECK(embedded_list(R"(x="{\"results\":[{\"title\":)", "results").empty());
  CHECK(embedded_list(R"(x="{\"results\":[1,2";)", "results").empty());
}

std::string release_json(const std::string &tag, const std::string &url,
                         const std::string &digest,
                         const std::string &extra = "") {
  return R"({"tag_name":")" + tag + R"(",)" + extra +
         R"("assets":[{"name":"SHA256.txt","size":91,"browser_download_url":"x"},)"
         R"({"name":"TrapShack.T7.Client.exe","size":11059712,"digest":")" +
         digest + R"(","browser_download_url":")" + url + R"("}]})";
}

const std::string DOWNLOAD = "https://github.com/Kronos-VII/TrapShack-T7-Client/"
                             "releases/download/v1.0.6/TrapShack.T7.Client.exe";
const std::string DIGEST = "sha256:" + std::string(64, 'a');

void releases_are_read() {
  const auto found = parse_release(release_json("v1.0.6", DOWNLOAD, DIGEST));
  CHECK(found && found->version == "1.0.6" && found->url == DOWNLOAD &&
        found->sha256 == std::string(64, 'a') && found->size == 11059712);
}

void untrusted_releases_are_refused() {
  CHECK(!parse_release(""));
  CHECK(!parse_release("[]"));
  CHECK(!parse_release(R"({"message":"rate limit exceeded"})"));
  CHECK(!parse_release(release_json("latest", DOWNLOAD, DIGEST)));
  CHECK(!parse_release(release_json("v1.0.6", DOWNLOAD, "")));
  CHECK(!parse_release(release_json("v1.0.6", DOWNLOAD, "sha256:abc")));
  CHECK(!parse_release(
      release_json("v1.0.6", "https://example.com/TrapShack.exe", DIGEST)));
  CHECK(!parse_release(release_json(
      "v1.0.6", "http" + DOWNLOAD.substr(5), DIGEST)));
  CHECK(!parse_release(
      release_json("v1.0.6", DOWNLOAD, DIGEST, R"("draft":true,)")));
  CHECK(!parse_release(
      release_json("v1.0.6", DOWNLOAD, DIGEST, R"("prerelease":true,)")));
}

void only_higher_versions_are_newer() {
  CHECK(is_newer_version("1.0.6", "1.0.5"));
  CHECK(is_newer_version("1.0.10", "1.0.9"));
  CHECK(is_newer_version("2.0.0", "1.9.9"));
  CHECK(!is_newer_version("1.0.5", "1.0.5"));
  CHECK(!is_newer_version("1.0.4", "1.0.5"));
  for (const char *bad : {"", "1", "1.0", "1.0.x", "1.0.6.1", "v1.0.6", "1..6",
                          "-1.0.6", "99999999999.0.0"})
    CHECK(!is_newer_version(bad, "0.0.1"));
}

void write_text(const std::filesystem::path &file, const std::string &text) {
  std::ofstream(file, std::ios::binary) << text;
}
std::string read_text(const std::filesystem::path &file) {
  std::ifstream stream(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(stream), {}};
}

void programs_are_replaced_safely() {
  namespace fs = std::filesystem;
  const fs::path folder = fs::temp_directory_path() / "trapshack_tests";
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path program = folder / "TrapShack T7 Client.exe";
  const fs::path fresh = folder / "fresh";

  write_text(program, "one");
  write_text(fresh, "two");
  CHECK(replace_program(program, fresh));
  CHECK(read_text(program) == "two" && !fs::exists(fresh));

  // Again before the first one was cleaned up.
  write_text(fresh, "three");
  CHECK(replace_program(program, fresh));
  CHECK(read_text(program) == "three");

  // Nothing to put there: the program must survive.
  CHECK(!replace_program(program, fresh));
  CHECK(read_text(program) == "three");

  write_text(folder / "friends.txt", "mine");
  CHECK(remove_replaced_programs(program));
  CHECK(std::distance(fs::directory_iterator(folder),
                      fs::directory_iterator()) == 2);
  CHECK(read_text(program) == "three");
  fs::remove_all(folder);
}
void playstation_buttons_match_xbox_positions() {
  pad_reading pad{};
  CHECK(to_xinput(pad).buttons == 0);
  pad.south = true;
  CHECK(to_xinput(pad).buttons == 0x1000); // Cross is A
  pad = {};
  pad.east = true;
  CHECK(to_xinput(pad).buttons == 0x2000); // Circle is B
  pad = {};
  pad.west = true;
  CHECK(to_xinput(pad).buttons == 0x4000); // Square is X
  pad = {};
  pad.north = true;
  CHECK(to_xinput(pad).buttons == 0x8000); // Triangle is Y
  pad = {};
  pad.up = pad.down = pad.left = pad.right = true;
  CHECK(to_xinput(pad).buttons == 0x000F);
  pad = {};
  pad.start = true;
  pad.back = true;
  pad.left_stick = true;
  pad.right_stick = true;
  pad.left_shoulder = true;
  pad.right_shoulder = true;
  CHECK(to_xinput(pad).buttons == 0x03F0);
  pad = {};
  pad.touchpad = true;
  CHECK(to_xinput(pad).buttons == 0x0020); // the scoreboard, like Back
}

void sticks_and_triggers_are_converted() {
  pad_reading pad{};
  pad.left_x = 1000;
  pad.left_y = 1000; // down
  pad.right_x = -32768;
  pad.right_y = -32768; // fully up
  pad.left_trigger = 32767;
  pad.right_trigger = 0;
  const xinput_pad out = to_xinput(pad);
  CHECK(out.left_x == 1000);
  CHECK(out.left_y == -1000);
  CHECK(out.right_x == -32768);
  CHECK(out.right_y == 32767);
  CHECK(out.left_trigger == 255 && out.right_trigger == 0);
  pad = {};
  pad.left_y = 32767; // fully down
  pad.left_trigger = 128;
  CHECK(to_xinput(pad).left_y == -32767);
  CHECK(to_xinput(pad).left_trigger == 1);
}

void settings_survive_trouble() {
  namespace fs = std::filesystem;
  const fs::path folder = fs::temp_directory_path() / "trapshack_settings_test";
  fs::remove_all(folder);
  const fs::path file = folder / "players" / "properties.json";

  // The folder does not exist yet the first time.
  CHECK(store_setting(file, "name", "Zo\xC3\xAB"));
  CHECK(store_setting(file, "netPassword", "one"));
  CHECK(store_setting(file, "netPassword", "two"));
  CHECK(load_setting(file, "name") == "Zo\xC3\xAB");
  CHECK(load_setting(file, "netPassword") == "two");
  CHECK(!load_setting(file, "missing"));

  // Saving never leaves a half-written or extra file behind.
  CHECK(std::distance(fs::directory_iterator(file.parent_path()),
                      fs::directory_iterator()) == 1);

  // Written by an older version, with a byte order mark.
  write_text(file, "\xEF\xBB\xBF{\"name\":\"old\",\"count\":3}");
  CHECK(load_setting(file, "name") == "old");
  CHECK(!load_setting(file, "count"));
  CHECK(store_setting(file, "extra", "x"));
  CHECK(load_setting(file, "name") == "old");
  CHECK(read_text(file).find("\"count\":3") != std::string::npos);

  // A damaged file is set aside instead of being overwritten.
  write_text(file, "{\"name\":\"kep");
  CHECK(!load_setting(file, "name"));
  CHECK(store_setting(file, "name", "new"));
  CHECK(load_setting(file, "name") == "new");
  CHECK(read_text(folder / "players" / "properties.json.damaged") ==
        "{\"name\":\"kep");

  // A file that can't be opened right now must keep its settings.
  const HANDLE busy = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr,
                                  OPEN_EXISTING, 0, nullptr);
  CHECK(busy != INVALID_HANDLE_VALUE);
  CHECK(!store_setting(file, "other", "y"));
  CloseHandle(busy);
  CHECK(load_setting(file, "name") == "new");
  fs::remove_all(folder);
}
} // namespace

int main(const int argc, char **argv) {
  if (argc > 1 && std::strcmp(argv[1], "--steam-check") == 0)
    return steam_check();

  invites_round_trip();
  other_versions_are_reported();
  bad_invites_are_rejected();
  addresses_are_stable_and_unique();
  only_the_reserved_range_is_virtual();
  packets_keep_their_order();
  packets_that_do_not_fit_are_dropped();
  a_full_queue_drops_the_oldest();
  joins_wait_for_the_menus();
  a_newer_invite_replaces_an_older_one();
  only_the_right_friends_get_in();
  party_status_round_trips();
  bad_party_status_is_refused();
  workshop_pages_give_their_lists();
  releases_are_read();
  untrusted_releases_are_refused();
  only_higher_versions_are_newer();
  programs_are_replaced_safely();
  playstation_buttons_match_xbox_positions();
  sticks_and_triggers_are_converted();
  settings_survive_trouble();
  std::puts(failures ? "tests failed" : "all tests passed");
  return failures ? 1 : 0;
}
