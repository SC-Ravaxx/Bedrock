#pragma once
// Star Citizen's Game Telemetry option (5.0 on): while it is on, the game
// serves live game data to apps on this PC - by default at 127.0.0.1:2942.
// The player turns it on in the game's options, or from Bedrock's Settings:
// Bedrock then writes the option into a channel's settings file the way the
// game's own options menu saves it - only while the game is closed, as a
// running game writes the file over -, after a backup of the channel's files
// in SC Blackbox's folder and form (GameFiles).
//
// Typed into the game's console the option did nothing for him (20 Nov 2026,
// 5.0 PTU); written into the file with the game closed, the game served at
// its next start.
#include "GameFiles.h"

#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace SCMiner {
namespace GameTelemetry {

// The settings file the game reads, under a channel's user folder
constexpr const char* SETTINGS_FILE = "client\\0\\Profiles\\default\\attributes.xml";
// The option, and the one that lets other computers in (Local Services
// Access: 0 Local Only, 1 External)
constexpr const char* OPTION = "GameTelemetryEnabled";
constexpr const char* ACCESS = "LocalServicesExternal";
// What says a game has the option: its console variable, in the game's exe
constexpr const char* EXE_MARK = "server.game.telemetry.enabled";
// The passphrase the game's server asks of its clients (5.0 PTU 13359551
// on): the game makes one while the option is on and keeps it in the
// settings file. A client sends at most this many characters, printable
// ASCII without a space at either end (the option's help in the exe).
constexpr const char* PASSPHRASE = "GameTelemetryPassphrase";
constexpr size_t PASSPHRASE_MOST = 128;
// ...and one the player typed into Bedrock's Settings, for when the game's
// will not do (passphraseToSend): kept beside the player's data, sealed
// (WholeFile::writeSealed) - never in a backup, the debug folder or a log
constexpr const char* TYPED_FILE = "telemetry_passphrase.dat";

// An attribute's value in the settings file's text; false where it has none
bool valueOf(const std::string& xml, const std::string& name, std::string& value);
// The text with the attribute set: its value replaced where it has one, else
// a line of its own among the others in name order, written as the game
// writes them, its line ends kept. "" where the text is no settings file.
std::string withValue(const std::string& xml, const std::string& name, const std::string& value);
// Whether a game's exe has the option (EXE_MARK in it). Read `piece` bytes
// at a time.
bool exeHasOption(const std::filesystem::path& exe, size_t piece = 8u << 20);
// The passphrase in a settings file's text, XML's escapes undone; "" where
// it has none, or none a client could send
std::string passphraseIn(const std::string& xml);
// Whether a client could send it, as the option's help in the exe has it
bool sendable(const std::string& passphrase);
// The passphrase for the next call: the game's own; the one typed into the
// Settings once the game turned its own down - or the call without one,
// where it has none -, and the game's again once that one is turned down too
// (the game may have made a new one meanwhile). One typed that no client
// could send is none.
std::string passphraseToSend(const std::string& game, const std::string& typed, bool turnedDown,
                             const std::string& turnedDownWith);

// A channel, as the Settings show it
struct Channel {
    std::string name;            // LIVE, PTU, ...
    bool hasOption = false;      // its game has the option
    bool on = false;             // ...and its settings file has it on
    bool external = false;       // other computers may connect too
};
// What a look found out of each exe, so an exe is read once: by its path,
// the size and time it had, and the answer
struct Cache {
    std::map<std::string, std::pair<std::string, bool>> exes;
};
// The channels beside `gameFolder` (GameFiles::channels) with a game in them
std::vector<Channel> look(const std::filesystem::path& gameFolder, Cache& cache);
// The option set in a channel's settings file: `on`. Nothing while Star
// Citizen runs (`gameRunning`, GameFiles::gameRunning). A backup of the
// channel's files first, in `backupRoot`. True where the file says so now;
// `why` where not.
bool apply(const GameFiles::Channel& channel, bool on, const std::filesystem::path& backupRoot, bool gameRunning,
           std::string& why);
// A channel's passphrase, as its settings file has it now ("" none)
std::string passphrase(const GameFiles::Channel& channel);

}  // namespace GameTelemetry
}  // namespace SCMiner
