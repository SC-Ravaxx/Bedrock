#pragma once
// The aUEC balance as Game Telemetry tells it (TelemetryFeed.h), kept in
// sessions - a session is one start of the game, to its close; Bedrock
// started again meanwhile goes on with the same - and each change in them.
// wallet.txt in the data folder: a line for each thing that happened, only
// ever added to.
#include <filesystem>
#include <string>
#include <vector>

namespace SCMiner {

class Wallet {
public:
    struct Change {
        long long at = 0;        // Unix seconds
        long long balance = 0;   // after it
        long long delta = 0;
        std::string what;        // what made it (WalletLog.h); "" not known
    };
    struct Session {
        long long game = 0;      // the game's start (its process), Unix seconds; 0 not known
        long long from = 0;      // first seen
        long long to = 0;        // last seen
        long long first = 0;     // the balance it started with
        std::vector<Change> changes;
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
    void flush();
    const std::vector<Session>& sessions() const { return sessions_; }

    // Without the game's start, a session goes on where it was seen less
    // than this ago
    static constexpr long long SAME_SESSION_GAP = 15 * 60;

private:
    void write(const std::string& line);
    std::filesystem::path file_;
    std::vector<Session> sessions_;
    long long writtenTo_ = 0;   // the session's end as the file has it
};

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
