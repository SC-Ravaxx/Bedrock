#pragma once
#include <chrono>
#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace SCMiner {

// Bedrock's marks in the game's own contract texts, when the player asks for
// them (the box in the Blueprints window): a mission that pays out blueprints
// gets [BP] in its title and the list of them in its description - what is
// still missing in blue, what is owned plain; the title's [BP] is blue while
// anything is missing. Blue is all the colour there is: the mobiGlas shows
// the game's <EM4> blue and <EM3> underlined, and prints <font color> and
// every other tag tried as raw text. The game reads its texts once, at
// start, so this is the next start's picture, rewritten whenever the
// library changes.
//
// And, with the box beside it, the names: a ship component's class, size and
// grade before its name - "Tundra" is "Mil/1/D Tundra" - and a missile's or
// torpedo's tracking signal and size - "[IR10] EX-T10-IR Torpedo" - the way
// MrKraken's StarStrings writes them. They are read off the game's own
// descriptions ("Item Type: Cooler\nManufacturer: ...\nSize: 1\nGrade: D\n
// Class: Military"), so they follow every patch with nothing to update here.
// The name itself is the game's, whatever StarStrings' list still has - but
// for the numeral a missile's name gives its size in, which the prefix says
// already: "Spark I Missile" is "[CS1] Spark Missile".
//
// How: the game reads data\Localization\english\global.ini beside Data.p4k in
// place of its own when user.cfg says g_language = english. Where no language
// pack stands there the file written is the game's own text, byte for byte,
// taken out of Data.p4k (and kept in Bedrock's data folder until the game's
// files change), with the marks of GameTextMarks.h added at the end of their
// values, the names' prefixes at the start of theirs, and one line of
// Bedrock's own at the very end. Nothing else is changed.
//
// A language pack - anyone else's global.ini, such as StarStrings or a
// translation - keeps its place in the game, and Bedrock's texts are put into
// it, one owner a text (merge). In an English pack a contract Bedrock marks is
// the game's own wording with the mark, and an item's name the pack's where the
// pack changed it, else the game's behind Bedrock's prefix. In a translation
// both keep the pack's words: the mark goes behind them, and the prefix before
// a name, but for one that says its size or grade itself. All the rest is the
// pack's, byte for byte.
//
// Which file: the one the game reads, in the folder of the language user.cfg
// sets (g_language), english where it sets none. Where that folder has no pack,
// the game's own text in that language is written, if Data.p4k has one. Bedrock's
// file in the folder of a language the player has left goes, its pack back.
// Where HOTFIX is a folder of its own beside LIVE's, each has its file,
// whichever is played: one server, one character, one library (foldersOf).
//
// Whose file it is decides everything: one Bedrock wrote (that last line, or
// the list heading an older hand-made one carried) is rewritten and, when the
// boxes are unticked, taken away again. A pack is copied in its own folder to
// global.ini.before-bedrock, byte for byte, before Bedrock's file takes its
// place; every write starts from that copy, never from Bedrock's own file,
// and it goes back when Bedrock's goes. A pack put in place again meanwhile
// (its updater) is the new copy at the next write - one copy, the newest.
// Never over a pack: one that stands there when Bedrock's goes is left, the
// copy too. Left alone: a file VerseKit writes into - it puts its lines back
// within seconds, and two would fight.
//
// Spelling: the game asks Windows for its files, and Windows - and Wine, which
// runs the game under Linux - finds them in any case: data\Localization and
// Data\localization are one folder to the game. Under Linux they are two to
// Bedrock, so a pack in Data\Localization would go unseen and Bedrock's file
// would stand beside it, and a USER.cfg set to German would go unread and a
// user.cfg saying English be put beside it. Every name here is looked up as
// Wine looks it up for the game - as spelt, else the first entry that differs
// from it only in case - and a pack in any spelling is saved beside itself.
//
// The marks' tokens, filled in here (gen_game_texts.py writes them):
//     {S}                   a space, unless the game's value ends with one
//     {I<b>|text}           a list line - blue while blueprint b is missing,
//                           plain once owned (b = -1: no row, always missing)
//     {O<n>:<b,b,...>}      ' · 2 missing' / ' · none owned' in blue, or ' · all owned'
//     {A<n>:<b,b,...>}      ' · all owned' when all n are, or nothing
//     {T<n>:<b,b,...>|tag}  the title's tag, blue - or plain when all n are owned
// b is a row of CRAFT_BLUEPRINTS.
class GameTexts {
public:
    using OwnedFn = std::function<bool(int blueprint)>;

    struct Outcome {
        bool written = false;
        std::string note;          // one line for the Blueprints window
    };

    // Writes <channel>\data\Localization\<language>\global.ini - channel is
    // the folder of the game's Data.p4k and Game.log (LIVE, PTU, ...). owned:
    // one flag per CRAFT_BLUEPRINTS row. marks: the contracts' marks; names:
    // the components' and missiles' prefixes - one of them at least. Slow the
    // first time per game build (the game's text comes out of the 160 GB
    // archive), quick after. A language pack standing there is copied first
    // (SAVED_PACK) and written into; where that cannot be done the pack stays
    // in the game as it was, and the note says so.
    static Outcome write(const std::filesystem::path& channel, const std::vector<bool>& owned, bool marks = true,
                         bool names = false);
    // What write() puts there where no pack stands, without putting it
    // anywhere - for --gametexts, which compares it with gen_game_texts.py's
    // reference. False with the reason in note.
    static bool build(const std::filesystem::path& channel, const std::vector<bool>& owned,
                      std::string& text, int& marked, std::string& note, bool marks = true, bool names = false);
    // Takes Bedrock's file away again, and only Bedrock's - and puts the pack
    // write() copied back in its place, where no other pack stands there now
    static Outcome remove(const std::filesystem::path& channel);
    // Bedrock's file in this channel stands on an older build of the game:
    // the channel's Data.p4k was written after it - a patch - and has stood
    // still for `settled` since, so the patch is over. The game reads that
    // file in place of its own text, so until it is written anew it hides
    // what the patch added and changed. The archive's time when it is (to be
    // acted on once), else 0.
    static long long outdatedSince(const std::filesystem::path& channel, std::chrono::seconds settled);
    // The game's channel folders - LIVE, PTU, EPTU... - beside this one, each
    // with a Data.p4k of its own: this one first, and a junction to one of
    // them (HOTFIX to LIVE, the usual case) not again.
    static std::vector<std::filesystem::path> channelsBeside(const std::filesystem::path& channel);
    // Two channel folders with one library: LIVE's and HOTFIX's, one server and
    // one character (AppPaths::fileChannel) - or a channel and itself
    static bool oneLibrary(const std::filesystem::path& a, const std::filesystem::path& b);
    // The folders the marks go into while Bedrock follows `channel`: that one
    // first, then the one beside it that has the same library, so HOTFIX shows
    // them from its first start on, and LIVE what was learnt there. Not one a
    // patch is being written to: its Data.p4k has not stood still for `settled`.
    static std::vector<std::filesystem::path> foldersOf(const std::filesystem::path& channel,
                                                        std::chrono::seconds settled);
    // write() into each of `folders`, an outcome for each in their order
    static std::vector<Outcome> writeEach(const std::vector<std::filesystem::path>& folders,
                                          const std::vector<bool>& owned, bool marks, bool names);

    // The game's own English text for this channel, out of its Data.p4k - or out
    // of the copy kept from the last time. False where there is none.
    static bool englishText(const std::filesystem::path& channel, std::string& text);

    // The pieces, public for the self-test
    static std::string render(const char* text, const std::string& value, const OwnedFn& owned);
    // A language pack with Bedrock's marks and/or names in it, as said above:
    // one owner a text, `game` the game's own English text of the build. What
    // the pack lacks of Bedrock's comes behind its last line. Returns how many
    // texts carry a mark, and puts how many names Bedrock wrote in `named`.
    static int merge(const std::string& pack, const std::string& game, const OwnedFn& owned, std::string& out,
                     bool marks = true, bool names = false, int* named = nullptr);
    // The game's own text with them: no pack, nothing changed before
    static int compose(const std::string& base, const OwnedFn& owned, std::string& out, bool marks = true,
                       bool names = false, int* named = nullptr) {
        return merge(base, base, owned, out, marks, names, named);
    }
    // An English pack, not a translation: most of the values it has in common
    // with the game's text are the game's, word for word
    static bool isEnglish(const std::string& pack, const std::string& game);
    // A file VerseKit writes into: its lines name it
    static bool isVerseKits(const std::string& text);
    // What goes before each name, by its key in lower case: "Mil/1/D " for a
    // military cooler of size 1 and grade D, "[IR10] " for an infrared
    // torpedo of size 10 - from the descriptions in the game's text
    static std::unordered_map<std::string, std::string> namePrefixes(const std::string& base);
    // Bedrock's file, by its last line - or the list heading of a hand-made one
    static bool isOurs(const std::string& text);
    // The language the game is set to in user.cfg, which names the folder it
    // reads its texts from. Where none is set, `g_language = english` is put
    // into `cfg`, as the game reads no file without it, and `added` says so.
    static std::string gameLanguage(std::string& cfg, bool& added);
    // Every file below `base` the game could take for base\steps: each step
    // matched in any case, "*" by any name. Under Windows one at most; under
    // Linux there can be several (data\ and Data\ side by side).
    static std::vector<std::filesystem::path> spellings(const std::filesystem::path& base,
                                                        const std::vector<std::string>& steps);
    // The one the game opens, found as Wine finds it: each step as spelt when
    // that is there, else the first entry that differs only in case - and,
    // where nothing is there yet, where Bedrock puts it (the spelling given).
    static std::filesystem::path placeFor(const std::filesystem::path& base, const std::vector<std::string>& steps);
    // The copy of a channel's text Bedrock keeps in its data folder,
    // game_text_<channel folder's name>.ini (the Wallet reads names from it) -
    // for another language than English with that behind the name
    static std::filesystem::path keptText(const std::filesystem::path& channel,
                                          const std::string& language = "english");

    // How long a Data.p4k has stood still once the launcher's patch is over
    static constexpr std::chrono::minutes PATCH_OVER{2};
    static constexpr const char* MARKER_KEY = "bedrock_game_texts";
    // ...and the copy of a language pack's global.ini while Bedrock's file is
    // in its place: global.ini.before-bedrock, in the same folder
    static constexpr const char* SAVED_PACK = ".before-bedrock";
};

}  // namespace SCMiner
