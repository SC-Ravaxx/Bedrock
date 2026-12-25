#pragma once
// The app's own texts in another language. English is the key: a text is looked
// up where it is drawn, and a language that has no line for it shows the English.
// One file per language, lang/<code>.tsv; its form is in the head of the
// catalogue that scripts/i18n/catalogue.py writes.
// Not here: which font draws a language, and where its lines break.

#include <cstddef>
#include <filesystem>
#include <cstdint>
#include <initializer_list>
#include <istream>
#include <string>
#include <vector>

// A literal that sits in a table. It stays English there (a table is filled
// before any language is read, and may be compared); the lookup is tr() where
// the table's text is drawn. The catalogue lists it like a tr() literal.
#define TR_NOOP(text) text

namespace SCMiner {

// `english` in the chosen language, or `english` itself: no language chosen, no
// line for it, or a line that could not be used. What comes back is never freed
// and never changes, so a pointer taken before a change of language stays good.
// Safe from any thread.
const wchar_t* tr(const wchar_t* english);

// A text with {0}, {1} ... in it, each replaced by its value: for a sentence
// whose parts another language puts in another order, looked up whole
// (fill(tr(L"{0} contracts from {1} outfits"), {...}) as wrap.py writes it).
// A {n} without a value stays as it is; a value is put in as it is, never read
// for braces itself.
std::wstring fill(const wchar_t* text, std::initializer_list<std::wstring> values);
std::wstring fill(const wchar_t* text, const std::vector<std::wstring>& values);

// A narrow note of the app's own that is put together around values (a path, a
// count, another note): `english`, written TR_NOOP("Cannot write to {0}") so that
// the catalogue lists the whole sentence, with each {n} filled in - in English,
// the same bytes the pieces gave, so whatever compares, writes or sends the note
// keeps them. The note is remembered with its sentence and its values (the last
// few thousand), and where it is drawn (shownW) the sentence is looked up whole
// and filled in: a language may order it its own way.
std::string englishNote(const char* english, std::initializer_list<std::string> values);

// swprintf into a buffer of `count` signs, for a format or a value that may come
// from a language file (wrap.py puts tr() round the format's literal). With no
// language in use it is swprintf and nothing else. With one, a result that does
// not fit is not left cut where a number could lose digits: a format that was
// looked up is printed once more as its English key - the words English, every
// number whole -, and where that does not fit either (a value is itself a long
// text) the cut text ends in "\u2026", so that a cut reads as a cut. What
// swprintf gave comes back: the number of signs, or less than 0 for a text
// that was cut.
int printInto(wchar_t* buffer, size_t count, const wchar_t* format, ...);

namespace Lang {

// What reading a language file found
struct Read {
    int texts = 0;       // lines taken
    int untranslated = 0;   // an empty translation: the English stays
    int withoutTab = 0;  // not a comment and no tab: skipped
    int twice = 0;       // a key that was there already: the first one stays
    int refused = 0;     // the translation's placeholders are not the key's, or the text is
                         // longer than 4096 signs: the English stays
};

// The language of a file's bytes (UTF-8, with or without a BOM) from now on.
// `olderBytes`, an older file of the same language, gives the texts the first
// one has no usable row for; `texts` counts both together, the rest the first.
Read use(const std::string& fileBytes, const std::string& code, const std::string& olderBytes = std::string());
// ...what use() would find in them, the language in use left as it is
Read inspect(const std::string& fileBytes);

// A language file is at most this
inline constexpr std::uintmax_t FILE_LIMIT = 4u << 20;
// Whether a code may name a language file ("zh-CN", "de": letters, digits, - and _)
bool isCode(const std::string& code);
// The value of the "# <tag> <value>" line among the comments at the head of a
// file (up to its first text), `tag` in lower case and matched in any case;
// "" where there is none
std::string headValue(std::istream& file, const char* tag);

// lang/<code>.tsv from the data folder (a translator's own file: read alone when
// it is there), else the rows of the server's (data folder, lang/feed) and the
// one beside the program, the newer's first (LangFeed::fileFor). False, and
// English, when there is none or the code is not a file name ("zh-CN", "de":
// letters, digits, - and _).
bool choose(const std::string& code);
bool choose(const std::string& code, const std::filesystem::path& dataFolder,
            const std::filesystem::path& programFolder, Read* read = nullptr);

// English from now on
void none();

// The code in use, empty for English
std::string code();

// region_config.txt's language= line: remembered for the next save, and chosen
void configure(const std::string& asked);
std::string configured();
// ...or remembered only, for the next start (the choice in Settings): the
// language in use stays as it is. Empty, or a code that is no file name, is
// English.
void remember(const std::string& code);

// The languages there are files for: every lang/<code>.tsv in the data
// folder and beside the program whose code is a file name, and every one of the
// server's that choose() would read, sorted, each once
std::vector<std::string> available();
std::vector<std::string> available(const std::filesystem::path& dataFolder, const std::filesystem::path& programFolder);

// One language under two spellings: zh_CN and zh-cn are zh-CN
bool sameCode(const std::string& a, const std::string& b);
// Those of `listed` that are none of `here`, not English and not the pseudo language: sorted, each once
std::vector<std::string> notAmong(const std::vector<std::string>& listed, const std::vector<std::string>& here);

// A language's name in its own language, as Settings offers it ("Deutsch",
// "\u7B80\u4F53\u4E2D\u6587"); the code itself for one this list lacks. zh_CN and
// zh-cn are named as zh-CN is.
std::wstring nameOf(const std::string& code);

// Who translated a language: the name on a "# Translated by: <name>" line
// among the comments at the head of the file choose() would read, empty where
// there is none. Only the head is read (up to the first text); signs that
// would move or hide other text are left out, and a name longer than 48 signs
// is cut.
std::wstring translatorOf(const std::string& code);
std::wstring translatorOf(const std::string& code, const std::filesystem::path& dataFolder,
                          const std::filesystem::path& programFolder);

// Developer builds: BEDROCK_LANG=<code> chooses a language whatever
// region_config.txt says (shot runs, the self-test); "pseudo" gives every text
// looked up back between \u00AB and \u00BB, with no file. BEDROCK_LANG_STATS=1 prints the
// number of lookups when the program ends.
void fromEnvironment();
bool pseudo();
void usePseudo();

// The language in use, to put back later (the self-test)
const void* mark();
void back(const void* mark);

// A text as a language file writes it, read back: \n \t \\ \s (a space, for the
// start and the end of a text) and \uXXXX; a backslash before anything else
// stands for itself
std::wstring unescaped(const std::wstring& written);

// The printf placeholders of a text, in their order, each as it is written
// without its "%": "d", "ls", ".1f", "+.2f" ...; "%%" for a percent sign written
// twice, "%n" (and the like) for a percent sign before a letter, digit, $ or *
// that is no placeholder, "%" for one that stands alone. A translation is only
// taken when this is the same as its key's, so it can neither read another
// argument nor print one in another form. (What a translator writes beside a
// placeholder - a digit, a sign, a unit - no rule can tell from a translation.)
std::vector<std::string> placeholders(const std::wstring& text);

// The {0} ... {9} of a text, sorted: a translation is only taken when they are
// the same as its key's - it may put them in another order, not drop one or
// add one
std::vector<std::string> slots(const std::wstring& text);

// What englishNote() made `text` of: its sentence and values. False for a text
// it did not make, or one it no longer remembers.
bool noteParts(const std::string& text, std::string* english, std::vector<std::string>* values);

// Lookups since the start (developer builds; 0 otherwise)
unsigned long long lookups();

}  // namespace Lang
}  // namespace SCMiner
