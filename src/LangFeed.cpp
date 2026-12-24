// Language files from the server (LangFeed.h): the index, the signed text, the
// checks, the choice between the files of a language and the taking of a newer
// one. Nothing here knows a window or the network: the caller hands in how a
// file is fetched.
#include "LangFeed.h"

#include "DevSwitch.h"
#include "GameFiles.h"
#include "Lang.h"
#include "MiniJson.h"
#include "WholeFile.h"

#include <sstream>

namespace SCMiner {
namespace LangFeed {

namespace {

// What a signature covers, with this in front
constexpr const char* SIGNED_PREFIX = "Bedrock language 1\n";

bool isDate(const std::string& date) {
    static const char FORM[] = "0000-00-00 00:00";
    if (date.size() != sizeof(FORM) - 1) return false;
    for (std::size_t i = 0; i < date.size(); i++) {
        if (FORM[i] == '0' ? date[i] < '0' || date[i] > '9' : date[i] != FORM[i]) return false;
    }
    return true;
}

// A name of a file beside the index: no folder, no address
bool isPlainName(const std::string& name) {
    if (name.empty() || name.size() > 64 || name[0] == '.') return false;
    return name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") ==
           std::string::npos;
}

// `name` beside the index: an address's or a path's last part replaced
std::string besideIndex(const std::string& indexUrl, const std::string& name) {
    const std::size_t slash = indexUrl.find_last_of("/\\");
    return slash == std::string::npos ? name : indexUrl.substr(0, slash + 1) + name;
}

std::filesystem::path feedFile(const std::filesystem::path& dataFolder, const std::string& name) {
    return dataFolder / "lang" / "feed" / name;
}

// The feed's file of a language where its signature holds, else From::None and `why`
File feedOf(const std::string& code, const std::filesystem::path& dataFolder, const std::vector<Plugins::Key>& keys,
            std::string* why) {
    File file;
    std::string bytes, signature;
    if (!WholeFile::readUpTo(feedFile(dataFolder, code + ".tsv"), Lang::FILE_LIMIT, bytes)) return file;
    const std::string date = dateIn(bytes);
    if (!WholeFile::readUpTo(feedFile(dataFolder, code + ".tsv.sig"), SIG_LIMIT, signature) || date.empty() ||
        !Plugins::signedMessage(signedText(code, date, bytes), signature, SIG_NAMESPACE, keys)) {
        if (why != nullptr) *why = "its signature does not hold";
        return file;
    }
    return File{File::From::Feed, std::move(bytes), date};
}

}  // namespace

std::string indexUrlBeside(const std::string& updateUrl) {
    if (updateUrl.rfind("https://", 0) != 0) return {};
    const std::size_t slash = updateUrl.rfind('/');
    if (slash == std::string::npos || slash < 8) return {};
    return updateUrl.substr(0, slash + 1) + "lang/index.json";
}

bool readIndex(const std::string& json, std::vector<Entry>& entries, std::string& why) {
    entries.clear();
    if (json.size() > INDEX_LIMIT) {
        why = "the index is too large";
        return false;
    }
    JsonValue root;
    if (!parseJson(json, root, why)) return false;
    const JsonValue* list = root.find("languages");
    if (list == nullptr || list->kind != JsonValue::Kind::Array) {
        why = "no list of languages in it";
        return false;
    }
    if (list->items.size() > ENTRY_LIMIT) {
        why = "the index names too many languages";
        return false;
    }
    for (const JsonValue& item : list->items) {
        Entry e;
        e.code = item.textOr("code");
        e.date = item.textOr("date");
        e.file = item.textOr("file");
        e.sig = item.textOr("sig");
        e.sha256 = item.textOr("sha256");
        long long size = 0;
        if (!Lang::isCode(e.code) || !isDate(e.date) || !isPlainName(e.file) || !isPlainName(e.sig) ||
            !wholeMember(item.find("size"), 1, static_cast<long long>(Lang::FILE_LIMIT), size) ||
            e.sha256.size() != 64) {
            continue;
        }
        e.size = static_cast<std::uint64_t>(size);
        entries.push_back(std::move(e));
    }
    return true;
}

std::string dateIn(const std::string& fileBytes) {
    std::istringstream in(fileBytes);
    const std::string date = Lang::headValue(in, "date:");
    return isDate(date) ? date : std::string();
}

std::string signedText(const std::string& code, const std::string& date, const std::string& fileBytes) {
    return SIGNED_PREFIX + ("code " + code + "\n") + "date " + date + "\n" + "sha512 " +
           Plugins::sha512Hex(fileBytes) + "\n";
}

std::vector<Plugins::Key> trustedKeys() {
    std::vector<Plugins::Key> keys = Plugins::trustedKeys();
    // a developer's own key, to try publishing with a throwaway one
    if (const char* file = DEV_ENV("SCMINER_LANG_KEYS")) {
        if (const auto key = Plugins::keyOfLine(WholeFile::readUpTo(std::filesystem::path(file), SIG_LIMIT))) {
            keys.push_back(*key);
        }
    }
    return keys;
}

std::string refusal(const Entry& entry, const std::string& file, const std::string& signature,
                    const std::vector<Plugins::Key>& keys) {
    if (file.size() != entry.size) return "its size is not the index's";
    if (GameFiles::sha256(file) != entry.sha256) return "its sha256 is not the index's";
    if (!Plugins::signedMessage(signedText(entry.code, entry.date, file), signature, SIG_NAMESPACE, keys)) {
        return "not signed with a trusted key for this language and date";
    }
    if (dateIn(file) != entry.date) return "its # Date: line is not the signed date";
    const int refused = Lang::inspect(file).refused;
    if (refused != 0) return std::to_string(refused) + " of its rows cannot be used";
    return {};
}

File fileFor(const std::string& code, const std::filesystem::path& dataFolder,
             const std::filesystem::path& programFolder, const std::vector<Plugins::Key>& keys,
             std::string* passedOver) {
    if (!Lang::isCode(code)) return File{};
    const std::string name = code + ".tsv";
    std::string bytes;
    if (WholeFile::readUpTo(dataFolder / "lang" / name, Lang::FILE_LIMIT, bytes)) {
        const std::string date = dateIn(bytes);
        return File{File::From::Own, std::move(bytes), date};
    }
    File feed = feedOf(code, dataFolder, keys, passedOver);
    if (!WholeFile::readUpTo(programFolder / "lang" / name, Lang::FILE_LIMIT, bytes)) return feed;
    File shipped{File::From::Program, std::move(bytes), {}};
    shipped.date = dateIn(shipped.bytes);
    if (feed.from != File::From::Feed) return shipped;
    // (dates as text: "" is before every date, and a tie keeps the program's)
    const bool feedNewer = feed.date > shipped.date;
    File& newer = feedNewer ? feed : shipped;
    newer.under = std::move(feedNewer ? shipped.bytes : feed.bytes);
    return std::move(newer);
}

bool asks(const std::string& indexUrl, bool updateCheck, const std::string& code) {
    return !indexUrl.empty() && updateCheck && Lang::isCode(code) && code != "en";
}

Outcome look(const std::string& indexUrl, const std::string& code, const std::filesystem::path& dataFolder,
             const std::filesystem::path& programFolder, const std::vector<Plugins::Key>& keys, const Fetch& fetch) {
    Outcome out;
    out.code = code;
    const auto say = [&out](const std::string& line) { out.lines.push_back("[language] " + line); };
    std::string body, why;
    std::vector<Entry> entries;
    if (!fetch(indexUrl, INDEX_LIMIT, body, why) || !readIndex(body, entries, why)) {
        say(code + ": list not available - " + why);
        return out;
    }
    const Entry* entry = nullptr;
    for (const Entry& one : entries) {
        if (one.code == code) entry = &one;
    }
    if (entry == nullptr) {
        say(code + ": the server has no file");
        return out;
    }
    // newer than the file in use, and than one taken before (which the
    // player's own file would keep out of use)
    const File inUse = fileFor(code, dataFolder, programFolder, keys);
    const File taken = feedOf(code, dataFolder, keys, nullptr);
    if (entry->date <= inUse.date || entry->date <= taken.date) {
        say(code + " " + entry->date + ": up to date");
        return out;
    }
    const std::string what = code + " " + entry->date + ": ";
    std::string file, signature;
    if (!fetch(besideIndex(indexUrl, entry->file), static_cast<std::size_t>(entry->size), file, why) ||
        !fetch(besideIndex(indexUrl, entry->sig), SIG_LIMIT, signature, why)) {
        say(what + "not fetched - " + why);
        return out;
    }
    why = refusal(*entry, file, signature, keys);
    if (!why.empty()) {
        say(what + "refused - " + why);
        return out;
    }
    std::error_code error;
    std::filesystem::create_directories(feedFile(dataFolder, code + ".tsv").parent_path(), error);
    if (!WholeFile::replace(feedFile(dataFolder, code + ".tsv"), file) ||
        !WholeFile::replace(feedFile(dataFolder, code + ".tsv.sig"), signature)) {
        say(what + "not written");
        return out;
    }
    out.taken = entry->date;
    out.inUseNextStart = inUse.from != File::From::Own;
    say(what + (out.inUseNextStart ? "taken, in use from the next start"
                                   : "taken - your own lang/" + code + ".tsv stays in use"));
    return out;
}

}  // namespace LangFeed
}  // namespace SCMiner
