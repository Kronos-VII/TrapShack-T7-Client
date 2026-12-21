#include <std_include.hpp>

#include "loader/component_loader.hpp"

#include "nat.hpp"
#include "network.hpp"
#include "scheduler.hpp"
#include "steam_transport.hpp"

#include <trapshack/packet_queue.hpp>
#include <trapshack/pending_join.hpp>
#include <trapshack/steam_session.hpp>
#include <trapshack/virtual_address.hpp>

#include <utils/concurrency.hpp>

namespace steam_transport {
namespace {
constexpr uint16_t VIRTUAL_PORT = 27017;
constexpr const char JOIN_VARIABLE[] = "TRAPSHACK_JOIN";

trapshack::address_table addresses;
trapshack::packet_queue incoming;
trapshack::pending_join accepted;
std::atomic_uint64_t accepted_host{};
utils::concurrency::container<std::optional<trapshack::invite_error>>
    last_invite_error;

void accept_invite(const std::string &text) {
  const auto parsed = trapshack::parse_invite(text);
  if (!parsed) {
    last_invite_error.access([&](auto &error) { error = parsed.error(); });
    return;
  }
  if (parsed->host_id == trapshack::steam_session::own_id())
    return;
  join(*parsed);
}

bool allow_session(const uint64_t steam_id) {
  if (trapshack::steam_session::is_friend(steam_id))
    return true;
  const auto address = address_of(steam_id);
  return address && nat::is_lobby_peer(*address);
}
} // namespace

void start() {
  static std::once_flag read_variable;
  std::call_once(read_variable, [] {
    char value[256]{};
    const DWORD length =
        GetEnvironmentVariableA(JOIN_VARIABLE, value, sizeof(value));
    SetEnvironmentVariableA(JOIN_VARIABLE, nullptr);
    if (length > 0 && length < sizeof(value))
      accept_invite(value);
  });

  trapshack::steam_session::start({
      .invite = [](uint64_t, const std::string &text) { accept_invite(text); },
      .allow_session = allow_session,
      .message =
          [](const uint64_t from, const uint8_t *data, const size_t size) {
            incoming.push(from, data, size);
          },
  });
}

void stop() { trapshack::steam_session::stop(); }

bool owns(const sockaddr_in &address) {
  return address.sin_family == AF_INET &&
         trapshack::address_table::is_virtual(
             ntohl(address.sin_addr.s_addr));
}

int send(const char *data, const int size, const sockaddr_in &to) {
  const auto steam_id = addresses.steam_id_for(ntohl(to.sin_addr.s_addr));
  if (steam_id && size > 0)
    trapshack::steam_session::send(*steam_id, data,
                                   static_cast<uint32_t>(size));
  // Like UDP, a packet that can't be delivered is not an error.
  return size;
}

int receive(char *buffer, const int capacity, sockaddr_in &from) {
  while (capacity > 0) {
    const auto next = incoming.pop(static_cast<size_t>(capacity));
    if (!next)
      return 0;
    const auto address = addresses.address_for(next->from);
    if (!address || next->data.empty())
      continue;
    from = {};
    from.sin_family = AF_INET;
    from.sin_port = htons(VIRTUAL_PORT);
    from.sin_addr.s_addr = htonl(*address);
    std::memcpy(buffer, next->data.data(), next->data.size());
    return static_cast<int>(next->data.size());
  }
  return 0;
}

std::optional<game::net::netadr_t> address_of(const uint64_t steam_id) {
  const auto address = addresses.address_for(steam_id);
  if (!address)
    return std::nullopt;
  return network::address_from_ip(htonl(*address), VIRTUAL_PORT);
}

std::optional<uint64_t> steam_id_of(const game::net::netadr_t &address) {
  return network::is_ip_address(address)
             ? addresses.steam_id_for(ntohl(address.addr))
             : std::nullopt;
}

std::optional<trapshack::invite> take_accepted_invite(const bool ready) {
  auto result = accepted.take_if_ready(ready);
  if (result)
    accepted_host = 0;
  return result;
}

void join(const trapshack::invite &target) {
  // First, or taking the invite in between would leave it set for good.
  accepted_host = target.host_id;
  accepted.set(target);
}

uint64_t accepted_invite_host() { return accepted_host; }

bool has_accepted_invite() { return accepted_host != 0; }

std::optional<trapshack::invite_error> take_invite_error() {
  std::optional<trapshack::invite_error> result;
  last_invite_error.access([&](auto &error) { std::swap(result, error); });
  return result;
}

void pass_invite_to_child(const std::function<bool()> &start_child) {
  const auto value = take_accepted_invite(true);
  if (value)
    SetEnvironmentVariableA(JOIN_VARIABLE,
                            trapshack::make_invite(*value).c_str());
  const bool started = start_child();
  SetEnvironmentVariableA(JOIN_VARIABLE, nullptr);
  // Keep the invite if the game never got it.
  if (value && !started)
    join(*value);
}

struct component final : client_component {
  DEFINE_COMPONENT_NAME("steam_transport");

  void post_unpack() override {
    start();
    scheduler::loop(
        [] {
          static std::string last;
          const bool connected = trapshack::steam_session::connected();
          std::string now =
              connected ? "connected" : trapshack::steam_session::last_error();
          if (now.empty() || now == last)
            return;
          last = std::move(now);
          if (connected)
            printf("Steam friends: connected, %zu friends\n",
                   trapshack::steam_session::friends().size());
          else
            printf("Steam friends: %s\n", last.c_str());
        },
        scheduler::pipeline::main, 2s);
  }
  void pre_destroy() override { stop(); }
};
} // namespace steam_transport

REGISTER_COMPONENT(steam_transport::component)
