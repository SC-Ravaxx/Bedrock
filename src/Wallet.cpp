// The aUEC balance kept in sessions (Wallet.h): wallet.txt read and written,
// a balance seen taken as a session's start or a change, and a balance held
// three seconds (Settle). Not here: reading the game (TelemetryFeed.cpp).
#include "Wallet.h"

#include <algorithm>
#include <ctime>
#include <fstream>
#include <sstream>
#include <system_error>

namespace SCMiner {

Wallet::Wallet(std::filesystem::path file) : file_(std::move(file)) {}

// The lines: "S <game> <from> <balance>" a session started, "C <at>
// <balance>" a change in it, "E <to>" it was still seen then, "L <at>
// <what>" what made the change at that moment
void Wallet::load() {
    sessions_.clear();
    writtenTo_ = 0;
    if (file_.empty()) return;
    std::ifstream in(file_, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream words(line);
        char kind = 0;
        words >> kind;
        if (kind == 'S') {
            Session s;
            if (!(words >> s.game >> s.from >> s.first)) continue;
            s.to = s.from;
            sessions_.push_back(s);
        } else if (kind == 'C' && !sessions_.empty()) {
            Change c;
            if (!(words >> c.at >> c.balance)) continue;
            Session& s = sessions_.back();
            c.delta = c.balance - s.last();
            s.changes.push_back(c);
            s.to = (std::max)(s.to, c.at);
        } else if (kind == 'E' && !sessions_.empty()) {
            long long to = 0;
            if (words >> to) sessions_.back().to = (std::max)(sessions_.back().to, to);
        } else if (kind == 'L') {
            long long at = 0;
            std::string what;
            if (!(words >> at) || !std::getline(words >> std::ws, what) || what.empty()) continue;
            for (auto s = sessions_.rbegin(); s != sessions_.rend(); ++s) {
                const auto c = std::find_if(s->changes.begin(), s->changes.end(), [&](const Change& x) { return x.at == at; });
                if (c == s->changes.end()) continue;
                c->what = what;
                break;
            }
        }
    }
    if (!sessions_.empty()) writtenTo_ = sessions_.back().to;
}

bool Wallet::seen(long long balance, long long now, long long game) {
    Session* current = sessions_.empty() ? nullptr : &sessions_.back();
    const bool same = current && (game != 0 ? current->game == game
                                            : current->game == 0 && now - current->to < SAME_SESSION_GAP);
    if (!same) {
        Session s;
        s.game = game;
        s.from = s.to = now;
        s.first = balance;
        sessions_.push_back(s);
        write("S " + std::to_string(game) + " " + std::to_string(now) + " " + std::to_string(balance));
        writtenTo_ = now;
        return true;
    }
    current->to = (std::max)(current->to, now);
    if (balance == current->last()) {
        still(now);
        return false;
    }
    Change c;
    c.at = now;
    c.balance = balance;
    c.delta = balance - current->last();
    current->changes.push_back(c);
    write("C " + std::to_string(now) + " " + std::to_string(balance));
    writtenTo_ = now;
    return true;
}

bool Wallet::label(long long at, const std::string& what) {
    if (what.empty() || what.find('\n') != std::string::npos) return false;
    for (auto s = sessions_.rbegin(); s != sessions_.rend(); ++s) {
        for (Change& c : s->changes) {
            if (c.at != at) continue;
            if (c.what == what) return false;
            c.what = what;
            write("L " + std::to_string(at) + " " + what);
            return true;
        }
    }
    return false;
}

void Wallet::still(long long now) {
    if (sessions_.empty()) return;
    Session& s = sessions_.back();
    s.to = (std::max)(s.to, now);
    if (s.to - writtenTo_ >= 60) flush();
}

void Wallet::flush() {
    if (sessions_.empty() || sessions_.back().to == writtenTo_) return;
    write("E " + std::to_string(sessions_.back().to));
    writtenTo_ = sessions_.back().to;
}

void Wallet::write(const std::string& line) {
    if (file_.empty()) return;
    std::error_code ec;
    if (file_.has_parent_path()) std::filesystem::create_directories(file_.parent_path(), ec);
    std::ofstream out(file_, std::ios::binary | std::ios::app);
    out << line << "\n";
}

namespace {

// The local day a moment is on, as one number
long long localDay(long long t) {
    const std::time_t at = (std::time_t)t;
    std::tm day{};
#ifdef _WIN32
    localtime_s(&day, &at);
#else
    localtime_r(&at, &day);
#endif
    return (long long)(day.tm_year + 1900) * 1000 + day.tm_yday;
}

}  // namespace

long long WalletDay::total() const {
    long long sum = 0;
    for (const Wallet::Session& s : sessions) sum += s.total();
    return sum;
}

long long WalletDay::played(long long end) const {
    long long seconds = 0;
    for (size_t i = 0; i < sessions.size(); i++) {
        const Wallet::Session& s = sessions[i];
        const long long until = i + 1 == sessions.size() ? (std::max)(end, s.to) : s.to;
        seconds += (std::max)(0LL, until - s.from);
    }
    return seconds;
}

std::vector<WalletDay> walletDays(const std::vector<Wallet::Session>& sessions) {
    std::vector<WalletDay> days;
    for (const Wallet::Session& s : sessions) {
        if (!days.empty()) {
            WalletDay& day = days.back();
            if (localDay(s.from) == localDay(day.from()) || s.from - day.to() < SAME_DAY_GAP) {
                day.sessions.push_back(s);
                day.changes.insert(day.changes.end(), s.changes.begin(), s.changes.end());
                continue;
            }
        }
        WalletDay day;
        day.sessions.push_back(s);
        day.changes = s.changes;
        days.push_back(std::move(day));
    }
    return days;
}

namespace {

std::wstring grouped(long long v) {
    std::wstring s = std::to_wstring(v < 0 ? -v : v);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert((size_t)i, L",");
    return (v < 0 ? L"\u2212" : L"") + s;
}

}  // namespace

std::wstring shortAuec(long long v) {
    const long long a = v < 0 ? -v : v;
    const std::wstring sign = v < 0 ? L"\u2212" : L"";
    if (a < 100000) return grouped(v);
    if (a < 1000000) return sign + std::to_wstring(a / 1000) + L" k";
    const long long millions = a / 1000000;
    if (millions >= 100) return sign + grouped(millions) + L" Mil";
    if (millions >= 10) return sign + std::to_wstring(millions) + L"." + std::to_wstring(a / 100000 % 10) + L" Mil";
    const long long hundredths = a / 10000 % 100;
    return sign + std::to_wstring(millions) + (hundredths < 10 ? L".0" : L".") + std::to_wstring(hundredths) + L" Mil";
}

bool Settle::hold(long long value, long long nowMs, long long& out) {
    if (!seen_ || value != value_) {
        seen_ = true;
        value_ = value;
        since_ = nowMs;
    }
    if (nowMs - since_ < holdMs_) return false;
    if (gave_ && given_ == value_) return false;
    gave_ = true;
    given_ = value_;
    out = value_;
    return true;
}

}  // namespace SCMiner
