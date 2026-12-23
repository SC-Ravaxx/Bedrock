// Bedrock's global.ini for the game: the marks and name prefixes put into the
// game's own text out of Data.p4k, or into a language pack, written, removed
// and renewed after a patch.
#include "GameTexts.h"
#include "Lang.h"

#include "AppPaths.h"
#include "GameFiles.h"
#include "LanguageFile.h"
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
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <string_view>
#include <unordered_map>

namespace SCMiner {
namespace {

using LanguageFile::afterBom;
using LanguageFile::bareKey;
using LanguageFile::nextLine;
using LanguageFile::trimmed;
using FileLine = LanguageFile::Line;

constexpr const char* DOT = " \xC2\xB7 ";       // " · " in UTF-8

// What is still to get is blue - <EM4>, the highlight the game's own English
// text uses and the mobiGlas shows light blue - and what is owned is plain.
// In the game, of <EM0> to <EM9> the mobiGlas shows EM4 blue and EM3
// underlined, the rest as plain text; <b>, <i>, <u>, <span style=color>,
// <color=> and <font color> come out as raw text, tags and all; and its
// font has none of the symbols tried (a tick, a cross, dots, stars,
// arrows - all empty boxes). Blue against plain is the whole choice.
std::string stillToGet(const std::string& text) { return "<EM4>" + text + "</EM4>"; }

// --- The names (see namePrefixes) ---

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

// --- The texts Bedrock writes (merge) ---

// A text of the game's that is Bedrock's to write: a contract's, with the mark
// that goes behind it, or an item's name, with the prefix that goes before it
struct OwnText {
    std::string_view key, value;   // the game's line
    const char* mark = nullptr;    // null for a name
    std::string prefix;
};

// All of them, in the game's order, and where each stands in that list by its
// key (bareKey)
struct OwnTexts {
    std::vector<OwnText> texts;
    std::unordered_map<std::string, size_t> byKey;
};

OwnTexts ownTexts(const std::string& game, bool marks, bool names) {
    // The marks by key, without the ',P' some keys carry, which a patch has
    // been known to add or drop
    static const auto markOf = [] {
        std::unordered_map<std::string, const char*> m;
        for (int i = 0; i < GAME_TEXT_MARK_COUNT; i++) m.emplace(bareKey(GAME_TEXT_MARKS[i].key), GAME_TEXT_MARKS[i].text);
        return m;
    }();
    const std::unordered_map<std::string, std::string> prefixes =
        names ? GameTexts::namePrefixes(game) : std::unordered_map<std::string, std::string>();
    OwnTexts own;
    FileLine line;
    for (size_t at = afterBom(game); nextLine(game, at, line);) {
        if (line.key.empty()) continue;
        std::string key = bareKey(line.key);
        OwnText one{line.key, line.value, nullptr, std::string()};
        const auto mark = markOf.find(key);
        const auto prefix = prefixes.find(TextTools::lowerAscii(std::string(line.key)));
        if (marks && mark != markOf.end()) {
            one.mark = mark->second;
        } else if (prefix != prefixes.end() && line.value.compare(0, prefix->second.size(), prefix->second) != 0) {
            one.prefix = prefix->second;
        } else {
            continue;
        }
        if (own.byKey.emplace(std::move(key), own.texts.size()).second) own.texts.push_back(std::move(one));
    }
    return own;
}

// The line of one of them, in the words of `value` - the game's, or a
// translation's: the mark behind them, or the prefix before them, and a
// missile's size in that alone
std::string ownLine(const OwnText& own, std::string_view key, const std::string& value,
                    const GameTexts::OwnedFn& owned) {
    const std::string front = std::string(key) + "=" + own.prefix;
    if (own.mark) return front + value + GameTexts::render(own.mark, value, owned);
    return front + (own.prefix[0] == '[' ? withoutSizeNumeral(value, own.prefix) : value);
}

// --- What a pack keeps of its own where Bedrock writes (merge) ---

// A translation's text without the [BP] it carries itself, as Bedrock's goes
// behind it: the Korean pack has one on 41 of the titles Bedrock marks
std::string withoutPacksTag(std::string text) {
    for (const std::string tag : {" <EM4>[BP]</EM4>", "<EM4>[BP]</EM4>", " [BP]", "[BP]"}) {
        for (size_t at; (at = text.find(tag)) != std::string::npos;) text.erase(at, tag.size());
    }
    return text;
}

// A name's words: its runs of ASCII letters and digits
std::vector<std::string> wordsOf(std::string_view name) {
    std::vector<std::string> words(1);
    for (const char c : name) {
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) words.back() += c;
        else if (!words.back().empty()) words.emplace_back();
    }
    if (words.back().empty()) words.pop_back();
    return words;
}

// A translation's name that says its item's size or grade itself: a word with
// a figure in it that the game's own name lacks - "AbsoluteZero S2 Competition
// B", "[CMP-S2-B] ... (AbsoluteZero)" - or the grade alone at the end. Measured
// on 23 Dec 2026: 216 names of the Italian pack and 463 of the Korean one, none
// of the six other translations'.
bool saysItsGrade(std::string_view name, std::string_view games) {
    const std::vector<std::string> words = wordsOf(name), known = wordsOf(games);
    for (const std::string& word : words) {
        if (std::find(known.begin(), known.end(), word) != known.end()) continue;
        if (word.find_first_of("0123456789") != std::string::npos) return true;
        if (&word == &words.back() && word.size() == 1 && word[0] >= 'A' && word[0] <= 'D') return true;
    }
    return false;
}

// An item's name that stays as the pack has it: in an English one a name it
// changed (blanks at the ends, which a pack's tool may have cut off, are no
// change), in a translation one that says the size or grade itself
bool keepsItsName(std::string_view name, std::string_view games, bool english) {
    if (!english) return saysItsGrade(name, games);
    return trimmed(std::string(name)) != trimmed(std::string(games));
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

// The language a game runs in that its user.cfg does not set to another
constexpr const char* ENGLISH = "english";
// In a step of spellings(): any name
constexpr const char* ANY_NAME = "*";

// Where the game reads the texts of a language
std::vector<std::string> targetSteps(const std::string& language) {
    return {"data", "Localization", language, "global.ini"};
}

// ...the file it opens there, in the spelling there is
std::filesystem::path targetOf(const std::filesystem::path& channel, const std::string& language) {
    return GameTexts::placeFor(channel, targetSteps(language));
}

// The language this channel's game is set to
std::string languageOf(const std::filesystem::path& channel) {
    std::string cfg;
    WholeFile::read(GameTexts::placeFor(channel, {"user.cfg"}), cfg);
    bool added = false;
    return GameTexts::gameLanguage(cfg, added);
}

// --- Someone else's file - a language pack - copied, and back (write, remove) ---

// Where a pack's copy is kept while Bedrock's file is in its place: in its own
// folder, under its own name and SAVED_PACK
std::filesystem::path savedPlace(const std::filesystem::path& file) {
    std::filesystem::path saved = file;
    saved += GameTexts::SAVED_PACK;
    return saved;
}

std::vector<std::string> savedSteps(const std::string& language) {
    std::vector<std::string> steps = targetSteps(language);
    steps.back() += GameTexts::SAVED_PACK;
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
void dropOlderCopies(const std::filesystem::path& channel, const std::string& language,
                     const std::vector<std::filesystem::path>& copies) {
    for (const auto& copy : copies) {
        for (const auto& saved : GameTexts::spellings(channel, savedSteps(language))) {
            std::error_code same, ignored;
            const bool newest = std::filesystem::equivalent(saved, copy, same);
            if (saved.parent_path() != copy.parent_path() || newest || same) continue;
            std::filesystem::remove(saved, ignored);
        }
    }
}

// What stands in the folder of a language, in every spelling of it there is
// (only under Linux can there be two)
struct Standing {
    std::vector<std::filesystem::path> ours;    // Bedrock's
    std::vector<std::filesystem::path> packs;   // anyone else's, the one the game reads first
    std::string pack;                           // the newest pack: the one in the game, else the copy kept
    bool verseKits = false;                     // VerseKit writes into a file in the game
    std::filesystem::path unread;               // one that cannot be read: whose it is, nobody knows
};

Standing standing(const std::filesystem::path& channel, const std::string& language) {
    Standing there;
    const auto read = [&there](const std::filesystem::path& file) {
        std::string text;
        if (!WholeFile::read(file, text)) there.unread = file;
        return text;
    };
    const std::filesystem::path inGame = targetOf(channel, language);
    for (const auto& one : GameTexts::spellings(channel, targetSteps(language))) {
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
    const std::vector<std::filesystem::path> copies = GameTexts::spellings(channel, savedSteps(language));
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

// The game's own text for this channel in a language, out of its Data.p4k - or
// out of the copy kept in Bedrock's data folder, while the archive is the same
bool baseText(const std::filesystem::path& channel, const std::string& language, std::string& text,
              std::string& error) {
    // (one at a time: a write and a look at the log's words may both ask)
    static std::mutex asking;
    const std::lock_guard<std::mutex> alone(asking);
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
    const std::filesystem::path copy = GameTexts::keptText(channel, language);
    const std::filesystem::path copyStamp = std::filesystem::path(copy).replace_extension(".txt");
    std::string kept;
    if (WholeFile::read(copyStamp, kept) && kept == stamp && WholeFile::read(copy, text) && !text.empty()) return true;
    if (!P4kReader::read(archive, "Data\\Localization\\" + language + "\\global.ini", text, error)) return false;
    // kept for the next time; a copy that could not be written only costs
    // the next write another read of the archive
    if (WholeFile::write(copy, text)) WholeFile::write(copyStamp, stamp);
    return true;
}

// The game's own text for this channel in a language; false, with the note that
// says why. The archive of 5.0 has English alone: a game set to another
// language shows the texts of a pack.
bool gameText(const std::filesystem::path& channel, const std::string& language, std::string& text,
              std::string& note) {
    std::string error;
    if (baseText(channel, language, text, error)) return true;
    note = language == ENGLISH ? englishNote(TR_NOOP("Game text unreadable: {0}"), {error})
                               : englishNote(TR_NOOP("Not written - No texts in {0}"), {language});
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

// Bedrock's file out of a language's folder, and the pack back in its place
GameTexts::Outcome removeFrom(const std::filesystem::path& channel, const std::string& language) {
    GameTexts::Outcome o;
    const Standing there = standing(channel, language);
    if (!there.unread.empty()) {
        o.note = unreadNote(there.unread);
        return o;
    }
    const std::vector<std::filesystem::path> copies = GameTexts::spellings(channel, savedSteps(language));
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
        if (!WholeFile::read(one, present) || !GameTexts::isOurs(present)) continue;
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

// ...out of the folder of every language but the one the game reads, where the
// player has set the game to another since
void leaveOtherLanguages(const std::filesystem::path& channel, const std::string& language) {
    std::set<std::string> others;
    for (const auto& steps : {targetSteps(ANY_NAME), savedSteps(ANY_NAME)}) {
        for (const auto& file : GameTexts::spellings(channel, steps)) {
            const std::string name = GameFiles::textOf(file.parent_path().filename());
            if (!TextTools::sameAscii(name, language)) others.insert(TextTools::lowerAscii(name));
        }
    }
    for (const std::string& other : others) removeFrom(channel, other);
}

// When a channel's Data.p4k was last written to, once it has stood still for
// `settled`. Nothing before: the launcher's patch is not over, and what stands
// in the archive then is neither build.
std::optional<std::filesystem::file_time_type> patchedAt(const std::filesystem::path& channel,
                                                         std::chrono::seconds settled) {
    std::error_code ec;
    const auto archive = std::filesystem::last_write_time(GameTexts::placeFor(channel, {"Data.p4k"}), ec);
    if (ec || std::filesystem::file_time_type::clock::now() - archive < settled) return std::nullopt;
    return archive;
}

}  // namespace

std::vector<std::filesystem::path> GameTexts::spellings(const std::filesystem::path& base,
                                                       const std::vector<std::string>& steps) {
    std::vector<std::filesystem::path> found = {base};
    for (size_t s = 0; s < steps.size() && !found.empty(); s++) {
        const std::filesystem::path step = GameFiles::pathOf(steps[s]);
        const bool any = steps[s] == ANY_NAME, last = s + 1 == steps.size();
        std::vector<std::filesystem::path> next;
        for (const auto& dir : found) {
            std::error_code ec;
            for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
                if (!any && !sameName(it->path().filename(), step)) continue;
                std::error_code kind;
                if (last ? it->is_regular_file(kind) : it->is_directory(kind)) next.push_back(it->path());
            }
        }
        found = std::move(next);
    }
    return found;
}

std::filesystem::path GameTexts::keptText(const std::filesystem::path& channel, const std::string& language) {
    const std::string which = language == ENGLISH ? std::string() : "_" + language;
    return AppPaths::data() / ("game_text_" + channel.filename().string() + which + ".ini");
}

std::filesystem::path GameTexts::placeFor(const std::filesystem::path& base, const std::vector<std::string>& steps) {
    std::filesystem::path at = base;
    for (const auto& step : steps) at = GameFiles::child(at, step);
    return at;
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
    const OwnTexts own = ownTexts(game, marks, names);
    const bool english = isEnglish(pack, game);
    std::vector<bool> placed(own.texts.size());
    int marked = 0, renamed = 0;
    const size_t bom = afterBom(pack);
    out.clear();
    out.reserve(pack.size() + 512 * 1024);
    out.append(pack, 0, bom);
    const auto put = [&](size_t i, std::string_view key, const std::string& value, std::string_view end) {
        out += ownLine(own.texts[i], key, value, owned);
        out += end;
        (own.texts[i].mark ? marked : renamed)++;
    };
    std::string_view nl;   // the pack's own line end, its first line's
    FileLine line;
    for (size_t at = bom; nextLine(pack, at, line);) {
        if (nl.empty()) nl = line.end;
        const auto mine = line.key.empty() ? own.byKey.end() : own.byKey.find(bareKey(line.key));
        const OwnText* text = mine == own.byKey.end() ? nullptr : &own.texts[mine->second];
        if (text) placed[mine->second] = true;
        if (!text || (!text->mark && keepsItsName(line.value, text->value, english))) {
            out += line.text;
            out += line.end;
        } else if (english) {
            // the game's words, without the marks an English pack puts on them
            put(mine->second, text->key, std::string(text->value), line.end);
        } else {
            put(mine->second, line.key, withoutPacksTag(std::string(line.value)), line.end);
        }
    }
    if (nl.empty()) nl = "\n";
    const auto endLine = [&] {
        if (out.size() > bom && out.back() != '\n') out += nl;
    };
    endLine();
    for (size_t i = 0; i < own.texts.size(); i++) {
        if (!placed[i]) put(i, own.texts[i].key, std::string(own.texts[i].value), nl);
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
    if (pack == game) return true;
    std::unordered_map<std::string, std::string_view> values;
    FileLine line;
    for (size_t at = afterBom(game); nextLine(game, at, line);) {
        if (!line.key.empty()) values.emplace(bareKey(line.key), line.value);
    }
    size_t shared = 0, same = 0;
    for (size_t at = afterBom(pack); nextLine(pack, at, line);) {
        const auto found = line.key.empty() ? values.end() : values.find(bareKey(line.key));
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
        const std::string other = TextTools::endsWith(s, "_scitem") ? s.substr(0, s.size() - 7) : s + "_scitem";
        auto found = byDescription.find(s);
        if (found == byDescription.end()) found = byDescription.find(other);
        if (found == byDescription.end() && TextTools::endsWith(s, "_short")) {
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

std::string GameTexts::gameLanguage(std::string& cfg, bool& added) {
    added = false;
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
                // (the game's folders are named in ASCII: a file saved in
                // another code page cannot name one)
                if (std::any_of(value.begin(), value.end(), [](char c) { return (unsigned char)c > 0x7E; })) value.clear();
                return TextTools::sameAscii(value, ENGLISH) ? ENGLISH : value;
            }
        }
        at = end + 1;
    }
    // Not set: the game reads its own text from the archive, and this file
    // would never be looked at. English is what an unset game runs in anyway.
    const std::string nl = cfg.find("\r\n") != std::string::npos || cfg.empty() ? "\r\n" : "\n";
    if (!cfg.empty() && cfg.back() != '\n') cfg += nl;
    cfg += "g_language = english" + nl;
    added = true;
    return ENGLISH;
}

bool GameTexts::englishText(const std::filesystem::path& channel, std::string& text) {
    std::string error;
    return baseText(channel, ENGLISH, text, error);
}

bool GameTexts::build(const std::filesystem::path& channel, const std::vector<bool>& owned,
                      std::string& text, int& marked, std::string& note, bool marks, bool names) {
    std::string game;
    return gameText(channel, ENGLISH, game, note) && putInto(game, game, owned, marks, names, text, marked, note);
}

GameTexts::Outcome GameTexts::write(const std::filesystem::path& channel, const std::vector<bool>& owned, bool marks,
                                    bool names) {
    Outcome o;
    const std::filesystem::path cfgPath = placeFor(channel, {"user.cfg"});
    std::string cfg;
    WholeFile::read(cfgPath, cfg);
    bool cfgChanged = false;
    const std::string language = gameLanguage(cfg, cfgChanged);
    leaveOtherLanguages(channel, language);
    const Standing there = standing(channel, language);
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
    std::string game, ground, text, why;
    int marked = 0;
    if (!gameText(channel, ENGLISH, game, why)) return failed(why);
    // (not a copy with VerseKit's lines, from before that was left alone: with
    // them in it Bedrock's own file would be left alone from then on)
    const bool intoPack = !there.pack.empty() && !isVerseKits(there.pack);
    if (intoPack) ground = there.pack;
    else if (!gameText(channel, language, ground, why)) return failed(why);
    if (!putInto(ground, game, owned, marks, names, text, marked, why)) return failed(why);
    for (const auto& pack : there.packs) {
        if (!savePack(pack, why)) return failed(why);
        copies.push_back(savedPlace(pack));
    }
    // Written beside and then put in place: a game starting this very moment
    // reads the old file or the new one, never half of one
    const std::filesystem::path file = targetOf(channel, language);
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
    for (const auto& one : spellings(channel, targetSteps(language))) {
        const bool placed = std::filesystem::equivalent(one, file, ec);
        if (!placed && !ec) std::filesystem::remove(one, ignored);
    }
    dropOlderCopies(channel, language, copies);
    o.written = true;
    if (cfgChanged && !WholeFile::write(cfgPath, cfg)) {
        o.note = TR_NOOP("Written, but g_language = english could not be set in user.cfg");
    } else if (intoPack) {
        o.note = TR_NOOP("Active in language pack from next start");
    } else {
        o.note = englishNote(TR_NOOP("Active in game from next start (written {0})"), {now()});
    }
    return o;
}

GameTexts::Outcome GameTexts::remove(const std::filesystem::path& channel) {
    const std::string language = languageOf(channel);
    leaveOtherLanguages(channel, language);
    return removeFrom(channel, language);
}

long long GameTexts::outdatedSince(const std::filesystem::path& channel, std::chrono::seconds settled) {
    const std::optional<std::filesystem::file_time_type> archive = patchedAt(channel, settled);
    if (!archive) return 0;
    for (const auto& one : spellings(channel, targetSteps(languageOf(channel)))) {
        std::error_code e;
        const auto written = std::filesystem::last_write_time(one, e);
        if (e || written >= *archive) continue;
        // read only now: ten megabytes, and nearly always the newer one
        std::string present;
        if (WholeFile::read(one, present) && isOurs(present)) return (long long)archive->time_since_epoch().count();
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

bool GameTexts::oneLibrary(const std::filesystem::path& a, const std::filesystem::path& b) {
    const auto library = [](const std::filesystem::path& folder) {
        return AppPaths::fileChannel(GameFiles::textOf(folder.filename()));
    };
    return library(a) == library(b);
}

std::vector<std::filesystem::path> GameTexts::foldersOf(const std::filesystem::path& channel,
                                                        std::chrono::seconds settled) {
    std::vector<std::filesystem::path> out = channelsBeside(channel);
    std::erase_if(out, [&](const std::filesystem::path& one) {
        return one != channel && !(oneLibrary(one, channel) && patchedAt(one, settled));
    });
    return out;
}

std::vector<GameTexts::Outcome> GameTexts::writeEach(const std::vector<std::filesystem::path>& folders,
                                                     const std::vector<bool>& owned, bool marks, bool names) {
    std::vector<Outcome> out;
    for (const auto& folder : folders) out.push_back(write(folder, owned, marks, names));
    return out;
}

}  // namespace SCMiner
