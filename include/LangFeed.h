#pragma once
// Language files from the server: the folder lang/ beside the update manifest
// holds index.json and, per language, <code>.tsv with its SSH signature. A
// newer one for the language the player chose goes to <data>/lang/feed/ and
// is used from the next start (Lang::choose reads it through fileFor). The
// player's own <data>/lang/<code>.tsv always wins; the program folder is
// never written. Settings offers the index's other languages too, and a
// picked one's file is taken the same way.

#include "Plugins.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace SCMiner {
namespace LangFeed {

// The server's limits (scripts/i18n/publish_lang.py writes within them)
constexpr std::size_t INDEX_LIMIT = 64u << 10;
constexpr std::size_t ENTRY_LIMIT = 64;
constexpr std::size_t SIG_LIMIT = 4u << 10;
// The signature's namespace: a plugin's signature never passes for a
// language file's
constexpr const char* SIG_NAMESPACE = "bedrock-language";

// One language the server offers
struct Entry {
    std::string code, date;   // date: UTC, "YYYY-MM-DD HH:MM"
    std::string file, sig;    // names beside the index
    std::uint64_t size = 0;
    std::string sha256;
};

// lang/index.json beside the update manifest; "" where that is no https address
std::string indexUrlBeside(const std::string& updateUrl);
// The server's index; unknown keys and entries out of form are passed over.
// False, and `why`, for one that is no index or larger than the limits.
bool readIndex(const std::string& json, std::vector<Entry>& entries, std::string& why);

// The date of a file's "# Date:" head line; "" where it has none in that form
std::string dateIn(const std::string& fileBytes);
// The bytes that are signed
std::string signedText(const std::string& code, const std::string& date, const std::string& fileBytes);
// The keys a language file's signature is checked against: the plugins' and,
// in developer builds, the one in SCMINER_LANG_KEYS (an OpenSSH public key file)
std::vector<Plugins::Key> trustedKeys();
// Why a downloaded file and signature are not taken for `entry`; "" when they are
std::string refusal(const Entry& entry, const std::string& file, const std::string& signature,
                    const std::vector<Plugins::Key>& keys);

// The file a language is read from
struct File {
    enum class From { None, Own, Feed, Program };
    From from = From::None;
    std::string bytes;
    std::string date;   // its "# Date:" line, "" where it has none
    std::string under;  // the older one's bytes, whose rows fill what this one lacks; "" none
};
// The player's own <data>/lang/<code>.tsv alone where there is one; else
// <data>/lang/feed/<code>.tsv and <program>/lang/<code>.tsv, the newer by their
// dates first and the older under it (no date is the oldest, a tie the
// program's). A feed file counts only while its signature holds; `passedOver`
// gets why one did not.
File fileFor(const std::string& code, const std::filesystem::path& dataFolder,
             const std::filesystem::path& programFolder, const std::vector<Plugins::Key>& keys,
             std::string* passedOver = nullptr);

// Whether the server's list may be asked for: there is an address and update
// checks are on
bool mayAsk(const std::string& indexUrl, bool updateCheck);
// ...and whether the chosen language's file is looked for in it: not English
bool asks(const std::string& indexUrl, bool updateCheck, const std::string& code);

// One GET of at most `cap` bytes; false and `why` where it gives nothing
using Fetch = std::function<bool(const std::string& url, std::size_t cap, std::string& body, std::string& why)>;
// Over https; developer builds read a path of their own disk too
// (src/app/LangFeedService.cpp)
Fetch overWeb();

// What became of a file asked for
enum class Taken { Yes, NotFetched, Refused, NotWritten };
// `entry`'s file and signature fetched, checked (refusal) and written to
// <data>/lang/feed/; anything but Yes changes nothing and says `why`
Taken takeFile(const std::string& indexUrl, const Entry& entry, const std::filesystem::path& dataFolder,
               const std::vector<Plugins::Key>& keys, const Fetch& fetch, std::string& why);

// What one look at the server came to
struct Outcome {
    std::string code;                 // the language looked for
    std::vector<std::string> lines;   // for the console, in plain English
    std::string taken;                // the date of a file taken, "" none
    bool inUseNextStart = false;      // ...and it is the one the next start reads
    std::wstring translator;          // ...and who its file names (Lang::translatorOf)
    bool listRead = false;            // the index was asked for and read...
    std::vector<Entry> listed;        // ...and this is what it offers
    std::string picked;               // the language picked in Settings this was for, "" none
    Taken result = Taken::NotFetched;   // ...and what became of its file
};
// The index asked for, and `code`'s file taken into <data>/lang/feed/ where it
// is newer than what is there. A request or a check that fails changes nothing.
Outcome look(const std::string& indexUrl, const std::string& code, const std::filesystem::path& dataFolder,
             const std::filesystem::path& programFolder, const std::vector<Plugins::Key>& keys, const Fetch& fetch);
// ...the same from a list already read
Outcome takeNewer(const std::string& indexUrl, const std::vector<Entry>& listed, const std::string& code,
                  const std::filesystem::path& dataFolder, const std::filesystem::path& programFolder,
                  const std::vector<Plugins::Key>& keys, const Fetch& fetch);
// The file of a language picked in Settings that has none here, from the list already read
Outcome takePicked(const std::string& indexUrl, const std::vector<Entry>& listed, const std::string& code,
                   const std::filesystem::path& dataFolder, const std::filesystem::path& programFolder,
                   const std::vector<Plugins::Key>& keys, const Fetch& fetch);

// What the app keeps between its requests: one index, for the feed and for Settings
struct Schedule {
    std::vector<Entry> listed;                    // the last index read
    std::chrono::steady_clock::time_point due{};  // the index is not asked for before this
    std::string lookedFor;                        // the chosen language whose file was last looked for
    std::string picked;                           // picked in Settings, its file still to be taken
};
enum class Ask { Nothing, Index, ChosenFile, PickedFile };
// What to ask the server now, noted in `s`. The index at most once per `every`, when the chosen
// language has a file there or Settings shows the languages (`listShown`); a language chosen since
// takes its file from the list kept. Nothing at all unless mayAsk.
Ask nextAsk(Schedule& s, std::chrono::steady_clock::time_point now, std::chrono::minutes every,
            const std::string& indexUrl, bool updateCheck, const std::string& code, bool listShown);
// ...that asked, off the window's thread (`s` as it was then)
Outcome request(Ask ask, const Schedule& s, const std::string& indexUrl, const std::string& code,
                const std::filesystem::path& dataFolder, const std::filesystem::path& programFolder,
                const std::vector<Plugins::Key>& keys, const Fetch& fetch);
// ...and its list and its pick kept
void answered(Schedule& s, const Outcome& out);

}  // namespace LangFeed
}  // namespace SCMiner
