#include <std_include.hpp>

#include "updater.hpp"

#include <trapshack/release.hpp>
#include <utils/cryptography.hpp>
#include <utils/http.hpp>
#include <utils/io.hpp>
#include <utils/nt.hpp>
#include <utils/string.hpp>

#if __has_include(<version.h>)
#include "version.h"
#else
#ifndef SHORTVERSION
#define SHORTVERSION "0"
#endif
#endif

#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <atomic>
#include <mutex>
#include <thread>

namespace launcher::updater {
namespace {
constexpr const char LATEST_RELEASE[] =
    "https://api.github.com/repos/Kronos-VII/TrapShack-T7-Client/releases/"
    "latest";

struct cancelled : std::exception {};

struct status {
  std::mutex mutex;
  // "idle", "checking", "current", "available", "downloading", "ready" or
  // "failed"
  std::string phase = "idle";
  std::string error;
  trapshack::release found;
  std::atomic<uint64_t> received{0};
  std::atomic<bool> busy{false};
  std::atomic<bool> cancel{false};
};

// Never destroyed: a download may still be running while the launcher exits.
status &current() {
  static status &instance = *new status();
  return instance;
}

void set_phase(const char *phase, const std::string &error = {}) {
  std::scoped_lock lock(current().mutex);
  current().phase = phase;
  current().error = error;
}

const std::filesystem::path &program() {
  static const std::filesystem::path result =
      utils::nt::library::get_by_address(clean_up).get_path();
  return result;
}

std::filesystem::path download_file() {
  std::filesystem::path result = program();
  result += L".new";
  return result;
}

void check_now() {
  const auto deadline = std::chrono::steady_clock::now() + 15s;
  std::optional<std::string> answer;
  try {
    // GitHub refuses requests that do not accept JSON.
    answer = utils::http::get_data(
        LATEST_RELEASE, {{"Accept", "application/vnd.github+json"}},
        [deadline](size_t) {
          if (std::chrono::steady_clock::now() > deadline)
            throw cancelled{};
        });
  } catch (const std::exception &) {
  }
  const auto found =
      answer ? trapshack::parse_release(*answer) : std::nullopt;
  if (!found) {
    // Being offline later does not take back what was already found.
    bool known;
    {
      std::scoped_lock lock(current().mutex);
      known =
          trapshack::is_newer_version(current().found.version, SHORTVERSION);
    }
    if (known) {
      set_phase("available");
      return;
    }
    set_phase("failed", answer ? "GitHub's answer could not be read."
                               : "GitHub could not be reached. Check your "
                                 "internet connection.");
    return;
  }
  {
    std::scoped_lock lock(current().mutex);
    current().found = *found;
  }
  set_phase(trapshack::is_newer_version(found->version, SHORTVERSION)
                ? "available"
                : "current");
}

void install_now(const trapshack::release &wanted) {
  std::optional<std::string> data;
  try {
    data = utils::http::get_data(wanted.url, {}, [](const size_t received) {
      if (current().cancel)
        throw cancelled{};
      current().received = received;
    });
  } catch (const cancelled &) {
    set_phase("available");
    return;
  }
  if (!data) {
    set_phase("failed", "The download stopped. Check your internet "
                        "connection.");
    return;
  }
  if (data->size() != wanted.size ||
      utils::string::to_lower(utils::cryptography::sha256::compute(
          *data, true)) != wanted.sha256) {
    set_phase("failed", "The download was damaged, so it was not installed.");
    return;
  }

  if (current().cancel) {
    set_phase("available");
    return;
  }

  const std::filesystem::path fresh = download_file();
  if (!utils::io::write_file(fresh, *data) ||
      !trapshack::replace_program(program(), fresh)) {
    utils::io::remove_file(fresh);
    set_phase("failed", "Windows did not let TrapShack replace its own file. "
                        "Move it out of a protected folder, or download the "
                        "new version yourself.");
    return;
  }
  set_phase("ready");
}

template <typename Work> void in_background(Work work) {
  std::thread([work = std::move(work)] {
    try {
      work();
    } catch (const std::exception &) {
      set_phase("failed", "Something went wrong.");
    }
    current().busy = false;
  }).detach();
}
} // namespace

void clean_up() {
  std::thread([file = program()] {
    utils::io::remove_file(download_file());
    // The version that started us may need a moment to close.
    for (int i = 0; i < 20 && !trapshack::remove_replaced_programs(file); ++i)
      std::this_thread::sleep_for(500ms);
  }).detach();
}

void check() {
  {
    std::scoped_lock lock(current().mutex);
    if (current().phase == "ready")
      return;
  }
  if (current().busy.exchange(true))
    return;
  set_phase("checking");
  in_background(check_now);
}

void install() {
  trapshack::release wanted;
  {
    std::scoped_lock lock(current().mutex);
    if (current().phase == "ready")
      return;
    wanted = current().found;
  }
  if (!trapshack::is_newer_version(wanted.version, SHORTVERSION) ||
      current().busy.exchange(true))
    return;
  current().cancel = false;
  current().received = 0;
  set_phase("downloading");
  in_background([wanted] { install_now(wanted); });
}

void cancel() { current().cancel = true; }

std::string state() {
  rapidjson::StringBuffer buffer;
  rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
  std::scoped_lock lock(current().mutex);
  writer.StartObject();
  writer.Key("phase");
  writer.String(current().phase);
  writer.Key("error");
  writer.String(current().error);
  writer.Key("installed");
  writer.String(SHORTVERSION);
  writer.Key("version");
  writer.String(current().found.version);
  writer.Key("newer");
  writer.Bool(trapshack::is_newer_version(current().found.version, SHORTVERSION));
  writer.Key("size");
  writer.Uint64(current().found.size);
  writer.Key("received");
  writer.Uint64(current().received);
  writer.EndObject();
  return {buffer.GetString(), buffer.GetSize()};
}

bool start_new_version() {
  {
    std::scoped_lock lock(current().mutex);
    if (current().phase != "ready")
      return false;
  }
  std::wstring command_line = L"\"" + program().wstring() + L"\"";
  STARTUPINFOW startup_info{};
  startup_info.cb = sizeof(startup_info);
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(program().c_str(), command_line.data(), nullptr, nullptr,
                      FALSE, 0, nullptr, nullptr, &startup_info, &process))
    return false;
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return true;
}
} // namespace launcher::updater
