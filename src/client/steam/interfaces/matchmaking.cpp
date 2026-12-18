#include <std_include.hpp>

#include "matchmaking.hpp"

namespace steam {
int32_t matchmaking::GetFavoriteGameCount() { return 0; }

bool matchmaking::GetFavoriteGame(int32_t, uint32_t *, uint32_t *, uint16_t *,
                                  uint16_t *, uint32_t *, uint32_t *) {
  return false;
}

int32_t matchmaking::AddFavoriteGame(uint32_t, uint32_t, uint16_t, uint16_t,
                                     uint32_t, uint32_t) {
  return 0;
}

bool matchmaking::RemoveFavoriteGame(uint32_t, uint32_t, uint16_t, uint16_t,
                                     uint32_t) {
  return false;
}

uint64_t matchmaking::RequestLobbyList() { return 0; }

void matchmaking::AddRequestLobbyListStringFilter(const char *pchKeyToMatch,
                                                  const char *pchValueToMatch,
                                                  int32_t eComparisonType) {}

void matchmaking::AddRequestLobbyListNumericalFilter(const char *pchKeyToMatch,
                                                     int32_t nValueToMatch,
                                                     int32_t eComparisonType) {}

void matchmaking::AddRequestLobbyListNearValueFilter(
    const char *pchKeyToMatch, int32_t nValueToBeCloseTo) {}

void matchmaking::AddRequestLobbyListFilterSlotsAvailable(
    int32_t nSlotsAvailable) {}

void matchmaking::AddRequestLobbyListDistanceFilter(
    int32_t eLobbyDistanceFilter) {}

void matchmaking::AddRequestLobbyListResultCountFilter(int32_t cMaxResults) {}

void matchmaking::AddRequestLobbyListCompatibleMembersFilter(steam_id steamID) {
}

steam_id matchmaking::GetLobbyByIndex(int32_t iLobby) {
  steam_id id;

  id.raw.account_id = SteamUser()->GetSteamID().raw.account_id;
  id.raw.universe = 1;
  id.raw.account_type = 8;
  id.raw.account_instance = 0x40000;

  return id;
}

uint64_t matchmaking::CreateLobby(int32_t eLobbyType, int32_t cMaxMembers) {
  const uint64_t result = callbacks::register_call();
  lobby_created *retvals =
      static_cast<lobby_created *>(calloc(1, sizeof(lobby_created)));
  //::Utils::Memory::AllocateArray<LobbyCreated>();
  steam_id id;

  id.raw.account_id = SteamUser()->GetSteamID().raw.account_id;
  id.raw.universe = 1;
  id.raw.account_type = 8;
  id.raw.account_instance = 0x40000;

  retvals->m_e_result = 1;
  retvals->m_ul_steam_id_lobby = id;

  callbacks::return_call(retvals, sizeof(lobby_created),
                         lobby_created::callback_id, result);

  matchmaking::JoinLobby(id);

  return result;
}

uint64_t matchmaking::JoinLobby(steam_id steamIDLobby) {
  const uint64_t result = callbacks::register_call();
  lobby_enter *retvals =
      static_cast<lobby_enter *>(calloc(1, sizeof(lobby_enter)));
  //::Utils::Memory::AllocateArray<LobbyEnter>();
  retvals->m_b_locked = false;
  retvals->m_e_chat_room_enter_response = 1;
  retvals->m_rgf_chat_permissions = 0xFFFFFFFF;
  retvals->m_ul_steam_id_lobby = steamIDLobby;

  callbacks::return_call(retvals, sizeof(lobby_enter), lobby_enter::callback_id,
                         result);

  return result;
}

void matchmaking::LeaveLobby(steam_id steamIDLobby) {}

bool matchmaking::InviteUserToLobby(steam_id steamIDLobby,
                                    steam_id steamIDInvitee) {
  return true;
}

int32_t matchmaking::GetNumLobbyMembers(steam_id steamIDLobby) { return 1; }

steam_id matchmaking::GetLobbyMemberByIndex(steam_id steamIDLobby,
                                            int32_t iMember) {
  return SteamUser()->GetSteamID();
}

const char *matchmaking::GetLobbyData(steam_id steamIDLobby,
                                      const char *pchKey) {
  return "";
}

bool matchmaking::SetLobbyData(steam_id steamIDLobby, const char *pchKey,
                               const char *pchValue) {
  return true;
}

int32_t matchmaking::GetLobbyDataCount(steam_id steamIDLobby) { return 0; }

bool matchmaking::GetLobbyDataByIndex(steam_id steamIDLobby, int32_t iLobbyData,
                                      char *pchKey, int32_t cchKeyBufferSize,
                                      char *pchValue,
                                      int32_t cchValueBufferSize) {
  return true;
}

bool matchmaking::DeleteLobbyData(steam_id steamIDLobby, const char *pchKey) {
  return true;
}

const char *matchmaking::GetLobbyMemberData(steam_id steamIDLobby,
                                            steam_id steamIDUser,
                                            const char *pchKey) {
  return "";
}

void matchmaking::SetLobbyMemberData(steam_id steamIDLobby, const char *pchKey,
                                     const char *pchValue) {}

bool matchmaking::SendLobbyChatMsg(steam_id steamIDLobby, const void *pvMsgBody,
                                   int32_t cubMsgBody) {
  return true;
}

int32_t matchmaking::GetLobbyChatEntry(steam_id steamIDLobby, int32_t iChatID,
                                       steam_id *pSteamIDUser, void *pvData,
                                       int32_t cubData,
                                       int32_t *peChatEntryType) {
  return 0;
}

bool matchmaking::RequestLobbyData(steam_id steamIDLobby) { return true; }

void matchmaking::SetLobbyGameServer(steam_id steamIDLobby,
                                     uint32_t unGameServerIP,
                                     uint16_t unGameServerPort,
                                     steam_id steamIDGameServer) {}

bool matchmaking::GetLobbyGameServer(steam_id steamIDLobby,
                                     uint32_t *punGameServerIP,
                                     uint16_t *punGameServerPort,
                                     steam_id *psteamIDGameServer) {
  return true;
}

bool matchmaking::SetLobbyMemberLimit(steam_id steamIDLobby,
                                      int32_t cMaxMembers) {
  return true;
}

int32_t matchmaking::GetLobbyMemberLimit(steam_id steamIDLobby) { return 0; }

bool matchmaking::SetLobbyType(steam_id steamIDLobby, int32_t eLobbyType) {
  return true;
}

bool matchmaking::SetLobbyJoinable(steam_id steamIDLobby, bool bLobbyJoinable) {
  return true;
}

steam_id matchmaking::GetLobbyOwner(steam_id steamIDLobby) {
  return SteamUser()->GetSteamID();
}

bool matchmaking::SetLobbyOwner(steam_id steamIDLobby,
                                steam_id steamIDNewOwner) {
  return true;
}

bool matchmaking::SetLinkedLobby(steam_id steamIDLobby,
                                 steam_id steamIDLobby2) {
  return true;
}
} // namespace steam
