#pragma once
// The player's in-game handle off the game's log: the last login line the
// log followed holds - "<Legacy login response> [CIG-net] User Login
// Success - Handle[Ravaxx] - Time[...]" (Crews::handleIn). The game writes
// it at login, early in the log, and again after a reconnect: so a log is
// read from its start - a step at a time, the first step catching the
// login - and then followed as it grows. Another log, or the same one begun
// anew by the game's next start, starts over with no handle.
// Not here: finding the log (GameLogPlaces), what the handle is for (Crews).
#include <cstdint>
#include <filesystem>
#include <string>

namespace SCMiner {

class GameHandle {
public:
    // How much of the log one poll reads at most: the first poll of a long
    // log reads its beginning, the rest follows over the next polls
    static constexpr std::uintmax_t STEP_BYTES = 4ull * 1024 * 1024;

    // A log to follow from its start; "" none. Nothing is known of it until
    // the next poll.
    void follow(const std::filesystem::path& log);
    const std::filesystem::path& log() const { return log_; }
    // What the log has grown by, a step at most; true where the handle
    // changed - a login read, or the log begun anew
    bool poll();
    // The handle of the last login read; "" until one is
    const std::string& handle() const { return handle_; }
    // Whether the log has been read to its end
    bool caughtUp() const;

private:
    std::filesystem::path log_;
    std::uintmax_t offset_ = 0;
    std::string handle_;
};

}  // namespace SCMiner
