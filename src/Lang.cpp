// The language of the app's own texts (Lang.h): a language file read into a
// table that is never freed, tr()'s lookup in it, and the pseudo language of
// developer builds. Nothing here draws or knows a window.
#include "Lang.h"

#include "AppPaths.h"
#include "DevSwitch.h"
#include "LangFeed.h"
#include "TextField.h"
#include "WholeFile.h"

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <iostream>
#include <mutex>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace SCMiner {

namespace {

// The marks the pseudo language puts around a text
constexpr wchar_t PSEUDO_OPEN = L'\u00AB';
constexpr wchar_t PSEUDO_CLOSE = L'\u00BB';

uint32_t hashOf(const wchar_t* text) {
    uint32_t h = 2166136261u;
    for (; *text; ++text) {
        h ^= static_cast<uint32_t>(*text);
        h *= 16777619u;
    }
    return h;
}

struct Slot {
    uint32_t hash = 0;
    const wchar_t* key = nullptr;
    const wchar_t* value = nullptr;
};

// One language as tr() reads it. Made once, never changed after it is put in
// use, never freed: a pointer into it outlives every change of language.
struct Table {
    std::string code;
    Slot* slots = nullptr;   // open addressing, a power of two long
    uint32_t mask = 0;
    bool pseudo = false;
    // the pseudo language's texts, made as they are asked for
    std::mutex making;
    std::unordered_map<std::wstring, std::wstring> made;
};

std::atomic<Table*> g_table{nullptr};
std::string g_configured;
std::mutex g_choosing;
#ifdef BEDROCK_DEV_TOOLS
std::atomic<unsigned long long> g_lookups{0};
#endif

const wchar_t* pseudoOf(Table& table, const wchar_t* english) {
    std::lock_guard<std::mutex> lock(table.making);
    auto found = table.made.find(english);
    if (found == table.made.end()) {
        std::wstring marked;
        marked += PSEUDO_OPEN;
        marked += english;
        marked += PSEUDO_CLOSE;
        found = table.made.emplace(english, std::move(marked)).first;
    }
    return found->second.c_str();
}

bool fileName(const std::string& code) {
    if (code.empty() || code.size() > 24) return false;
    std::string small;
    for (char c : code) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (!ok) return false;
        small += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    // not a name Windows reads as a device whatever stands behind its dot: com1.tsv is a serial port
    // that would be read to its end
    return !AppPaths::deviceName(small);
}

// A language file is a plain file of a few hundred kilobytes with one line per
// text. What stands under its name and is something else is no language file:
// a folder, a pipe (to open one would wait for ever), a device, a file of many
// megabytes (Lang::FILE_LIMIT). And more keys than any catalogue has are not read: a file made so
// that every key falls on the same place of the table would hold the start for
// minutes.
constexpr size_t KEY_LIMIT = 20000;
// The app's longest text has a few hundred signs. A longer line than this is
// no text of it: drawn, every sign of such a text may be measured on every
// paint (a line of Chinese breaks between any two signs), which would hold
// the window as a hang does.
constexpr size_t TEXT_LIMIT = 4096;

// The English key a text of the table was looked up with, by the pointer tr()
// gave; nullptr for any other text
const wchar_t* keyOf(Table& table, const wchar_t* text) {
    if (table.pseudo) {
        std::lock_guard<std::mutex> lock(table.making);
        for (const auto& one : table.made) {
            if (one.second.c_str() == text) return one.first.c_str();
        }
        return nullptr;
    }
    for (uint32_t at = 0; at <= table.mask; at++) {
        if (table.slots[at].key != nullptr && table.slots[at].value == text) return table.slots[at].key;
    }
    return nullptr;
}

int printArgs(wchar_t* buffer, size_t count, const wchar_t* format, std::va_list args) {
#ifdef _WIN32
    return std::vswprintf(buffer, count, format, args);
#else
    return bedrock_vswprintf_fixed(buffer, count, format, args);   // %s as MSVC reads it (Portability.h)
#endif
}

// A file's rows that can be used: the English text and its translation
using Texts = std::vector<std::pair<std::wstring, std::wstring>>;

// The rows of a file's bytes that can be used, the rest counted into `read`
Texts textsOf(const std::string& fileBytes, Lang::Read& read) {
    std::string bytes = fileBytes;
    if (bytes.size() >= 3 && bytes.compare(0, 3, "\xEF\xBB\xBF") == 0) bytes.erase(0, 3);
    const std::wstring all = Chars::toWide(Chars::fromUtf8(bytes));

    Texts texts;
    std::unordered_map<std::wstring, size_t> seen;
    size_t start = 0;
    while (start <= all.size()) {
        size_t end = all.find(L'\n', start);
        if (end == std::wstring::npos) end = all.size();
        std::wstring line = all.substr(start, end - start);
        start = end + 1;
        // CR LF, and a file whose line ends were converted twice (CR CR LF): no CR stays on a text
        while (!line.empty() && line.back() == L'\r') line.pop_back();
        if (line.empty() || line[0] == L'#') continue;
        // english<TAB>translation; with three columns the first is a note on
        // where the text belongs and is not read
        std::vector<std::wstring> columns;
        size_t from = 0;
        for (;;) {
            const size_t tab = line.find(L'\t', from);
            if (tab == std::wstring::npos) {
                columns.push_back(line.substr(from));
                break;
            }
            columns.push_back(line.substr(from, tab - from));
            from = tab + 1;
        }
        if (columns.size() < 2) {
            read.withoutTab++;
            continue;
        }
        const size_t first = columns.size() >= 3 ? 1 : 0;
        // A text ends at its first NUL: that is how tr() and the table read it. Cut here, so the
        // rule below is held on the very texts tr() compares and gives back, and nothing behind
        // a NUL can stand for a placeholder that is not there
        const std::wstring english = Lang::unescaped(columns[first]).c_str();
        const std::wstring translation = Lang::unescaped(columns[first + 1]).c_str();
        if (english.empty()) continue;
        if (english.size() > TEXT_LIMIT) {
            read.refused++;
            continue;
        }
        if (seen.size() >= KEY_LIMIT) break;
        if (seen.count(english) != 0) {
            read.twice++;
            continue;
        }
        seen.emplace(english, texts.size());
        if (translation.empty()) {
            read.untranslated++;
            continue;
        }
        if (translation.size() > TEXT_LIMIT || Lang::placeholders(english) != Lang::placeholders(translation) ||
            Lang::slots(english) != Lang::slots(translation)) {
            read.refused++;
            continue;
        }
        texts.emplace_back(english, translation);
    }
    read.texts = static_cast<int>(texts.size());
    return texts;
}

// An older file's rows under a newer's: each of a text the newer has no usable
// row for is added, up to KEY_LIMIT texts of both together
void addOlder(Texts& newer, Texts older) {
    std::unordered_set<std::wstring> had;
    for (const auto& text : newer) had.insert(text.first);
    for (auto& text : older) {
        if (newer.size() >= KEY_LIMIT) break;
        if (had.count(text.first) == 0) newer.push_back(std::move(text));
    }
}

}  // namespace

int printInto(wchar_t* buffer, size_t count, const wchar_t* format, ...) {
    if (buffer == nullptr || count == 0 || format == nullptr) return -1;
    std::va_list args, again;
    va_start(args, format);
    va_copy(again, args);
    int written = printArgs(buffer, count, format, args);
    va_end(args);
    Table* table = g_table.load(std::memory_order_acquire);
    if (written < 0 && table != nullptr) {
        const wchar_t* english = keyOf(*table, format);
        if (english != nullptr) written = printArgs(buffer, count, english, again);
        if (written < 0) {
            buffer[count - 1] = L'\0';
            size_t length = std::wcslen(buffer);
            if (length + 1 >= count && length > 0) length--;   // full: the last sign makes room
            if (length > 0 && buffer[length - 1] >= 0xD800 && buffer[length - 1] <= 0xDBFF) length--;   // no half pair
            if (length + 1 < count) {
                buffer[length] = L'\u2026';
                buffer[length + 1] = L'\0';
            }
        }
    }
    va_end(again);
    return written;
}

const wchar_t* tr(const wchar_t* english) {
#ifdef BEDROCK_DEV_TOOLS
    g_lookups.fetch_add(1, std::memory_order_relaxed);
#endif
    Table* table = g_table.load(std::memory_order_acquire);
    if (table == nullptr || english == nullptr) return english;
    if (table->pseudo) return *english ? pseudoOf(*table, english) : english;
    const uint32_t hash = hashOf(english);
    for (uint32_t at = hash & table->mask;; at = (at + 1) & table->mask) {
        const Slot& slot = table->slots[at];
        if (slot.key == nullptr) return english;
        if (slot.hash == hash && std::wcscmp(slot.key, english) == 0) return slot.value;
    }
}

namespace {

// {0} ... {9} of `text` replaced by the value of that number, wide or narrow
template <typename Char, typename Values>
std::basic_string<Char> filledIn(const Char* text, const Values& values) {
    std::basic_string<Char> out;
    if (text == nullptr) return out;
    for (const Char* at = text; *at != Char('\0'); at++) {
        if (at[0] == Char('{') && at[1] >= Char('0') && at[1] <= Char('9') && at[2] == Char('}') &&
            static_cast<size_t>(at[1] - Char('0')) < values.size()) {
            out += *(values.begin() + (at[1] - Char('0')));
            at += 2;
        } else {
            out += *at;
        }
    }
    return out;
}

// The notes englishNote() made, by their text: two generations, the newer one
// filled until it holds NOTES_KEPT, then it becomes the older one. A note asked
// for (noteParts) goes into the newer one again, so a note that stays on the
// screen is not forgotten.
struct NoteParts {
    std::string english;
    std::vector<std::string> values;
};
constexpr size_t NOTES_KEPT = 2048;
std::mutex g_notesLock;
std::unordered_map<std::string, NoteParts> g_notesNew;
std::unordered_map<std::string, NoteParts> g_notesOld;

void keepNote(const std::string& text, NoteParts parts) {
    if (g_notesNew.size() >= NOTES_KEPT) {
        g_notesOld = std::move(g_notesNew);
        g_notesNew.clear();
    }
    g_notesNew[text] = std::move(parts);
}

}  // namespace

std::wstring fill(const wchar_t* text, std::initializer_list<std::wstring> values) {
    return filledIn(text, values);
}

std::wstring fill(const wchar_t* text, const std::vector<std::wstring>& values) {
    return filledIn(text, values);
}

std::string englishNote(const char* english, std::initializer_list<std::string> values) {
    std::string text = filledIn(english, values);
    if (english != nullptr) {
        std::lock_guard<std::mutex> hold(g_notesLock);
        keepNote(text, NoteParts{english, std::vector<std::string>(values)});
    }
    return text;
}

namespace Lang {

std::wstring unescaped(const std::wstring& written) {
    std::wstring text;
    text.reserve(written.size());
    for (size_t i = 0; i < written.size(); i++) {
        const wchar_t c = written[i];
        if (c != L'\\' || i + 1 >= written.size()) {
            text += c;
            continue;
        }
        const wchar_t next = written[i + 1];
        if (next == L'n') { text += L'\n'; i++; }
        else if (next == L't') { text += L'\t'; i++; }
        else if (next == L's') { text += L' '; i++; }
        else if (next == L'\\') { text += L'\\'; i++; }
        else if (next == L'u' && i + 5 < written.size()) {
            unsigned value = 0;
            bool hex = true;
            for (size_t k = i + 2; k < i + 6; k++) {
                const wchar_t h = written[k];
                if (h >= L'0' && h <= L'9') value = value * 16 + (h - L'0');
                else if (h >= L'a' && h <= L'f') value = value * 16 + (h - L'a' + 10);
                else if (h >= L'A' && h <= L'F') value = value * 16 + (h - L'A' + 10);
                else hex = false;
            }
            if (hex && value != 0) {
                text += static_cast<wchar_t>(value);
                i += 5;
            } else {
                text += c;
            }
        } else {
            text += c;
        }
    }
    return text;
}

bool noteParts(const std::string& text, std::string* english, std::vector<std::string>* values) {
    std::lock_guard<std::mutex> hold(g_notesLock);
    auto found = g_notesNew.find(text);
    if (found == g_notesNew.end()) {
        const auto old = g_notesOld.find(text);
        if (old == g_notesOld.end()) return false;
        NoteParts parts = old->second;
        g_notesOld.erase(old);
        keepNote(text, std::move(parts));
        found = g_notesNew.find(text);
    }
    if (english != nullptr) *english = found->second.english;
    if (values != nullptr) *values = found->second.values;
    return true;
}

std::vector<std::string> slots(const std::wstring& text) {
    std::vector<std::string> found;
    for (size_t i = 0; i + 2 < text.size(); i++) {
        if (text[i] == L'{' && text[i + 1] >= L'0' && text[i + 1] <= L'9' && text[i + 2] == L'}') {
            found.push_back(std::string("{") + static_cast<char>(text[i + 1]) + "}");
        }
    }
    std::sort(found.begin(), found.end());
    return found;
}

std::vector<std::string> placeholders(const std::wstring& text) {
    std::vector<std::string> found;
    const size_t n = text.size();
    for (size_t i = 0; i < n; i++) {
        if (text[i] != L'%') continue;
        if (i + 1 < n && text[i + 1] == L'%') {
            found.push_back("%%");
            i++;
            continue;
        }
        size_t k = i + 1;
        while (k < n && (text[k] == L'-' || text[k] == L'+' || text[k] == L'#' || text[k] == L'0')) k++;
        if (k < n && text[k] == L'*') k++;
        while (k < n && text[k] >= L'0' && text[k] <= L'9') k++;
        if (k < n && text[k] == L'.') {
            k++;
            if (k < n && text[k] == L'*') k++;
            while (k < n && text[k] >= L'0' && text[k] <= L'9') k++;
        }
        while (k < n && (text[k] == L'h' || text[k] == L'l' || text[k] == L'L' || text[k] == L'z' || text[k] == L'j' ||
                         text[k] == L't')) {
            k++;
        }
        const wchar_t conversion = k < n ? text[k] : L'\0';
        if (conversion != L'\0' && std::wcschr(L"diouxXeEfgGcsp", conversion) != nullptr) {
            // the whole of it, flags, width and precision too: "%.0f" for a key's "%.1f"
            // would show another number
            std::string whole;
            for (size_t at = i + 1; at <= k; at++) whole += static_cast<char>(text[at]);
            found.push_back(whole);
            i = k;
        } else if ((conversion >= L'a' && conversion <= L'z') || (conversion >= L'A' && conversion <= L'Z') ||
                   (conversion >= L'0' && conversion <= L'9') || conversion == L'$' || conversion == L'*') {
            // what is no placeholder of a key's but would be read as one ("%n", "%1$s"): only
            // where the key has it too
            found.push_back(std::string("%") + static_cast<char>(conversion));
        } else {
            found.push_back("%");
        }
    }
    return found;
}

Read inspect(const std::string& fileBytes) {
    Read read;
    textsOf(fileBytes, read);
    return read;
}

Read use(const std::string& fileBytes, const std::string& code, const std::string& olderBytes) {
    Read read, older;
    Texts texts = textsOf(fileBytes, read);
    addOlder(texts, textsOf(olderBytes, older));
    read.texts = static_cast<int>(texts.size());

    Table* table = new Table;
    table->code = code;
    uint32_t length = 16;
    while (length < texts.size() * 2 + 1) length *= 2;
    table->slots = new Slot[length];
    table->mask = length - 1;
    size_t letters = 0;
    for (const auto& text : texts) letters += text.first.size() + text.second.size() + 2;
    wchar_t* store = new wchar_t[letters + 1];
    for (const auto& text : texts) {
        const wchar_t* key = store;
        std::wmemcpy(store, text.first.c_str(), text.first.size() + 1);
        store += text.first.size() + 1;
        const wchar_t* value = store;
        std::wmemcpy(store, text.second.c_str(), text.second.size() + 1);
        store += text.second.size() + 1;
        const uint32_t hash = hashOf(key);
        uint32_t at = hash & table->mask;
        while (table->slots[at].key != nullptr) at = (at + 1) & table->mask;
        table->slots[at] = Slot{hash, key, value};
    }
    g_table.store(table, std::memory_order_release);
    return read;
}

bool isCode(const std::string& code) {
    return fileName(code);
}

bool choose(const std::string& code, const std::filesystem::path& dataFolder,
            const std::filesystem::path& programFolder, Read* read) {
    if (read != nullptr) *read = Read{};
#ifdef BEDROCK_DEV_TOOLS
    if (code == "pseudo") {
        usePseudo();
        return true;
    }
#endif
    std::string passedOver;
    const LangFeed::File file =
        LangFeed::fileFor(code, dataFolder, programFolder, LangFeed::trustedKeys(), &passedOver);
    if (!passedOver.empty()) {
        std::cout << "[language] " << code << ": the file from the server is passed over - " << passedOver << std::endl;
    }
    if (file.from == LangFeed::File::From::None) {
        none();
        return false;
    }
    const Read got = use(file.bytes, code, file.under);
    if (read != nullptr) *read = got;
    return true;
}

bool choose(const std::string& code) {
    return choose(code, AppPaths::data(), AppPaths::program());
}

void none() {
    g_table.store(nullptr, std::memory_order_release);
}

std::string code() {
    const Table* table = g_table.load(std::memory_order_acquire);
    return table != nullptr ? table->code : std::string();
}

void configure(const std::string& asked) {
    // as the line of region_config.txt has it: blanks and a line end may hang on it
    std::string code = asked;
    while (!code.empty() && (code.back() == ' ' || code.back() == '\t' || code.back() == '\r')) code.pop_back();
    while (!code.empty() && (code.front() == ' ' || code.front() == '\t')) code.erase(0, 1);
    {
        std::lock_guard<std::mutex> lock(g_choosing);
        g_configured = fileName(code) ? code : std::string();
    }
    if (fileName(code)) choose(code);
    else none();
}

std::string configured() {
    std::lock_guard<std::mutex> lock(g_choosing);
    return g_configured;
}

void remember(const std::string& code) {
    std::lock_guard<std::mutex> lock(g_choosing);
    g_configured = fileName(code) ? code : std::string();
}

std::vector<std::string> available(const std::filesystem::path& dataFolder, const std::filesystem::path& programFolder) {
    std::vector<std::string> codes;
    for (const std::filesystem::path& folder :
         {dataFolder / "lang", programFolder / "lang", dataFolder / "lang" / "feed"}) {
        std::error_code error;
        for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
            const std::filesystem::path file = it->path();
            if (file.extension() != ".tsv" || !it->is_regular_file(error) || error) continue;
            // what choose() would not read is not offered
            if (it->file_size(error) > FILE_LIMIT || error) continue;
            // The name sign by sign, never converted: path::string() throws on Windows for a
            // name with a sign outside the system's code page, and that would end the start
            const std::filesystem::path stem = file.stem();
            std::string code;
            for (const auto sign : stem.native()) {
                if (sign < 0x20 || sign > 0x7E) {
                    code.clear();
                    break;
                }
                code += static_cast<char>(sign);
            }
            if (fileName(code) && code != "pseudo") codes.push_back(code);
        }
    }
    std::sort(codes.begin(), codes.end());
    codes.erase(std::unique(codes.begin(), codes.end()), codes.end());
    // (a server's file whose signature does not hold is no language of its own)
    const auto unread = [&](const std::string& code) {
        return LangFeed::fileFor(code, dataFolder, programFolder, LangFeed::trustedKeys()).from ==
               LangFeed::File::From::None;
    };
    codes.erase(std::remove_if(codes.begin(), codes.end(), unread), codes.end());
    return codes;
}

std::vector<std::string> available() {
    return available(AppPaths::data(), AppPaths::program());
}

bool sameCode(const std::string& a, const std::string& b) {
    const auto plain = [](char sign) {
        if (sign == '_') return '-';
        return sign >= 'A' && sign <= 'Z' ? static_cast<char>(sign - 'A' + 'a') : sign;
    };
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [&](char x, char y) { return plain(x) == plain(y); });
}

std::vector<std::string> notAmong(const std::vector<std::string>& listed, const std::vector<std::string>& here) {
    std::vector<std::string> codes;
    const auto among = [](const std::vector<std::string>& list, const std::string& code) {
        return std::any_of(list.begin(), list.end(), [&](const std::string& one) { return sameCode(one, code); });
    };
    for (const std::string& code : listed) {
        if (!sameCode(code, "en") && code != "pseudo" && !among(here, code) && !among(codes, code)) codes.push_back(code);
    }
    std::sort(codes.begin(), codes.end());
    return codes;
}

std::string headValue(std::istream& in, const char* tag) {
    const size_t tagSize = std::strlen(tag);
    std::string line;
    for (bool first = true; std::getline(in, line); first = false) {
        if (first && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);
        while (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        // the head ends with the first text
        if (line[0] != '#') break;
        size_t at = 1;
        while (at < line.size() && (line[at] == ' ' || line[at] == '\t')) at++;
        if (line.size() - at < tagSize) continue;
        bool tagged = true;
        for (size_t i = 0; i < tagSize && tagged; i++) {
            char sign = line[at + i];
            if (sign >= 'A' && sign <= 'Z') sign = static_cast<char>(sign - 'A' + 'a');
            tagged = sign == tag[i];
        }
        if (!tagged) continue;
        std::string value = line.substr(at + tagSize);
        value.erase(0, value.find_first_not_of(" \t"));
        value.erase(value.find_last_not_of(" \t") + 1);
        return value;
    }
    return std::string();
}

std::wstring translatorOf(const std::string& code, const std::filesystem::path& dataFolder,
                          const std::filesystem::path& programFolder) {
    // of the file choose() would read
    std::istringstream in(LangFeed::fileFor(code, dataFolder, programFolder, LangFeed::trustedKeys()).bytes);
    const std::string written = headValue(in, "translated by:");
    std::u32string name;
    for (const char32_t sign : Chars::fromUtf8(written)) {
        // no control sign, and none that turns or hides the text around it
        const bool control = sign < 0x20 || (sign >= 0x7F && sign < 0xA0);
        const bool direction = (sign >= 0x200B && sign <= 0x200F) || (sign >= 0x202A && sign <= 0x202E) ||
                               (sign >= 0x2066 && sign <= 0x2069) || sign == 0xFEFF;
        if (!control && !direction) name += sign;
    }
    while (!name.empty() && name.front() == U' ') name.erase(0, 1);
    while (!name.empty() && name.back() == U' ') name.pop_back();
    if (name.size() > 48) {
        name.resize(47);
        name += U'\u2026';
    }
    return Chars::toWide(name);
}

std::wstring translatorOf(const std::string& code) {
    return translatorOf(code, AppPaths::data(), AppPaths::program());
}

std::wstring nameOf(const std::string& code) {
    static const std::pair<const char*, const wchar_t*> names[] = {
        {"en", L"English"},
        {"de", L"Deutsch"},
        {"fr", L"Fran\u00E7ais"},
        {"es", L"Espa\u00F1ol"},
        {"it", L"Italiano"},
        {"nl", L"Nederlands"},
        {"pl", L"Polski"},
        {"pt", L"Portugu\u00EAs"},
        {"pt-BR", L"Portugu\u00EAs (Brasil)"},
        {"cs", L"\u010Ce\u0161tina"},
        {"tr", L"T\u00FCrk\u00E7e"},
        {"ru", L"\u0420\u0443\u0441\u0441\u043A\u0438\u0439"},
        {"uk", L"\u0423\u043A\u0440\u0430\u0457\u043D\u0441\u044C\u043A\u0430"},
        {"zh-CN", L"\u7B80\u4F53\u4E2D\u6587"},
        {"zh-TW", L"\u7E41\u9AD4\u4E2D\u6587"},
        {"ja", L"\u65E5\u672C\u8A9E"},
        {"ko", L"\uD55C\uAD6D\uC5B4"},
    };
    // (a file may be named either way)
    for (const auto& name : names) {
        if (sameCode(code, name.first)) return name.second;
    }
    return std::wstring(code.begin(), code.end());
}

void fromEnvironment() {
    const char* asked = DEV_ENV("BEDROCK_LANG");
    if (asked != nullptr && *asked != '\0') choose(asked);
#ifdef BEDROCK_DEV_TOOLS
    static bool statsAsked = false;
    const char* stats = DEV_ENV("BEDROCK_LANG_STATS");
    if (stats != nullptr && *stats != '\0' && !statsAsked) {
        statsAsked = true;
        std::atexit([] { std::printf("lang: %llu lookups\n", lookups()); std::fflush(stdout); });
    }
#endif
}

bool pseudo() {
    const Table* table = g_table.load(std::memory_order_acquire);
    return table != nullptr && table->pseudo;
}

void usePseudo() {
#ifdef BEDROCK_DEV_TOOLS
    Table* table = new Table;
    table->code = "pseudo";
    table->pseudo = true;
    g_table.store(table, std::memory_order_release);
#else
    none();
#endif
}

const void* mark() {
    return g_table.load(std::memory_order_acquire);
}

void back(const void* mark) {
    g_table.store(const_cast<Table*>(static_cast<const Table*>(mark)), std::memory_order_release);
}

unsigned long long lookups() {
#ifdef BEDROCK_DEV_TOOLS
    return g_lookups.load(std::memory_order_relaxed);
#else
    return 0;
#endif
}

}  // namespace Lang
}  // namespace SCMiner
