// The Wallet's Summary over a period (WalletPeriods.h): the window of
// calendar days, what the wallet's days in it came to, its bars by day or by
// week, the best and the worst of them, an hour's worth, the kinds.
#include "WalletPeriods.h"
#include "Portability.h"
#include "WalletLog.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <map>

namespace SCMiner {

namespace {

// All's days are stepped one date at a time: ten years of them at most
constexpr int ALL_DAYS_MOST = 3660;

std::tm localOf(long long t) {
    const std::time_t at = (std::time_t)t;
    std::tm out{};
    localtime_s(&out, &at);
    return out;
}

// The local date of a moment as one number, later dates larger
long long dateOf(long long t) {
    const std::tm at = localOf(t);
    return (long long)(at.tm_year + 1900) * 1000 + at.tm_yday;
}

// Days of a window before today: the 7 and the 30 days are today and the
// 6 (29) days before it
int daysBefore(WalletPeriod period) { return period == WalletPeriod::Week ? 6 : 29; }

// A wallet day's game time: the last one's runs to `now` while it goes on
long long playedOf(const WalletDay& day, bool last, bool goingOn, long long now) {
    return day.played(last && goingOn ? (std::max)(now, day.to()) : day.to());
}

}  // namespace

long long noonAfter(long long t, int n) {
    std::tm at = localOf(t);
    at.tm_mday += n;
    at.tm_hour = 12;
    at.tm_min = 0;
    at.tm_sec = 0;
    at.tm_isdst = -1;
    return (long long)std::mktime(&at);
}

WalletPeriodSums walletPeriodSums(WalletPeriod period, const std::vector<WalletDay>& days, long long now,
                                  bool goingOn) {
    WalletPeriodSums out;
    // (Today and All start at a day of the wallet; the 7 and 30 days at now)
    if (days.empty() && (period == WalletPeriod::Today || period == WalletPeriod::All)) return out;
    if (period == WalletPeriod::Today) {
        const WalletDay& day = days.back();
        WalletBar bar;
        bar.at = noonAfter(day.from(), 0);
        bar.total = day.total();
        bar.played = playedOf(day, true, goingOn, now);
        bar.daysPlayed = 1;
        out.days.push_back(bar);
        out.total = bar.total;
        out.played = bar.played;
        out.daysPlayed = 1;
        out.changes = day.changes;
        out.dayIndexes.push_back(days.size() - 1);
        return out;
    }
    // the window's days, oldest first, a noon each
    if (period == WalletPeriod::All) {
        const long long last = (std::max)(dateOf(now), dateOf(days.back().from()));
        for (int k = 0; k < ALL_DAYS_MOST; k++) {
            const long long at = noonAfter(days.front().from(), k);
            if (dateOf(at) > last) break;
            out.days.push_back(WalletBar{at});
        }
    } else {
        for (int k = daysBefore(period); k >= 0; k--) out.days.push_back(WalletBar{noonAfter(now, -k)});
    }
    std::map<long long, size_t> byDate;
    for (size_t i = 0; i < out.days.size(); i++) byDate[dateOf(out.days[i].at)] = i;
    for (size_t i = 0; i < days.size(); i++) {
        const auto in = byDate.find(dateOf(days[i].from()));
        if (in == byDate.end()) continue;
        WalletBar& bar = out.days[in->second];
        const long long played = playedOf(days[i], i + 1 == days.size(), goingOn, now);
        if (bar.daysPlayed == 0) out.daysPlayed++;
        bar.daysPlayed = 1;
        bar.total += days[i].total();
        bar.played += played;
        out.total += days[i].total();
        out.played += played;
        out.changes.insert(out.changes.end(), days[i].changes.begin(), days[i].changes.end());
        out.dayIndexes.push_back(i);
    }
    return out;
}

std::vector<WalletBar> walletBars(WalletPeriod period, const std::vector<WalletBar>& days, bool& weeks) {
    weeks = period == WalletPeriod::All && days.size() > WALLET_DAY_BARS;
    return weeks ? walletWeeks(days) : days;
}

std::vector<WalletBar> walletWeeks(const std::vector<WalletBar>& days) {
    std::vector<WalletBar> weeks;
    for (const WalletBar& day : days) {
        const int fromMonday = (localOf(day.at).tm_wday + 6) % 7;
        if (weeks.empty() || fromMonday == 0) weeks.push_back(WalletBar{noonAfter(day.at, -fromMonday)});
        WalletBar& week = weeks.back();
        week.total += day.total;
        week.played += day.played;
        week.daysPlayed += day.daysPlayed;
    }
    return weeks;
}

int walletBest(const std::vector<WalletBar>& bars) {
    int best = -1;
    for (size_t i = 0; i < bars.size(); i++) {
        if (bars[i].daysPlayed > 0 && (best < 0 || bars[i].total > bars[(size_t)best].total)) best = (int)i;
    }
    return best;
}

int walletWorst(const std::vector<WalletBar>& bars) {
    int worst = -1;
    for (size_t i = 0; i < bars.size(); i++) {
        if (bars[i].daysPlayed > 0 && (worst < 0 || bars[i].total < bars[(size_t)worst].total)) worst = (int)i;
    }
    return worst;
}

long long aUecAnHour(long long total, long long seconds) {
    return (long long)std::llround((double)total * 3600.0 / (double)(std::max)(60LL, seconds));
}

WalletKinds walletKinds(const std::vector<Wallet::Change>& changes) {
    WalletKinds out;
    std::map<std::string, long long> in, gone;
    for (const Wallet::Change& c : changes) (c.delta > 0 ? in : gone)[walletKindOf(c.what)] += c.delta;
    out.earned.assign(in.begin(), in.end());
    out.spent.assign(gone.begin(), gone.end());
    const auto most = [](const auto& a, const auto& b) { return std::llabs(a.second) > std::llabs(b.second); };
    std::sort(out.earned.begin(), out.earned.end(), most);
    std::sort(out.spent.begin(), out.spent.end(), most);
    return out;
}

}  // namespace SCMiner
