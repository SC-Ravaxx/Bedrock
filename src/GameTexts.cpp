// Bedrock's global.ini for the game: the marks and name prefixes put into the
// game's own text out of Data.p4k, or into an English language pack, written,
// removed and renewed after a patch.
#include "GameTexts.h"
#include "Lang.h"

#include "AppPaths.h"
#include "GameFiles.h"
#include "CraftingData.h"
#include "GameTextMarks.h"
#include "LocalTime.h"
#include "P4kReader.h"
#include "TextTools.h"
#include "WholeFile.h"
#include "resource.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string_view>
#include <unordered_map>

namespace SCMiner {
namespace {

constexpr const char* DOT = " \xC2\xB7 ";       // " · " in UTF-8
constexpr const char* ARCHIVE_NAME = "Data\\Localization\\english\\global.ini";

// What is still to get is blue - <EM4>, the highlight the game's own English
// text uses and the mobiGlas shows light blue - and what is owned is plain.
// In the game, of <EM0> to <EM9> the mobiGlas shows EM4 blue and EM3
// underlined, the rest as plain text; <b>, <i>, <u>, <span style=color>,
// <color=> and <font color> come out as raw text, tags and all; and its
// font has none of the symbols tried (a tick, a cross, dots, stars,
// arrows - all empty boxes). Blue against plain is the whole choice.
std::string stillToGet(const std::string& text) { return "<EM4>" + text + "</EM4>"; }

// "Foxwell_..._Desc,P" and "Foxwell_..._Desc" are one key to the game
std::string bare(std::string_view key) {
    std::string k = TextTools::lowerAscii(std::string(key));
    if (k.size() > 2 && k.compare(k.size() - 2, 2, ",p") == 0) k.resize(k.size() - 2);
    return k;
}

// One line of a global.ini, "key=value", and how it ends: CR-LF, LF, or
// nothing at the end of the file. A comment or an empty line has no key.
struct FileLine {
    std::string_view text;   // without its end
    std::string_view end;
    std::string_view key, value;
};

// Where the first line begins: the BOM belongs to the file, not to its key
size_t afterBom(std::string_view file) { return file.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0; }

// The line at `at`, which goes on to the next one; false at the file's end
bool nextLine(std::string_view file, size_t& at, FileLine& line) {
    if (at >= file.size()) return false;
    const size_t lf = file.find('\n', at);
    const size_t next = lf == std::string_view::npos ? file.size() : lf + 1;
    size_t last = lf == std::string_view::npos ? next : lf;
    if (last < next && last > at && file[last - 1] == '\r') last--;
    line.text = file.substr(at, last - at);
    line.end = file.substr(last, next - last);
    const size_t eq = line.text.find('=');
    const bool keyed = eq != std::string_view::npos && eq > 0;
    line.key = keyed ? line.text.substr(0, eq) : std::string_view();
    line.value = keyed ? line.text.substr(eq + 1) : std::string_view();
    at = next;
    return true;
}

// --- The names (see namePrefixes) ---

// Spaces round a value, the no-break one too: "Class:" and a U+00A0 before
// "Competition" is how the QuikCool's description has it
std::string trimmed(std::string s) {
    for (;;) {
        if (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.erase(0, 1);
        else if (s.compare(0, 2, "\xC2\xA0") == 0) s.erase(0, 2);
        else if (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
        else if (s.size() >= 2 && s.compare(s.size() - 2, 2, "\xC2\xA0") == 0) s.resize(s.size() - 2);
        else return s;
    }
}

// One line of the head the game writes over an item's description -
// "Item Type: Cooler\nManufacturer: ...\nSize: 1\nGrade: D\nClass: Military" -
// by its name: at the very start, or after a \n, up to the next one. Empty
// when it is not there.
std::string headLine(const std::string& value, const std::string& name) {
    const std::string find = name + ":";
    for (size_t at = value.find(find); at != std::string::npos; at = value.find(find, at + 1)) {
        if (at != 0 && (at < 2 || value.compare(at - 2, 2, "\\n") != 0)) continue;
        const size_t from = at + find.size();
        size_t to = value.find('\\', from);
        if (to == std::string::npos) to = value.size();
        return trimmed(value.substr(from, to - from));
    }
    return std::string();
}

// "1", "12", "1 (Ground Vehicle Only)": the number a size starts with, of one
// or two digits - or nothing
std::string sizeOf(const std::string& s) {
    size_t n = 0;
    while (n < s.size() && s[n] >= '0' && s[n] <= '9') n++;
    return n >= 1 && n <= 2 ? s.substr(0, n) : std::string();
}

// What goes before an item's name, by its description: "Mil/1/D " for a
// military component of size 1 and grade D, "[IR10] " for an infrared
// missile or torpedo of size 10, nothing for anything else
std::string prefixFor(const std::string& description) {
    const std::string size = sizeOf(headLine(description, "Size"));
    const std::string signal = TextTools::lowerAscii(headLine(description, "Tracking Signal"));
    if (!signal.empty()) {
        // "Infrared" - and "Infared", as the S12 Executor has it
        const char* s = signal.compare(0, 3, "inf") == 0   ? "IR"
                        : signal.compare(0, 3, "ele") == 0 ? "EM"
                        : signal.compare(0, 3, "cro") == 0 ? "CS"
                                                           : nullptr;
        return s && !size.empty() ? "[" + std::string(s) + size + "] " : std::string();
    }
    // the Burke QD's head says "Type:", every other one "Item Type:"
    std::string kind = headLine(description, "Item Type");
    if (kind.empty()) kind = headLine(description, "Type");
    kind = TextTools::lowerAscii(kind);
    static const char* const COMPONENTS[] = {"cooler",       "power plant",      "shield generator",
                                             "quantum drive", "life support",    "radar",
                                             "computer",     "jump module",      "quantum dampener",
                                             "quantum enforcement device"};
    bool component = false;
    for (const char* one : COMPONENTS) component = component || kind == one;
    if (!component) return std::string();
    const std::string grade = headLine(description, "Grade");
    const char g = grade.size() == 1 ? grade[0] : '\0';
    if (size.empty() || !((g >= 'A' && g <= 'Z') || (g >= 'a' && g <= 'z'))) return std::string();
    const std::string cls = TextTools::lowerAscii(headLine(description, "Class"));
    const char* c = cls == "civilian"      ? "Civ"
                    : cls == "military"    ? "Mil"
                    : cls == "industrial"  ? "Ind"
                    : cls == "stealth"     ? "Sth"
                    : cls == "competition" ? "Cmp"
                                           : nullptr;
    if (!c) return std::string();
    return std::string(c) + "/" + size + "/" + (char)(g >= 'a' ? g - 32 : g) + " ";
}

// A missile's or torpedo's name without the numeral it carries its size in -
// "Spark I Missile", "Spark I-G", "Calamity XII-CS Torpedo" - as the prefix
// says the size already: "[CS1] Spark Missile", "[CS1] Spark-G". Only its own
// size, and only as a word of its own: "EX-T10-IR" and "GVI-CS" stay as they
// are.
std::string withoutSizeNumeral(const std::string& value, const std::string& prefix) {
    size_t d = 0;
    while (d < prefix.size() && !(prefix[d] >= '0' && prefix[d] <= '9')) d++;
    int size = 0;
    while (d < prefix.size() && prefix[d] >= '0' && prefix[d] <= '9') size = size * 10 + (prefix[d++] - '0');
    static const struct {
        int value;
        const char* letters;
    } ROMAN[] = {{90, "XC"}, {50, "L"}, {40, "XL"}, {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"}};
    std::string numeral;
    for (const auto& r : ROMAN) {
        for (; size >= r.value; size -= r.value) numeral += r.letters;
    }
    if (numeral.empty()) return value;
    for (size_t at = value.find(numeral); at != std::string::npos; at = value.find(numeral, at + 1)) {
        const size_t after = at + numeral.size();
        if (at == 0 || value[at - 1] != ' ') continue;
        if (after < value.size() && value[after] != ' ' && value[after] != '-') continue;
        return value.substr(0, at - 1) + value.substr(after);
    }
    return value;
}

// "item_NameCOOL_..." and "item_Name_COOL_..." are about one item: the key
// after its word, in lower case and without the underscore some put after
// it. Empty when the key does not begin with the word.
std::string stemAfter(const std::string& lowerKey, const std::string& word) {
    if (lowerKey.compare(0, word.size(), word) != 0) return std::string();
    std::string s = lowerKey.substr(word.size());
    if (!s.empty() && s[0] == '_') s.erase(0, 1);
    return s;
}

bool endsWith(const std::string& s, const std::string& end) {
    return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

// --- The texts Bedrock writes (merge) ---

// A text of the game's that is Bedrock's to write
struct OwnLine {
    std::string line;         // the game's, with the mark behind the value or the prefix before it
    std::string_view value;   // the game's alone
    bool mark = false;        // a contract's text; an item's name where not
};

// Every text of the game's Bedrock writes, in the game's order, and where each
// stands in that list by its key (bare)
struct OwnLines {
    std::vector<OwnLine> lines;
    std::unordered_map<std::string, size_t> byKey;
};

OwnLines ownLines(const std::string& game, const GameTexts::OwnedFn& owned, bool marks, bool names) {
    // The marks by key, without the ',P' some keys carry, which a patch has
    // been known to add or drop
    static const auto markOf = [] {
        std::unordered_map<std::string, const char*> m;
        for (int i = 0; i < GAME_TEXT_MARK_COUNT; i++) m.emplace(bare(GAME_TEXT_MARKS[i].key), GAME_TEXT_MARKS[i].text);
        return m;
    }();
    const std::unordered_map<std::string, std::string> prefixes =
        names ? GameTexts::namePrefixes(game) : std::unordered_map<std::string, std::string>();
    OwnLines own;
    FileLine line;
    for (size_t at = afterBom(game); nextLine(game, at, line);) {
        if (line.key.empty()) continue;
        std::string key = bare(line.key);
        OwnLine one{std::string(line.text), line.value, false};
        const auto mark = markOf.find(key);
        const auto prefix = prefixes.find(TextTools::lowerAscii(std::string(line.key)));
        if (marks && mark != markOf.end()) {
            one.line += GameTexts::render(mark->second, std::string(line.value), owned);
            one.mark = true;
        } else if (prefix != prefixes.end() && line.value.compare(0, prefix->second.size(), prefix->second) != 0) {
            // the prefix goes in front of the game's value - once - and a
            // missile's size stands in it alone
            const std::string& front = prefix->second;
            const std::string name(line.value);
            one.line = std::string(line.key) + "=" + front;
            one.line += front[0] == '[' ? withoutSizeNumeral(name, front) : name;
        } else {
            continue;
        }
        if (own.byKey.emplace(std::move(key), own.lines.size()).second) own.lines.push_back(std::move(one));
    }
    return own;
}

// --- The files, as the game finds them ---

// Two names that Windows, and Wine, take for one: the same but for case.
// Compared in the system's own spelling of a path, so that a name with
// letters no code page has cannot throw.
bool sameName(const std::filesystem::path& a, const std::filesystem::path& b) {
    auto fold = [](std::filesystem::path::string_type s) {
        for (auto& c : s) {
            if (c >= 'A' && c <= 'Z') c = (std::filesystem::path::value_type)(c + 32);
        }
        return s;
    };
    return fold(a.native()) == fold(b.native());
}

const std::vector<std::string>& targetSteps() {
    static const std::vector<std::string> steps = {"data", "Localization", "english", "global.ini"};
    return steps;
}

// --- Someone else's file - a language pack - copied, and back (write, remove) ---

// Where a pack's copy is kept while Bedrock's file is in its place: in its own
// folder, under its own name and SAVED_PACK
std::filesystem::path savedPlace(const std::filesystem::path& file) {
    std::filesystem::path saved = file;
    saved += GameTexts::SAVED_PACK;
    return saved;
}

// The copies there are, in every spelling of the folders and the name
const std::vector<std::string>& savedSteps() {
    static const std::vector<std::string> steps = {"data", "Localization", "english",
                                                   std::string("global.ini") + GameTexts::SAVED_PACK};
    return steps;
}

// The pack copied beside itself, byte for byte, over the copy of an older one -
// under a name of its own first, whole or not at all. False, with why.
bool savePack(const std::filesystem::path& pack, std::string& why) {
    const std::filesystem::path saved = savedPlace(pack);
    std::filesystem::path fresh = saved;
    fresh += ".new";
    std::error_code ec, ignored;
    std::filesystem::copy_file(pack, fresh, std::filesystem::copy_options::overwrite_existing, ec);
    if (!ec) std::filesystem::rename(fresh, saved, ec);
    if (!ec) return true;
    why = ec.message();
    std::filesystem::remove(fresh, ignored);
    return false;
}

// One copy a pack, the newest: an older one in another spelling of the name
// (only under Linux can it stand beside the new one) goes
void dropOlderCopies(const std::filesystem::path& channel, const std::vector<std::filesystem::path>& copies) {
    for (const auto& copy : copies) {
        for (const auto& saved : GameTexts::spellings(channel, savedSteps())) {
            std::error_code same, ignored;
            const bool newest = std::filesystem::equivalent(saved, copy, same);
            if (saved.parent_path() != copy.parent_path() || newest || same) continue;
            std::filesystem::remove(saved, ignored);
        }
    }
}

// What stands in a channel's language folder, in every spelling of it there is
// (only under Linux can there be two)
struct Standing {
    std::vector<std::filesystem::path> ours;    // Bedrock's
    std::vector<std::filesystem::path> packs;   // anyone else's, the one the game reads first
    std::string pack;                           // the newest pack: the one in the game, else the copy kept
    bool verseKits = false;                     // VerseKit writes into a file in the game
    std::filesystem::path unread;               // one that cannot be read: whose it is, nobody knows
};

Standing standing(const std::filesystem::path& channel) {
    Standing there;
    const auto read = [&there](const std::filesystem::path& file) {
        std::string text;
        if (!WholeFile::read(file, text)) there.unread = file;
        return text;
    };
    const std::filesystem::path inGame = GameTexts::target(channel);
    for (const auto& one : GameTexts::spellings(channel, targetSteps())) {
        std::string present = read(one);
        there.verseKits = there.verseKits || GameTexts::isVerseKits(present);
        if (GameTexts::isOurs(present)) {
            there.ours.push_back(one);
        } else if (there.packs.empty() || one == inGame) {
            there.packs.insert(there.packs.begin(), one);
            there.pack = std::move(present);
        } else {
            there.packs.push_back(one);
        }
    }
    if (!there.packs.empty()) return there;
    const std::vector<std::filesystem::path> copies = GameTexts::spellings(channel, savedSteps());
    const auto newest = std::max_element(copies.begin(), copies.end(), [](const auto& a, const auto& b) {
        std::error_code ignored;
        return std::filesystem::last_write_time(a, ignored) < std::filesystem::last_write_time(b, ignored);
    });
    if (newest != copies.end()) there.pack = read(*newest);
    return there;
}

std::string unreadNote(const std::filesystem::path& file) {
    return englishNote(TR_NOOP("Cannot read {0}"), {GameFiles::textOf(file.filename())});
}

std::string now() {
    return LocalTime::text("%H:%M");
}

// The game's own text for this channel, out of its Data.p4k - or out of the
// copy kept in Bedrock's data folder, while the archive is the same one
bool baseText(const std::filesystem::path& channel, std::string& text, std::string& error) {
    const std::filesystem::path archive = GameTexts::placeFor(channel, {"Data.p4k"});
    std::error_code ec;
    const auto size = std::filesystem::file_size(archive, ec);
    if (ec) {
        error = englishNote(TR_NOOP("No Data.p4k in {0}"), {channel.string()});
        return false;
    }
    const auto time = std::filesystem::last_write_time(archive, ec);
    const std::string stamp = std::to_string(size) + " " + std::to_string((long long)time.time_since_epoch().count());
    // one copy per channel: LIVE and PTU are different builds
    const std::filesystem::path copy = GameTexts::keptText(channel);
    const std::filesystem::path copyStamp = std::filesystem::path(copy).replace_extension(".txt");
    std::string kept;
    if (WholeFile::read(copyStamp, kept) && kept == stamp && WholeFile::read(copy, text) && !text.empty()) return true;
    if (!P4kReader::read(archive, ARCHIVE_NAME, text, error)) return false;
    // kept for the next time; a copy that could not be written only costs
    // the next write another read of the archive
    if (WholeFile::write(copy, text)) WholeFile::write(copyStamp, stamp);
    return true;
}

// The game's own text for this channel; false, with the note that says why
bool gameText(const std::filesystem::path& channel, std::string& text, std::string& note) {
    std::string error;
    if (baseText(channel, text, error)) return true;
    note = englishNote(TR_NOOP("Game text unreadable: {0}"), {error});
    return false;
}

// Bedrock's texts put into `ground`, a pack or the game's own text; false, with
// the note that says why, where the game's text has none of them
bool putInto(const std::string& ground, const std::string& game, const std::vector<bool>& owned, bool marks,
             bool names, std::string& text, int& marked, std::string& note) {
    const GameTexts::OwnedFn isOwned = [&owned](int b) { return b >= 0 && b < (int)owned.size() && owned[b]; };
    int named = 0;
    marked = GameTexts::merge(ground, game, isOwned, text, marks, names, &named);
    if (marked > 0 || named > 0) return true;
    note = marks ? TR_NOOP("No known contracts in this game text")
                 : TR_NOOP("No component class and grade in this game text");
    return false;
}

}  // namespace

std::vector<std::filesystem::path> GameTexts::spellings(const std::filesystem::path& base,
                                                       const std::vector<std::string>& steps) {
    std::vector<std::filesystem::path> found = {base};
    for (size_t s = 0; s < steps.size() && !found.empty(); s++) {
        const std::filesystem::path step = steps[s];
        const bool last = s + 1 == steps.size();
        std::vector<std::filesystem::path> next;
        for (const auto& dir : found) {
            std::error_code ec;
            for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
                if (!sameName(it->path().filename(), step)) continue;
                std::error_code kind;
                if (last ? it->is_regular_file(kind) : it->is_directory(kind)) next.push_back(it->path());
            }
        }
        found = std::move(next);
    }
    return found;
}

std::filesystem::path GameTexts::keptText(const std::filesystem::path& channel) {
    return AppPaths::data() / ("game_text_" + channel.filename().string() + ".ini");
}

std::filesystem::path GameTexts::placeFor(const std::filesystem::path& base, const std::vector<std::string>& steps) {
    std::filesystem::path at = base;
    for (const auto& step : steps) at = GameFiles::child(at, step);
    return at;
}

std::filesystem::path GameTexts::target(const std::filesystem::path& channel) {
    return placeFor(channel, targetSteps());
}

std::string GameTexts::render(const char* text, const std::string& value, const OwnedFn& owned) {
    std::string out;
    const char* p = text;
    while (*p) {
        if (*p != '{') {
            out += *p++;
            continue;
        }
        const char* close = std::strchr(p, '}');
        if (!close) {            // not written by gen_game_texts.py; kept as it is
            out += p;
            break;
        }
        const std::string tok(p + 1, close);
        p = close + 1;
        if (tok == "S") {
            if (value.empty() || value.back() != ' ') out += ' ';
            continue;
        }
        if (tok.empty()) continue;
        const char kind = tok[0];
        if (kind == 'I') {
            const size_t bar = tok.find('|');
            if (bar == std::string::npos) continue;
            const std::string line = tok.substr(bar + 1);
            out += owned(std::atoi(tok.c_str() + 1)) ? line : stillToGet(line);
            continue;
        }
        // O, A, T: n:rows, and T its tag after a bar
        const size_t colon = tok.find(':');
        if (colon == std::string::npos) continue;
        const int n = std::atoi(tok.c_str() + 1);
        const size_t bar = tok.find('|', colon);
        const std::string list = tok.substr(colon + 1, bar == std::string::npos ? std::string::npos : bar - colon - 1);
        int have = 0;
        for (size_t at = 0; at < list.size();) {
            const size_t comma = list.find(',', at);
            const std::string one = list.substr(at, comma == std::string::npos ? std::string::npos : comma - at);
            if (!one.empty() && owned(std::atoi(one.c_str()))) have++;
            if (comma == std::string::npos) break;
            at = comma + 1;
        }
        // The count says what the colours mean: blue is what is missing
        if (kind == 'O') {
            if (n > 0 && have == n) out += DOT + std::string("All owned");
            else if (have == 0) out += DOT + stillToGet("None owned");
            else out += DOT + stillToGet(std::to_string(n - have) + " missing");
        } else if (kind == 'A') {
            if (n > 0 && have == n) out += DOT + std::string("All owned");
        } else if (kind == 'T') {
            const std::string tag = bar == std::string::npos ? std::string("[BP]") : tok.substr(bar + 1);
            out += (n > 0 && have == n) ? tag : stillToGet(tag);
        }
    }
    return out;
}

int GameTexts::merge(const std::string& pack, const std::string& game, const OwnedFn& owned, std::string& out,
                     bool marks, bool names, int* named) {
    const OwnLines own = ownLines(game, owned, marks, names);
    std::vector<bool> placed(own.lines.size());
    int marked = 0, renamed = 0;
    const size_t bom = afterBom(pack);
    out.clear();
    out.reserve(pack.size() + 512 * 1024);
    out.append(pack, 0, bom);
    const auto put = [&](size_t i, std::string_view end) {
        out += own.lines[i].line;
        out += end;
        placed[i] = true;
        (own.lines[i].mark ? marked : renamed)++;
    };
    std::string_view nl;   // the pack's own line end, its first line's
    FileLine line;
    for (size_t at = bom; nextLine(pack, at, line);) {
        if (nl.empty()) nl = line.end;
        const auto mine = line.key.empty() ? own.byKey.end() : own.byKey.find(bare(line.key));
        if (mine != own.byKey.end()) {
            // a name the pack changed is the pack's; blanks at its ends, which
            // a pack's tool may have cut off, are no change
            const OwnLine& text = own.lines[mine->second];
            const bool changed = trimmed(std::string(line.value)) != trimmed(std::string(text.value));
            if (text.mark || !changed) {
                put(mine->second, line.end);
                continue;
            }
            placed[mine->second] = true;
        }
        out += line.text;
        out += line.end;
    }
    if (nl.empty()) nl = "\n";
    const auto endLine = [&] {
        if (out.size() > bom && out.back() != '\n') out += nl;
    };
    endLine();
    for (size_t i = 0; i < own.lines.size(); i++) {
        if (!placed[i]) put(i, nl);
    }
    // The last line is Bedrock's: a key the game never asks for, that says
    // whose file this is - and so whose it is to rewrite or take away
    out += std::string(MARKER_KEY) + "=Written by Bedrock " + BEDROCK_VERSION +
           ". Untick the options in its Blueprints window to undo it.";
    if (named) *named = renamed;
    return marked;
}

// Of the values a pack has in common with the game's English, the share that
// is the game's word for word. Measured on 23 Dec 2026 against 5.0 LIVE
// 13468618: 96.1 to 100 % for six English packs, one of them seven months old,
// 4.0 to 33.1 % for eight translations (German, French, Italian, Portuguese,
// Spanish, Korean).
constexpr double ENGLISH_SHARE = 0.8;

bool GameTexts::isEnglish(const std::string& pack, const std::string& game) {
    std::unordered_map<std::string, std::string_view> values;
    FileLine line;
    for (size_t at = afterBom(game); nextLine(game, at, line);) {
        if (!line.key.empty()) values.emplace(bare(line.key), line.value);
    }
    size_t shared = 0, same = 0;
    for (size_t at = afterBom(pack); nextLine(pack, at, line);) {
        const auto found = line.key.empty() ? values.end() : values.find(bare(line.key));
        if (found == values.end()) continue;
        shared++;
        if (found->second == line.value) same++;
    }
    return shared > 0 && (double)same >= ENGLISH_SHARE * (double)shared;
}

bool GameTexts::isVerseKits(const std::string& text) {
    // under a contract, over an item's recipe, in the main menu ("Verse-Kit" in
    // older versions) - the sources of v5.13.1, 22 Dec 2026
    for (const char* name : {"VerseKit", "VERSEKIT", "Verse-Kit"}) {
        if (text.find(name) != std::string::npos) return true;
    }
    return false;
}

std::unordered_map<std::string, std::string> GameTexts::namePrefixes(const std::string& base) {
    // The descriptions first, by what follows "item_Desc" - the first of a
    // spelling that has a head to read - then the names that go with them:
    // the same, or the same but for "_SCItem" (item_NameCOOL_..._SCItem and
    // item_DescCOOL_..., either way round), or a missile's "_short" name,
    // "Spark I" beside "Spark I Missile". A component's short name keeps as
    // it is, as in StarStrings.
    std::unordered_map<std::string, std::string> byDescription;
    std::vector<std::string> nameKeys;
    FileLine line;
    for (size_t at = afterBom(base); nextLine(base, at, line);) {
        if (line.key.empty()) continue;
        std::string key = TextTools::lowerAscii(std::string(line.key));
        const std::string description = stemAfter(key, "item_desc");
        if (!description.empty()) {
            if (byDescription.find(description) == byDescription.end()) {
                std::string prefix = prefixFor(std::string(line.value));
                if (!prefix.empty()) byDescription.emplace(description, std::move(prefix));
            }
        } else if (!stemAfter(key, "item_name").empty()) {
            nameKeys.push_back(std::move(key));
        }
    }
    std::unordered_map<std::string, std::string> out;
    for (const std::string& key : nameKeys) {
        const std::string s = stemAfter(key, "item_name");
        const std::string other = endsWith(s, "_scitem") ? s.substr(0, s.size() - 7) : s + "_scitem";
        auto found = byDescription.find(s);
        if (found == byDescription.end()) found = byDescription.find(other);
        if (found == byDescription.end() && endsWith(s, "_short")) {
            const auto missile = byDescription.find(s.substr(0, s.size() - 6));
            if (missile != byDescription.end() && missile->second[0] == '[') found = missile;
        }
        if (found != byDescription.end()) out[key] = found->second;
    }
    return out;
}

bool GameTexts::isOurs(const std::string& text) {
    // Bedrock's last line - or, in a file made by hand before Bedrock wrote
    // them, the heading of its lists
    return text.find(std::string("\n") + MARKER_KEY + "=") != std::string::npos ||
           text.find("<EM4>BLUEPRINTS</EM4>") != std::string::npos;
}

bool GameTexts::wantEnglish(std::string& cfg, std::string& language, bool& changed) {
    changed = false;
    size_t at = 0;
    while (at < cfg.size()) {
        size_t end = cfg.find('\n', at);
        if (end == std::string::npos) end = cfg.size();
        std::string line = cfg.substr(at, end - at);
        size_t a = line.find_first_not_of(" \t");
        if (a != std::string::npos && TextTools::lowerAscii(line.substr(a, 10)) == "g_language") {
            // g_language, then '=' - not g_languageAudio
            size_t b = line.find_first_not_of(" \t", a + 10);
            if (b != std::string::npos && line[b] == '=') {
                std::string value = line.substr(b + 1);
                const size_t v0 = value.find_first_not_of(" \t\"");
                const size_t v1 = value.find_last_not_of(" \t\r\"");
                value = (v0 == std::string::npos) ? std::string() : value.substr(v0, v1 - v0 + 1);
                language = value;
                return TextTools::lowerAscii(value) == "english";
            }
        }
        at = end + 1;
    }
    // Not set: the game reads its own text from the archive, and this file
    // would never be looked at. English is what an unset game runs in anyway.
    const std::string nl = cfg.find("\r\n") != std::string::npos || cfg.empty() ? "\r\n" : "\n";
    if (!cfg.empty() && cfg.back() != '\n') cfg += nl;
    cfg += "g_language = english" + nl;
    language = "english";
    changed = true;
    return true;
}

bool GameTexts::build(const std::filesystem::path& channel, const std::vector<bool>& owned,
                      std::string& text, int& marked, std::string& note, bool marks, bool names) {
    std::string game;
    return gameText(channel, game, note) && putInto(game, game, owned, marks, names, text, marked, note);
}

GameTexts::Outcome GameTexts::write(const std::filesystem::path& channel, const std::vector<bool>& owned, bool marks,
                                    bool names) {
    Outcome o;
    const std::filesystem::path cfgPath = placeFor(channel, {"user.cfg"});
    std::string cfg, language;
    WholeFile::read(cfgPath, cfg);
    bool cfgChanged = false;
    if (!wantEnglish(cfg, language, cfgChanged)) {
        o.note = englishNote(TR_NOOP("Game language is {0} - Marks are English only"), {language});
        return o;
    }
    const Standing there = standing(channel);
    if (there.verseKits) {
        o.note = TR_NOOP("Not written - Another app edits the file");
        return o;
    }
    // Whatever cannot be done from here on, a pack in the game stays there as
    // it was, without a copy beside it
    std::vector<std::filesystem::path> copies;
    std::error_code ec, ignored;
    const auto failed = [&](const std::string& why) {
        for (const auto& copy : copies) std::filesystem::remove(copy, ignored);
        o.note = there.packs.empty() ? why : englishNote(TR_NOOP("Pack unchanged - {0}"), {why});
        return o;
    };
    if (!there.unread.empty()) return failed(unreadNote(there.unread));
    std::string game, text, why;
    int marked = 0;
    if (!gameText(channel, game, why)) return failed(why);
    // (not a copy with VerseKit's lines, from before that was left alone: with
    // them in it Bedrock's own file would be left alone from then on)
    const bool intoPack = isEnglish(there.pack, game) && !isVerseKits(there.pack);
    if (!putInto(intoPack ? there.pack : game, game, owned, marks, names, text, marked, why)) return failed(why);
    for (const auto& pack : there.packs) {
        if (!savePack(pack, why)) return failed(why);
        copies.push_back(savedPlace(pack));
    }
    // Written beside and then put in place: a game starting this very moment
    // reads the old file or the new one, never half of one
    const std::filesystem::path file = target(channel);
    std::filesystem::create_directories(file.parent_path(), ec);
    std::filesystem::path fresh = file;
    fresh += ".bedrock";
    if (!WholeFile::write(fresh, text)) {
        std::filesystem::remove(fresh, ignored);
        return failed(englishNote(TR_NOOP("Cannot write to {0}"), {file.parent_path().string()}));
    }
    std::filesystem::rename(fresh, file, ec);
    // ...or written over in place, but not with a pack at stake: half a file,
    // without Bedrock's last line, would be taken for the pack
    if (ec && there.pack.empty()) {
        std::filesystem::copy_file(fresh, file, std::filesystem::copy_options::overwrite_existing, ec);
    }
    std::filesystem::remove(fresh, ignored);
    if (ec) return failed(englishNote(TR_NOOP("Cannot place the file: {0}"), {ec.message()}));
    // One global.ini, the one the game opens: Bedrock's or a pack's in another
    // spelling goes - the pack's copy is made
    for (const auto& one : spellings(channel, targetSteps())) {
        const bool placed = std::filesystem::equivalent(one, file, ec);
        if (!placed && !ec) std::filesystem::remove(one, ignored);
    }
    dropOlderCopies(channel, copies);
    o.written = true;
    if (cfgChanged && !WholeFile::write(cfgPath, cfg)) {
        o.note = TR_NOOP("Written, but g_language = english could not be set in user.cfg");
    } else if (intoPack) {
        o.note = TR_NOOP("Active in language pack from next start");
    } else if (!there.packs.empty()) {
        o.note = TR_NOOP("Language pack saved - Back when unticked");
    } else {
        o.note = englishNote(TR_NOOP("Active in game from next start (written {0})"), {now()});
    }
    return o;
}

GameTexts::Outcome GameTexts::remove(const std::filesystem::path& channel) {
    Outcome o;
    const Standing there = standing(channel);
    if (!there.unread.empty()) {
        o.note = unreadNote(there.unread);
        return o;
    }
    const std::vector<std::filesystem::path> copies = spellings(channel, savedSteps());
    std::error_code ec;
    // The pack first, back under its own name and so over Bedrock's file -
    // where no other pack stands by now: that one stays, and the copy with it
    const bool back = there.packs.empty() && !copies.empty();
    if (back) {
        for (const auto& copy : copies) {
            std::filesystem::path name = copy;
            name.replace_extension();   // global.ini, in the spelling it had
            std::filesystem::rename(copy, name, ec);
            if (ec) {
                o.note = englishNote(TR_NOOP("Cannot put the language pack back: {0}"), {ec.message()});
                return o;
            }
        }
    }
    // ...then Bedrock's, read again: where the pack came back it is the pack
    std::error_code failed;
    for (const auto& one : there.ours) {
        std::string present;
        if (!WholeFile::read(one, present) || !isOurs(present)) continue;
        std::filesystem::remove(one, ec);
        if (ec) failed = ec;
    }
    if (failed) o.note = englishNote(TR_NOOP("Cannot remove the file: {0}"), {failed.message()});
    else if (back) o.note = TR_NOOP("Language pack put back - Active from next start");
    else if (!copies.empty()) o.note = TR_NOOP("Another pack is installed - Saved copy kept too");
    else if (!there.packs.empty()) o.note = TR_NOOP("Another language file is installed - Left untouched");
    else if (there.ours.empty()) o.note = TR_NOOP("Game shows its own texts");
    else o.note = TR_NOOP("Removed - Game shows its own texts from next start");
    return o;
}

long long GameTexts::outdatedSince(const std::filesystem::path& channel, std::chrono::seconds settled) {
    std::error_code ec;
    const auto archive = std::filesystem::last_write_time(placeFor(channel, {"Data.p4k"}), ec);
    if (ec) return 0;
    // still being written to: the launcher's patch is not over, and what
    // stands in the archive now is neither build
    if (std::filesystem::file_time_type::clock::now() - archive < settled) return 0;
    for (const auto& one : spellings(channel, targetSteps())) {
        std::error_code e;
        const auto written = std::filesystem::last_write_time(one, e);
        if (e || written >= archive) continue;
        // read only now: ten megabytes, and nearly always the newer one
        std::string present;
        if (WholeFile::read(one, present) && isOurs(present)) return (long long)archive.time_since_epoch().count();
    }
    return 0;
}

std::vector<std::filesystem::path> GameTexts::channelsBeside(const std::filesystem::path& channel) {
    std::vector<std::filesystem::path> out = {channel};
    std::error_code ec;
    for (std::filesystem::directory_iterator it(channel.parent_path(), ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e;
        if (!it->is_directory(e)) continue;
        bool listed = false;
        for (const auto& one : out) {
            std::error_code same;
            if (std::filesystem::equivalent(it->path(), one, same)) listed = true;
        }
        if (listed) continue;
        if (std::filesystem::exists(placeFor(it->path(), {"Data.p4k"}), e)) out.push_back(it->path());
    }
    return out;
}

}  // namespace SCMiner
