// The basics of a line of the game's log (Game.log): the time stamp it
// begins with, a stamp as seconds, the game's version off the header's
// server name, and the whole lines of a log from a byte on. What a line says beyond that - places, ships, contracts,
// trades - is its reader's (GameState, BlueprintLibrary, TradeBook, WalletLog).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace SCMiner {
namespace GameLogLine {

// Days since 1970-01-01 of a civil date (Howard Hinnant's days_from_civil)
std::int64_t daysFromCivil(int year, unsigned month, unsigned day);

// A stamp as the log writes it, "2026-10-02T16:39:32" with or without its
// milliseconds, as seconds since 1970 (UTC); -1 for anything else: every
// figure and every separator of the nineteen characters is looked at.
long long stampSeconds(std::string_view stamp);

// The stamp a line begins with: of "<2026-09-30T14:01:53.116Z> ..." the 23
// characters inside the bracket. Empty for a line that does not begin with
// '<', has no 'T' between date and time or is shorter than 25 bytes; nothing
// else of the stamp is looked at here (stampSeconds does that).
std::string_view stampIn(std::string_view line);

// Which game wrote the log, off the name of the servers in its header:
// "@env_session: 'pub-sc-alpha-4100-12519617'" is 41000 (4.10.0),
// "...-490-..." 40900, "...-500-..." 50000; 0 for a line that names none.
// `env`, where the line names a version, takes the word in front of
// "-sc-alpha-" in lower case: "pub" is LIVE, "ptu" the PTU.
int versionIn(std::string_view line, std::string* env = nullptr);

// "4.10.0" of 41000
std::string versionText(int version);

// What `file` holds from byte `from` on, up to and with its last newline:
// the game may be writing a line, and its rest waits for the next round.
// Empty where no newline came; false where the file cannot be opened.
bool wholeLinesFrom(const std::filesystem::path& file, std::uintmax_t from, std::string& lines);

}  // namespace GameLogLine
}  // namespace SCMiner
