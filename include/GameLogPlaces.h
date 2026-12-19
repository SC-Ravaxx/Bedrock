#pragma once
// Where Star Citizen's Game.log is. The clues, in the order they count: the
// path pinned by hand (gamelog= in region_config.txt), the running game's
// exe, the folder the RSI Launcher last started the game from, the newest log
// in the Wine prefixes (Linux), and the log found the last time
// (gamelog_found=). What is written down - the launcher's log,
// region_config.txt - is UTF-8.
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

namespace SCMiner::GameLogPlaces {

// A path written in UTF-8, as a path. Windows reads a narrow path in the ANSI
// code page, where a folder with an umlaut in its name comes out as another.
std::filesystem::path fromUtf8(const std::string& text);
// ...and back, for region_config.txt
std::string toUtf8(const std::filesystem::path& path);

// <channel>\Bin64\StarCitizen.exe -> <channel>\Game.log
std::filesystem::path besideExe(const std::filesystem::path& exe);

// The exes of the running processes named `name`, in any case, off the
// process list. Windows; elsewhere none.
std::vector<std::filesystem::path> runningExes(const std::wstring& name);
// ...the game's: StarCitizen.exe, and whatever owns a window of class
// CryENGINE - minimised or not, and its exe has been renamed across builds
std::vector<std::filesystem::path> gameExes();

// The folder the launcher last started the game from: the last
//   [Launcher::launch] Launching Star Citizen LIVE from (E:\\RSI\\StarCitizen\\LIVE)
// in <logs>\log.log, or else in log.old.log, where the launcher moves its log
// at 5 MB. Empty when neither names one.
std::filesystem::path launchedFrom(const std::filesystem::path& logs);

struct Clues {
    std::string pinned;                        // gamelog=, UTF-8
    std::vector<std::filesystem::path> exes;   // the running game's
    std::filesystem::path launcherLogs;        // %APPDATA%\rsilauncher\logs
    std::filesystem::path scanned;             // the newest log in the Wine prefixes
    std::string foundBefore;                   // gamelog_found=, UTF-8
};
// The first clue that leads to a Game.log that is there; empty when none does
std::filesystem::path locate(const Clues& clues);

// The Game.log of another channel beside `log`'s (...\StarCitizen\LIVE and
// ...\StarCitizen\PTU stand side by side) written more than `slack` after
// it, the newest such; empty when none is. One game runs at a time and writes
// its own channel's log: a log another channel's has been written since is
// not the running game's. A folder that is `log`'s own under another name (a
// junction: HOTFIX to LIVE) is passed over.
std::filesystem::path writtenSince(const std::filesystem::path& log, std::chrono::seconds slack);
// ...Bedrock's slack: logs half a minute apart or less count as alike (a
// margin, not measured; followRunningGame looks every half minute as well)
constexpr std::chrono::seconds WRITTEN_SINCE_SLACK{30};

// The Game.log the running game writes where it is not `followed`, else empty.
// The running game's exe decides (`exes`, gameExes()): the log beside the
// first of them that has one, unless that is `followed` itself (in a folder
// that is `followed`'s under another name too). With none, the newest log of
// another channel beside `followed`'s written since (writtenSince).
std::filesystem::path runningGameLog(const std::filesystem::path& followed,
                                     const std::vector<std::filesystem::path>& exes, std::chrono::seconds slack);

// The channel folder of the game running now, for what its Game Telemetry
// tells (the Wallet's balance): its exe's where a log is beside it (`exes`,
// gameExes()), else that of another channel's log written since `followed`
// (writtenSince: no exe to be read), else `followed`'s; empty where none is
// known. Not the log Bedrock follows alone: that turns to the running game's
// up to half a minute later (Application::followRunningGame)
std::filesystem::path runningChannel(const std::filesystem::path& followed,
                                     const std::vector<std::filesystem::path>& exes, std::chrono::seconds slack);

}  // namespace SCMiner::GameLogPlaces
