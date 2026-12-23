// The aUEC balance kept in sessions (Wallet.h): wallet.txt read and written -
// its sessions, changes and labels, a sale's check, the spans of play by
// activity -, a balance seen taken as a session's start or a change, and a
// balance held three seconds (Settle); a wallet.txt from before the channels
// were apart split by channel. Not here: reading the game (TelemetryFeed.cpp).
#include "Wallet.h"
#include "AppPaths.h"
#include "GameFiles.h"
#include "Lang.h"
#include "WalletActivity.h"
#include "WholeFile.h"

#include <algorithm>
#include <ctime>
#include <fstream>
#include <map>
#include <sstream>
#include <system_error>
#include <utility>
#include <vector>

namespace SCMiner {

Wallet::Wallet(std::filesystem::path file) : file_(std::move(file)) {}

// The lines: "S <game> <from> <balance>" a session started, "C <at>
// <balance>" a change in it, "E <to>" it was still seen then, "L <at>
// <what>" what made the change at that moment, "P <at> ..." its sale's check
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
        if (kind == 'T') {
            // "T <from> <to> <activity> <ship>" its time by activity (WalletActivity.h)
            loadSpan(line);
            continue;
        }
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
        } else if (kind == 'P') {
            loadSale(line);
        }
    }
    if (!sessions_.empty()) writtenTo_ = sessions_.back().to;
}

bool Wallet::seen(long long balance, long long now, long long game) {
    Session* current = sessions_.empty() ? nullptr : &sessions_.back();
    const bool same = current && (game != 0 ? current->game == game
                                            : current->game == 0 && now - current->to < SAME_SESSION_GAP);
    if (!same) {
        writeSpan();   // (the last session's time, before the new one's line)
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
    writeSpan();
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

bool Wallet::keepSale(long long at, const SaleCheck& check) {
    if (!check.known()) return false;
    for (auto s = sessions_.rbegin(); s != sessions_.rend(); ++s) {
        for (Change& c : s->changes) {
            if (c.at != at) continue;
            c.sale = check;
            write("P " + std::to_string(at) + " " + saleLine(check));
            return true;
        }
    }
    return false;
}

void Wallet::loadSale(const std::string& line) {
    std::istringstream words(line);
    char kind = 0;
    long long at = 0;
    std::string rest;
    SaleCheck check;
    if (!(words >> kind >> at) || !std::getline(words >> std::ws, rest) || !readSaleLine(rest, check)) return;
    for (auto s = sessions_.rbegin(); s != sessions_.rend(); ++s) {
        for (Change& c : s->changes) {
            if (c.at != at) continue;
            c.sale = check;
            return;
        }
    }
}

// An earlier session's label goes before the next session's S line - every line from a session's S line to the
// next belongs to it, and the wallet's split into channels moves them so - the file written anew (WholeFile::replace)
bool Wallet::labelInSession(long long at, const std::string& what) {
    if (what.empty() || what.find('\n') != std::string::npos || sessions_.empty()) return false;
    for (const Change& c : sessions_.back().changes) {
        if (c.at == at) return label(at, what);   // the open session's lines end the file
    }
    Change* change = nullptr;
    for (Session& s : sessions_) {
        for (Change& c : s.changes) {
            if (c.at == at) change = &c;
        }
    }
    if (change == nullptr || change->what == what) return false;
    change->what = what;
    const std::string line = "L " + std::to_string(at) + " " + what;
    std::string text;
    WholeFile::read(file_, text);
    const size_t made = text.find("\nC " + std::to_string(at) + " ");
    const size_t next = made == std::string::npos ? std::string::npos : text.find("\nS ", made + 1);
    if (next == std::string::npos) {
        write(line);   // (no session after it in the file: its lines end the file)
        return true;
    }
    text.insert(next + 1, line + "\n");
    return WholeFile::replace(file_, text);
}

void Wallet::loadSpan(const std::string& line) {
    Span span;
    if (sessions_.empty() || !spanOfLine(line, span)) return;
    addSpan(sessions_.back().spans, span);
    spanWritten_ = sessions_.back().spans.back().to;
}

void Wallet::doing(long long now, WalletActivity activity, const std::string& ship) {
    if (sessions_.empty()) return;
    Session& s = sessions_.back();
    const std::string kept = activity == WalletActivity::Mining ? ship : std::string();
    if (!s.spans.empty()) {
        Span& last = s.spans.back();
        if (last.activity == activity && last.ship == kept) {
            last.to = (std::max)(last.to, now);
            return;
        }
        writeSpan();   // (it ended: the file has it whole)
    }
    // every second of the session in one span: from its start, or where the
    // last one ended
    Span span;
    span.from = s.spans.empty() ? s.from : s.spans.back().to;
    span.to = (std::max)(span.from, now);
    span.activity = activity;
    span.ship = kept;
    s.spans.push_back(span);
    spanWritten_ = 0;
}

void Wallet::writeSpan() {
    if (sessions_.empty() || sessions_.back().spans.empty()) return;
    const Span& last = sessions_.back().spans.back();
    if (last.to <= last.from || last.to == spanWritten_) return;
    write(spanLine(last));
    spanWritten_ = last.to;
}

namespace {

// A file's lines, without their ends ('\n', a '\r' before it); `next`, where
// given, gets where the line after each begins
std::vector<std::string> linesOf(const std::string& text, std::vector<size_t>* next = nullptr) {
    std::vector<std::string> lines;
    for (size_t from = 0; from < text.size();) {
        size_t end = text.find('\n', from);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(from, end - from);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        from = (std::min)(end + 1, text.size());
        if (next) next->push_back(from);
    }
    return lines;
}

// Where the lines after a file's last CHANNELS_SPLIT line begin; 0 where it
// has none
size_t pastLastMark(const std::string& text) {
    std::vector<size_t> next;
    const std::vector<std::string> lines = linesOf(text, &next);
    size_t past = 0;
    for (size_t i = 0; i < lines.size(); i++) {
        if (lines[i] == Wallet::CHANNELS_SPLIT) past = next[i];
    }
    return past;
}

}  // namespace

int splitWalletByChannel(const std::filesystem::path& dataFolder, const std::filesystem::path& channelFolder) {
    namespace fs = std::filesystem;
    const fs::path file = dataFolder / Wallet::FILE_NAME;
    std::string text;
    if (!WholeFile::read(file, text)) return 0;
    // a split before: what is up to its last mark stays as it is
    const std::string head = text.substr(0, pastLastMark(text));
    const std::vector<std::string> lines = linesOf(text.substr(head.size()));
    // when each channel's logs started (Unix seconds), and the name its files
    // carry ("" LIVE's)
    std::vector<std::pair<long long, std::string>> starts;
    for (const GameFiles::Channel& c : GameFiles::channels(channelFolder)) {
        for (const GameFiles::LogStart& s : GameFiles::logStarts(c.folder)) {
            starts.emplace_back(s.ms / 1000, AppPaths::fileChannel(c.name));
        }
    }
    const auto channelOfGame = [&](long long game) {
        std::string channel;
        long long nearest = CHANNEL_SPLIT_TOLERANCE + 1;
        for (const auto& [at, name] : starts) {
            const long long off = at > game ? at - game : game - at;
            if (game != 0 && off < nearest) {
                nearest = off;
                channel = name;
            }
        }
        return channel;
    };
    // each line to its session's channel, read as load() reads it: an L line
    // to the session that holds its change
    struct Read {
        std::string channel;
        std::vector<long long> changes;
    };
    std::vector<Read> sessions;
    std::vector<std::string> lineChannel(lines.size());
    int moved = 0;
    for (size_t i = 0; i < lines.size(); i++) {
        std::istringstream words(lines[i]);
        char kind = 0;
        long long a = 0, b = 0, c = 0;
        words >> kind;
        if (kind == 'S' && words >> a >> b >> c) {
            sessions.push_back({channelOfGame(a), {}});
            moved += sessions.back().channel.empty() ? 0 : 1;
        } else if (kind == 'C' && !sessions.empty() && words >> a >> b) {
            sessions.back().changes.push_back(a);
        } else if (kind == 'L' && words >> a) {
            const auto holds = std::find_if(sessions.rbegin(), sessions.rend(), [&](const Read& s) {
                return std::find(s.changes.begin(), s.changes.end(), a) != s.changes.end();
            });
            if (holds != sessions.rend()) lineChannel[i] = holds->channel;
            continue;
        }
        if (!sessions.empty()) lineChannel[i] = sessions.back().channel;
    }
    if (moved == 0) return 0;
    // the file as it was, on the first split alone; then each channel's lines
    // to the end of its file, and what stays written anew
    std::error_code ec;
    const fs::path before = dataFolder / Wallet::BEFORE_CHANNELS_FILE;
    if (head.empty() && !fs::exists(before, ec) && !WholeFile::write(before, text)) return 0;
    std::map<std::string, std::string> parts;   // channel -> its lines
    for (size_t i = 0; i < lines.size(); i++) parts[lineChannel[i]] += lines[i] + "\n";
    for (const auto& [channel, part] : parts) {
        if (channel.empty()) continue;
        const fs::path target = dataFolder / AppPaths::channelFile(Wallet::FILE_NAME, channel);
        std::string had;
        WholeFile::read(target, had);
        if (!had.empty() && had.back() != '\n') had += '\n';
        if (!WholeFile::replace(target, had + part)) return 0;
    }
    if (!WholeFile::replace(file, head + parts[""] + Wallet::CHANNELS_SPLIT + "\n")) return 0;
    return moved;
}

std::tm localClock(long long at) {
    const std::time_t t = (std::time_t)at;
    std::tm out{};
    localtime_s(&out, &t);
    return out;
}

long long localDate(long long at) {
    const std::tm day = localClock(at);
    return (long long)(day.tm_year + 1900) * 1000 + day.tm_yday;
}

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
            if (localDate(s.from) == localDate(day.from()) || s.from - day.to() < SAME_DAY_GAP) {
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
    if (a < 1000000) return sign + std::to_wstring(a / 1000) + tr(L" k");
    const long long millions = a / 1000000;
    if (millions >= 100) return sign + grouped(millions) + tr(L" Mil");
    if (millions >= 10) return sign + std::to_wstring(millions) + L"." + std::to_wstring(a / 100000 % 10) + tr(L" Mil");
    const long long hundredths = a / 10000 % 100;
    return sign + std::to_wstring(millions) + (hundredths < 10 ? L".0" : L".") + std::to_wstring(hundredths) + tr(L" Mil");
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
