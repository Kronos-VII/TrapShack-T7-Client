#include <trapshack/lobby_access.hpp>
#include <trapshack/party_status.hpp>
#include <trapshack/invite.hpp>
#include <trapshack/packet_queue.hpp>
#include <trapshack/page_data.hpp>
#include <trapshack/pending_join.hpp>
#include <trapshack/virtual_address.hpp>

#include <cstdio>
#include <cstring>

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
  std::puts(failures ? "tests failed" : "all tests passed");
  return failures ? 1 : 0;
}
