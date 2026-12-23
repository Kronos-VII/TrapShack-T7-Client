#include <std_include.hpp>

#include "chat.hpp"
#include <loader/component_loader.hpp>

#include <game/utils.hpp>

#include <game/impl/game/game.hpp>

#include <utils/hook.hpp>
#include <utils/string.hpp>

#include "command.hpp"
#include "scheduler.hpp"
#include "sv.hpp"

namespace chat {
namespace {
game::EngineDependentDvar sv_sayname;

void notify_chat(game::level::gentity_s *ent, const char *text) {
  if (static_cast<unsigned char>(text[0]) < 0x20 && text[0] != '\0') {
    ++text;
  }
  game::scr::Scr_AddString(game::scr::SCRIPTINSTANCE_SERVER, text);
  game::scr::Scr_Notify_Canon(ent, game::CanonHash("chat"), 1);
}

utils::hook::detour g_say_hook;
void g_say_stub(game::level::gentity_s *ent, game::level::gentity_s *target,
                const int32_t mode, const char *text) {
  if (ent && text) {
    notify_chat(ent, text);
  }
  g_say_hook.invoke(ent, target, mode, text);
}

utils::hook::detour g_chat_hook;
void g_chat_stub(game::level::gentity_s *ent, const char *text) {
  if (ent && text && text[0] && text[1] == ' ') {
    notify_chat(ent, text + 2);
  }
  g_chat_hook.invoke(ent, text);
}

uint64_t *divert_xuid_to_client_num_stub(int /*unused*/,
                                         const game::ClientNum_t client_num,
                                         int /*unused*/) {
  thread_local uint64_t value;
  // zero xuid is invalid, so increase the clientnum to prevent 0 values
  value = static_cast<uint64_t>(client_num) + 1;
  return &value;
}

void cl_handle_chat(char *dest, size_t dest_size, const char *src) {
  game::I_strcpy(dest, dest_size, src);
  printf("%s\n", dest);
}

inline const char *sv_sayname_val() {
  return sv_sayname ? sv_sayname.get_cstring() : nullptr;
}
} // namespace

const char *get_client_name(const uint64_t xuid) {
  if (xuid == 0 || xuid == 0xFFFFFFFF || xuid == 0xFFFFFFFFFFFFFFFF) {
    const char *val = sv_sayname_val();
    return val != nullptr && val[0] != NULL ? val : "Server";
  }

  if (xuid > 0 && xuid < 19) {
    char buffer[256]{};
    game::cl::CL_GetClientName(game::LOCAL_CLIENT_0, static_cast<int>(xuid - 1),
                               buffer, sizeof(buffer), true);
    std::string name(buffer);
    const size_t pipe = name.find('|');
    if (pipe != std::string::npos) {
      name = name.substr(0, pipe);
    }
    return utils::string::va("%s", name.c_str());
  }

  return "Server";
}

class component final : public generic_component {
  DEFINE_COMPONENT_NAME("chat");

public:
  void post_unpack() override {
    utils::hook::call(0x141974B24_g, divert_xuid_to_client_num_stub);

    scheduler::once(
        [] {
          sv_sayname = game::register_dvar_string(
              "sv_sayname", "", game::dvarFlags_e::SERVERINFO,
              "Custom name for server chat messages");
        },
        scheduler::pipeline::main);

    utils::hook::call(0x141DDDF7F_g, cl_handle_chat);

    g_say_hook.create(game::G_Say.get(), g_say_stub);
    g_chat_hook.create(game::G_Chat.get(), g_chat_stub);
  }
};
} // namespace chat

REGISTER_COMPONENT(chat::component)
