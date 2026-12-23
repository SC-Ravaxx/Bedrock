#pragma once

// A moment as the player's clock shows it, as text: the one way the notes,
// the data backup, the session recorder, the game texts, the blueprint
// library and the app's logs write a local time.
#include <ctime>
#include <string>

namespace SCMiner {
namespace LocalTime {

// `when` in local time as strftime writes `format`, 63 bytes at most: "" when
// the system has no local time for `when` or the text would be longer.
inline std::string text(const char* format, std::time_t when = std::time(nullptr)) {
    std::tm local{};
    if (localtime_s(&local, &when) != 0) return "";
    char out[64];
    if (std::strftime(out, sizeof out, format, &local) == 0) return "";
    return out;
}

}  // namespace LocalTime
}  // namespace SCMiner
