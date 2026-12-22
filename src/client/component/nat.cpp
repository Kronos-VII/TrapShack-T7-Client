#include <std_include.hpp>

#include "game/impl/ugc/ugc.hpp"
#include "loader/component_loader.hpp"

#include "game/utils.hpp"

#include "auth.hpp"
#include "friends.hpp"
#include "getinfo.hpp"
#include "nat.hpp"
#include "network.hpp"
#include "network_password.hpp"
#include "party.hpp"
#include "profile_infos.hpp"
#include "ready_check.hpp"
#include "scheduler.hpp"
#include "steam_transport.hpp"
#include "toast.hpp"
#include "workshop/workshop.hpp"

#include <trapshack/lobby_access.hpp>
#include <trapshack/party_status.hpp>
#include <trapshack/steam_session.hpp>

#include <utils/hook.hpp>
#include <utils/string.hpp>

#include <random>
#include <sstream>

namespace nat {
namespace {
constexpr std::chrono::seconds PUBLISH_INTERVAL = 2s;
// Steam can need a few seconds to open the first route between two friends.
constexpr std::chrono::seconds STEAM_JOIN_TIMEOUT = 20s;
constexpr std::chrono::seconds DIRECT_JOIN_TIMEOUT = 4s;
constexpr const char *FRIEND_REJOIN_ROUTE = "192.0.2.254:40000";

// Friends can join without being invited.
bool open_to_friends{};
std::string open_token;
// Lets friends we invited in, whether or not the party is open.
std::string invite_token;
uint64_t joining_friend{};

struct joined_match {
  std::string token;
  game::net::netadr_t host{};
};

std::optional<joined_match> joined;

struct lobby_request {
  bool active{};
  std::string token;
  game::net::netadr_t host{};
  std::string message;
  std::chrono::steady_clock::time_point expires;
  std::chrono::steady_clock::time_point next_send;
  std::function<void()> fallback;
};

lobby_request lobby_joining;
std::function<void()> game_join_fallback;
std::optional<game::net::netadr_t> server_lobby;
std::optional<std::pair<game::net::netadr_t, game::XUID>> game_lobby_host;
std::mutex peers_mutex;
typedef std::unordered_map<std::string, game::net::netadr_t> lobbyPeerMap_t;
lobbyPeerMap_t lobby_peers;
utils::hook::detour dw_common_addr_to_netadr_hook;
utils::hook::detour dw_get_connection_status_hook;
utils::hook::detour send_join_response_hook;

std::string payload_string(const network::data_view &data) {
  return {reinterpret_cast<const char *>(data.data()), data.size()};
}

std::vector<std::string> fields(const std::string &value) {
  std::istringstream input(value);
  std::vector<std::string> result;
  for (std::string field; input >> field;)
    result.emplace_back(std::move(field));
  return result;
}

bool valid_token(const std::string &token) {
  if (token.size() < 8 || token.size() > 64)
    return false;

  return std::all_of(token.begin(), token.end(), [](const unsigned char c) {
    return std::isalnum(c) || c == '-' || c == '_';
  });
}

std::string new_token() {
  static constexpr char alphabet[] = "0123456789abcdef";
  std::random_device entropy;
  std::mt19937 generator(entropy());
  std::uniform_int_distribution<unsigned int> pick(0, 15);
  std::string result(16, '0');
  for (auto &character : result)
    character = alphabet[pick(generator)];
  return result;
}

std::string to_hex(const void *data, const size_t size) {
  std::string result;
  for (size_t i = 0; i < size; ++i)
    result += std::format("{:02x}", static_cast<const uint8_t *>(data)[i]);
  return result;
}

bool from_hex(const std::string &text, void *out, const size_t size) {
  if (text.size() != size * 2)
    return false;
  uint8_t *bytes = static_cast<uint8_t *>(out);
  for (size_t i = 0; i < size; ++i) {
    if (std::from_chars(text.data() + i * 2, text.data() + i * 2 + 2, bytes[i],
                        16)
            .ec != std::errc{})
      return false;
  }
  return true;
}

std::string peer_key(const game::net::XNADDR &address) {
  return std::string(reinterpret_cast<const char *>(address.addrBuff),
                     sizeof(game::net::XNADDR));
}

void add_peer(const game::net::XNADDR &address,
              const game::net::netadr_t &endpoint) {
  {
    std::scoped_lock lock(peers_mutex);
    lobby_peers.insert_or_assign(peer_key(address), endpoint);
  }
  profile_infos::distribute_profile_infos_to_user(endpoint);
}

std::optional<game::net::netadr_t> find_peer(const game::net::XNADDR &address) {
  constexpr size_t ENDPOINT_SIZE = 6;
  std::scoped_lock lock(peers_mutex);
  if (const lobbyPeerMap_t::iterator peer = lobby_peers.find(peer_key(address));
      peer != lobby_peers.end())
    return peer->second;

  std::optional<game::net::netadr_t> match;
  for (const auto &[key, endpoint] : lobby_peers) {
    if (std::memcmp(key.data(), address, ENDPOINT_SIZE) == 0) {
      if (match)
        return std::nullopt;
      match = endpoint;
    }
  }
  return match;
}

bool dw_common_addr_to_netadr_stub(game::net::netadr_t *netadr,
                                   const game::net::XNADDR &common_addr,
                                   const game::net::bdSecurityID *sec_id) {
  if (const std::optional<game::net::netadr_t> peer = find_peer(common_addr)) {
    *netadr = *peer;
    return true;
  }
  return dw_common_addr_to_netadr_hook.invoke<bool>(netadr, common_addr,
                                                    sec_id);
}

int32_t dw_get_connection_status_stub(const game::net::netadr_t *netadr) {
  constexpr int32_t CONNECTED = 2;
  return is_lobby_peer(*netadr)
             ? CONNECTED
             : dw_get_connection_status_hook.invoke<int32_t>(netadr);
}

game::net::HostInfo *lobby_host_info(
    const game::lobby::LobbyType type = game::lobby::LobbyType::PRIVATE) {
  if (!game::lobby::LobbyHost_IsHost(type))
    return nullptr;
  game::lobby::session::LobbySession *session =
      game::lobby::LobbyHostData_GetSession(type);
  return session ? &session->host.info : nullptr;
}

bool is_lobby_address(const game::net::netadr_t &address) {
  return network::is_connectable_address(address) ||
         (network::is_ip_address(address) && address.ipv4.a == 127);
}

bool hosting_match() {
  return getinfo::is_host() && !game::com::Com_IsRunningUILevel();
}

std::optional<game::net::netadr_t> dedicated_server() {
  if (hosting_match() || !game::com::Com_IsInGame() ||
      !party::cl_connected_to_dedi.get_bool())
    return std::nullopt;
  const game::net::netadr_t server = party::get_connected_server();
  if (server != party::get_connect_host() ||
      !network::is_connectable_address(server))
    return std::nullopt;
  return server;
}

std::optional<std::string> joined_match_token() {
  if (!joined || hosting_match() || !game::com::Com_IsInGame() ||
      !network::are_addresses_equal(party::get_connected_server(),
                                    joined->host))
    return std::nullopt;
  return joined->token;
}

bool can_host() {
  return hosting_match() || lobby_host_info() ||
         lobby_host_info(game::lobby::LobbyType::GAME) || dedicated_server();
}

void show_error(const std::string &message) {
  game::ui::UI_OpenErrorPopupWithMessage(game::LOCAL_CLIENT_0,
                                         game::errorCode::UI, message.c_str());
}

void connect_to(const game::net::netadr_t &endpoint) {
  const std::string address = network::address_to_string(endpoint);
  if (!address.empty()) {
    party::connect(endpoint);
  }
}

void request_lobby(const game::net::netadr_t &host, const std::string &token,
                   std::function<void()> fallback = {}) {
  const game::net::HostInfo *own = lobby_host_info();
  if (!own) {
    if (fallback) {
      fallback();
      return;
    }
    show_error("Open the Multiplayer or Zombies menu first, then join your "
               "friend again.");
    return;
  }
  const std::chrono::steady_clock::time_point now =
      std::chrono::steady_clock::now();
  lobby_joining = {
      .active = true,
      .token = token,
      .host = host,
      .message = token + " " +
                 to_hex(own->serializedAdr.addrBuff,
                        sizeof(own->serializedAdr.addrBuff)) +
                 " " + network_password::get_password_hash_string(),
      .expires = now + (steam_transport::steam_id_of(host)
                            ? STEAM_JOIN_TIMEOUT
                            : DIRECT_JOIN_TIMEOUT),
      .next_send = now + 1s,
      .fallback = std::move(fallback),
  };
  network::send(host, "lobbyJoin", lobby_joining.message);
}

void show_join_failure() {
  show_error("Could not reach your friend through Steam.\n\nCheck that you are "
             "Steam friends with the host and that both of you are online in "
             "Steam with TrapShack open, then try again.");
}

void lobby_join_complete(int32_t, const game::lobby::join::JoinResult result) {
  using game::lobby::join::JoinResult;
  const std::function<void()> fallback = std::exchange(game_join_fallback, {});
  if (result != JoinResult::SUCCESS && fallback) {
    fallback();
    return;
  }
  std::string message;
  switch (result) {
  case JoinResult::SUCCESS:
    return;
  case JoinResult::LOBBY_FULL:
  case JoinResult::COULD_NOT_RESERVE:
    message = "Your friend's lobby is full.";
    break;
  case JoinResult::NOT_JOINABLE_NOT_IDLE:
  case JoinResult::MIGRATE_IN_PROGRESS:
    message = "Your friend's lobby is busy starting or changing a match. Try "
              "again in a few seconds.";
    break;
  case JoinResult::JOIN_DISABLED:
  case JoinResult::NOT_JOINABLE_NOT_HOSTING:
  case JoinResult::NOT_JOINABLE_CLOSED:
  case JoinResult::NOT_JOINABLE_INVITE_ONLY:
  case JoinResult::NOT_JOINABLE_FRIENDS_ONLY:
    message = "Your friend's party is closed. Ask them to open it to friends.";
    break;
  case JoinResult::NETWORK_MODE_MISMATCH:
    message = "One of you is in LAN or offline mode. Both of you need to be "
              "in online play.";
    break;
  case JoinResult::MISMATCH_PROTOCOL_VERSION:
  case JoinResult::MISMATCH_NETFIELD_CHECKSUM:
  case JoinResult::MISMATCH_FFOTD_VERSION_TO_NEW:
  case JoinResult::MISMATCH_FFOTD_VERSION_TO_OLD:
  case JoinResult::MISMATCH_PLAYLISTID:
  case JoinResult::MISMATCH_PLAYLIST_VERSION_TO_NEW:
  case JoinResult::MISMATCH_PLAYLIST_VERSION_TO_OLD:
    message = "Your game doesn't match your friend's. Both of you should "
              "update TrapShack to the same version.";
    break;
  case JoinResult::JOIN_ALREADY_IN_PROGRESS:
    message = "Already joining a lobby. Please wait.";
    break;
  case JoinResult::INVALID:
    message = "Your friend's lobby refused the join. Try again in a few "
              "seconds.";
    break;
  default:
    message = std::format(
        "Your friend's lobby stopped responding while joining (code {}). Try "
        "again in a few seconds.",
        static_cast<uint32_t>(result));
    break;
  }
  show_error(message);
}

void join_lobby(const game::net::netadr_t &host,
                const std::vector<std::string> &parts) {
  game::net::HostInfo info{};
  info.xuid = std::strtoull(parts[1].c_str(), nullptr, 16);
  info.serializedAdr.valid = 1;
  if (!info.xuid ||
      !from_hex(parts[2], info.serializedAdr.addrBuff,
                sizeof(info.serializedAdr.addrBuff)) ||
      !from_hex(parts[3], &info.secId, sizeof(info.secId)) ||
      !from_hex(parts[4], &info.secKey, sizeof(info.secKey)))
    return;

  const game::lobby::LobbyType target = parts[5] == "game"
                                            ? game::lobby::LobbyType::GAME
                                            : game::lobby::LobbyType::PRIVATE;
  std::vector<std::string> content{"", "", ""};
  size_t name_index = 6;
  if (parts[6].starts_with("c:")) {
    content = utils::string::split(parts[6].substr(2), ':');
    content.resize(3);
    name_index = 7;
  }
  std::string name;
  for (size_t i = name_index; i < parts.size(); ++i)
    name.append(name.empty() ? "" : " ").append(parts[i]);
  utils::string::copy(info.name, name.c_str());

  if (target == game::lobby::LobbyType::GAME) {
    game_lobby_host = {host, info.xuid};
    if (!game_join_fallback) {
      game_join_fallback = [host] { connect_to(host); };
    }
  } else {
    game_join_fallback = {};
  }

  const auto fail = [](const std::string &message) {
    if (const std::function<void()> fallback =
            std::exchange(game_join_fallback, {})) {
      fallback();
    } else if (!message.empty()) {
      show_error(message);
    }
  };

  const bool on_server =
      server_lobby && network::are_addresses_equal(*server_lobby, host);
  if ((game::com::Com_IsInGame() && !on_server) || !lobby_host_info()) {
    fail("Leave your current match to join your friend's lobby.");
    return;
  }

  const std::string &mod = content[0];
  const std::string &map = content[1];
  const std::string &usermap = content[2];
  const std::string host_mod =
      mod.empty() && !usermap.empty() ? std::string{"usermaps"} : mod;
  const std::string loaded_mod = game::ugc::UGC_ActiveMod_PublisherId();
  const bool same_mod =
      loaded_mod == host_mod || (host_mod.empty() && loaded_mod == "usermaps");
  const bool needs_usermaps = host_mod == "usermaps" && loaded_mod.empty();
  if (needs_usermaps) {
    game_join_fallback = {};
  } else if (game_join_fallback && !same_mod) {
    fail({});
    return;
  }

  if (!workshop::check_valid_mod_id(mod, {}) ||
      (target == game::lobby::LobbyType::GAME && !map.empty() &&
       !workshop::check_valid_usermap_id(map, usermap, usermap, {}))) {
    game_join_fallback = {};
    ready_check::follow(host, {mod, map, usermap});
    if (joining_friend) {
      friends::remember_browser_route(joining_friend, FRIEND_REJOIN_ROUTE);
      workshop::set_pending_download_reconnect(FRIEND_REJOIN_ROUTE);
    }
    return;
  }

  if (!same_mod) {
    workshop::setup_same_mod_as_host(game::LOCAL_CLIENT_0, usermap, host_mod);
    scheduler::once(
        [friend_id = joining_friend] {
          // Loading the mod restarts the menus, so wait for their lobby.
          const auto deadline = std::chrono::steady_clock::now() + 20s;
          scheduler::schedule(
              [=] {
                if (!lobby_host_info() &&
                    std::chrono::steady_clock::now() < deadline)
                  return scheduler::COND_CONTINUE;
                rejoin_friend(friend_id);
                return scheduler::COND_END;
              },
              scheduler::pipeline::main, 250ms);
        },
        scheduler::pipeline::main, 3s);
    return;
  }

  add_peer(info.serializedAdr.addrBuff, host);
  using game::lobby::LobbyType;
  if (!game::lobby::join::LobbyJoin_Begin(
          0,
          game::com::Com_LocalClient_GetControllerIndex(game::LOCAL_CLIENT_0),
          LobbyType::PRIVATE, target, lobby_join_complete)) {
    fail("Already joining a lobby. Please wait.");
    return;
  }
  game::lobby::join::LobbyJoin_Add(
      info.xuid, info.name, &info.secId, &info.secKey, &info.serializedAdr,
      target == LobbyType::GAME ? game::lobby::join::JoinType::PLAYLIST
                                : game::lobby::join::JoinType::FRIEND,
      0);
  game::lobby::join::LobbyJoin_Finalize();
}

void update_joining() {
  const std::chrono::steady_clock::time_point now =
      std::chrono::steady_clock::now();
  if (!lobby_joining.active)
    return;
  if (now >= lobby_joining.expires) {
    lobby_joining.active = false;
    if (const std::function<void()> fallback =
            std::exchange(lobby_joining.fallback, {})) {
      fallback();
    } else {
      printf("[Friends] Your friend's game did not answer\n");
      show_join_failure();
    }
  } else if (now >= lobby_joining.next_send) {
    lobby_joining.next_send = now + 1s;
    network::send(lobby_joining.host, "lobbyJoin", lobby_joining.message);
  }
}

void set_open(const bool enabled) {
  open_to_friends = enabled;
  game::Dvar_SetFromStringByName("nat_open", enabled ? "1" : "0", true);
  game::Dvar_SetFromStringByName("friends_open", enabled ? "1" : "0", true);
  refresh_lobby_buttons();
  game::Dvar_SetFromStringByName("com_pauseSupported", enabled ? "0" : "1",
                                 true);
  if (!enabled) {
    open_token.clear();
    invite_token.clear();
  }
}

std::string current_party_status() {
  const bool in_match = hosting_match();
  const game::lobby::LobbyType lobby =
      lobby_host_info(game::lobby::LobbyType::GAME)
          ? game::lobby::LobbyType::GAME
          : game::lobby::LobbyType::PRIVATE;
  const auto players = static_cast<uint32_t>(
      in_match ? game::connected_client_count()
               : game::lobby::LobbyHost_GetClientCount(
                     lobby, game::lobby::LobbyClientType::LOCAL) +
                     game::lobby::LobbyHost_GetClientCount(
                         lobby, game::lobby::LobbyClientType::REMOTE));
  const int32_t limit =
      game::get_dvar_int("party_maxplayers").value_or(0);
  const game::eModes mode = game::com::Com_SessionMode_GetMode();
  return trapshack::make_party_status({
      .mode = mode == game::eModes::ZOMBIES    ? "zm"
              : mode == game::eModes::CAMPAIGN ? "cp"
                                               : "mp",
      .map = std::string(
          game::get_dvar_string(in_match ? "mapname" : "ui_mapname")
              .value_or("")),
      .players = players,
      .max_players = std::max(players, static_cast<uint32_t>(
                                           std::max(limit, 0))),
      .in_match = in_match,
  });
}

// Friends picked in the launcher get their invite as soon as the lobby of the
// picked mode is open.
constexpr const char PLANNED_VARIABLE[] = "TRAPSHACK_INVITES";
std::vector<uint64_t> planned_invites;

void read_planned_invites() {
  char list[1024]{};
  const DWORD length =
      GetEnvironmentVariableA(PLANNED_VARIABLE, list, sizeof(list));
  // A restart of the game does not invite everybody again.
  SetEnvironmentVariableA(PLANNED_VARIABLE, nullptr);
  if (!length || length >= sizeof(list))
    return;
  for (const std::string &part : utils::string::split(std::string(list), ','))
    if (const uint64_t id = std::strtoull(part.c_str(), nullptr, 10))
      planned_invites.push_back(id);
}

void send_planned_invites() {
  static std::chrono::steady_clock::time_point lobby_since{};
  if (planned_invites.empty())
    return;
  const auto now = std::chrono::steady_clock::now();
  if (!can_host() || !trapshack::steam_session::own_id()) {
    lobby_since = {};
    return;
  }
  // The menus may still be switching lobbies right after the start.
  const auto settle =
      lobby_host_info(game::lobby::LobbyType::GAME) ? 4s : 15s;
  if (lobby_since == std::chrono::steady_clock::time_point{})
    lobby_since = now;
  if (now - lobby_since < settle)
    return;
  const std::string invite = create_invite();
  if (invite.empty())
    return;
  size_t sent = 0;
  for (const uint64_t id : planned_invites)
    sent += trapshack::steam_session::is_friend(id) &&
            trapshack::steam_session::invite(id, invite);
  planned_invites.clear();
  if (sent)
    toast::show("Friends",
                sent == 1 ? "Invite sent to your friend."
                          : std::format("Invites sent to {} friends.", sent),
                "uie_t7_icon_menu_invite_sent");
}

// Friends see this in Steam: it fills in their friends list and puts Join Game
// on our name.
void update_hosting() {
  send_planned_invites();
  if (!open_to_friends) {
    trapshack::steam_session::set_presence("connect", "");
    trapshack::steam_session::set_presence("party", "");
    return;
  }
  const uint64_t own_id = trapshack::steam_session::own_id();
  static std::chrono::steady_clock::time_point last_joinable{};
  const auto now = std::chrono::steady_clock::now();
  if (!own_id || !can_host()) {
    // Changing maps closes the lobby for a moment. A guest in a match still
    // points friends at its host.
    if (own_id && joined_match_token()) {
      last_joinable = now;
    } else if (now - last_joinable > 30s) {
      trapshack::steam_session::set_presence("connect", "");
      trapshack::steam_session::set_presence("party", "");
    }
    return;
  }
  last_joinable = now;
  if (open_token.empty())
    open_token = new_token();
  trapshack::steam_session::set_presence(
      "connect",
      trapshack::make_invite({.host_id = own_id, .token = open_token}));
  trapshack::steam_session::set_presence("party", current_party_status());
}

void receive_lobby_join(const game::net::netadr_t &sender,
                        const network::data_view &data,
                        game::LocalClientNum_t) {
  const std::vector<std::string> parts = fields(payload_string(data));
  // Only Steam friends and players already in our lobby can reach us this way.
  if (parts.size() != 3 || !steam_transport::steam_id_of(sender))
    return;
  if (parts[0] == "match") {
    if (joinable_lobby().empty())
      return;
  } else {
    const auto answer = trapshack::check_door(
        {open_token, invite_token,
         network_password::get_password_hash_string()},
        parts[0], parts[2]);
    if (answer != trapshack::lobby_answer::allowed) {
      if (valid_token(parts[0])) {
        const char *reason = answer == trapshack::lobby_answer::closed
                                 ? " closed"
                             : answer == trapshack::lobby_answer::wrong_password
                                 ? " password"
                                 : " expired";
        network::send(sender, "lobbyDenied", parts[0] + reason);
      }
      return;
    }
  }

  if (hosting_match() && !lobby_host_info(game::lobby::LobbyType::GAME)) {
    network::send(sender, "lobbyGame", parts[0]);
    return;
  }

  if (const std::optional<game::net::netadr_t> server = dedicated_server()) {
    network::send(sender, "lobbyGame",
                  parts[0] + " " + network::address_to_string(*server));
    return;
  }

  // We are a guest in this match, so point them at its host instead.
  if (const std::optional<std::string> token = joined_match_token()) {
    if (const auto host_id = steam_transport::steam_id_of(joined->host)) {
      network::send(
          sender, "lobbyGame",
          parts[0] + " " +
              trapshack::make_invite({.host_id = *host_id, .token = *token}));
    }
    return;
  }

  const game::net::HostInfo *game_lobby =
      lobby_host_info(game::lobby::LobbyType::GAME);
  const game::net::HostInfo *host = game_lobby ? game_lobby : lobby_host_info();
  game::net::XNADDR peer{};
  if (!host || !from_hex(parts[1], peer.addrBuff, sizeof(peer.addrBuff)))
    return;

  add_peer(peer, sender);
  // They may have to download something before they really join.
  ready_check::expect(sender);
  const lobby_content content = current_lobby_content();
  network::send(sender, "lobbyHost",
                std::format("{} {:x} {} {} {} {} c:{}:{}:{} {}", parts[0],
                            host->xuid,
                            to_hex(host->serializedAdr.addrBuff,
                                   sizeof(host->serializedAdr.addrBuff)),
                            to_hex(&host->secId, sizeof(host->secId)),
                            to_hex(&host->secKey, sizeof(host->secKey)),
                            game_lobby ? "game" : "party",
                            content.mod, content.map,
                            content.usermap_id, host->name));
}

bool from_lobby_request(const game::net::netadr_t &sender,
                        const std::string &token) {
  if (!lobby_joining.active || token != lobby_joining.token ||
      !is_lobby_address(sender))
    return false;
  lobby_joining.active = false;
  game_join_fallback = std::exchange(lobby_joining.fallback, {});
  return true;
}

void receive_lobby_host(const game::net::netadr_t &sender,
                        const network::data_view &data,
                        game::LocalClientNum_t) {
  const std::vector<std::string> parts = fields(payload_string(data));
  if (parts.size() >= 7 && from_lobby_request(sender, parts[0]))
    scheduler::once([sender, parts] { join_lobby(sender, parts); },
                    scheduler::pipeline::main);
}

void receive_lobby_follow(const game::net::netadr_t &sender,
                          const network::data_view &data,
                          game::LocalClientNum_t) {
  // Hosting an empty party of our own doesn't make us a leader, so only one
  // with members stays behind
  if (has_party_members() || game::com::Com_IsInGame() ||
      !is_lobby_peer(sender))
    return;
  const game::net::netadr_t server =
      network::address_from_string(payload_string(data));
  if (!network::is_connectable_address(server))
    return;
  {
    std::scoped_lock lock(peers_mutex);
    std::erase_if(lobby_peers, [&](const lobbyPeerMap_t::value_type &peer) {
      return network::are_addresses_equal(peer.second, sender);
    });
  }
  scheduler::once([server] { party::connect(server); },
                  scheduler::pipeline::main);
}

void receive_lobby_game(const game::net::netadr_t &sender,
                        const network::data_view &data,
                        game::LocalClientNum_t) {
  const std::vector<std::string> parts = fields(payload_string(data));
  if (parts.empty() || !from_lobby_request(sender, parts[0]))
    return;

  const std::function<void()> fallback = std::exchange(game_join_fallback, {});
  if (parts.size() > 1) {
    const game::net::netadr_t server = network::address_from_string(parts[1]);
    if (network::is_connectable_address(server)) {
      scheduler::once([server] { connect_to(server); },
                      scheduler::pipeline::main);
      return;
    }
    if (const auto target = trapshack::parse_invite(parts[1])) {
      scheduler::once([target = *target] { begin_join(target); },
                      scheduler::pipeline::main);
      return;
    }
  }
  scheduler::once(
      fallback ? fallback : [sender] { connect_to(sender); },
      scheduler::pipeline::main);
}

void receive_lobby_denied(const game::net::netadr_t &sender,
                          const network::data_view &data,
                          game::LocalClientNum_t) {
  const std::vector<std::string> parts = fields(payload_string(data));
  if (parts.size() != 2 || !network::are_addresses_equal(
                               sender, lobby_joining.host) ||
      !from_lobby_request(sender, parts[0]))
    return;
  game_join_fallback = {};
  const char *message =
      parts[1] == "closed"
          ? "Your friend's party is closed. Ask them to open it or invite you."
      : parts[1] == "password"
          ? "Your friend's party has a different T7 password. Set the same one "
            "in TrapShack under Settings > Private Match, or ask for an invite."
          : "That invite has expired. Ask your friend for a new one.";
  scheduler::once([message] { show_error(message); },
                  scheduler::pipeline::main);
}

// Acts on an invite accepted in Steam once the menus can join a lobby.
void update_accepted_invite() {
  static bool told_to_wait{};
  if (const auto error = steam_transport::take_invite_error()) {
    show_error(*error == trapshack::invite_error::version_mismatch
                   ? "You and your friend have different TrapShack versions. "
                     "Both of you should update."
                   : "That invite could not be read. Ask your friend for a new "
                     "one.");
  }
  if (!steam_transport::has_accepted_invite()) {
    told_to_wait = false;
    return;
  }
  const bool in_match = game::com::Com_IsInGame();
  const bool ready = !in_match && lobby_host_info();
  if (const auto target = steam_transport::take_accepted_invite(ready)) {
    begin_join(*target);
  } else if (!told_to_wait && game::ui::UI_Model_GetGlobalModel()) {
    told_to_wait = true;
    toast::show("Invite accepted",
                in_match ? "Leave this match to join your friend."
                         : "Open Multiplayer or Zombies to join your friend.",
                "uie_t7_icon_menu_invite_sent");
  }
}
} // namespace

lobby_content current_lobby_content() {
  const std::string mod = workshop::get_mod_publisher_id();
  const game::ugc::UGCItem &active_usermap = *game::ugc::active_usermap;
  const bool on_usermap = mod == "usermaps" && active_usermap.publisherId[0];
  std::string map =
      on_usermap
          ? std::string(active_usermap.internalName)
          : std::string(game::get_dvar_string("ui_mapname").value_or(""));

  const bool numeric_map = utils::string::is_numeric(map.data());
  const game::ugc::OptionalUGCItemRef usermap_item =
      numeric_map ? game::ugc::UGC_GetUsermapByPublisherId(map.c_str())
                  : game::ugc::UGC_GetUsermapByInternalName(map);
  const std::string usermap_id =
      usermap_item.has_value() ? std::string(usermap_item->get().publisherId)
      : on_usermap             ? std::string(active_usermap.publisherId)
      : numeric_map            ? map
                               : std::string{};
  if (usermap_item.has_value() && usermap_item->get().internalName[0]) {
    map = usermap_item->get().internalName;
  }
  return {mod == "usermaps" ? std::string{} : mod, map, usermap_id};
}

void refresh_lobby_buttons() {
  if (const uint16_t global = game::ui::UI_Model_GetGlobalModel()) {
    if (const uint16_t model = game::ui::UI_Model_CreateModelFromPath(
            global, "lobbyRoot.lobbyButtonUpdate"))
      game::ui::UI_Model_ForceNotify(model);
  }
}

std::string create_invite() {
  const uint64_t own_id = trapshack::steam_session::own_id();
  if (!own_id || !can_host())
    return {};
  if (invite_token.empty()) {
    invite_token = new_token();
    // Others can't play on while the host has the match paused.
    game::Dvar_SetFromStringByName("com_pauseSupported", "0", true);
  }
  return trapshack::make_invite({.host_id = own_id, .token = invite_token});
}

void begin_join(const trapshack::invite &target) {
  const auto address = steam_transport::address_of(target.host_id);
  if (!address || !valid_token(target.token)) {
    show_error(
        "Your friend's party is closed. Ask them to open it to friends.");
    return;
  }
  if (lobby_joining.active && lobby_joining.token == target.token)
    return;

  joining_friend = target.host_id;
  joined = joined_match{target.token, *address};
  toast::show("Friends", "Joining your friend...", "t7_icon_connect_overlays");
  request_lobby(*address, target.token);
}

bool rejoin_friend(const uint64_t steam_id) {
  // A closed party has no public token, but the invite we came with still works.
  if (joined && steam_id && steam_id == joining_friend) {
    begin_join({.host_id = steam_id, .token = joined->token});
    return true;
  }
  return friends::connect_to_friend(steam_id);
}

bool is_joined_host(const game::net::netadr_t &address) {
  return joined && network::are_addresses_equal(joined->host, address);
}

std::string joinable_lobby() {
  if (hosting_match() || game::is_server()) {
    return lobby_host_info(game::lobby::LobbyType::GAME) ? "game" : "";
  }
  const bool joinable = open_to_friends || !invite_token.empty();
  return joinable && lobby_host_info() ? "party" : "";
}

void join_match_lobby(const game::net::netadr_t &host,
                      std::function<void()> fallback) {
  const auto deadline = std::chrono::steady_clock::now() + 20s;
  scheduler::schedule(
      [=] {
        if (!lobby_host_info() && std::chrono::steady_clock::now() < deadline) {
          return scheduler::COND_CONTINUE;
        }
        request_lobby(host, "match", fallback);
        return scheduler::COND_END;
      },
      scheduler::pipeline::main, 250ms);
}

bool has_party_lobby() {
  return lobby_host_info() && game::lobby::LobbyHost_GetClientCount(
                                  game::lobby::LobbyType::PRIVATE,
                                  game::lobby::LobbyClientType::LOCAL) > 0;
}

bool has_party_members() {
  return lobby_host_info() && game::lobby::LobbyHost_GetClientCount(
                                  game::lobby::LobbyType::PRIVATE,
                                  game::lobby::LobbyClientType::REMOTE) > 0;
}

void send_party_to_server(const game::net::netadr_t &server) {
  // In the Zombies menus friends join our game lobby instead of our party
  const bool game_lobby_members =
      lobby_host_info(game::lobby::LobbyType::GAME) &&
      game::lobby::LobbyHost_GetClientCount(
          game::lobby::LobbyType::GAME, game::lobby::LobbyClientType::REMOTE) >
          0;
  if (!has_party_members() && !game_lobby_members)
    return;
  std::vector<game::net::netadr_t> members;
  {
    std::scoped_lock lock(peers_mutex);
    for (const auto &[key, endpoint] : lobby_peers) {
      if (!network::are_addresses_equal(endpoint, server) &&
          std::ranges::none_of(members, [&](const game::net::netadr_t &m) {
            return network::are_addresses_equal(m, endpoint);
          }))
        members.push_back(endpoint);
    }
  }
  for (const game::net::netadr_t &member : members)
    network::send(member, "lobbyFollow", network::address_to_string(server));
}

// Find Match, our own matches and a party leader's lobby also count as a game
// lobby, so check it's the one this host told us about
bool in_game_lobby_of(const game::net::netadr_t &host) {
  const game::lobby::session::LobbySession *session =
      game::lobby::client::LobbyClient_GetSession(game::lobby::LobbyType::GAME);
  return session &&
         session->active != game::lobby::session::SessionActive::INACTIVE &&
         game_lobby_host &&
         network::are_addresses_equal(game_lobby_host->first, host) &&
         session->host.info.xuid == game_lobby_host->second;
}

void join_server_lobby(const game::net::netadr_t &server) {
  server_lobby = server;
  request_lobby(server, "match", [] {});
}

void leave_server_lobby() {
  if (!server_lobby) {
    return;
  }
  std::scoped_lock lock(peers_mutex);
  std::erase_if(lobby_peers, [](const lobbyPeerMap_t::value_type &peer) {
    return network::are_addresses_equal(peer.second, *server_lobby);
  });
  server_lobby.reset();
}

bool is_lobby_peer(const game::net::netadr_t &address) {
  std::scoped_lock lock(peers_mutex);
  return std::ranges::any_of(
      lobby_peers, [&address](lobbyPeerMap_t::value_type &peer) {
        return network::are_addresses_equal(peer.second, address);
      });
}

std::vector<game::net::netadr_t> get_lobby_peers() {
  std::scoped_lock lock(peers_mutex);
  std::vector<game::net::netadr_t> peers;
  for (const auto &[key, endpoint] : lobby_peers) {
    peers.push_back(endpoint);
  }
  return peers;
}

void invite_after_start(const std::string &friends) {
  SetEnvironmentVariableA(PLANNED_VARIABLE,
                          friends.empty() ? nullptr : friends.c_str());
}

bool set_open_to_friends(const bool enabled) {
  if (enabled && !can_host())
    return false;
  set_open(enabled);
  update_hosting();
  return true;
}

class component final : public generic_component {
  DEFINE_COMPONENT_NAME("nat");

public:
  void post_unpack() override {
    dw_common_addr_to_netadr_hook.create(game::dw::dwCommonAddrToNetadr.get(),
                                         dw_common_addr_to_netadr_stub);
    dw_get_connection_status_hook.create(game::dw::dwGetConnectionStatus.get(),
                                         dw_get_connection_status_stub);
    network::on("lobbyJoin", receive_lobby_join);

    if (game::is_server()) {
      return;
    }

    scheduler::once(
        [] {
          game::register_dvar_bool("nat_open", false, game::dvarFlags_e::NONE,
                                   "Allow friends to join this match");
        },
        scheduler::pipeline::main);

    network::on("lobbyHost", receive_lobby_host);
    network::on("lobbyGame", receive_lobby_game);
    network::on("lobbyFollow", receive_lobby_follow);
    network::on("lobbyDenied", receive_lobby_denied);

    read_planned_invites();
    scheduler::loop(update_joining, scheduler::pipeline::main, 250ms);
    scheduler::loop(update_accepted_invite, scheduler::pipeline::main, 250ms);
    scheduler::loop(update_hosting, scheduler::pipeline::main,
                    PUBLISH_INTERVAL);
  }
};
} // namespace nat

REGISTER_COMPONENT(nat::component)
