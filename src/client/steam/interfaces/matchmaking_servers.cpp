#include <std_include.hpp>

#include "matchmaking_servers.hpp"

// TrapShack has no servers to list: matches are joined through Steam friends.
// The game still expects this interface, so every list is empty.
namespace steam {
namespace {
void *const empty_request = reinterpret_cast<void *>(1);
}

void *matchmaking_servers::RequestInternetServerList(
    unsigned int, void **, unsigned int, matchmaking_server_list_response *) {
  return empty_request;
}

void *
matchmaking_servers::RequestLANServerList(unsigned int,
                                          matchmaking_server_list_response *) {
  return empty_request;
}

void *matchmaking_servers::RequestFriendsServerList(
    unsigned int, void **, unsigned int, matchmaking_server_list_response *) {
  return empty_request;
}

void *matchmaking_servers::RequestFavoritesServerList(
    unsigned int, void **, unsigned int, matchmaking_server_list_response *) {
  return empty_request;
}

void *matchmaking_servers::RequestHistoryServerList(
    unsigned int, void **, unsigned int, matchmaking_server_list_response *) {
  return empty_request;
}

void *matchmaking_servers::RequestSpectatorServerList(
    unsigned int, void **, unsigned int, matchmaking_server_list_response *) {
  return empty_request;
}

void matchmaking_servers::ReleaseRequest(void *) {}

gameserveritem_t *matchmaking_servers::GetServerDetails(void *, int) {
  return nullptr;
}

void matchmaking_servers::CancelQuery(void *) {}

void matchmaking_servers::RefreshQuery(void *) {}

bool matchmaking_servers::IsRefreshing(void *) { return false; }

int matchmaking_servers::GetServerCount(void *) { return 0; }

void matchmaking_servers::RefreshServer(void *, int) {}

void *matchmaking_servers::PingServer(unsigned int, unsigned short,
                                      matchmaking_ping_response *response) {
  if (response)
    response->ServerFailedToRespond();
  return empty_request;
}

int matchmaking_servers::PlayerDetails(unsigned int, unsigned short, void *) {
  return 0;
}

int matchmaking_servers::ServerRules(unsigned int, unsigned short, void *) {
  return 0;
}

void matchmaking_servers::CancelServerQuery(int) {}
} // namespace steam
