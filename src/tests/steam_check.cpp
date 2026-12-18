#include <trapshack/steam_session.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <thread>
#include <vector>

// Talks to the Steam client on this PC. Prints counts only, never names or IDs.
int steam_check() {
  namespace session = trapshack::steam_session;
  std::mutex mutex;
  std::vector<std::vector<uint8_t>> received;
  bool sender_matches = true;
  session::start({
      .invite = {},
      .allow_session = [](const uint64_t id) { return id == session::own_id(); },
      .message =
          [&](const uint64_t id, const uint8_t *data, const size_t size) {
            const std::scoped_lock lock(mutex);
            sender_matches &= id == session::own_id();
            received.emplace_back(data, data + size);
          },
  });
  for (int i = 0; i < 40 && !session::connected(); ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

  const bool connected = session::connected();
  const bool messaging = session::messaging_available();
  const auto friends = session::friends();
  size_t online = 0;
  bool names = true;
  bool recognised = true;
  for (const auto &entry : friends) {
    online += entry.online;
    names &= !entry.name.empty();
    recognised &= session::is_friend(entry.id);
  }
  const bool own_id_valid = (session::own_id() >> 32) == 0x01100001;
  const char *game_app = std::getenv("SteamAppId");
  std::printf("connected=%d messaging=%d own_id_valid=%d friends=%zu online=%zu "
              "names=%d recognised=%d environment_restored=%d\n",
              connected, messaging, own_id_valid, friends.size(), online, names,
              recognised, game_app == nullptr);
  if (!connected)
    std::printf("reason: %s\n", session::last_error().c_str());
  std::fflush(stdout);

  // Loops packets through Steam to this account: small, a full game packet and
  // one that Steam has to split up.
  std::vector<std::vector<uint8_t>> sent;
  for (const size_t size : {1, 1400, 5000}) {
    std::vector<uint8_t> data(size);
    for (size_t i = 0; i < size; ++i)
      data[i] = static_cast<uint8_t>(i * 7 + size);
    sent.push_back(data);
  }
  size_t accepted = 0;
  for (const auto &data : sent)
    accepted += session::send(session::own_id(), data.data(),
                              static_cast<uint32_t>(data.size()));
  size_t arrived = 0;
  for (int i = 0; i < 100 && arrived < sent.size(); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const std::scoped_lock lock(mutex);
    arrived = received.size();
  }
  const bool loopback = [&] {
    const std::scoped_lock lock(mutex);
    return received == sent && sender_matches;
  }();
  std::printf("loopback accepted=%zu arrived=%zu intact=%d\n", accepted, arrived,
              loopback);
  std::fflush(stdout);
  session::stop();
  std::puts("stopped cleanly");
  return connected && messaging && own_id_valid && names && recognised && loopback ? 0 : 1;
}
