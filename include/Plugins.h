#pragma once
// Plugins: features that come apart from Bedrock - Wikelo's trades the first
// - each a folder of Lua and data in the data folder's plugins\<id>, written
// and signed by Ravaxx. Bedrock runs no plugin that is not signed with a key
// it carries (PluginKeys.h): a folder copied in from anywhere else stays
// shut, whatever it holds. Plugins come in through Bedrock alone.
//
// A plugin runs in a Lua of its own, on Bedrock's own thread, with the
// language and none of the world: no files, no programs, no network - only
// what the `bedrock` table below hands it. A mistake in it, or a plugin that
// runs too long or eats too much memory, stops that plugin and nothing else.
//
//   bedrock.data(name)           its own data/<name>.json, as tables
//   bedrock.load()               what it saved last, or nil
//   bedrock.save(t)              ...the table, kept in plugin_data\<id>.json
//   bedrock.watch(text, f, old)  f(line, old) for every line of Game.log with
//                                `text` in it - with `old` also the lines of
//                                the older logs (logbackups), read once
//   bedrock.now()                the time, Unix milliseconds
//   bedrock.time(line)           ...and the time a log line was written, or nil
//   bedrock.date(ms)             a time as the player reads it: "19 Oct 15:38"
//   bedrock.note(text)           a line at the foot of Bedrock's window
//   bedrock.copy(text)           ...text onto the clipboard, from a click
//   bedrock.redraw()             its window drawn again
//   bedrock.require(name)        its own <name>.lua
//   bedrock.every(seconds, f)    f() every `seconds` (1 to 3600, 8 at most),
//                                the first time `seconds` from now
//   title = "..."                its window's title
//   function draw(ui) ... end    its window: see UiItem
//
// Its plugin.json's "icon" is its icon on the rail - "crate", "alien" or
// "history" (a round arrow going back); without one, its first letter.
//
// A plugin whose plugin.json says "access": ["game-files"] has the game's
// settings files besides (GameFiles.h for the names and the backups' form) -
// keybinds, saved layouts, game settings, characters, nothing else - and
// SC Blackbox's backups of them. `ch` is a channel's name, `files` a table
// {[name] = {data = <bytes>, time = <Unix ms>}}:
//
//   bedrock.game.channels()        {{name = "LIVE", aliases = {...}}, ...}
//   bedrock.game.running()         whether Star Citizen runs
//   bedrock.game.blackbox()        ...and the SC Blackbox app
//   bedrock.game.stamp(ch)         a text that changes when one of its files does
//   bedrock.game.files(ch)         its files as they are
//   bedrock.game.played(ch)        when its keybinds were written, Unix ms; 0
//   bedrock.game.restore(ch, {[name] = <bytes>})   files put in; n, or nil and
//                                  why (not while the game runs)
//   bedrock.game.versions(ch)      the versions it ran, oldest first: {{version
//                                  = "4.10.3", build = 13165946, since = <ms>
//                                  of its first start, builds = {13165946,
//                                  13220821}}, ...} (GameFiles.h); Bedrocks
//                                  before 3.1 have none
//   bedrock.backups.where()        {folder = ..., keep = 30, keepdistinct = 10}
//   bedrock.backups.list(ch)       newest first: {id, created, reason, summary,
//                                  detail, flag, kept, binds, allhash, keybindhash,
//                                  restoredfrom, restoredparts, characters, counted}
//   bedrock.backups.files(ch, id)  a backup's files; nil and why
//   bedrock.backups.write(ch, files, info)  a new one: its id; nil and why
//   bedrock.backups.mark(ch, id, kept)      true; nil and why
//   bedrock.backups.remove(ch, id)          true; nil and why
//   bedrock.backups.log(text)      a line in the folder's log.txt
//   bedrock.hashes(files)          {all = ..., keybinds = ..., characters = ...}
//
// A plugin whose plugin.json says "access": ["uex"] has UEX's commodity
// prices and vehicles as Bedrock fetches them (UexPrices.h, UexVehicles.h),
// nil while there are none - UEX off in Bedrock, or not fetched yet:
//
//   bedrock.uex.stamp()            when the prices were fetched, Unix ms; 0 none
//   bedrock.uex.prices()           {updated = <ms>, rows = {{commodity, terminal,
//                                  system, place, buy, sell, scuBuy, stockBuy,
//                                  scuSellStock, stockSell, scuSell, boxes = {..},
//                                  reported = <ms>, illegal}, ...}}; stock 1
//                                  empty ... 7 full; scuSell what it still buys,
//                                  0 not said; illegal: UEX marks the
//                                  commodity illegal (its commodity list)
//   bedrock.uex.vehicles()         {{name, fullName, scu, boxes = {..}}, ...}
//
// Every plugin has what a ship's hold takes, by the game's own cargo grids
// (CargoPack.h): a ship by its class, its name or UEX's name for it, the box
// sizes a terminal sells (nil: all), how much is wanted (nil: all it takes),
// the modules fitted where it takes others (nil: its default's); nil where
// the ship's grids are not known. module and modules = {{name, capacity},
// ...} only for a ship that takes other modules ("Cargo Module"):
//   bedrock.cargo(ship, sizes, want, module) {ship, scu, capacity, grids, module, modules, boxes =
//                                  {{size, count}, ...}, the biggest first,
//                                  parts = {{place, size, scu, capacity, boxes},
//                                  ...}, grid by grid: place "rear", size
//                                  "4 x 9 x 3" (SCU across, along, up)}
//
// A plugin whose plugin.json says "access": ["wallet"] has the player's
// money as Game Telemetry tells it, and "access": ["ship"] where the
// player sits; both nil while the game's stream is not up:
//   bedrock.wallet()               {balance, updated = <ms>, session = {from =
//                                  <ms>, start, total, changes = {{at = <ms>,
//                                  delta, balance, what, kind}, ...}}}; what
//                                  as the Wallet says it, kind its summary's
//   bedrock.ship()                 {class, name, pilot, turret, onFoot}; class
//                                  "ARGO_MOLE", name "Argo MOLE", turret 1-3
//                                  in a MOLE's (left, front, right), else nil
//
// The time these take is Bedrock's, not counted against the plugin's.
//
// A table saved comes back as it went, but for one thing: the keys of a
// table that is no list come back as text - t[5] as t["5"]. A plugin keeps
// its maps keyed by text.
#include <array>
#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

struct lua_State;

namespace SCMiner {
class UexPrices;
struct UexVehicle;
namespace Plugins {

using Key = std::array<unsigned char, 32>;

// Keys a signature is checked against (PluginKeys.h); developer builds add
// the test key
std::vector<Key> trustedKeys();
// The test key's seed (PluginKeys.h)
Key testSeed();
Key publicKeyOf(const Key& seed);

// A plugin folder's manifest: per file but plugin.sig its SHA-512 in hex,
// two spaces and its path ('/'), sorted by path. "" if a file cannot be read.
std::string manifestOf(const std::filesystem::path& folder);
// The bytes that are signed: "Bedrock plugin 1\n" and the manifest
std::string signedText(const std::string& manifest);
// plugin.sig: an SSH signature (SSHSIG, ssh-ed25519, namespace
// "bedrock-plugin", sha512) of signedText - what
//   ssh-keygen -Y sign -f <key> -n bedrock-plugin -O hashalg=sha512 <file>
// writes. True if it is valid and by one of `keys`.
bool signedBy(const std::string& manifest, const std::string& signature, const std::vector<Key>& keys);
// The same signature made with a seed (test key, self-test)
std::string signatureOf(const std::string& manifest, const Key& seed);
// An SSHSIG (ssh-ed25519, sha512) of `message` in namespace `ns` by one of
// `keys`, and one made with a seed: what signedBy() and signatureOf() do for a
// manifest, for whatever else Bedrock signs (LangFeed.h)
bool signedMessage(const std::string& message, const std::string& signature, std::string_view ns,
                   const std::vector<Key>& keys);
std::string signatureIn(const std::string& message, const Key& seed, std::string_view ns);
// The key of an OpenSSH public key line ("ssh-ed25519 AAAA... name")
std::optional<Key> keyOfLine(const std::string& line);
// The SHA-512 of bytes in hex
std::string sha512Hex(std::string_view bytes);

// A plugin folder, as Bedrock finds it
struct Info {
    std::string id, name, version, description;
    std::string needs;                  // the oldest Bedrock it runs on; "" any
    std::string icon;                   // its icon on the rail: "crate", "alien", "history"; "" its first letter
    std::vector<std::string> access;    // what of the world it reaches: "game-files"
    std::filesystem::path folder;
    bool trusted = false;               // signed with one of the keys
    std::string problem;                // "" where it can run; else why not, in the window's words
    bool reaches(const std::string& what) const;
};

// The player as Bedrock has them from Game Telemetry: money and seat
struct Player {
    struct Change {
        long long at = 0, delta = 0, balance = 0;   // Unix seconds; aUEC
        std::string what, kind;                     // WalletLog.h's words; "" not known
    };
    bool walletKnown = false;
    long long balance = 0, updated = 0;             // aUEC; Unix seconds
    long long sessionFrom = 0, sessionStart = 0;    // Unix seconds; the balance then
    std::vector<Change> changes;                    // this session's
    bool seatKnown = false;
    bool pilot = false, onFoot = false;
    int turret = -1;                                // 0 left, 1 front, 2 right
    std::string shipClass, shipName;
};

// What the world is for the plugins that reach into it: the game's folder
// Bedrock reads (a channel's, beside the others), and the backups' folder
// ("" for SC Blackbox's own)
struct Places {
    std::filesystem::path gameFolder;
    std::filesystem::path backupRoot;
    // UEX's lists, for a plugin with "access": ["uex"] - as Bedrock last
    // fetched them; null where UEX is off in Bedrock or nothing came yet
    std::shared_ptr<const UexPrices> prices;
    long long pricesAt = 0;                                    // when fetched, Unix seconds
    std::shared_ptr<const std::vector<UexVehicle>> vehicles;
    // The player, for plugins with "wallet" or "ship" access (Player)
    std::shared_ptr<const Player> player;
};

// Whether version a is older than b: "2.10.1" against "2.9.0", by numbers
bool olderVersion(const std::string& a, const std::string& b);
// Whether a plugin that needs Bedrock `needs` ("" any) asks for a newer one
// than `bedrock`
bool needsNewerBedrock(const std::string& needs, const std::string& bedrock);
// Whether the server's version of a plugin put in is one to update to: newer
// than the one put in (`installed`), and for this Bedrock (`needs`, the
// offer's oldest Bedrock, "" or not newer than `bedrock`)
bool updateOffered(const std::string& installed, const std::string& offered, const std::string& needs,
                   const std::string& bedrock);
// A plugin's id or a data file's name: lower-case letters, figures, - and _
bool plainName(const std::string& name, size_t longest);

// Every plugin folder under `root`, its plugin.json read and its signature
// checked; `acceptUnsigned` for a developer's own plugins. Folders whose
// name starts with a dot are Bedrock's own, half-installed ones.
std::vector<Info> discover(const std::filesystem::path& root, const std::vector<Key>& keys, bool acceptUnsigned,
                           const std::string& bedrockVersion);

// ---- the window ------------------------------------------------------------
// A plugin draws its window anew whenever something in it changes: draw(ui)
// calls the ui functions top to bottom, and each adds a piece. What the
// player did in the window since - a click, a pick, a field typed into, a
// card opened - comes back as the answer of the piece it was done in:
//
//   ui.heading(text, {mark})               a section's heading
//   ui.text(text, tone)                    a paragraph
//   ui.tabs(id, {labels}, picked)          -> the tab picked, 1 up
//   ui.chips(id, {labels}, picked)         -> the chip picked, 1 up
//   ui.search(id, hint)                    -> what is typed in it
//   ui.card(id, title, {subtitle, note, chip, tone, faint, mark}) -> whether
//       it is open; then its rows, and ui.close()
//   ui.row(label, value, tone)             a line of a card: left and right
//   ui.row(label, value, tone, id)         ...that opens and shuts as a card's
//                                             head does -> whether it is open
//   ui.counter(id, label, value)           -> the value, changed by - and +
//                                             or typed
//   ui.number(id, label, value, unit)      -> the value typed into a wide field
//                                             (no - and +), up to 12 figures,
//                                             shown with thousands separators
//   ui.buttons({{id, text, kind}, ...})    -> the id of the button clicked, or nil
//   ui.progress(fraction, text)            a bar
//   ui.gap()                               a little room
//
// tone: "good", "warn", "bad", "dim" or nil; kind: "primary", "plain" or
// "danger". A card's note is a third line under its subtitle, fainter; a
// faint card is one that matters less, its title and lines drawn dimmer. A
// card's mark is a word beside its chip in the warning colour ("Illegal"); a
// heading's, the same word just after the heading.
// Bedrocks before 3.0.2 leave both out: ui.features (nil there) says what
// this one draws - {note = true, faint = true, number = true, rows = true} -
// so that a plugin can put the note's text elsewhere where it would be lost,
// use a counter where there is no ui.number (Bedrocks before 3.1) and know
// whether a row with an id opens (3.1 on); mark = true where a card's and a
// heading's mark are drawn (3.1 on).
struct UiItem {
    enum class Kind { Heading, Text, Tabs, Chips, Search, Card, CardEnd, Row, Counter, Buttons, Progress, Gap, Number };
    enum class Tone { Plain, Good, Warn, Bad, Dim };
    Kind kind = Kind::Text;
    std::string id;
    std::string text;                   // heading, paragraph, card title, row and counter label
    std::string value;                  // row's right side, card subtitle, counter's value, search's hint
    std::string chip;                   // a card's
    std::string note;                   // a card's third line; a number field's unit
    std::string mark;                   // a card's word beside its chip, a heading's after it, in the warning colour
    Tone tone = Tone::Plain;
    std::vector<std::string> options;   // tabs', chips' and buttons' labels
    std::vector<std::string> optionIds; // buttons' ids
    std::vector<std::string> kinds;     // buttons' kinds
    int picked = 0;                     // tabs and chips: which, 1 up
    bool open = false;                  // a card's, and a row's with an id
    bool faint = false;                 // a card's: drawn dimmer
    double fraction = 0;                // a bar's
};

// What a plugin's window keeps between two draws
struct UiState {
    std::string clicked;                        // a button's id, a card's, or "<counter id>:-" and ":+"
    std::map<std::string, int> picks;           // tabs and chips
    std::map<std::string, std::string> typed;   // search fields
    std::map<std::string, long long> numbers;   // counters and number fields typed into, until the next draw
    std::set<std::string> open;                 // cards open
};

// A plugin running
class Plugin {
public:
    Plugin(Info info, std::filesystem::path stateFile, const Places* places = nullptr);
    ~Plugin();
    Plugin(const Plugin&) = delete;
    Plugin& operator=(const Plugin&) = delete;

    // Its main.lua run: false, and error(), where it could not start
    bool start();
    bool running() const { return lua_ != nullptr; }
    const Info& info() const { return info_; }
    const std::string& error() const { return error_; }
    std::string title() const;
    std::string subtitle() const;   // the line under it: the plugin's `subtitle`, "" where none

    // A line of Game.log - `old`: of an older log, read at start
    void logLine(std::string_view line, bool old);
    // Whether any of its watches wants this line at all (cheap)
    bool wants(std::string_view line, bool old) const;
    // What its watches look for in the older logs; empty where they want none
    std::vector<std::string> oldWatches() const;

    // Its window: the pieces, the player's doings taken in; empty, and the
    // plugin stopped, where draw went wrong
    std::vector<UiItem> draw(UiState& state);

    // Its bedrock.every functions that are due at `nowMs` (Unix ms) - or all
    // of them, `all`; whether one ran
    bool runTimers(long long nowMs, bool all = false);

    // What came of it since: a line it wants at the foot of the window; and
    // whether its window wants drawing anew - a watch of it ran, or it asked
    std::string takeNote();
    bool takeChanged();
    // ...its window to be drawn anew all the same: what it reads changed (UEX's lists)
    void touch() { changed_ = true; }
    // Text it put on the clipboard while it drew; "" none
    std::string takeCopy();

    // Limits: memory and time a call may take
    static constexpr size_t MEMORY_LIMIT = 64u << 20;
    static constexpr int CALL_MS = 250;
    static constexpr int START_MS = 2000;

private:
    struct Watch {
        std::string text;
        int function = 0;   // its reference in the registry
        bool old = false;
    };
    struct Timer {
        int function = 0;
        long long everyMs = 0, dueMs = 0;
    };
    friend struct Api;
    bool call(int args, int results, int budgetMs);
    void stop(const std::string& why);

    Info info_;
    std::filesystem::path stateFile_;
    const Places* places_ = nullptr;
    lua_State* lua_ = nullptr;
    size_t used_ = 0;
    std::chrono::steady_clock::time_point deadline_{};
    std::vector<Watch> watches_;
    std::vector<Timer> timers_;
    std::string error_, note_, copy_;
    bool changed_ = false;
    // while draw runs: the window's state and the pieces so far
    UiState* drawing_ = nullptr;
    std::vector<UiItem>* items_ = nullptr;

    static void* allocate(void* self, void* block, size_t oldSize, size_t newSize);
};

}  // namespace Plugins
}  // namespace SCMiner
