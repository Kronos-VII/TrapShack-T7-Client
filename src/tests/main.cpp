#include <trapshack/config_text.hpp>
#include <trapshack/crash_report.hpp>
#include <trapshack/download_offer.hpp>
#include <trapshack/entity_watch.hpp>
#include <trapshack/frame_times.hpp>
#include <trapshack/gamepad_map.hpp>
#include <trapshack/invite.hpp>
#include <trapshack/language_files.hpp>
#include <trapshack/lobby_access.hpp>
#include <trapshack/packet_queue.hpp>
#include <trapshack/page_data.hpp>
#include <trapshack/party_status.hpp>
#include <trapshack/pending_join.hpp>
#include <trapshack/ready_check.hpp>
#include <trapshack/release.hpp>
#include <trapshack/round_status.hpp>
#include <trapshack/settings_file.hpp>
#include <trapshack/velocity_snap.hpp>
#include <trapshack/virtual_address.hpp>
#include <trapshack/zombie_records.hpp>
#include <utils/io.hpp>
#include <utils/string.hpp>

#include <algorithm>
#include <cmath>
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
  CHECK(make_invite(SAMPLE) ==
        "trapshack:1:76561197960265729:0123456789abcdef");
  const auto parsed = parse_invite(make_invite(SAMPLE));
  CHECK(parsed && parsed->host_id == SAMPLE.host_id &&
        parsed->token == SAMPLE.token);
}

void frame_times_are_summarized() {
  CHECK(summarize_frames({}).average_fps == 0.0f);
  std::vector<float> times(198, 10.0f);
  times.push_back(60.0f);
  times.push_back(40.0f);
  const frame_summary result = summarize_frames(times);
  CHECK(result.stutters == 2);
  CHECK(result.worst_ms == 60.0f);
  CHECK(result.low_fps == 20.0f);
  CHECK(result.average_fps > 95.0f && result.average_fps < 97.0f);
  // A steady 30 fps is slow, but nothing in it stutters.
  CHECK(summarize_frames(std::vector<float>(100, 33.0f)).stutters == 0);
}

void reports_have_no_account_name() {
  CHECK(without_account_name(R"(in C:\Users\Some One\AppData\a.dll now)") ==
        R"(in C:\Users\...\AppData\a.dll now)");
  CHECK(without_account_name("c:/users/me/x\nC:\\USERS\\Me") ==
        "c:/users/.../x\nC:\\USERS\\...");
  CHECK(without_account_name("D:\\Games\\users.dll") ==
        "D:\\Games\\users.dll");
  CHECK(without_account_name("").empty());
}

void a_full_map_warns_once() {
  entity_watch watch;
  CHECK(!watch.update(900));
  CHECK(watch.update(960));
  CHECK(!watch.update(1000));
  CHECK(!watch.update(890));
  CHECK(!watch.update(970));
  CHECK(!watch.update(500));
  CHECK(watch.update(970));
}

void other_versions_are_reported() {
  const auto parsed =
      parse_invite("trapshack:2:76561197960265729:0123456789abcdef");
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

const std::string DOWNLOAD =
    "https://github.com/Kronos-VII/TrapShack-T7-Client/"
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
  CHECK(!parse_release(
      release_json("v1.0.6", "http" + DOWNLOAD.substr(5), DIGEST)));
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
constexpr uint64_t GIB = 1ull << 30;

void download_settings_are_read() {
  using enum download_choice::kind;
  CHECK(parse_download_choice("ask") == download_choice{ask});
  CHECK(parse_download_choice("off") == download_choice{off});
  CHECK(parse_download_choice("any") == download_choice{automatic});
  CHECK(parse_download_choice("5") == (download_choice{automatic, 5 * GIB}));
  // Never download by itself because of a typo.
  for (const char *bad : {"", "0", "-1", "5x", "ANY", "99999999999999999999"})
    CHECK(parse_download_choice(bad) == download_choice{ask});
}

void downloads_respect_the_disk() {
  using enum download_verdict;
  const download_choice ask_first{};
  const auto up_to_5 = parse_download_choice("5");
  const auto any = parse_download_choice("any");
  const std::vector<download_item> modest{{"Test", 2 * GIB}};
  const std::vector<download_item> large{{"Test", 8 * GIB}};
  CHECK(judge_download(ask_first, modest, 500 * GIB) == ask);
  CHECK(judge_download(up_to_5, modest, 500 * GIB) == start);
  CHECK(judge_download(up_to_5, large, 500 * GIB) == ask);
  CHECK(judge_download(any, large, 500 * GIB) == start);
  // It fits, but would nearly fill the drive.
  CHECK(judge_download(any, large, 15 * GIB) == ask);
  CHECK(judge_download(any, large, 8 * GIB) == no_space);
  CHECK(judge_download(ask_first, large, 8 * GIB) == no_space);
  // Both together count.
  CHECK(judge_download(up_to_5, {{"A", 3 * GIB}, {"B", 3 * GIB}}, 500 * GIB) ==
        ask);
  // Without knowing the size or the space, somebody has to decide.
  CHECK(judge_download(any, {{"Test", {}}}, 500 * GIB) == ask);
  CHECK(judge_download(any, modest, {}) == ask);
  CHECK(judge_download(any, {}, 500 * GIB) == ask);
}

void downloads_are_described() {
  CHECK(describe_size(2 * GIB + GIB / 2) == "2.5 GB");
  CHECK(describe_size(300ull << 20) == "300 MB");
  CHECK(describe_size(1) == "1 MB");
  CHECK(describe_download({{"Test", 2 * GIB}}, 80 * GIB) ==
        "Test\n\nDownload: 2.0 GB\nFree space: 80.0 GB, 78.0 GB left "
        "afterwards");
  CHECK(describe_download({{"A", GIB}, {"B", {}}}, 80 * GIB) ==
        "A and B\n\nDownload: more than 1.0 GB\nFree space: 80.0 GB");
  CHECK(describe_download({{"Test", {}}}, {}) ==
        "Test\n\nDownload: size unknown");
  CHECK(describe_no_space({{"Test", 8 * GIB}}, 3 * GIB)
            .starts_with("Test needs 8.5 GB, but only 3.0 GB is free. Free up "
                         "5.5 GB first."));
}

struct jump {
  float height{};
  float seconds{};
};

jump try_jump(const float gravity, const int frame_ms) {
  const float frame = static_cast<float>(frame_ms) / 1000.0f;
  jump result;
  float speed = 200.0f;
  float height = 0.0f;
  while (height >= 0.0f && result.seconds < 20.0f) {
    speed = snap_velocity(speed - gravity * frame, frame);
    height += speed * frame;
    result.height = std::max(result.height, height);
    result.seconds += frame;
  }
  return result;
}

void jumps_are_the_same_at_every_frame_rate() {
  // Like the original at 60 frames per second and below.
  CHECK(snap_velocity(199.9f, 0.016f) == 199.0f);
  CHECK(snap_velocity(-2.7f, 0.05f) == -2.0f);
  CHECK(snap_velocity(0.0f, 0.004f) == 0.0f);
  CHECK(snap_velocity(0.001f, 0.004f) == 0.0f);
  // Moon and everywhere else.
  for (const float gravity : {136.0f, 800.0f}) {
    const jump original = try_jump(gravity, 17);
    for (const int frame_ms : {1, 2, 3, 4, 6, 8, 11}) {
      const jump now = try_jump(gravity, frame_ms);
      CHECK(std::abs(now.height / original.height - 1.0f) < 0.1f);
      CHECK(std::abs(now.seconds / original.seconds - 1.0f) < 0.1f);
    }
  }
}

void round_status_survives_the_trip() {
  const round_status status{.left = 24, .own_rules = true};
  CHECK(status.write() == "24 1");
  CHECK(round_status::parse("24 1") == status);
  CHECK(round_status::parse("0 0") == round_status{});
  for (const char *bad : {"", "24", "24 ", "24 2", "-1 0", "10000 0", "24 1x",
                          "x 1", "99999999999 0"})
    CHECK(!round_status::parse(bad));
}

void missing_languages_are_replaced() {
  const auto files =
      other_language_files("C:/BO3/mods/a_mod/zone/ge_core_mod.ff");
  CHECK(files.size() == LANGUAGE_PREFIXES.size() - 1);
  CHECK(files.at(0) == "C:/BO3/mods/a_mod/zone/en_core_mod.ff");
  // Made in French only, and played in English
  const auto english = other_language_files("workshop\\1\\en_zm_x.ff");
  CHECK(std::ranges::contains(english, "workshop\\1\\fr_zm_x.ff"));
  // The game's own files, and files without a language
  for (const char *path : {"C:/BO3/zone/ge_zm_moon.ff",
                           "C:/BO3/usermaps/zm_x/zone/zm_x.ff",
                           "C:/BO3/mods/a/zone/core_mod.ff", "mods/", ""})
    CHECK(other_language_files(path).empty());
}

void best_rounds_are_kept() {
  record_book book;
  zombie_match match{.started = 1000,
                     .seconds = 60,
                     .map = "zm_zod",
                     .title = "",
                     .round = 2,
                     .players = {"Bo"}};
  book.note(match);
  match.round = 12;
  match.seconds = 900;
  book.note(match);
  // The same match going on is not a second one.
  CHECK(book.matches() == 1 && book.seconds() == 900);
  CHECK(book.recent().size() == 1 && book.best_round("zm_zod") == 12);

  // A worse match later is remembered, but not as the best.
  book.note({.started = 5000,
             .seconds = 100,
             .map = "zm_zod",
             .title = "",
             .round = 5});
  CHECK(book.best_round("zm_zod") == 12 && book.best()[0].started == 1000);
  CHECK(book.recent()[0].round == 5 && book.matches() == 2);
  // Cheats never set a record.
  book.note({.started = 6000,
             .map = "zm_zod",
             .title = "",
             .round = 99,
             .cheats = true});
  CHECK(book.best_round("zm_zod") == 12 && book.recent()[0].round == 99);

  book.note({.started = 7000, .map = "zm_moon", .title = "", .round = 30});
  CHECK(book.best().size() == 2 && book.best()[0].map == "zm_moon");
  CHECK(book.best_round("zm_tomb") == 0);
  book.note({.started = 8000, .map = "", .title = "", .round = 3});
  book.note({.started = 8000, .map = "zm_zod", .title = "", .round = 0});
  CHECK(book.matches() == 4);
}

void records_round_trip() {
  record_book book;
  for (int i = 1; i <= 80; ++i)
    book.note({.started = i,
               .seconds = 10,
               .map = "zm_" + std::to_string(i),
               .title = "Quote \" Zo\xC3\xAB",
               .round = 7,
               .players = {"Ann", "Bo"}});
  const auto again = record_book::parse(book.write());
  CHECK(again && again->best() == book.best());
  CHECK(again && again->recent() == book.recent());
  CHECK(again && again->matches() == 80 && again->seconds() == 800);
  // Old matches make room, but their records stay.
  CHECK(book.recent().size() == 50 && book.best().size() == 80);

  for (const char *bad : {"", "[]", "{}", "{\"version\":2}", "{\"version\":1"})
    CHECK(!record_book::parse(bad));
  const auto odd = record_book::parse(
      "{\"version\":1,\"best\":[3,{},{\"map\":\"zm_a\",\"round\":-4},"
      "{\"map\":\"zm_b\",\"round\":4,\"players\":[1,\"Bo\"]}],"
      "\"recent\":{},\"matches\":\"x\"}");
  CHECK(odd && odd->best().size() == 1 && odd->matches() == 0);
  CHECK(odd && odd->best()[0].players == std::vector<std::string>{"Bo"});
}

const ready_content WANTED{"1.0.9",   "",         "",     "",
                           "zm_test", "12345678", "Test", "aaaa"};

void copies_are_judged() {
  using enum trapshack::ready_state;
  const ready_copy same{"1.0.9", false, "", true, "aaaa", false};
  CHECK(judge_copy(WANTED, same) == fine);
  auto own = same;
  own.version = "1.0.8";
  CHECK(judge_copy(WANTED, own) == other_version);
  own = same;
  own.map_hash = "bbbb";
  CHECK(judge_copy(WANTED, own) == other_map);
  // Could not be read on one side, which says nothing about the copy.
  own.map_hash = "";
  CHECK(judge_copy(WANTED, own) == fine);
  own.has_map = false;
  CHECK(judge_copy(WANTED, own) == missing_map);
  own.downloading = true;
  CHECK(judge_copy(WANTED, own) == downloading);
  // Downloading something else changes nothing for this match.
  own = same;
  own.downloading = true;
  CHECK(judge_copy(WANTED, own) == fine);

  auto stock = WANTED;
  stock.map_id = "";
  own = same;
  own.has_map = false;
  CHECK(judge_copy(stock, own) == missing_dlc);

  auto modded = WANTED;
  modded.mod = "87654321";
  modded.mod_hash = "cccc";
  CHECK(judge_copy(modded, same) == missing_mod);
  own = same;
  own.has_mod = true;
  own.mod_hash = "dddd";
  CHECK(judge_copy(modded, own) == other_mod);
}

void ready_rows_are_described() {
  ready_row row{1, "Ann", ready_state::fine};
  CHECK(describe_ready(row) == "Not ready");
  row.ready = true;
  CHECK(describe_ready(row) == "Ready");
  row = {1, "Ann", ready_state::downloading, 43, false, true};
  CHECK(describe_ready(row) == "Downloading 43%");
  for (int i = 0; i <= static_cast<int>(ready_state::last); ++i)
    CHECK(!describe_ready({1, "", static_cast<ready_state>(i)}).empty());

  CHECK(list_unready({}).empty());
  std::vector<ready_row> rows{{1, "Ann", ready_state::fine, 0, true}};
  CHECK(list_unready(rows).empty());
  rows.push_back({2, "Bo", ready_state::fine});
  CHECK(list_unready(rows) == "Bo");
  rows.push_back({3, "", ready_state::silent});
  CHECK(list_unready(rows) == "Bo and a friend");
  rows.push_back({4, "Di", ready_state::fine});
  rows.push_back({5, "Ed", ready_state::fine});
  CHECK(list_unready(rows) == "Bo, a friend and 2 more");
}

void ready_messages_round_trip() {
  const ready_answer sent{5, 7, ready_state::downloading, 43, false, "1.0.9"};
  const auto got = parse_ready_answer(make_ready_answer(sent));
  CHECK(got && got->player == 5 && got->round == 7 &&
        got->state == ready_state::downloading);
  CHECK(got && got->progress == 43 && !got->ready && got->version == "1.0.9");

  ready_sheet sheet{3, WANTED, {}};
  auto back = parse_ready_sheet(make_ready_sheet(sheet));
  CHECK(back && back->round == 3 && back->content == WANTED);
  CHECK(back && back->rows.empty());
  sheet.rows = {{1, "Ann", ready_state::fine, 0, true, false},
                {2, "", ready_state::missing_map, 0, false, true}};
  back = parse_ready_sheet(make_ready_sheet(sheet));
  CHECK(back && back->rows == sheet.rows);
}

void ready_messages_stay_clean() {
  // A name can't break the message or colour the menu.
  ready_sheet sheet{1, WANTED, {{1, "^1a|b;c\n", ready_state::fine, 0, true}}};
  auto back = parse_ready_sheet(make_ready_sheet(sheet));
  CHECK(back && back->rows.size() == 1 && back->rows[0].name == "1abc");
  // Cut in front of a letter, not in the middle of it.
  sheet.rows[0].name = std::string(23, 'x') + "\xC3\xA9";
  back = parse_ready_sheet(make_ready_sheet(sheet));
  CHECK(back && back->rows[0].name == std::string(23, 'x'));

  sheet.content.map_title = std::string(500, 'm');
  sheet.content.mod_title = std::string(500, 'm');
  sheet.rows.clear();
  for (uint64_t id = 1; id <= 30; ++id)
    sheet.rows.push_back({76561197960265728ULL + id, std::string(80, 'n'),
                          ready_state::downloading, 100, false, true});
  const std::string full = make_ready_sheet(sheet);
  CHECK(full.size() <= 1300);
  CHECK(parse_ready_sheet(full));
}

void bad_ready_messages_are_refused() {
  for (const char *text :
       {"", "1", "1|5|1|1|0|0", "2|5|1|1|0|0|1.0", "1|5|x|1|0|0|1.0",
        "1|0|1|1|0|0|1.0", "1|5|1|99|0|0|1.0", "1|5|1|1|101|0|1.0",
        "1|5|1|1|0|2|1.0", "1|5|1|1|0|0|1.0|9", "1|5|1|1|0|0|^1"})
    CHECK(!parse_ready_answer(text));
  const std::string good = make_ready_sheet({1, WANTED, {}});
  CHECK(parse_ready_sheet(good));
  CHECK(!parse_ready_sheet(""));
  CHECK(!parse_ready_sheet("9" + good.substr(1)));
  CHECK(!parse_ready_sheet(good + ";"));
  CHECK(!parse_ready_sheet(good + ";1|Ann|1|0|1"));
  CHECK(!parse_ready_sheet(good + ";x|Ann|1|0|1|0"));
  CHECK(!parse_ready_sheet(good + ";1|Ann|99|0|1|0"));
  auto bad = WANTED;
  bad.map = "../zm";
  CHECK(!parse_ready_sheet(make_ready_sheet({1, bad, {}})));
  bad = WANTED;
  bad.map_id = "12a";
  CHECK(!parse_ready_sheet(make_ready_sheet({1, bad, {}})));
}

void the_host_keeps_track() {
  using enum trapshack::ready_state;
  ready_desk desk;
  CHECK(desk.set_content(WANTED));
  CHECK(!desk.set_content(WANTED));
  // Steam friends 101 and 102 are players 1 and 2 in the game's lobby.
  desk.set_members({{1, "^1A|nn"}}, 800);
  CHECK(desk.sheet(800).rows[0].name == "1Ann");
  desk.set_members({}, 850);
  desk.expect(101, "Ann", 900);
  desk.expect(102, "Bo", 900);
  desk.set_members({{1, "Ann"}, {2, "Bo"}}, 1000);
  auto sheet = desk.sheet(1000);
  CHECK(sheet.rows.size() == 2);
  CHECK(sheet.rows[0].state == checking);
  CHECK(desk.audience(1000).size() == 2);
  const auto answer = [&](const uint32_t round, const ready_state state,
                          const int64_t now, const char *version = "1.0.9") {
    desk.receive(101, {1, round, state, 0, true, version}, now);
    return desk.sheet(now).rows[0];
  };
  answer(sheet.round, fine, 2000);
  desk.set_members({{1, "Ann"}, {2, "Bo"}}, 12000);
  auto row = answer(sheet.round, fine, 12000);
  CHECK(row.ready && row.state == fine);
  // An older TrapShack never answers.
  row = desk.sheet(12000).rows[1];
  CHECK(row.state == silent && !row.ready);
  // Somebody with a problem is never ready, whatever they say.
  CHECK(!answer(sheet.round, missing_map, 12100).ready);
  row = answer(sheet.round, fine, 12200, "1.0.8");
  CHECK(row.state == other_version && !row.ready);

  // Another map clears every Ready, also one that is still on its way.
  answer(sheet.round, fine, 12300);
  auto other = WANTED;
  other.map = "zm_other";
  CHECK(desk.set_content(other));
  row = answer(sheet.round, fine, 12400);
  CHECK(!row.ready && row.state == checking);
  const uint32_t round = desk.sheet(12400).round;
  CHECK(round != sheet.round);
  CHECK(answer(round, fine, 12500).ready);
  // Gone quiet after answering before.
  row = desk.sheet(40000).rows[0];
  CHECK(!row.ready && row.state == checking);

  // Leaving takes them off the list at once.
  answer(round, fine, 40500);
  desk.set_members({}, 41000);
  CHECK(desk.sheet(41000).rows.empty());
  // Still asked, since they may come back.
  CHECK(desk.audience(41000).size() == 2);
  desk.set_members({}, 900000);
  CHECK(desk.audience(900000).empty());
}

void a_long_match_forgets_nobody() {
  ready_desk desk;
  desk.set_content(WANTED);
  desk.expect(101, "Ann", 0);
  desk.set_members({{1, "Ann"}}, 1000);
  desk.receive(101, {1, 1, ready_state::fine, 0, true, "1.0.9"}, 2000);
  // Nobody answers during a match. The lobby may be empty for a moment after.
  constexpr int64_t AFTER = 60 * 60 * 1000;
  desk.set_members({}, AFTER);
  CHECK(desk.audience(AFTER).empty());
  desk.set_members({{1, "Ann"}}, AFTER + 1000);
  CHECK(desk.audience(AFTER + 1000).size() == 1);
  CHECK(!desk.sheet(AFTER + 1000).rows[0].ready);
  desk.receive(101, {1, 1, ready_state::fine, 0, true, "1.0.9"}, AFTER + 2000);
  CHECK(desk.sheet(AFTER + 2000).rows[0].ready);
}

void friends_on_their_way_are_listed() {
  ready_desk desk;
  desk.set_content(WANTED);
  // Nobody we did not let in gets on the list.
  desk.receive(109, {9, 1, ready_state::fine, 0, true, "1.0.9"}, 100);
  CHECK(desk.sheet(100).rows.empty() && desk.audience(100).empty());

  desk.expect(101, "Ann", 1000);
  CHECK(desk.sheet(1000).rows.empty());
  // They have not seen the sheet yet, so their round is not ours.
  desk.receive(101, {1, 0, ready_state::downloading, 43, false, "1.0.9"}, 1100);
  auto sheet = desk.sheet(1200);
  CHECK(sheet.rows.size() == 1 && sheet.rows[0].arriving);
  CHECK(sheet.rows.size() == 1 && sheet.rows[0].progress == 43);
  CHECK(sheet.rows.size() == 1 && sheet.rows[0].name == "Ann");
  // Closed the game while downloading.
  CHECK(desk.sheet(60000).rows.empty());

  desk.receive(101, {1, 0, ready_state::downloading, 90, false, "1.0.9"},
               60100);
  desk.set_members({{1, "Ann"}}, 61000);
  sheet = desk.sheet(61000);
  CHECK(sheet.rows.size() == 1 && !sheet.rows[0].arriving);
}

void long_messages_are_kept_whole() {
  // The buffer for these starts small and has to grow with the message
  const std::string text(100000, 'x');
  const std::string made = utils::string::va("[%s]", text.c_str());
  CHECK(made == "[" + text + "]");
}

void failed_saves_are_reported() {
  namespace fs = std::filesystem;
  const fs::path folder = fs::temp_directory_path() / "trapshack_io_test";
  fs::remove_all(folder);
  const fs::path file = folder / "new" / "save.bin";
  CHECK(utils::io::write_file(file, std::string("one")));
  CHECK(utils::io::write_file(file, std::string("two"), true));
  CHECK(read_text(file) == "onetwo");

  // The file opens, but nothing can be written: like a full disk.
  const HANDLE locked = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                    OPEN_EXISTING, 0, nullptr);
  CHECK(locked != INVALID_HANDLE_VALUE);
  CHECK(LockFile(locked, 0, 0, MAXDWORD, 0) != FALSE);
  CHECK(!utils::io::write_file(file, std::string("three"), true));
  CloseHandle(locked);

  // A file stands where the folder should be.
  bool saved = true;
  try {
    saved = utils::io::write_file(file / "below" / "save.bin",
                                  std::string("x"));
  } catch (const std::exception &) {
    std::puts("write_file threw");
  }
  CHECK(!saved);
  fs::remove_all(folder);
}

void saves_replace_the_old_file_whole() {
  namespace fs = std::filesystem;
  using utils::io::replace_file;
  const fs::path folder = fs::temp_directory_path() / "trapshack_io_test";
  fs::remove_all(folder);
  const fs::path file = folder / "stats.ddl";
  CHECK(replace_file(file, "one"));
  CHECK(replace_file(file, "two"));
  CHECK(read_text(file) == "two");

  const HANDLE busy = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                  nullptr, OPEN_EXISTING, 0, nullptr);
  CHECK(busy != INVALID_HANDLE_VALUE);
  CHECK(!replace_file(file, "three"));
  CloseHandle(busy);
  CHECK(read_text(file) == "two");
  CHECK(std::distance(fs::directory_iterator(folder),
                      fs::directory_iterator()) == 1);
  fs::remove_all(folder);
}

void folders_are_replaced_or_kept() {
  namespace fs = std::filesystem;
  using utils::io::replace_directory;
  const fs::path folder = fs::temp_directory_path() / "trapshack_io_test";
  fs::remove_all(folder);
  const fs::path profile = folder / "players";
  const fs::path backup = folder / "restore";
  CHECK(utils::io::write_file(profile / "stats", std::string("now")));
  CHECK(utils::io::write_file(backup / "stats", std::string("before")));

  // A file in use keeps its folder where it is.
  const HANDLE busy =
      CreateFileW((profile / "stats").c_str(), GENERIC_READ, FILE_SHARE_READ,
                  nullptr, OPEN_EXISTING, 0, nullptr);
  CHECK(busy != INVALID_HANDLE_VALUE);
  CHECK(!replace_directory(profile, backup));
  CloseHandle(busy);
  CHECK(read_text(profile / "stats") == "now" && fs::exists(backup / "stats"));

  CHECK(replace_directory(profile, backup));
  CHECK(read_text(profile / "stats") == "before");
  CHECK(std::distance(fs::directory_iterator(folder),
                      fs::directory_iterator()) == 1);

  CHECK(!replace_directory(profile, backup));
  CHECK(read_text(profile / "stats") == "before");
  // Nothing there yet.
  CHECK(replace_directory(folder / "first", profile));
  CHECK(read_text(folder / "first" / "stats") == "before");
  fs::remove_all(folder);
}

void config_entries_are_changed_in_place() {
  std::string config = "// FOV = \"1\"\r\nCgFOV = \"2\"\r\n"
                       "FOV = \"80\" // 65 to 120\r\nVsync = \"0\"";
  CHECK(read_config_entry(config, "FOV =") == "80");
  CHECK(!read_config_entry(config, "MaxFPS ="));
  write_config_entry(config, "FOV =", "1\"0\n0");
  write_config_entry(config, "MaxFPS =", "165");
  CHECK(config == "// FOV = \"1\"\r\nCgFOV = \"2\"\r\n"
                  "FOV = \"100\" // 65 to 120\r\nVsync = \"0\"\n"
                  "MaxFPS = \"165\"\n");

  config = "set g_password_old \"a\"\nset g_password \"\"\n";
  CHECK(read_config_entry(config, "set g_password") == "");
  write_config_entry(config, "set g_password", "x");
  CHECK(config == "set g_password_old \"a\"\nset g_password \"x\"\n");

  // A broken line must not borrow the quote of the next one.
  CHECK(!read_config_entry("FOV = \"8\nVsync = \"0\"", "FOV ="));
  config.clear();
  write_config_entry(config, "FOV =", "90");
  CHECK(config == "FOV = \"90\"\n");
}

void any_folder_name_becomes_text() {
  using utils::io::path_text;
  using utils::io::text_path;
  // No Windows code page has all of these letters.
  const std::filesystem::path path = L"C:\\mods\\Zo\u00EB \u65E5\u672C \u0416";
  const std::string text = "C:\\mods\\Zo\xC3\xAB \xE6\x97\xA5\xE6\x9C\xAC \xD0\x96";
  CHECK(path_text(path) == text);
  CHECK(text_path(text) == path);
  CHECK(path_text({}).empty() && text_path("").empty());
  // Saved by an older version, not UTF-8.
  CHECK(text_path("C:\\caf\xE9") == std::filesystem::path("C:\\caf\xE9"));
}

void long_text_is_cut_between_letters() {
  using utils::string::shorten;
  CHECK(shorten("abc", 3) == "abc");
  CHECK(shorten("abcd", 3) == "abc...");
  CHECK(shorten("ab\xC3\xAB", 3) == "ab...");
  CHECK(shorten("ab\xC3\xAB", 4) == "ab\xC3\xAB");
}
} // namespace

int main(const int argc, char **argv) {
  if (argc > 1 && std::strcmp(argv[1], "--steam-check") == 0)
    return steam_check();

  invites_round_trip();
  frame_times_are_summarized();
  a_full_map_warns_once();
  reports_have_no_account_name();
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
  copies_are_judged();
  ready_rows_are_described();
  ready_messages_round_trip();
  ready_messages_stay_clean();
  bad_ready_messages_are_refused();
  download_settings_are_read();
  downloads_respect_the_disk();
  downloads_are_described();
  jumps_are_the_same_at_every_frame_rate();
  round_status_survives_the_trip();
  missing_languages_are_replaced();
  best_rounds_are_kept();
  records_round_trip();
  the_host_keeps_track();
  a_long_match_forgets_nobody();
  friends_on_their_way_are_listed();
  long_messages_are_kept_whole();
  failed_saves_are_reported();
  saves_replace_the_old_file_whole();
  folders_are_replaced_or_kept();
  config_entries_are_changed_in_place();
  any_folder_name_becomes_text();
  long_text_is_cut_between_letters();
  std::puts(failures ? "tests failed" : "all tests passed");
  return failures ? 1 : 0;
}
