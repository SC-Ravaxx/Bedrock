// The blueprint library: the blueprints the game's logs say were received, the
// contracts that paid nothing (ContractScan), the evidence files, the contracts
// kept for the ranks, and the old logs read one per tick.
#include "BlueprintLibrary.h"

#include "AppPaths.h"
#include "CraftingData.h"
#include "FileTimes.h"
#include "GameLogLine.h"
#include "GameTextMarks.h"
#include "LanguageFile.h"
#include "LocalTime.h"
#include "TextTools.h"
#include "WholeFile.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string_view>

namespace SCMiner {

namespace {

std::string now() {
    return LocalTime::text("%Y-%m-%d %H:%M");
}

// The time now the way the game's log writes it, "2026-10-04T13:05:00.000"
// in UTC: a rank set by hand is told apart from the contracts before and
// after it by comparing the two
std::string logStampNow() {
    const std::time_t t = std::time(nullptr);
    std::tm utc{};
    gmtime_s(&utc, &t);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S.000", &utc);
    return buf;
}

// "<2026-09-30T14:01:53.116Z> ..." -> "2026-09-30 14:01"
std::string stampOf(std::string_view line) {
    if (line.size() < 20 || line[0] != '<' || line[11] != 'T') return {};
    return std::string(line.substr(1, 10)) + " " + std::string(line.substr(12, 5));
}

// The line end of the library's files written anew whole
using WholeFile::LINE_END;

// `file` read whole and written anew without the lines in `drop`; false, and
// the file as it was, where it cannot be read or written
bool fileWithout(const std::filesystem::path& file, const std::set<std::string>& drop) {
    std::string text;
    if (!WholeFile::read(file, text)) return false;
    std::string kept;
    for (std::string line : TextTools::split(text, '\n')) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        if (!drop.count(line)) kept += line + LINE_END;
    }
    return WholeFile::replace(file, kept);
}

// A ship part's class, size and grade, off its folded name: "ind 1 b guardian"; as packs write them "cmp 1c zerorush"
// and "zerorush competition c", with the game's five classes only: "fbl 8a arms secondwind" is a name of the table
void dropClassAndGrade(std::string& name) {
    const auto letter = [&name](size_t i) { return name[i] >= 'a' && name[i] <= 'z'; };
    const auto digit = [&name](size_t i) { return name[i] >= '0' && name[i] <= '9'; };
    const auto grade = [&name](size_t i) { return name[i] >= 'a' && name[i] <= 'd'; };
    if (name.size() > 8 && letter(0) && letter(1) && letter(2) && name[3] == ' ' && digit(4) && name[5] == ' ' &&
        grade(6) && name[7] == ' ') {
        name.erase(0, 8);
        return;
    }
    for (const char* front : {"civ ", "cmp ", "ind ", "mil ", "stl "}) {
        if (name.size() > 7 && name.compare(0, 4, front) == 0 && digit(4) && grade(5) && name[6] == ' ') {
            name.erase(0, 7);
            return;
        }
    }
    for (const char* behind : {" civilian ", " competition ", " industrial ", " military ", " stealth "}) {
        const size_t length = std::strlen(behind);
        if (name.size() > length + 1 && grade(name.size() - 1) &&
            name.compare(name.size() - 1 - length, length, behind) == 0) {
            name.erase(name.size() - 1 - length);
            return;
        }
    }
}

}  // namespace

// --- contracts that paid nothing -----------------------------------------------

std::int64_t ContractScan::secondsOf(std::string_view line) {
    // <2026-09-30T14:01:53.116Z>
    if (line.size() < 21 || line[0] != '<') return -1;
    return GameLogLine::stampSeconds(line.substr(1, 19));
}

std::string ContractScan::bareTitle(std::string_view logTitle) {
    // Bedrock's own marks, when its language file is in: "<EM4>[BP]</EM4>"
    std::string s = LanguageFile::withoutMarkup(std::string(logTitle));
    for (const char* mark : {"[BP*]", "[BP]"}) {
        for (size_t k; (k = s.find(mark)) != std::string::npos;) s.erase(k, std::strlen(mark));
    }
    // ...and what Bedrock writes after a title, how hard and where it goes, the
    // places filled in by the game: " · Easy · Lorville > Area18" (no title of
    // the game's has a "·")
    for (const char* dot : {" \xC2\xB7 ", " \xB7 "}) {
        const size_t k = s.find(dot);
        if (k != std::string::npos) s.erase(k);
    }
    // ...or a pack behind a bar: " | Lorville > Area18", " | to Area18" (the
    // game's own titles go on with a risk or a gang there)
    const size_t bar = s.rfind(" | ");
    if (bar != std::string::npos && (s.compare(bar, 6, " | to ") == 0 || s.compare(bar, 8, " | from ") == 0 ||
                                     s.find(" > ", bar) != std::string::npos)) {
        s.erase(bar);
    }
    auto trimEnd = [&] {
        while (!s.empty() && (s.back() == ' ' || s.back() == '*')) s.pop_back();
    };
    trimEnd();
    // ...and the reputation a pack writes after it: " [300 Rep]", " [60/100 Rep]",
    // " [-190500/400/2400 Rep]"
    if (s.size() > 6 && s.compare(s.size() - 5, 5, " Rep]") == 0) {
        const size_t open = s.rfind('[');
        if (open != std::string::npos &&
            std::all_of(s.begin() + (std::ptrdiff_t)open + 1, s.end() - 5,
                        [](char c) { return (c >= '0' && c <= '9') || c == '/' || c == '-'; })) {
            s.erase(open);
            trimEnd();
        }
    }
    // one space between words, none at either end
    std::string out;
    for (char c : s) {
        if (c == ' ' && (out.empty() || out.back() == ' ')) continue;
        out += c;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

bool ContractScan::titleMatches(const char* pattern, const std::string& bare) {
    const std::string p = TextTools::lowerAscii(pattern), t = TextTools::lowerAscii(bare);
    static const std::string ANY = "{*}";
    std::vector<std::string> parts;
    for (size_t at = 0;;) {
        const size_t k = p.find(ANY, at);
        parts.push_back(p.substr(at, k == std::string::npos ? std::string::npos : k - at));
        if (k == std::string::npos) break;
        at = k + ANY.size();
    }
    if (parts.size() == 1) return p == t;
    // the first piece at the start, the last at the end, the rest in order
    if (t.compare(0, parts.front().size(), parts.front()) != 0) return false;
    size_t at = parts.front().size();
    for (size_t i = 1; i + 1 < parts.size(); i++) {
        const size_t k = t.find(parts[i], at);
        if (k == std::string::npos) return false;
        at = k + parts[i].size();
    }
    const std::string& tail = parts.back();
    return t.size() >= at + tail.size() && t.compare(t.size() - tail.size(), tail.size(), tail) == 0;
}

const ContractPayout* ContractScan::payoutFor(const std::string& bare) {
    const ContractPayout* found = nullptr;
    for (int i = 0; i < CONTRACT_PAYOUT_COUNT; i++) {
        if (!titleMatches(CONTRACT_PAYOUTS[i].title, bare)) continue;
        if (found) return nullptr;   // two titles could be this one: not sure which
        found = &CONTRACT_PAYOUTS[i];
    }
    return found;
}

const ContractPayout* ContractScan::payoutForContract(std::string_view contract) {
    // CONTRACT_VARIANT_PAYOUTS is sorted byte by byte (gen_game_texts.py)
    int lo = 0, hi = CONTRACT_VARIANT_PAYOUT_COUNT - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        const int c = std::string_view(CONTRACT_VARIANT_PAYOUTS[mid].title).compare(contract);
        if (c == 0) return &CONTRACT_VARIANT_PAYOUTS[mid];
        if (c < 0) lo = mid + 1;
        else hi = mid - 1;
    }
    return nullptr;
}

void ContractScan::reset() {
    ruleHolds_ = false;
    versionSeen_ = false;
    pending_.clear();
    last_ = -1;
    lastReceived_ = -1;
    env_.clear();
    version_ = 0;
    contractOf_.clear();
    shared_.clear();
    shares_.clear();
    rankEvents_.clear();
    if (!running_.empty()) runningChanges_++;
    running_.clear();
}

void ContractScan::markShared(const std::string& mission) {
    for (Running& r : running_) {
        if (r.mission == mission && !r.shared) {
            r.shared = true;
            runningChanges_++;
        }
    }
}

void ContractScan::endRunning(std::string_view mission) {
    for (auto it = running_.begin(); it != running_.end(); ++it) {
        if (it->mission == mission) {
            running_.erase(it);
            runningChanges_++;
            return;
        }
    }
}

// The lines that make a RankEvent. All three kinds come in this order in the
// game's logs - the marker before the notification in 3,461 of 3,462, the
// share always before - so one pass down the file is enough. A shared
// contract the game names again in a later log has its share in an earlier
// one: the library hands those in (knownShared).
void ContractScan::rankLine(std::string_view text, const LogWords::Heard* note) {
    static constexpr std::string_view MARKER = "Creating objective marker: missionId [";
    static constexpr std::string_view SHARE = "Received share push message:";
    // what stands in brackets after a word, from `from` on; `end` past it
    auto bracketed = [&](std::string_view word, size_t from, size_t& end) -> std::string_view {
        const size_t w = text.find(word, from);
        if (w == std::string_view::npos) return {};
        const size_t a = w + word.size();
        const size_t b = text.find(']', a);
        if (b == std::string_view::npos) return {};
        end = b + 1;
        return text.substr(a, b - a);
    };
    size_t at = text.find(MARKER);
    if (at != std::string_view::npos) {
        // ...missionId [M], generator name [G], contract [D]
        size_t end = at;
        const std::string_view mission = bracketed("missionId [", at, end);
        const std::string_view generator = bracketed("generator name [", end, end);
        const std::string_view contract = bracketed("contract [", end, end);
        if (mission.size() == 36 && !generator.empty() && !contract.empty()) {
            contractOf_.emplace(std::string(mission), std::string(generator) + "/" + std::string(contract));
        }
        return;
    }
    at = text.find(SHARE);
    if (at != std::string_view::npos) {
        // ...ownerId[..] - missionId[M]
        size_t end = at;
        const std::string_view mission = bracketed("missionId[", at, end);
        if (mission.size() == 36) {
            shared_.insert(std::string(mission));
            shares_.emplace_back(std::string(GameLogLine::stampIn(text)), std::string(mission));
        }
        return;
    }
    static constexpr std::string_view END = "<EndMission> Ending mission for player. MissionId[";
    static constexpr std::string_view ENDED = "<MissionEnded> Received MissionEnded push message for: mission_id ";
    for (const std::string_view key : {END, ENDED}) {
        at = text.find(key);
        if (at == std::string_view::npos) continue;
        const std::string_view mission = text.substr(at + key.size(), 36);
        if (mission.size() == 36) endRunning(mission);
        return;
    }
    if (!note || note->note == LogWords::RECEIVED) return;
    const bool completed = note->note == LogWords::COMPLETE, failed = note->note == LogWords::FAILED;
    at = note->at;
    size_t end = at;
    const std::string_view mission = bracketed("MissionId: [", at, end);
    if (mission.size() != 36) return;
    if (completed || failed) endRunning(mission);
    if (failed) return;
    // shared in this log, or in one before it: the game names a shared
    // contract again after a restart, as "Contract Accepted", without the share
    const std::string id(mission);
    const bool shared = shared_.count(id) > 0 || (knownShared_ && knownShared_->count(id) > 0);
    const auto named = contractOf_.find(std::string(mission));
    if (named == contractOf_.end()) return;
    // <2026-10-02T16:39:32.688Z> at the front
    const std::string stamp(GameLogLine::stampIn(text));
    if (stamp.empty()) return;
    if (!completed) {
        bool known = false;
        for (const Running& r : running_) known = known || r.mission == mission;
        if (!known) {
            running_.push_back(Running{std::string(mission), named->second, stamp, shared});
            runningChanges_++;
        }
    }
    // a contract somebody shared proves no rank and earns its owner's board nothing
    if (shared) return;
    rankEvents_.push_back(RankEvent{stamp, completed, std::string(mission), named->second, version_});
}

void ContractScan::line(std::string_view text, std::vector<Unpaid>& out) {
    if (text.empty() || text[0] != '<') return;
    // The header says which game wrote the log, in the name of the servers it
    // talks to: "@env_session: 'pub-sc-alpha-4100-12519617'" is 4.10.0,
    // "...-490-..." 4.9.0. (Its FileVersion is no help: 1.0.191 in August's.)
    // ...and whose servers: "pub" LIVE, "ptu" the PTU
    if (!versionSeen_) {
        if (const int version = GameLogLine::versionIn(text, &env_); version > 0) {
            ruleHolds_ = version >= 41000;
            versionSeen_ = true;
            version_ = version;
        }
    }
    LogWords::Heard note;
    const bool heard = words_->hear(text, note);
    rankLine(text, heard ? &note : nullptr);
    const bool received = heard && note.note == LogWords::RECEIVED;
    // (in a language whose words for a blueprint received are not known no
    // contract can be said to have paid none)
    const bool complete = heard && note.note == LogWords::COMPLETE && !note.language->phrases[LogWords::RECEIVED].empty();
    if (pending_.empty() && !received && !complete) return;

    const std::int64_t at = secondsOf(text);
    if (at < 0) return;
    last_ = at;
    // A completion that has waited its window out without a blueprint paid nothing
    for (auto it = pending_.begin(); it != pending_.end();) {
        if (at - it->at > WINDOW) {
            if (!it->ambiguous) out.push_back(Unpaid{it->title, it->payout, it->stamp});
            it = pending_.erase(it);
        } else {
            ++it;
        }
    }
    if (received) {
        // ...a blueprint: the completion waiting longest is the one that paid it
        if (!pending_.empty()) pending_.erase(pending_.begin());
        else lastReceived_ = at;
        return;
    }
    if (!complete || !ruleHolds_) return;
    const size_t start = note.at;
    size_t tail = text.find(" to queue", start);
    if (tail == std::string_view::npos) tail = text.size();
    const size_t end = text.rfind(": \" [", tail);
    if (end == std::string_view::npos || end < start) return;
    // A blueprint just before it, that no completion claimed, is its own
    if (lastReceived_ >= 0 && at - lastReceived_ <= 5) {
        lastReceived_ = -1;
        return;
    }
    const std::string bare = bareTitle(text.substr(start, end - start));
    // The very contract, when its objective marker was in this log: what its
    // own pools pay out of. The title only where the log did not name it -
    // a title can stand for variants with other pools (Disable Outlaw
    // Stronghold at ...: one in Pyro I, Monox and Bloom, another in Pyro IV,
    // Pyro V and Terminus).
    const ContractPayout* payout = nullptr;
    const size_t id = text.find("MissionId: [", tail);
    const auto named = (id == std::string_view::npos || id + 12 + 36 > text.size())
                           ? contractOf_.end()
                           : contractOf_.find(std::string(text.substr(id + 12, 36)));
    if (named != contractOf_.end()) payout = payoutForContract(named->second);
    else payout = payoutFor(bare);
    if (!payout) return;
    // Two completions inside one window: which of them a blueprint belongs to
    // cannot be told, and neither says anything
    bool ambiguous = false;
    for (Pending& p : pending_) {
        p.ambiguous = true;
        ambiguous = true;
    }
    pending_.push_back(Pending{bare, payout, stampOf(text), at, ambiguous});
}

void ContractScan::finish(std::vector<Unpaid>& out) {
    for (const Pending& p : pending_) {
        if (!p.ambiguous && last_ - p.at > WINDOW) out.push_back(Unpaid{p.title, p.payout, p.stamp});
    }
    reset();
}

// --- the library ---------------------------------------------------------------

std::string BlueprintLibrary::normalise(const std::string& raw) {
    // "<EM4>[BP]</EM4>": the HUD's own markup, still on the names in older logs
    std::string s = LanguageFile::withoutMarkup(raw);
    for (size_t k; (k = s.find("[BP]")) != std::string::npos;) s.erase(k, 4);

    // One case, letters and digits only, one space between words. This also
    // turns the no-break space (C2 A0) some names carry into a plain one.
    std::string out;
    bool space = true;
    for (unsigned char c : s) {
        const bool word = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (word) {
            out += (char)((c >= 'A' && c <= 'Z') ? c + 32 : c);
            space = false;
        } else if (!space) {
            out += ' ';
            space = true;
        }
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    dropClassAndGrade(out);
    return out;
}

bool BlueprintLibrary::parseReceived(const std::string& line, std::string& name, std::string& stamp,
                                     const LogWords& words) {
    LogWords::Heard note;
    if (!words.hear(line, note) || note.note != LogWords::RECEIVED) return false;
    const size_t start = note.at;
    size_t tail = line.find(" to queue", start);
    if (tail == std::string::npos) tail = line.size();
    // The name ends at the last ': " [' before the queue note - the name
    // itself may carry quotes (Arclight "Stormfall" Pistol)
    const size_t end = line.rfind(": \" [", tail);
    if (end == std::string::npos || end < start) return false;
    name = TextTools::trimmedLine(line.substr(start, end - start));
    if (name.empty()) return false;
    name = LogWords::inEnglish(note, name);
    // <2026-08-30T21:17:49.987Z> at the front
    stamp = stampOf(line);
    return true;
}

void BlueprintLibrary::buildIndex() {
    byName_.clear();
    for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
        // The first row wins where two blueprints share a name
        byName_.emplace(normalise(CRAFT_BLUEPRINTS[b].name), b);
    }
}

// The source a blueprint is saved with while this build has no row for it
// (unknown_): the log said it was received
static const char* const NO_ROW_SOURCE = "log (no row in this build)";

void BlueprintLibrary::load() {
    buildIndex();
    owned_.clear();
    denied_.clear();
    unknown_.clear();
    doubted_.clear();
    historyUntil_.clear();
    legacyUntil_ = 0;
    payoutsRead_ = false;
    ranksRead_ = false;
    sharesRead_ = false;
    tradesRead_ = false;
    wordsRead_.clear();
    checkingLogs_ = false;
    foreignLines_.clear();
    words_.load(AppPaths::file(LogWords::FILE_NAME));
    std::ifstream in(AppPaths::file(fileName().c_str()));
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        if (line == "payouts\t1") {
            payoutsRead_ = true;
            continue;
        }
        if (line == "ranks\t1") {
            ranksRead_ = true;
            continue;
        }
        if (line == "shares\t1") {
            sharesRead_ = true;
            continue;
        }
        if (line == "trades\t1") {
            tradesRead_ = true;
            continue;
        }
        if (line.rfind("words\t", 0) == 0) {
            wordsRead_.insert(line.substr(6));
            continue;
        }
        if (line.rfind("doubt\t", 0) == 0) {
            doubted_.insert(TextTools::lowerAscii(line.substr(6)));
            continue;
        }
        if (line.rfind("history_until=", 0) == 0) {
            // 3.6.0 wrote one watermark for its one folder
            try { legacyUntil_ = std::stoll(line.substr(14)); } catch (...) {}
            continue;
        }
        if (line.rfind("history_until\t", 0) == 0) {
            // history_until <TAB> folder <TAB> seconds
            const size_t a = line.find('\t'), b = line.find('\t', a + 1);
            if (b != std::string::npos) {
                try { historyUntil_[line.substr(a + 1, b - a - 1)] = std::stoll(line.substr(b + 1)); } catch (...) {}
            }
            continue;
        }
        // state <TAB> stamp <TAB> name <TAB> source
        const std::vector<std::string> f = TextTools::split(line, '\t');
        if (f.size() < 3) continue;
        const std::string key = normalise(f[2]);
        if (f[0] == "owned") {
            const auto it = byName_.find(key);
            if (it == byName_.end()) {
                unknown_[f[2]] = f[1];
            } else {
                // a name saved before the build had its row (a data update
                // since) is the log's, as any other the log gave
                const std::string source = f.size() > 3 && f[3] != NO_ROW_SOURCE ? f[3] : "log";
                owned_[it->second] = Entry{f[1], source, f[2]};
            }
        } else if (f[0] == "not-owned") {
            denied_.insert(key);
        }
    }
    // A library read before contracts were looked at has never seen one: the
    // game's old logs are read once more, from the first (what they add of
    // blueprints is owned already and changes nothing)
    if (!payoutsRead_) {
        historyUntil_.clear();
        legacyUntil_ = 0;
        payoutsRead_ = true;   // written with the watermarks as the reading goes on
    }
    // ...and for the contracts the player took and which game each log is
    // of: the flag is written once the last of them has been read (see
    // finishLogCheck), so a reading cut short starts over
    if (!ranksRead_) {
        historyUntil_.clear();
        legacyUntil_ = 0;
        checkingLogs_ = true;
    }
    // ...and for the contracts somebody shared, whose share a library of
    // 3.0 forgot at the end of each log: the same reading, which finds the
    // shares in the logs the launcher has kept (see finishLogCheck)
    if (!sharesRead_) {
        historyUntil_.clear();
        legacyUntil_ = 0;
        checkingLogs_ = true;
    }
    // ...and for what was traded at the terminals
    if (!tradesRead_) {
        historyUntil_.clear();
        legacyUntil_ = 0;
        tradesRead_ = true;   // written with the watermarks as the reading goes on
    }
    // ...and for the words of a language learnt since
    if (wordsUnread()) {
        historyUntil_.clear();
        legacyUntil_ = 0;
    }
    loadArchive();
    addStarters();
    loadRanks();
    trades_.load(AppPaths::file(channelFile(TradeBook::FILE_NAME).c_str()));
    dirty_ = false;
}

// Whether the logs were read without the words of a language known by now -
// said once: they are taken for read with them from here on
bool BlueprintLibrary::wordsUnread() {
    const size_t before = wordsRead_.size();
    wordsRead_.merge(words_.learntPhrases());
    return wordsRead_.size() > before;
}

void BlueprintLibrary::learnWords(const LogWords::Learnt& learnt) {
    if (!words_.take(learnt)) return;
    words_.save(AppPaths::file(LogWords::FILE_NAME));
    if (!wordsUnread()) return;
    // A name kept as one of no row may be a blueprint's now, and comes in
    // again with its line
    for (auto it = unknown_.begin(); it != unknown_.end();) {
        if (byName_.count(normalise(words_.inEnglish(it->first)))) it = unknown_.erase(it);
        else ++it;
    }
    // The old logs once more, and the one being written from its start
    historyUntil_.clear();
    dirty_ = true;
    setGameLog(gameLog_);
}

// The blueprints every player has from the start, the game's own list
// (defaultBlueprintSelection): no log names them, so they are owned unless
// ticked off by hand - after what the logs said, which they do not overrule
void BlueprintLibrary::addStarters() {
    for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
        if (!CRAFT_BLUEPRINTS[b].knownFromStart || owned_.count(b)) continue;
        if (denied_.count(normalise(CRAFT_BLUEPRINTS[b].name))) continue;
        owned_[b] = Entry{"", "start", CRAFT_BLUEPRINTS[b].name};
    }
}

// The kept lines, read back through the same parser that put them there.
// This is what makes the file a backup rather than an archive: with no game
// logs at all - a new machine, a fresh install, a wiped folder - the library
// comes back from this alone.
void BlueprintLibrary::loadArchive() {
    archived_.clear();
    std::ifstream in(AppPaths::file(archiveName().c_str()));
    if (!in.is_open()) return;
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
        if (line.empty() || line[0] != '<') continue;
        archived_.insert(line);
        importLine(line);
    }
}

std::string BlueprintLibrary::archiveName() const {
    // One per channel, the way the library file is: PTU is a different
    // character and its evidence does not belong with LIVE's
    return channelFile(ARCHIVE_NAME);
}

// Appended, never rewritten: one line per blueprint ever received, and
// nothing written at all on a run that finds nothing new.
void BlueprintLibrary::flushArchive() {
    if (toArchive_.empty()) return;
    const bool fresh = !std::filesystem::exists(AppPaths::file(archiveName().c_str()));
    std::ofstream out(AppPaths::file(archiveName().c_str()), std::ios::app);
    // not opened: the lines wait for the next flush - archived_ holds them
    // already and would not queue them again
    if (!out.is_open()) return;
    if (fresh) {
        out << "# Bedrock - every \"Received Blueprint\" line the game has written, kept.\n"
               "# The game's own logbackups folder runs to gigabytes and the launcher\n"
               "# prunes it; these are the few hundred kilobytes of it that say what you\n"
               "# own. Nothing else is copied. Take this file to another machine, or keep\n"
               "# it in a backup, and the library rebuilds from it with no game logs at\n"
               "# all. Lines are appended, never rewritten - delete the file to start over.\n";
    }
    for (const auto& line : toArchive_) out << line << "\n";
    toArchive_.clear();
}

bool BlueprintLibrary::save() {
    std::ostringstream out;
    out << "# Bedrock blueprint library - what the game's log said you received, plus what you ticked by hand."
        << LINE_END;
    out << "# One line per blueprint: state, when, name, source. Delete the file to rebuild it from the logs."
        << LINE_END;
    out << "# 'assumed: <contract>' - that contract was completed and paid no blueprint, so it had none" << LINE_END;
    out << "# left to give; 'doubt' - a contract that paid one later all the same, and assumes nothing now."
        << LINE_END;
    out << "# 'kiosk' - seen in the fabrication kiosk's list with the Owned filter on." << LINE_END;
    if (!channel_.empty()) out << "# channel: " << channel_ << LINE_END;
    if (payoutsRead_) out << "payouts\t1" << LINE_END;
    if (ranksRead_) out << "ranks\t1" << LINE_END;
    if (sharesRead_) out << "shares\t1" << LINE_END;
    if (tradesRead_) out << "trades\t1" << LINE_END;
    for (const auto& words : wordsRead_) out << "words\t" << words << LINE_END;
    for (const auto& [folder, until] : historyUntil_) out << "history_until\t" << folder << "\t" << until << LINE_END;
    for (const auto& title : doubted_) out << "doubt\t" << title << LINE_END;
    for (const auto& [index, e] : owned_) {
        (void)index;
        if (e.source == "start") continue;   // the table says which, every start
        out << "owned\t" << e.stamp << "\t" << e.name << "\t" << e.source << LINE_END;
    }
    for (const auto& [name, stamp] : unknown_) {
        out << "owned\t" << stamp << "\t" << name << "\t" << NO_ROW_SOURCE << LINE_END;
    }
    for (const auto& key : denied_) {
        out << "not-owned\t" << now() << "\t" << key << "\thand" << LINE_END;
    }
    dirty_ = !WholeFile::replace(AppPaths::file(fileName().c_str()), out.str());
    return !dirty_;
}

void BlueprintLibrary::setGameLog(const std::filesystem::path& gameLog) {
    // What the library holds and has not saved yet (a backup's watermark is
    // saved every fiftieth) goes to its own file first: another channel's
    // log reads another channel's file in its place
    if (dirty_) save();
    gameLog_ = gameLog;
    offset_ = 0;
    liveEpoch_ = 0;
    liveScan_.reset();
    // read from its start again, so where the player was is said anew by it:
    // after a restored backup, the place the last session ended at would
    // otherwise stand over the deals read again
    trades_.liveLogRestarted();
    backlog_.clear();
    folders_.clear();
    extraLogs_.clear();
    if (gameLog_.empty()) return;

    std::error_code ec;
    const std::filesystem::path folder = gameLog_.parent_path();
    std::string name = folder.filename().string();
    for (auto& c : name) c = (char)std::toupper((unsigned char)c);
    folders_.push_back(folder);
    if (name == "LIVE" || name == "HOTFIX") {
        // One server, one character: the other folder's logs belong to the
        // same library. A junction (the usual case) is the same folder and
        // is not read twice.
        channel_ = "LIVE";
        const std::filesystem::path sibling = folder.parent_path() / (name == "LIVE" ? "HOTFIX" : "LIVE");
        if (std::filesystem::is_directory(sibling, ec) && !std::filesystem::equivalent(sibling, folder, ec)) {
            folders_.push_back(sibling);
            const std::filesystem::path log = sibling / "Game.log";
            if (std::filesystem::exists(log, ec)) extraLogs_.push_back(log);
            channel_ = "LIVE + HOTFIX";
        }
    } else {
        // PTU, EPTU, TECH-PREVIEW: a copy of the character, kept apart
        channel_ = name;
    }
    const std::string channel = AppPaths::fileChannel(name);
    if (channel != fileChannel_) {
        fileChannel_ = channel;
        load();
    }
    // A 3.6.0 file knew one folder only: that watermark is this folder's
    if (legacyUntil_ > 0 && !historyUntil_.count(folder.string())) historyUntil_[folder.string()] = legacyUntil_;
    legacyUntil_ = 0;

    queueHistory();
    // The other channel's current log is static while this one runs; it is
    // small and reads once per start (what it holds is already owned after
    // the first time, so nothing is counted twice)
    for (const auto& log : extraLogs_) backlog_.push_back(Pending{log, ""});
}

void BlueprintLibrary::queueHistory() {
    // Every backup newer than the last one read, oldest first, so the
    // watermark can move up as they are consumed
    std::error_code ec;
    struct Found {
        std::int64_t time;
        std::filesystem::path file;
        std::string folderKey;
        bool operator<(const Found& o) const { return time < o.time; }
    };
    std::vector<Found> found;
    for (const auto& folder : folders_) {
        const std::string key = folder.string();
        const std::int64_t until = historyUntil_.count(key) ? historyUntil_[key] : 0;
        for (const auto& entry : std::filesystem::directory_iterator(folder / "logbackups", ec)) {
            if (!entry.is_regular_file(ec)) continue;
            if (entry.path().extension() != ".log") continue;
            const std::int64_t t = FileTimes::markSeconds(entry.path());
            if (t > until) found.push_back(Found{t, entry.path(), key});
        }
    }
    std::sort(found.begin(), found.end());
    for (auto& f : found) {
        const bool queued = std::any_of(backlog_.begin(), backlog_.end(),
                                        [&](const Pending& p) { return p.file == f.file; });
        if (!queued) backlog_.push_back(Pending{f.file, f.folderKey});
    }
}

bool BlueprintLibrary::importLine(const std::string& line) {
    std::string name, stamp;
    if (!parseReceived(line, name, stamp, words_)) return false;
    const std::string key = normalise(name);
    if (denied_.count(key)) return false;   // ticked off by hand: the log does not overrule that
    const auto it = byName_.find(key);
    if (it == byName_.end()) {
        if (unknown_.count(name)) return false;
        unknown_[name] = stamp;
        dirty_ = true;
        return true;
    }
    const auto own = owned_.find(it->second);
    if (own != owned_.end()) {
        // Assumed owned, and here it comes after all: the contract that paid
        // nothing had it to give. The game says so, and it is owned now. In the
        // contract's own minute too - stamps are to the minute -: one received
        // before the contract was the log's already, and never assumed.
        if (own->second.source.rfind("assumed: ", 0) == 0) {
            if (stamp >= own->second.stamp) doubt(own->second.source.substr(9));
            owned_[it->second] = Entry{stamp, "log", name};
            dirty_ = true;
            return true;
        }
        // Seen at the fabricator, and the log names when it came: the log's
        if (own->second.source == KIOSK) {
            owned_[it->second] = Entry{stamp, "log", name};
            dirty_ = true;
            return true;
        }
        return false;
    }
    owned_[it->second] = Entry{stamp, "log", name};
    dirty_ = true;
    return true;
}

int BlueprintLibrary::assume(const ContractScan::Unpaid& unpaid) {
    if (!unpaid.payout || doubted_.count(TextTools::lowerAscii(unpaid.title))) return 0;
    std::vector<int> rows;
    for (const char* p = unpaid.payout->rows; *p;) {
        char* end = nullptr;
        const long b = std::strtol(p, &end, 10);
        if (end == p) break;
        if (b >= 0 && b < CRAFT_BLUEPRINT_COUNT) rows.push_back((int)b);
        p = (*end == ',') ? end + 1 : end;
    }
    // The log against itself: one of them received AFTER the contract paid
    // nothing means it had one to give then - not for this contract, then
    for (int b : rows) {
        const auto own = owned_.find(b);
        if (own != owned_.end() && own->second.source == "log" && own->second.stamp > unpaid.stamp) {
            doubt(unpaid.title);
            return 0;
        }
    }
    int added = 0;
    for (int b : rows) {
        if (owned_.count(b)) continue;
        if (denied_.count(normalise(CRAFT_BLUEPRINTS[b].name))) continue;   // ticked off by hand
        owned_[b] = Entry{unpaid.stamp, "assumed: " + unpaid.title, CRAFT_BLUEPRINTS[b].name};
        added++;
    }
    if (added > 0) dirty_ = true;
    return added;
}

// The rule failed for this contract: it assumes nothing from now on, and what
// it did assume goes back to missing - the blue of a blueprint still to get
// is worth more than a guess
void BlueprintLibrary::doubt(const std::string& title) {
    doubted_.insert(TextTools::lowerAscii(title));
    const std::string source = TextTools::lowerAscii("assumed: " + title);
    for (auto it = owned_.begin(); it != owned_.end();) {
        if (TextTools::lowerAscii(it->second.source) == source) it = owned_.erase(it);
        else ++it;
    }
    dirty_ = true;
}

int BlueprintLibrary::readFile(const std::filesystem::path& path, std::uintmax_t from, std::uintmax_t* endOffset,
                               ContractScan& scan, bool whole) {
    std::string data;
    if (!GameLogLine::wholeLinesFrom(path, from, data)) return 0;
    if (data.empty()) {
        if (endOffset) *endOffset = from;
        return 0;
    }
    const size_t usable = data.size();
    int added = 0;
    size_t pos = 0;
    size_t stamped = std::string::npos;      // the last line that carries its time
    while (pos < usable) {
        size_t nl = data.find('\n', pos);
        if (nl == std::string::npos || nl >= usable) nl = usable - 1;
        const std::string_view text(data.data() + pos, nl - pos);
        added += feedLine(text, scan);
        // (the log being written: where the player is, and what they trade there)
        if (!whole && !foreign(scan)) {
            trades_.live(text);
            if (liveSink_) liveSink_(text);
        }
        if (nl - pos > 21 && data[pos] == '<' && data[pos + 11] == 'T') stamped = pos;
        pos = nl + 1;
    }
    // A log that is over is read a second time for its trades, where it has
    // any: where each was made is said by the lines before it, and reading
    // every log for that would double the work of all of them (two of a
    // hundred have a trade in them).
    if (whole && !foreign(scan) && TradeBook::hasRequest(std::string_view(data.data(), usable))) {
        trades_.replay(std::string_view(data.data(), usable));
    }
    // (of the log being written, for liveLogEpoch())
    if (!whole && stamped != std::string::npos) {
        const long long at = Reputation::epochOf(data.substr(stamped + 1, 19));
        if (at > 0) liveEpoch_ = at;
    }
    if (whole) added += finishFile(scan);
    if (endOffset) *endOffset = from + usable;
    flushArchive();
    flushRankArchive();
    trades_.save();
    return added;
}

int BlueprintLibrary::feedLine(std::string_view line, ContractScan& scan) {
    // Only lines that can be the event are worth parsing - and the look
    // stays inside the line, or a quiet file would be rescanned per line
    if (line.empty() || line[0] != '<') return 0;
    if (byName_.empty()) buildIndex();
    scan.knownShared(&sharedMissions_);
    scan.speaks(&words_);
    int added = 0;
    LogWords::Heard note;
    if (line.find("Received Blueprint") != std::string_view::npos ||
        (words_.hear(line, note) && note.note == LogWords::RECEIVED)) {
        std::string text(line);
        while (!text.empty() && text.back() == '\r') text.pop_back();
        if (foreign(scan)) {
            // the other game's: not owned here. Noted while the old logs are
            // checked, so what an earlier reading took from it can go again
            if (checkingLogs_) foreignLines_.insert(text);
        } else {
            // Kept whether or not it is news to the library: the point is
            // to hold the evidence, and a line already owned is still the
            // proof of it once the game's own logs are gone
            if (archived_.insert(text).second) toArchive_.push_back(text);
            if (importLine(text)) added++;
        }
    }
    // ...and the contracts completed, and whether they paid - after the
    // blueprint above is in, so that it counts as owned
    std::vector<ContractScan::Unpaid> unpaid;
    scan.line(line, unpaid);
    if (!foreign(scan)) {
        for (const auto& u : unpaid) added += assume(u);
    }
    takeRankEvents(scan);
    return added;
}

int BlueprintLibrary::finishFile(ContractScan& scan) {
    std::vector<ContractScan::Unpaid> unpaid;
    const bool theirs = foreign(scan);
    takeRankEvents(scan);
    scan.finish(unpaid);
    int added = 0;
    if (!theirs) {
        for (const auto& u : unpaid) added += assume(u);
    }
    return added;
}

// A log of the other game: a PTU log in LIVE's folder - the launcher leaves
// them there (80 of 1,288 in one install, from 4.6 to 4.8) - or a LIVE one
// in the PTU's. A log whose header was never read counts as this channel's.
bool BlueprintLibrary::foreign(const ContractScan& scan) const {
    if (scan.env().empty()) return false;
    return live() ? scan.env() != "pub" : scan.env() == "pub";
}

void BlueprintLibrary::takeRankEvents(ContractScan& scan) {
    std::vector<std::pair<std::string, std::string>>& shares = scan.shares();
    std::vector<RankEvent>& fresh = scan.rankEvents();
    if (shares.empty() && fresh.empty()) return;
    if (!foreign(scan)) {
        // A share learnt now takes back what the same contract counted for
        // until then: taken again in a later log that was read first, it
        // passed for the player's own
        for (const auto& [stamp, mission] : shares) {
            if (!sharedMissions_.insert(mission).second) continue;
            toRankArchive_.push_back("shared\t" + stamp + "\t" + mission);
            if (rankEvents_.erase("a" + mission) + rankEvents_.erase("c" + mission) > 0) ranksChanged_ = true;
            liveScan_.markShared(mission);
            scan.markShared(mission);
        }
        for (const RankEvent& e : fresh) {
            if (e.version <= 0 || !keepRankEvent(e)) continue;
            toRankArchive_.push_back(std::string(e.completed ? "completed" : "accepted") + "\t" + e.stamp + "\t" +
                                     e.mission + "\t" + e.contract + "\t" + std::to_string(e.version));
        }
    }
    shares.clear();
    fresh.clear();
}

bool BlueprintLibrary::keepRankEvent(const RankEvent& e) {
    if (sharedMissions_.count(e.mission)) return false;
    const std::string key = std::string(e.completed ? "c" : "a") + e.mission;
    if (!rankEvents_.emplace(key, e).second) return false;
    ranksChanged_ = true;
    return true;
}

std::string BlueprintLibrary::channelFile(const char* base) const {
    return AppPaths::channelFile(base, fileChannel_);
}

// The contracts kept, and the ranks set, of this channel
void BlueprintLibrary::loadRanks() {
    rankEvents_.clear();
    sharedMissions_.clear();
    toRankArchive_.clear();
    rankSettings_.clear();
    std::string line;
    std::ifstream kept(AppPaths::file(channelFile(RANK_ARCHIVE_NAME).c_str()));
    readRankArchive(kept);
    std::ifstream set(AppPaths::file(channelFile(RANK_FILE_NAME).c_str()));
    while (std::getline(set, line)) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        // set <TAB> outfit's GUID <TAB> ladder's GUID <TAB> reputation <TAB> when <TAB> what, for the eye
        const std::vector<std::string> f = TextTools::split(line, '\t');
        if (f.size() < 5 || f[0] != "set") continue;
        rankSettings_.push_back(RankSetting{f[1], f[2], std::atoll(f[3].c_str()), f[4]});
    }
    ranksChanged_ = true;
}

void BlueprintLibrary::readRankArchive(std::istream& in) {
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        const std::vector<std::string> f = TextTools::split(line, '\t');
        // shared <TAB> when <TAB> MissionId - written after the contract's
        // own lines where a later log was read first
        if (f.size() >= 3 && f[0] == "shared") {
            sharedMissions_.insert(f[2]);
            continue;
        }
        if (f.size() < 5 || (f[0] != "accepted" && f[0] != "completed")) continue;
        RankEvent e{f[1], f[0] == "completed", f[2], f[3], std::atoi(f[4].c_str())};
        keepRankEvent(e);
    }
    for (const std::string& mission : sharedMissions_) {
        rankEvents_.erase("a" + mission);
        rankEvents_.erase("c" + mission);
    }
    ranksChanged_ = true;
}

// Appended, never rewritten, like the blueprints' evidence
void BlueprintLibrary::flushRankArchive() {
    if (toRankArchive_.empty()) return;
    const std::string name = channelFile(RANK_ARCHIVE_NAME);
    const bool fresh = !std::filesystem::exists(AppPaths::file(name.c_str()));
    std::ofstream out(AppPaths::file(name.c_str()), std::ios::app);
    if (!out.is_open()) return;   // the lines wait for the next flush, as the blueprints' do
    if (fresh) {
        out << "# Bedrock - every contract you took or finished yourself, as the game's log\n"
               "# names it: when, its MissionId, the contract's generator and name, the\n"
               "# game's version. What the Grind Planner reads your rank with each outfit\n"
               "# from; kept here because the launcher prunes its logbackups folder.\n"
               "# 'shared' - a contract somebody else shared with you: it counts for nothing.\n"
               "# Lines are appended, never rewritten - delete the file to start over.\n";
    }
    for (const auto& line : toRankArchive_) out << line << "\n";
    toRankArchive_.clear();
}

bool BlueprintLibrary::saveRankSettings() {
    std::ostringstream out;
    out << "# Bedrock - the ranks you set in the Grind Planner. Your rank with an outfit" << LINE_END
        << "# is counted on from here: what you finish after it adds to it." << LINE_END
        << "# set, the outfit, the ladder, where the rank begins, when (UTC), which." << LINE_END;
    for (const RankSetting& s : rankSettings_) {
        const int f = Reputation::factionByGuid(s.faction), l = Reputation::ladderByGuid(s.ladder);
        std::string which;
        if (f >= 0 && l >= 0) {
            which = std::string(REP_FACTIONS[f].name) + " - " +
                    REP_RANKS[REP_LADDERS[l].first + Reputation::rankOf(l, s.reputation)].name;
        }
        out << "set\t" << s.faction << "\t" << s.ladder << "\t" << s.reputation << "\t" << s.stamp << "\t"
            << which << LINE_END;
    }
    return WholeFile::replace(AppPaths::file(channelFile(RANK_FILE_NAME).c_str()), out.str());
}

std::vector<Standing> BlueprintLibrary::standings() const {
    std::vector<RankEvent> events;
    events.reserve(rankEvents_.size());
    for (const auto& [key, e] : rankEvents_) {
        (void)key;
        events.push_back(e);
    }
    return Reputation::standings(events, rankSettings_, countsFrom());
}

int BlueprintLibrary::countsFrom() const {
    if (live()) return Reputation::LIVE_WIPE;
    int newest = 0;
    for (const auto& [key, e] : rankEvents_) {
        (void)key;
        newest = (std::max)(newest, e.version);
    }
    return newest;
}

void BlueprintLibrary::setRank(int faction, int ladder, int rank) {
    if (faction < 0 || faction >= REP_FACTION_COUNT || ladder < 0 || ladder >= REP_LADDER_COUNT) return;
    const std::string f = REP_FACTIONS[faction].guid, l = REP_LADDERS[ladder].guid;
    // The rank the logs already put them at, picked to say so: counted on
    // from where in it the logs have them, not from its bottom
    long long from = Reputation::rankMin(ladder, rank);
    for (const Standing& s : standings()) {
        if (s.faction == faction && s.ladder == ladder && s.rank == rank) from = s.reputation;
    }
    rankSettings_.erase(std::remove_if(rankSettings_.begin(), rankSettings_.end(),
                                       [&](const RankSetting& s) { return s.faction == f && s.ladder == l; }),
                        rankSettings_.end());
    if (rank >= 0) rankSettings_.push_back(RankSetting{f, l, from, logStampNow()});
    saveRankSettings();
    ranksChanged_ = true;
}

// The end of the reading started in load(): what the other game's logs had
// put in goes again. Their lines leave the evidence file, and a blueprint
// nothing else speaks for leaves the library; one a LIVE log received as
// well takes the date of that line. Ticked by hand, or assumed, is left
// alone.
void BlueprintLibrary::finishLogCheck() {
    checkingLogs_ = false;
    if (!foreignLines_.empty()) {
        bool held = false;
        for (const auto& line : foreignLines_) held = held || archived_.count(line) > 0;
        // the evidence file, without them - where it cannot be read or
        // written anew (another program holding it), the reading is not
        // over, and the next start reads the logs and gathers them again
        if (held && !fileWithout(AppPaths::file(archiveName().c_str()), foreignLines_)) {
            foreignLines_.clear();
            return;
        }
        for (const auto& line : foreignLines_) archived_.erase(line);
        // what the lines left speak for, and from when
        std::map<std::string, std::string> firstSeen;     // normalised name -> stamp
        for (const auto& line : archived_) {
            std::string name, stamp;
            if (!parseReceived(line, name, stamp, words_)) continue;
            const std::string key = normalise(name);
            const auto at = firstSeen.find(key);
            if (at == firstSeen.end() || stamp < at->second) firstSeen[key] = stamp;
        }
        for (const auto& line : foreignLines_) {
            std::string name, stamp;
            if (!parseReceived(line, name, stamp, words_)) continue;
            const std::string key = normalise(name);
            const auto seen = firstSeen.find(key);
            const auto row = byName_.find(key);
            if (row == byName_.end()) {
                if (seen == firstSeen.end() && unknown_.erase(name)) foreignDropped_++;
                continue;
            }
            const auto own = owned_.find(row->second);
            if (own == owned_.end() || own->second.source != "log") continue;
            if (seen == firstSeen.end()) {
                owned_.erase(own);
                foreignDropped_++;
            } else if (own->second.stamp == stamp) {
                own->second.stamp = seen->second;
            }
        }
        foreignLines_.clear();
    }
    ranksRead_ = true;
    sharesRead_ = true;
    dirty_ = true;
    ranksChanged_ = true;
    save();
}

bool BlueprintLibrary::poll() {
    bool changed = false;
    const bool fromHistory = !backlog_.empty();
    if (fromHistory) {
        // One backup per call: the largest is a few MB, and the window must
        // not freeze while a year of logs is read
        const Pending p = backlog_.front();
        backlog_.erase(backlog_.begin());
        historyScan_.reset();
        changed = readFile(p.file, 0, nullptr, historyScan_, true) > 0;
        if (!p.folderKey.empty()) {
            historyUntil_[p.folderKey] = (std::max)(historyUntil_[p.folderKey], FileTimes::markSeconds(p.file));
        }
        historyRead_++;
        dirty_ = true;
        if (backlog_.empty() && checkingLogs_) {
            finishLogCheck();
            changed = true;     // what it took away, or the dates it moved
        }
        if (backlog_.empty() || historyRead_ % 50 == 0) save();
        // ...and the live log all the same, not only after the whole backlog: the
        // trades' first read queues every backup once - a thousand and more for a
        // player of a year, one a tick - and the orders accepted and the deals made
        // meanwhile would show nothing.
    }
    if (!gameLog_.empty()) {
        std::error_code ec;
        const auto size = std::filesystem::file_size(gameLog_, ec);
        if (!ec) {
            if (size < offset_) {
                // The game started again: the old log went to logbackups
                offset_ = 0;
                liveScan_.reset();
                trades_.liveLogRestarted();
                queueHistory();
            }
            if (size > offset_) changed = readFile(gameLog_, offset_, &offset_, liveScan_, false) > 0 || changed;
        }
        // a backlog is looked for anew once it is done: while it runs, the
        // look would weigh every backup against every one queued
        if (backlog_.empty() && ++ticks_ % 15 == 0) queueHistory();
    }
    // a backup read saves every fiftieth time, not on every tick
    if (dirty_ && !fromHistory) save();
    return changed;
}

std::vector<std::string> BlueprintLibrary::stamps() const {
    std::vector<std::string> out(CRAFT_BLUEPRINT_COUNT);
    for (const auto& [index, e] : owned_) {
        if (index >= 0 && index < CRAFT_BLUEPRINT_COUNT) {
            const bool assumed = e.source.rfind("assumed: ", 0) == 0;
            out[index] = e.source == "start" ? std::string("(start)")
                         : e.stamp + (e.source == "hand"  ? " (by hand)"
                                      : e.source == KIOSK ? " (kiosk)"
                                      : assumed           ? " (assumed)"
                                                          : "");
        }
    }
    return out;
}

void BlueprintLibrary::setByHand(int blueprint, bool owned) {
    if (blueprint < 0 || blueprint >= CRAFT_BLUEPRINT_COUNT) return;
    const std::string key = normalise(CRAFT_BLUEPRINTS[blueprint].name);
    if (owned) {
        denied_.erase(key);
        owned_[blueprint] = Entry{now(), "hand", CRAFT_BLUEPRINTS[blueprint].name};
    } else {
        owned_.erase(blueprint);
        denied_.insert(key);
    }
    save();
}

bool BlueprintLibrary::seenAtKiosk(int blueprint) {
    if (blueprint < 0 || blueprint >= CRAFT_BLUEPRINT_COUNT) return false;
    if (byName_.empty()) buildIndex();
    const std::string key = normalise(CRAFT_BLUEPRINTS[blueprint].name);
    // the row the file's name comes back to: the first of a name two share
    const auto row = byName_.find(key);
    if (row != byName_.end()) blueprint = row->second;
    const auto own = owned_.find(blueprint);
    if (own != owned_.end()) {
        // the log's, a tick by hand or seen before: as it is; assumed: seen now
        if (own->second.source.rfind("assumed: ", 0) != 0) return false;
        own->second = Entry{now(), KIOSK, CRAFT_BLUEPRINTS[blueprint].name};
        save();
        return false;
    }
    // ...ticked off by hand, or never known: owned, and new
    denied_.erase(key);
    owned_[blueprint] = Entry{now(), KIOSK, CRAFT_BLUEPRINTS[blueprint].name};
    save();
    return true;
}

int BlueprintLibrary::byHandCount() const {
    int n = 0;
    for (const auto& [index, e] : owned_) {
        (void)index;
        if (e.source == "hand") n++;
    }
    return n;
}

int BlueprintLibrary::assumedCount() const {
    int n = 0;
    for (const auto& [index, e] : owned_) {
        (void)index;
        if (e.source.rfind("assumed: ", 0) == 0) n++;
    }
    return n;
}

std::string BlueprintLibrary::sourceOf(int blueprint) const {
    const auto it = owned_.find(blueprint);
    return it == owned_.end() ? std::string() : it->second.source;
}

}  // namespace SCMiner
