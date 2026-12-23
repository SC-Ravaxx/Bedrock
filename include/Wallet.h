#pragma once
// The aUEC balance as Game Telemetry tells it (TelemetryFeed.h), kept in
// sessions - a session is one start of the game, to its close; Bedrock
// started again meanwhile goes on with the same - and each change in them.
// wallet.txt in the data folder: a line for each thing that happened, only
// ever added to - "S" a session started, "C" a change in it, "E" the session
// still seen then, "L" what made a change, "P" a sale's check against UEX
// (SaleCheck.h), "T" a span of play on one activity (WalletActivity.h).
#include "SaleCheck.h"

#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

namespace SCMiner {

enum class WalletActivity;   // WalletActivity.h

class Wallet {
public:
    // LIVE's, and HOTFIX's; another channel's carries its name
    // (AppPaths::channelFile: wallet_PTU.txt)
    static constexpr const char* FILE_NAME = "wallet.txt";
    // A wallet.txt split by channel keeps what it held before in this, and
    // ends with this line (load passes over it)
    static constexpr const char* BEFORE_CHANNELS_FILE = "wallet_before_channels.txt";
    static constexpr const char* CHANNELS_SPLIT = "# channels";

    struct Change {
        long long at = 0;        // Unix seconds
        long long balance = 0;   // after it
        long long delta = 0;
        std::string what;        // what made it (WalletLog.h); "" not known
        SaleCheck sale;          // a sale's, against UEX when it was labelled (SaleCheck.h)
    };
    // A stretch of the time of play spent on one activity, a "T" line
    // (WalletActivity.h)
    struct Span {
        long long from = 0, to = 0;   // Unix seconds
        WalletActivity activity{};
        std::string ship;             // mining's: the ship's name; else ""
    };
    struct Session {
        long long game = 0;      // the game's start (its process), Unix seconds; 0 not known
        long long from = 0;      // first seen
        long long to = 0;        // last seen
        long long first = 0;     // the balance it started with
        std::vector<Change> changes;
        std::vector<Span> spans;   // its time by activity, oldest first; none before it was recorded
        long long last() const { return changes.empty() ? first : changes.back().balance; }
        long long total() const { return last() - first; }
    };
    // Kept in `file`; with none, in memory alone
    explicit Wallet(std::filesystem::path file = {});
    // What the file holds, in place of what is in memory
    void load();
    // A balance seen at `now` (Unix seconds) in the game started at `game`
    // (0 not known): the first of a game starts its session, one other than
    // the last a change. True where something was added.
    bool seen(long long balance, long long now, long long game);
    // Still seen at `now`: the session's end moves on - written once a minute
    // at most, and by flush
    void still(long long now);
    // What made the change at `at`, once it is known; false where no change
    // was at that moment, or it says so already
    bool label(long long at, const std::string& what);
    // ...and where it was a sale, its check against UEX then (SaleCheck.h);
    // false where no change was at that moment or it was not checked
    bool keepSale(long long at, const SaleCheck& check);
    // A label for a change of any session, its line among that session's lines in the file
    bool labelInSession(long long at, const std::string& what);
    // The change made at `at`: the newest session's first - the one the
    // file's L and P lines, which name a change by its second, are read back
    // onto; null for none
    const Change* changeAt(long long at) const;
    void flush();
    const std::vector<Session>& sessions() const { return sessions_; }
    // The player busy with `activity` at `now`, in `ship` (mining's, else
    // ""): the last session's span of it goes on, or one begins where the last
    // ended - written as a T line once it ends, and by flush
    void doing(long long now, WalletActivity activity, const std::string& ship);

    // Without the game's start, a session goes on where it was seen less
    // than this ago
    static constexpr long long SAME_SESSION_GAP = 15 * 60;

private:
    std::filesystem::path file_;
    long long writtenTo_ = 0;     // the session's end as the file has it
    long long spanWritten_ = 0;   // the last span's end as the file has it; 0 none
    std::vector<Session> sessions_;
    void write(const std::string& line);
    void loadSale(const std::string& line);   // a "P" line
    void loadSpan(const std::string& line);   // a "T" line
    void writeSpan();                         // ...the last span, where the file does not have it so far
    Change* changeAt(long long at);           // (changeAt, to change it)
};

// A wallet.txt from before the channels were kept apart, split once: a
// session whose game started with a log of another channel - its S line's
// `game` against the starts of the logs of the channels beside
// `channelFolder` (GameFiles::logStarts), the nearest within
// CHANNEL_SPLIT_TOLERANCE - goes to the end of that channel's file with every
// line up to the next S line, in their order, of whatever kind; a label goes
// with the session that holds its change, as load() reads it. LIVE's and
// HOTFIX's sessions, and a game not known, stay. Only where one goes: the
// file as it was kept in BEFORE_CHANNELS_FILE (on the first split), and
// wallet.txt written anew, ended with CHANNELS_SPLIT. A file split before is
// read after its last CHANNELS_SPLIT alone, the lines up to it kept as they
// are: an older Bedrock on the same data folder adds every channel's sessions
// after it. How many went
int splitWalletByChannel(const std::filesystem::path& dataFolder, const std::filesystem::path& channelFolder);
// ...a log is named a few seconds after its game's process started (13:06:35,
// the log "13 06 37"): two minutes leave room
constexpr long long CHANNEL_SPLIT_TOLERANCE = 120;

// The sessions by day, as the Wallet page shows them: a session counts to
// the day it began on - one going on past midnight stays that day's - and so
// does one begun within the hour after the one before it ended (the game
// started again: the same evening, midnight or not)
struct WalletDay {
    std::vector<Wallet::Session> sessions;   // oldest first, one at least
    std::vector<Wallet::Change> changes;     // theirs, oldest first
    long long from() const { return sessions.front().from; }
    long long to() const { return sessions.back().to; }
    long long first() const { return sessions.front().first; }
    long long last() const { return sessions.back().last(); }
    // What its sessions came to together - not what the balance did while
    // the game was closed
    long long total() const;
    // How long the game ran in it, the last session up to `end` (one going
    // on: now)
    long long played(long long end) const;
};
std::vector<WalletDay> walletDays(const std::vector<Wallet::Session>& sessions);
// ...one begun this long after the one before ended still counts to its day
constexpr long long SAME_DAY_GAP = 60 * 60;

// A moment (Unix seconds) on this PC's clock, as the page shows the changes
std::tm localClock(long long at);
// ...its local date as one number, later dates larger: the day walletDays
// counts a session to and the one walletPeriodSums counts that day to, alike
long long localDate(long long at);

// The balance in a few letters, under the rail's icon: in full below a
// hundred thousand (45,320), then in k (944 k), from a million in Mil with
// three figures (1.56 Mil, 15.3 Mil, 153 Mil) - cut, never rounded up: it
// does not show more than there is
std::wstring shortAuec(long long aUec);

// A value taken once it has held for `holdMs`: a balance that flickers
// through another for a frame or two is no change. hold() gives it once.
class Settle {
public:
    explicit Settle(long long holdMs) : holdMs_(holdMs) {}
    // `value` seen at `nowMs`; true (and `out`) the moment it has held long
    // enough, unless it is the value given last
    bool hold(long long value, long long nowMs, long long& out);
    // ...and when the value given was first seen, in the clock of `nowMs`
    long long since() const { return since_; }

private:
    long long holdMs_;
    long long value_ = 0, since_ = 0, given_ = 0;
    bool seen_ = false, gave_ = false;
};

}  // namespace SCMiner
