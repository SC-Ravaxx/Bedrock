// The self-test of the language layer (Lang.h): a language file read - its
// escapes, columns, doubles and placeholders -, the lookups, pointers that stay
// good over a change of language, where the file is found, and the pseudo
// language of developer builds. The texts here are made up.
#include "SelfTestSupport.h"

#include "Lang.h"
#include "LangFeed.h"
#include "LineBreak.h"
#include "OrePlaces.h"
#include "RefineryTerminal.h"
#include "WalletLog.h"
#include "../gui/GuiInternal.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <map>
#ifndef _WIN32
#include <sys/stat.h>
#endif

namespace selftest_detail {

void checkLanguage(bool& allPassed) {
    namespace Lang = SCMiner::Lang;
    using SCMiner::tr;
    // BEDROCK_LANG may have chosen a language for this run: put back at the end
    const void* before = Lang::mark();

    // ---- no language ----
    Lang::none();
    {
        const wchar_t* text = L"Edit ship";
        allPassed &= check(tr(text) == text && Lang::code().empty() && tr(nullptr) == nullptr,
                           "Language: with none chosen a text comes back as the pointer it went in as");
    }

    // ---- a file read ----
    const std::string german =
        "\xEF\xBB\xBF# a comment\r\n"
        "\r\n"
        "Edit ship\tSchiff bearbeiten\r\n"
        "Settings\t\r\n"
        "a line without a tab\r\n"
        "Edit ship\tein zweites Mal\r\n"
        "window\tOre Finder\tErzsucher\r\n"
        "done in\\s\tfertig in\\s\r\n"
        " contract\t Auftrag\r\n"
        "Line one\\nLine two\\tend\tZeile eins\\nZeile zwei\\tEnde\r\n"
        "notes\\\\\tNotizen\\\\\r\n"
        "A\\u00B7B\tA \\u00B7 B\r\n"
        "Ship\t\xE8\x88\xB9\r\n"
        "%d of %ls\t%ls von %d\r\n"
        "%d files\t%s Dateien\r\n"
        "%.0f %% power\t%.0f % Leistung\r\n"
        "%.1f %% of %d\t%.0f %% von %d\r\n"
        "100 % sure\t100 % sicher\r\n";
    {
        const Lang::Read read = Lang::use(german, "de");
        const bool ok = read.texts == 9 && read.untranslated == 1 && read.withoutTab == 1 && read.twice == 1 &&
                        read.refused == 4 && Lang::code() == "de";
        allPassed &= check(ok, "Language: a file read - BOM and comment skipped, 9 texts taken, 1 left empty, 1 line "
                               "without a tab, 1 key twice, 4 refused for their placeholders (got " +
                                   std::to_string(read.texts) + "/" + std::to_string(read.untranslated) + "/" +
                                   std::to_string(read.withoutTab) + "/" + std::to_string(read.twice) + "/" +
                                   std::to_string(read.refused) + ")");
    }
    {
        const wchar_t* settings = L"Settings";
        const wchar_t* unknown = L"No such text";
        const bool ok = std::wstring(tr(L"Edit ship")) == L"Schiff bearbeiten" && tr(settings) == settings &&
                        tr(unknown) == unknown && std::wstring(tr(L"Ore Finder")) == L"Erzsucher" &&
                        std::wstring(tr(L"Ship")) == L"\u8239";
        allPassed &= check(ok, "Language: a text is looked up by its English - the first of two lines stays, an "
                               "empty translation and an unknown text give the English pointer back, a third "
                               "column in front is not read, UTF-8 is read");
    }
    {
        const bool ok = std::wstring(tr(L"done in ")) == L"fertig in " && std::wstring(tr(L" contract")) == L" Auftrag" &&
                        std::wstring(tr(L"Line one\nLine two\tend")) == L"Zeile eins\nZeile zwei\tEnde" &&
                        std::wstring(tr(L"notes\\")) == L"Notizen\\" && std::wstring(tr(L"A\u00B7" L"B")) == L"A \u00B7 B" &&
                        Lang::unescaped(L"a\\qb\\") == L"a\\qb\\" && Lang::unescaped(L"\\s\\s") == L"  ";
        allPassed &= check(ok, "Language: \\s keeps a space at a text's end, \\n \\t \\\\ and \\u00B7 are read, a "
                               "backslash before anything else stands for itself");
    }
    {
        const wchar_t* ordered = L"%d of %ls";
        const wchar_t* kind = L"%d files";
        const wchar_t* percent = L"%.0f %% power";
        const wchar_t* digits = L"%.1f %% of %d";
        const std::vector<std::string> found = Lang::placeholders(L"%d %ls  %+.2f %% %lld %-8s 5 % x %n %1$s");
        const bool ok = tr(ordered) == ordered && tr(kind) == kind && tr(percent) == percent && tr(digits) == digits &&
                        std::wstring(tr(L"100 % sure")) == L"100 % sicher" &&
                        found == std::vector<std::string>{"d", "ls", "+.2f", "%%", "lld", "-8s", "%", "%n", "%$"};
        allPassed &= check(ok, "Language: a translation whose placeholders differ from its key's in kind, order, "
                               "flags, width or digits, or that loses a doubled percent sign, is not taken");
    }

    // ---- pointers stay good ----
    {
        const wchar_t* first = tr(L"Edit ship");
        Lang::use("Edit ship\tModifier le vaisseau\n", "fr");
        const wchar_t* second = tr(L"Edit ship");
        const wchar_t* english = L"Edit ship";
        Lang::none();
        const bool ok = std::wstring(first) == L"Schiff bearbeiten" && std::wstring(second) == L"Modifier le vaisseau" &&
                        tr(english) == english;
        allPassed &= check(ok, "Language: a text taken before a change of language still reads as it did after "
                               "two changes");
    }

    // ---- where the file is found ----
    {
        TempFolder folder("lang");
        const std::filesystem::path data = folder.path() / "data";
        const std::filesystem::path program = folder.path() / "program";
        writeFile(program / "lang" / "xx.tsv", "Edit ship\tprogram's\n");
        writeFile(program / "lang" / "yy.tsv", "Edit ship\tprogram's alone\n");
        writeFile(data / "lang" / "xx.tsv", "Edit ship\tdata's\nSettings\tdata's settings\n");
        Lang::Read read;
        const bool own = Lang::choose("xx", data, program, &read) && std::wstring(tr(L"Edit ship")) == L"data's" &&
                         read.texts == 2 && Lang::code() == "xx";
        const bool shipped = Lang::choose("yy", data, program) && std::wstring(tr(L"Edit ship")) == L"program's alone";
        const wchar_t* english = L"Edit ship";
        const bool missing = !Lang::choose("zz", data, program) && tr(english) == english && Lang::code().empty();
        Lang::choose("xx", data, program);
        const bool noPath = !Lang::choose("../data/lang/xx", data, program) && tr(english) == english &&
                            !Lang::choose("", data, program) && !Lang::choose("lang/xx", data, program);
        allPassed &= check(own && shipped && missing && noPath,
                           "Language: lang/<code>.tsv in the data folder is read before the one beside the "
                           "program; no file, or a code that is not a file name, leaves English" +
                               std::string(own ? "" : " (own)") + (shipped ? "" : " (shipped)") +
                               (missing ? "" : " (missing)") + (noPath ? "" : " (path)"));
        Lang::none();
    }
    // ---- what stands under a language file's name ----
    {
        TempFolder folder("lang_kinds");
        const std::filesystem::path data = folder.path() / "data";
        const std::filesystem::path program = folder.path() / "program";
        const wchar_t* english = L"Edit ship";
        writeFile(program / "lang" / "xx.tsv", "Edit ship\tprogram's\n");
        writeFile(data / "lang" / "de.tsv", "Edit ship\tdata's\n");
        // a folder where the data folder's file would be: the file beside the program is read
        std::error_code error;
        std::filesystem::create_directories(data / "lang" / "xx.tsv", error);
        const bool folderSkipped = Lang::choose("xx", data, program) && std::wstring(tr(english)) == L"program's";
        // a file of more megabytes than a language file has is not read
        writeFile(data / "lang" / "big.tsv", "Edit ship\tbig\n" + std::string(4u << 20, '#'));
        const bool bigSkipped = !Lang::choose("big", data, program) && tr(english) == english;
#ifndef _WIN32
        // a pipe: asked what it is before it is opened, so the start does not wait on it
        const bool piped = ::mkfifo((data / "lang" / "pipe.tsv").c_str(), 0600) == 0;
        const bool pipeSkipped = !piped || (!Lang::choose("pipe", data, program) && tr(english) == english);
#else
        const bool pipeSkipped = true;
#endif
        // names that are no code: letters of other scripts (on Windows outside the system's code page,
        // where converting the name would throw), a blank. Written as UTF-8 (u8): a wide name is converted
        // by the C locale's codecvt in GCC 11's libstdc++ (the Linux package's), which throws on them
        writeFile(data / "lang" / std::filesystem::path(u8"\u65E5\u672C\u8A9E.tsv"), "Edit ship\tx\n");
        writeFile(data / "lang" / std::filesystem::path(u8"\u0420\u0443\u0441\u0441\u043A\u0438\u0439.tsv"), "Edit ship\tx\n");
        writeFile(data / "lang" / "my file.tsv", "Edit ship\tx\n");
        std::vector<std::string> offered;
        bool threw = false;
        try {
            offered = Lang::available(data, program);
        } catch (...) {
            threw = true;
        }
        const bool codes = !threw && offered == std::vector<std::string>{"de", "xx"};
        Lang::none();
        allPassed &= check(folderSkipped && bigSkipped && pipeSkipped && codes,
                           "Language: a folder, a pipe or a file of many megabytes under a language file's name is "
                           "not read, and a file whose name is no code - letters of another script, a blank - is "
                           "not offered" +
                               std::string(folderSkipped ? "" : " (folder)") + (bigSkipped ? "" : " (size)") +
                               (pipeSkipped ? "" : " (pipe)") + (codes ? "" : threw ? " (names: thrown)" : " (names)"));
    }
    {
        // 200,000 keys made to fall on one place of the table: only as many are read as a catalogue can
        // have, so reading takes no longer than for any file
        std::string colliding;
        int lines = 0;
        for (char32_t lead = U'a'; lead <= U'j'; lead++) {
            for (char32_t middle = 0x4E00; middle <= 0x9FFF; middle++) {
                uint32_t hash = 2166136261u;
                hash = (hash ^ static_cast<uint32_t>(lead)) * 16777619u;
                hash = (hash ^ static_cast<uint32_t>(middle)) * 16777619u;
                const char32_t last = hash & 0xFFFFu;   // with it the hash's low 16 bits are zero
                if (last < 0x20 || (last >= 0xD800 && last <= 0xDFFF) || last >= 0xFFFE) continue;
                colliding += SCMiner::Chars::toUtf8(std::u32string{lead, middle, last}) + "\tx\n";
                lines++;
            }
        }
        const auto start = std::chrono::steady_clock::now();
        const Lang::Read read = Lang::use(colliding, "colliding");
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        Lang::none();
        allPassed &= check(lines > 150000 && read.texts > 0 && read.texts <= 20000 && took < 10.0,
                           "Language: of a file whose keys all fall on one place of the table no more are read "
                           "than a catalogue can have, and reading it does not hold the start");
    }
    {
        const std::string kept = Lang::configured();
        Lang::configure("selftest-no-such-file");
        const bool remembered = Lang::configured() == "selftest-no-such-file" && Lang::code().empty();
        Lang::configure("..\\x");
        bool refused = Lang::configured().empty();
        // nor a name Windows reads as a device, in any case
        for (const char* device : {"con", "NUL", "aux", "Prn", "com1", "LPT9"}) {
            Lang::configure(device);
            refused &= Lang::configured().empty() && !Lang::choose(device);
        }
        Lang::configure("com");
        const bool word = Lang::configured() == "com";
        Lang::configure(kept);
        Lang::none();
        allPassed &= check(remembered && refused && word,
                           "Language: region_config.txt's language is kept for the next save even without its file, "
                           "and not kept when it is no file name or the name of a device");
    }

#ifdef BEDROCK_DEV_TOOLS
    // ---- the pseudo language ----
    {
        Lang::usePseudo();
        const wchar_t* marked = tr(L"Settings");
        const wchar_t* again = tr(std::wstring(L"Settings").c_str());
        const wchar_t* empty = L"";
        const bool ok = Lang::pseudo() && std::wstring(marked) == L"\u00ABSettings\u00BB" && marked == again &&
                        tr(empty) == empty && std::wstring(tr(L"%d of %ls")) == L"\u00AB%d of %ls\u00BB";
        Lang::none();
        allPassed &= check(ok && std::wstring(marked) == L"\u00ABSettings\u00BB" && !Lang::pseudo(),
                           "Language: the pseudo language gives every text back between its marks, the same "
                           "pointer for the same text, and an empty text as it is");
    }
#endif

    // ---- a language file can never harm ----
    {
        // bytes of every kind: UTF-8 that is none, NULs, lone CRs, a BOM in the middle, a line of a megabyte
        // (read, and not taken: no text is that long), a text of 4096 signs (the longest that is taken) and
        // one of 4097, escapes cut off, lines of tabs alone, translations that would read other arguments,
        // and then bytes as they come
        std::string hostile = "Edit ship\t\xFF\xFE\xC0\x80 \xED\xA0\x80 \xF4\x90\x80\x80 \xE8\x88\n";
        hostile += std::string("Settings\tA") + '\0' + "B\n";
        hostile += "Rows\tR\rLine\tL\r\n\xEF\xBB\xBF" "Ore Finder\t\\u12\\\n\t\t\t\n\t\n";
        hostile += "done in\\s\t" + std::string(1 << 20, 'W') + "\n";
        hostile += "Open\t" + std::string(4096, 'W') + "\nShow\t" + std::string(4097, 'W') + "\n";
        hostile += "%d files\t%n\n%d of %ls\t%ls %d %ls\n%.0f %% power\t%.0f %% %s\nMin %d\t%999999999d\n"
                   "HEAD %d\t%*d\n%s at %.0f %%\t%1$s at %.0f %%\n%.1f m\t%.0f m\n%d slot%s\t%d slot%\n"
                   "%.0f %%\t%.0f %\n100 % sure\t100 %n sure\n";
        // a NUL in the key or in the translation: a text ends there for tr(), so nothing behind it may
        // count for the rule; a key that starts with one is no key
        hostile += std::string("%.2f SCU") + '\0' + "%ls\t%.2f SCU %ls\n";
        hostile += std::string("%d of %d\t%d von") + '\0' + " %d\n";
        hostile += std::string("{0} h ago\tvor") + '\0' + " {0} h\n";
        hostile += std::string(1, '\0') + "Close\tNo key\n";
        // line ends converted twice (CR CR LF): an empty translation stays empty, no CR hangs on a text
        hostile += "Cancel\t\r\r\nSave\tS\r\r\n";
        uint32_t seed = 12345;
        for (int i = 0; i < 200000; i++) {
            seed = seed * 1103515245u + 12345u;
            hostile += static_cast<char>(seed >> 16);
        }
        const auto start = std::chrono::steady_clock::now();
        const Lang::Read read = Lang::use(hostile, "hostile");
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        const wchar_t* keys[] = {L"Edit ship", L"Settings", L"Rows", L"Line", L"Ore Finder", L"done in "};
        bool readable = true;
        for (const wchar_t* key : keys) {
            const wchar_t* got = tr(key);
            readable &= got != nullptr && std::wcslen(got) <= 4096;
        }
        const wchar_t* formats[] = {L"%d files", L"%d of %ls", L"%.0f %% power", L"Min %d", L"HEAD %d",
                                    L"%s at %.0f %%", L"%.1f m", L"%d slot%s", L"%.0f %%",
                                    L"%.2f SCU", L"%d of %d", L"{0} h ago", L"Cancel", L"", L"done in ", L"Show"};
        bool kept = true;
        for (const wchar_t* format : formats) kept &= tr(format) == format;
        const bool whole = std::wcslen(tr(L"Open")) == 4096 && std::wstring(tr(L"Settings")) == L"A" &&
                           std::wstring(tr(L"Save")) == L"S";
        Lang::none();
        allPassed &= check(readable && kept && whole && took < 10.0,
                           "Language: a file of broken UTF-8, NULs, lone and doubled CRs, a line of a megabyte and "
                           "200,000 bytes as they come is read, every text it gives ends and is no longer than a "
                           "text may be, and no translation is taken that would read another argument or print one "
                           "in another form (" +
                               std::to_string(read.texts) + " taken, " + std::to_string(read.refused) + " refused)");
    }
    {
        // a translation longer than the buffer it is printed into: cut there, and the buffer ends where it is cut
        Lang::use("HEAD %d\tKOPF NUMMER %d MIT EINEM LANGEN NAMEN\n", "long");
        wchar_t buffer[16];
        std::fill(buffer, buffer + 16, L'#');
        const int written = std::swprintf(buffer, 16, tr(L"HEAD %d"), 2);
        bool ends = std::find(buffer, buffer + 16, L'\0') != buffer + 16;
#ifndef _WIN32
        // glibc 2.35 (Ubuntu 22.04, where the Linux package is built) leaves the buffer unended on a cut,
        // newer ones end it: the app prints every translated format through printInto, which ends it itself
        if (!ends) {
            wchar_t own[16];
            std::fill(own, own + 16, L'#');
            SCMiner::printInto(own, 16, tr(L"HEAD %d"), 2);
            ends = std::find(own, own + 16, L'\0') != own + 16;
        }
#endif
        // as the app prints it (printInto): the format once more in English, so the number is whole; what
        // fits is printed as translated; a value that is itself too long ends in an ellipsis
        Lang::use("HEAD %d\tLASERKOPF NUMMER %d\nMin %d\tMin. %d\nNovember\tELFTER MONAT DES JAHRES\n", "long");
        wchar_t number[16], fits[16], date[16];
        const bool whole = SCMiner::printInto(number, 16, tr(L"HEAD %d"), 12) == 7 && std::wstring(number) == L"HEAD 12";
        const bool translated = SCMiner::printInto(fits, 16, tr(L"Min %d"), 3) == 6 && std::wstring(fits) == L"Min. 3";
        const bool marked = SCMiner::printInto(date, 16, L"%d %ls, %02d:%02d", 4, tr(L"November"), 17, 42) < 0 &&
                            std::wstring(date) == L"4 ELFTER MONAT\u2026";
        Lang::none();
        // and with no language it is swprintf, a cut text too
        wchar_t library[8], own[8];
        std::fill(library, library + 8, L'#');
        std::fill(own, own + 8, L'#');
        const int byLibrary = std::swprintf(library, 8, L"HEAD %d", 123456);
        const int byOwn = SCMiner::printInto(own, 8, L"HEAD %d", 123456);
        const bool asBefore = byLibrary == byOwn && std::wmemcmp(library, own, 8) == 0;
        allPassed &= check(written < 0 && ends,
                           "Language: a translated format longer than its buffer is cut, and the buffer still ends "
                           "in it");
        allPassed &= check(whole && translated && marked && asBefore,
                           "Language: printed by the app, a translated format too long for its place comes in "
                           "English with its number whole, a value too long ends in an ellipsis, and with no "
                           "language the print is swprintf's" +
                               std::string(whole ? "" : " (number)") + (translated ? "" : " (fits)") +
                               (marked ? "" : " (ellipsis)") + (asBefore ? "" : " (plain)"));
    }

    // ---- what a lookup costs ----
    {
        std::string big;
        for (int i = 0; i < 2000; i++) {
            big += "Text number " + std::to_string(i) + " of the table\tText Nummer " + std::to_string(i) + "\n";
        }
        const wchar_t* hit = L"Text number 1234 of the table";
        const wchar_t* miss = L"Click a row for missing blueprints";
        const int rounds = 200000;
        const auto timed = [&](const wchar_t* text) {
            const auto start = std::chrono::steady_clock::now();
            size_t sum = 0;
            for (int i = 0; i < rounds; i++) sum += reinterpret_cast<size_t>(tr(text)) & 1;
            const auto took = std::chrono::steady_clock::now() - start;
            return static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(took).count() + sum * 0) /
                   rounds;
        };
        Lang::none();
        const double off = timed(hit);
        Lang::use(big, "big");
        const bool found = std::wstring(tr(hit)) == L"Text Nummer 1234" && tr(miss) == miss;
        const double in = timed(hit);
        const double out = timed(miss);
        Lang::none();
        char figures[160];
        std::snprintf(figures, sizeof(figures), "%.1f ns with no language, %.1f ns found and %.1f ns not found among 2000",
                      off, in, out);
        allPassed &= check(found && off < 2000.0 && in < 20000.0 && out < 20000.0,
                           std::string("Language: a lookup costs ") + figures);
    }

    // ---- a sentence with {0} {1}: its parts put in where the language wants them ----
    {
        using SCMiner::fill;
        const bool english = fill(L"{0} contracts from {1} outfits", {L"12", L"3"}) == L"12 contracts from 3 outfits" &&
                             fill(L"You set {0} on {1}{2}.", {L"Senior", L"4 Oct", L""}) == L"You set Senior on 4 Oct." &&
                             fill(L"{0} and {0}", {L"x"}) == L"x and x" && fill(L"{1} {5}", {L"a", L"b"}) == L"b {5}" &&
                             fill(L"{0}", {L"{1}"}) == L"{1}" && fill(L"{", {}) == L"{" && fill(L"{9", {}) == L"{9" &&
                             // a value that holds a slot of its own while the other value is there: a fill
                             // that puts value after value into the whole text would fill it in too
                             fill(L"{0} {1}", {L"{1}", L"x"}) == L"{1} x" && fill(L"{1} {0}", {L"x", L"{0}"}) == L"{0} x" &&
                             fill(L"{3}{2}", {L"a", L"b", L"c", L"d"}) == L"dc" &&
                             fill(nullptr, {L"x"}).empty();
        const Lang::Read read = Lang::use("{0} contracts from {1} outfits\t{1} Auftraggeber, {0} Auftr\u00E4ge\n"
                                          "{0} h ago\tvor {0} h\n"
                                          "{0} days ago\tvor ein paar Tagen\n"
                                          "{0} min ago\tvor {0} {1} min\n",
                                          "de");
        const bool moved = fill(tr(L"{0} contracts from {1} outfits"), {L"12", L"3"}) == L"3 Auftraggeber, 12 Auftr\u00E4ge" &&
                           fill(tr(L"{0} h ago"), {L"5"}) == L"vor 5 h";
        const bool refused = read.texts == 2 && read.refused == 2 &&
                             fill(tr(L"{0} days ago"), {L"3"}) == L"3 days ago" &&
                             fill(tr(L"{0} min ago"), {L"7"}) == L"7 min ago";
        Lang::none();
        const std::wstring filter = SCMiner::gui_detail::dialogFilter({{L"Bedrock notes (*.txt)", L"*.txt"}, {L"All files", L"*.*"}});
        const wchar_t old[] = L"Bedrock notes (*.txt)\0*.txt\0All files\0*.*\0";
        const bool filtered = filter.size() + 1 == sizeof(old) / sizeof(old[0]) &&
                              std::wmemcmp(filter.c_str(), old, filter.size() + 1) == 0;
        allPassed &= check(filtered, "Language: a file dialog's filter put together from its kinds is the one written "
                                     "out before, NULs and the closing NUL included");
        allPassed &= check(english && moved && refused && Lang::slots(L"{1} x {0} {0}") == std::vector<std::string>{"{0}", "{0}", "{1}"},
                           "Language: {0} {1} filled in by number, in the translation's order; a translation that "
                           "drops or adds one is not used; a value is never read for braces itself");
    }

    // ---- narrow texts of the app: English where they are made, the language where they are drawn ----
    {
        Lang::use("Contracts\tVertr\u00E4ge\nheavy\thoch\nPLANETS\tPLANETEN\nInstability\tInstabilit\u00E4t\n", "de");
        const std::string kind = SCMiner::walletKindOf("Contract completed");
        const std::string workload = SCMiner::refineryWorkloadName(2);
        const std::string heading = SCMiner::placeKindHeading(0);
        using SCMiner::gui_detail::shownW;
        const bool made = kind == "Contracts" && workload == "heavy" && heading == "PLANETS";
        const bool shown = shownW(kind) == L"Vertr\u00E4ge" && shownW(workload) == L"hoch" &&
                           shownW(heading) == L"PLANETEN" && shownW("Instability") == L"Instabilit\u00E4t" &&
                           shownW("Pyro") == L"Pyro" && shownW("") == L"";
        Lang::none();
        allPassed &= check(made && shown && shownW(kind) == L"Contracts",
                           "Language: a narrow text stays English where it is made (wallet kind, workload, place "
                           "heading) and is looked up where it is drawn; a name without a line stays as it is");
    }

    // ---- a narrow note put together around values: its English bytes where it is made, its whole
    // sentence where it is drawn ----
    {
        Lang::use("Line {0} is not a note heading\tZeile {0} ist keine Notiz\u00FCberschrift\n"
                  "Plugin list not available - {0}\tPlugin-Liste nicht verf\u00FCgbar - {0}\n"
                  "Server unreachable\tServer nicht erreichbar\nSent to UEX\tAn UEX gesendet\n1 row\t1 Zeile\n", "de");
        using SCMiner::gui_detail::shownW;
        const std::string note = SCMiner::englishNote("Line {0} is not a note heading", {"7"});
        const std::string nested = SCMiner::englishNote("Plugin list not available - {0}", {"Server unreachable"});
        const std::string row = std::string("Sent to UEX") + "  \xC2\xB7  " + "1 row";
        std::string sentence;
        std::vector<std::string> values;
        const bool made = note == "Line 7 is not a note heading" &&
                          nested == "Plugin list not available - Server unreachable" &&
                          Lang::noteParts(note, &sentence, &values) && sentence == "Line {0} is not a note heading" &&
                          values == std::vector<std::string>{"7"} && !Lang::noteParts("Line 7", nullptr, nullptr);
        const bool shown = shownW(note) == L"Zeile 7 ist keine Notiz\u00FCberschrift" &&
                           shownW(nested) == L"Plugin-Liste nicht verf\u00FCgbar - Server nicht erreichbar" &&
                           shownW(row) == L"An UEX gesendet  \u00B7  1 Zeile";
        Lang::none();
        allPassed &= check(made && shown && shownW(nested) == L"Plugin list not available - Server unreachable",
                           "Language: a narrow note put together around values keeps its English bytes where it is "
                           "made and is looked up as its whole sentence where it is drawn, a value that is a note of "
                           "its own as well; notes in a row each on their own");
    }

    Lang::back(before);
}

void checkLineBreaks(bool& allPassed) {
    namespace LineBreak = SCMiner::LineBreak;
    // ---- where a line breaks without a space (LineBreak.h) ----
    {
        // no CJK sign: a word stays whole, whatever its marks
        bool whole = true;
        for (const wchar_t* word : {L"Edit", L"(base", L"12 %)", L"«Settings»", L"a·b", L"–",
                                    L"Kläranlage,", L"Шахта", L"and/or", L"well-known…", L""}) {
            const std::vector<std::wstring> got = LineBreak::pieces(std::wstring(word));
            whole &= got.size() == 1 && got[0] == word;
        }
        // between ideographs and kana; not before a closing mark, not after an opening one
        const auto cut = [](const std::wstring& word) {
            std::wstring joined;
            for (const std::wstring& piece : LineBreak::pieces(word)) joined += (joined.empty() ? L"" : L"|") + piece;
            return joined;
        };
        const bool cjk = cut(L"开采矿石。") == L"开|采|矿|石。" &&
                         cut(L"激光（工具），好") ==
                             L"激|光|（工|具），|好" &&
                         cut(L"データ「石」") == L"デー|タ|「石」" &&
                         cut(L"使用Bedrock。") == L"使|用|Bedrock。" &&
                         cut(L"25%的矿") == L"25%|的|矿";
        // the straight quotes open and close; a combining mark, a variation selector and the half-width
        // voiced mark stay with their sign; half-width kana breaks like kana; no break beside a no-break
        // space, and the ideographic space starts no line; neither does an ellipsis, a hyphen or a slash
        const bool marks = cut(L"点击\"设置\"按钮") == L"点|击\"设|置\"按|钮" &&
                           cut(L"用'矿'好") == L"用'矿'好" &&
                           cut(L"か\u3099か") == L"か\u3099|か" && cut(L"字\uFE0F字") == L"字\uFE0F|字" &&
                           cut(L"字\u200D字") == L"字\u200D字" &&
                           cut(L"ｶﾞｽｸﾗｳﾄﾞ") == L"ｶﾞ|ｽ|ｸ|ﾗ|ｳ|ﾄﾞ" &&
                           cut(L"功率\u00A050\u00A0%") == L"功|率\u00A050\u00A0%" &&
                           cut(L"中文\u3000中文") == L"中|文\u3000|中|文" &&
                           cut(L"加载中…") == L"加|载|中…" && cut(L"等待……完成") == L"等|待……|完|成" &&
                           cut(L"米/秒") == L"米/|秒" && cut(L"A-级") == L"A-|级" && cut(L"东京〜大阪") == L"东|京〜|大|阪";
        // a sign beyond the BMP is never cut in two where wchar_t is 16 bits wide
        const std::u16string pair = u"字\U00020000\U00020001";
        const std::vector<std::u16string> pairs = LineBreak::pieces(pair);
        const bool surrogates = pairs.size() == 3 && pairs[1] == u"\U00020000" && pairs[2] == u"\U00020001";
        allPassed &= check(whole && cjk && marks && surrogates,
                           "Line breaks: a word without a CJK sign is never cut; one of ideographs or kana is cut "
                           "between its signs, not before a closing mark nor after an opening one, not before a "
                           "combining mark, not beside a no-break space, and never inside a surrogate pair" +
                               std::string(whole ? "" : " (whole)") + (cjk ? "" : " (cjk)") + (marks ? "" : " (marks)") +
                               (surrogates ? "" : " (pairs)"));
    }
    {
#ifdef _WIN32
        const GdiplusRun gdiplus;
        const bool started = gdiplus.started;
#else
        const bool started = true;
#endif
        bool fits = started, noSpace = started, noMark = started, english = started;
        int lines = 0;
        if (started) {
            Gdiplus::Bitmap picture(400, 200, PixelFormat32bppPARGB);
            Gdiplus::Graphics g(&picture);
            Gdiplus::FontFamily family(L"Segoe UI");
            Gdiplus::Font font(&family, 14.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            // a Chinese line with no space in it, in the room of its first seven signs: the eighth is a
            // comma, which starts no line, so a breaker that only counts signs fails here
            const std::wstring text = L"这块矿石太硬了，需要两把"
                                      L"激光一起开采（大约一半功率"
                                      L"）。";
            const float room = SCMiner::gui_detail::lineWidth(g, text.substr(0, 7), font) + 1.0f;
            const SCMiner::gui_detail::Fitted fit = SCMiner::gui_detail::fitLines(g, text, font, room);
            std::wstring joined;
            for (const std::wstring& row : SCMiner::gui_detail::fittedRows(fit)) {
                lines++;
                joined += row;
                fits &= SCMiner::gui_detail::lineWidth(g, row, font) <= room;
                noMark &= !row.empty() && !LineBreak::closes(static_cast<char32_t>(row[0])) &&
                          !LineBreak::opens(static_cast<char32_t>(row.back()));
            }
            noSpace = joined == text;
            // an English one breaks between its words as ever
            const std::wstring words = L"Back away to near 12 meters, then set laser power near 40 %";
            const SCMiner::gui_detail::Fitted plain =
                SCMiner::gui_detail::fitLines(g, words, font, SCMiner::gui_detail::lineWidth(g, words, font) / 2.0f);
            std::wstring again;
            for (const std::wstring& row : SCMiner::gui_detail::fittedRows(plain)) again += (again.empty() ? L"" : L" ") + row;
            english = again == words && plain.text.find(L'\n') != std::wstring::npos;
        }
        allPassed &= check(fits && noSpace && noMark && english && lines >= 3,
                           "Line breaks: fitLines breaks a Chinese line with no space between its signs, every line "
                           "in its room, none starting with a closing mark, no space put in (" +
                               std::to_string(lines) + " lines); an English one still between its words");
    }
}

void checkLanguageFaces(bool& allPassed) {
    // ---- the faces a language's words are drawn in (GuiInternal.cpp, facesFor) ----
    using SCMiner::gui_detail::Face;
    using SCMiner::gui_detail::facesFor;
    using Faces = std::vector<std::wstring>;
    const Faces numeral = {L"Bahnschrift", L"Segoe UI", L"DejaVu Sans Condensed", L"DejaVu Sans"};
    const Faces text = {L"Segoe UI", L"DejaVu Sans", L"Liberation Sans"};
    const Faces mark = {L"Segoe UI Semibold", L"Segoe UI", L"DejaVu Sans", L"Liberation Sans"};
    const Faces light = {L"Bahnschrift Light", L"Bahnschrift", L"Segoe UI Light", L"DejaVu Sans Condensed",
                         L"DejaVu Sans"};
    // English, and a language whose letters those faces hold, as they always were
    bool english = true;
    for (const char* code : {"", "de", "fr", "pt-BR", "ru", "pseudo", "zhx", "jam"}) {
        english &= facesFor(code, Face::Numeral) == numeral && facesFor(code, Face::Text) == text &&
                   facesFor(code, Face::Mark) == mark && facesFor(code, Face::LightNumeral) == light;
    }
    // Chinese, Japanese, Korean: their own faces first for words, the English list after them; figures
    // as ever
    const auto leads = [&](const char* code, Face face, const wchar_t* first, const Faces& english) {
        const Faces got = facesFor(code, face);
        return got.size() > english.size() && got.front() == first &&
               Faces(got.end() - (long)english.size(), got.end()) == english;
    };
    const bool cjk = leads("zh-CN", Face::Text, L"Microsoft YaHei UI", text) &&
                     leads("zh", Face::Mark, L"Microsoft YaHei UI", mark) &&
                     leads("zh-TW", Face::Text, L"Microsoft JhengHei UI", text) &&
                     leads("zh-Hant", Face::Text, L"Microsoft JhengHei UI", text) &&
                     leads("ja", Face::Text, L"Yu Gothic UI", text) && leads("ko", Face::Mark, L"Malgun Gothic", mark) &&
                     facesFor("zh-CN", Face::Numeral) == numeral && facesFor("ja", Face::LightNumeral) == light;
    // a code written with an underscore or in other case is the same language: its faces and its name
    const bool written = facesFor("zh_CN", Face::Text) == facesFor("zh-CN", Face::Text) &&
                         facesFor("ZH_tw", Face::Mark) == facesFor("zh-TW", Face::Mark) &&
                         facesFor("ja_JP", Face::Text) == facesFor("ja", Face::Text) &&
                         facesFor("ko_KR", Face::Text) == facesFor("ko", Face::Text) &&
                         SCMiner::Lang::nameOf("zh_CN") == SCMiner::Lang::nameOf("zh-CN") &&
                         SCMiner::Lang::nameOf("zh-cn") == L"\u7B80\u4F53\u4E2D\u6587" &&
                         SCMiner::Lang::nameOf("pt_br") == SCMiner::Lang::nameOf("pt-BR") &&
                         SCMiner::Lang::nameOf("DE") == L"Deutsch" && SCMiner::Lang::nameOf("zh") == L"zh" &&
                         SCMiner::Lang::nameOf("de_x") == L"de_x";
    allPassed &= check(english && cjk && written,
                       "Fonts: English and the languages Segoe UI holds keep the faces they always had; Chinese, "
                       "Japanese and Korean words take their own faces first, figures stay in Bahnschrift; a code "
                       "written with an underscore or in other case has the same faces and the same name");
}

void checkDecimalPoint(bool& allPassed) {
    // Figures are read, written and parsed with a decimal point whatever the
    // system's language: on Linux, Qt takes the C library's locale from the
    // environment, and under LANG=de_DE.UTF-8 64.16 parses as 64 and a
    // crafted laser's 12.4 per cent as 12 (linux_app.cpp).
    {
        char text[32];
        std::snprintf(text, sizeof(text), "%.2f", 64.16);
        allPassed &= check(std::strtod("64.16", nullptr) == 64.16 && std::atof("12.4") == 12.4 &&
                               std::string(text) == "64.16",
                           "figures go with a decimal point, whatever the system's language (got " + std::string(text) +
                               ")");
    }
}

// ---- language files from the server (LangFeed.h) ----
namespace {

namespace Feed = SCMiner::LangFeed;

// A language file as the server would offer it, signed with the test key
struct Offered {
    std::string file, signature;
    Feed::Entry entry;
};

Offered offered(const std::string& code, const std::string& date, const std::string& file,
                const char* signNamespace = Feed::SIG_NAMESPACE) {
    Offered o;
    o.file = file;
    o.signature = SCMiner::Plugins::signatureIn(Feed::signedText(code, date, file),
                                                SCMiner::Plugins::testSeed(), signNamespace);
    o.entry = Feed::Entry{code, date, code + ".tsv", code + ".tsv.sig", file.size(), SCMiner::GameFiles::sha256(file)};
    return o;
}

std::string datedFile(const std::string& date, const std::string& text) {
    return "# Date: " + date + "\nEdit ship\t" + text + "\n";
}

std::string indexOf(const Offered& o) {
    return "{\"languages\": [{\"code\": \"" + o.entry.code + "\", \"date\": \"" + o.entry.date + "\", \"file\": \"" +
           o.entry.file + "\", \"sig\": \"" + o.entry.sig + "\", \"size\": " + std::to_string(o.entry.size) +
           ", \"sha256\": \"" + o.entry.sha256 + "\"}]}";
}

// A server folder held in memory, https://x/lang/; what was asked for noted
struct Server {
    std::map<std::string, std::string> files;
    std::vector<std::string> asked;
    void offer(const Offered& o) {
        files["https://x/lang/index.json"] = indexOf(o);
        files["https://x/lang/" + o.entry.file] = o.file;
        files["https://x/lang/" + o.entry.sig] = o.signature;
    }
    Feed::Fetch fetch() {
        return [this](const std::string& url, std::size_t cap, std::string& body, std::string& why) {
            asked.push_back(url);
            const auto found = files.find(url);
            if (found == files.end() || found->second.size() > cap) {
                why = "not there";
                return false;
            }
            body = found->second;
            return true;
        };
    }
};

void setVariable(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value != nullptr ? value : "");
#else
    if (value != nullptr) ::setenv(name, value, 1);
    else ::unsetenv(name);
#endif
}

void checkLangFeedSignature(bool& allPassed, const std::vector<SCMiner::Plugins::Key>& keys) {
    namespace P = SCMiner::Plugins;
    const std::string date = "2026-12-24 13:38";
    const std::string body = datedFile(date, "Schiff bearbeiten");
    const Offered good = offered("de", date, body);
    const auto refused = [&](const Feed::Entry& entry, const std::string& file, const std::string& signature) {
        return !Feed::refusal(entry, file, signature, keys).empty();
    };
    allPassed &= check(Feed::signedText("zh-CN", date, "abc") ==
                           "Bedrock language 1\ncode zh-CN\ndate 2026-12-24 13:38\nsha512 "
                           "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
                           "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f\n",
                       "Language feed: the signed text is the four lines of the contract, byte for byte");
    // ...and one made by ssh-keygen -Y sign -n bedrock-language -O hashalg=sha512 (a throwaway key)
    const P::Key sshKey = {0xab, 0x81, 0xd2, 0xef, 0x7a, 0xf0, 0xa1, 0xc4, 0x1f, 0xee, 0x0a, 0x29, 0x8b, 0x62, 0xae,
                           0xc9, 0x32, 0xa7, 0xd9, 0x03, 0xe8, 0xd7, 0x8c, 0xa0, 0x95, 0x53, 0x55, 0xe5, 0xe2, 0x51,
                           0x57, 0xe3};
    const std::string sshSignature =
        "-----BEGIN SSH SIGNATURE-----\n"
        "U1NIU0lHAAAAAQAAADMAAAALc3NoLWVkMjU1MTkAAAAgq4HS73rwocQf7gopi2KuyTKn2Q\n"
        "Po14yglVNV5eJRV+MAAAAQYmVkcm9jay1sYW5ndWFnZQAAAAAAAAAGc2hhNTEyAAAAUwAA\n"
        "AAtzc2gtZWQyNTUxOQAAAEDkAqAv4ynXJIqXZc7/s1IyBpYBexcA2P8wjN9qIcgMrASIe7\n"
        "8huG+wf6yGGasH91V5CkBPSG6LfXg823oPvmoD\n"
        "-----END SSH SIGNATURE-----\n";
    allPassed &= check(Feed::refusal(good.entry, good.file, good.signature, keys).empty() &&
                           Feed::refusal(good.entry, good.file, sshSignature, {sshKey}).empty() &&
                           refused(good.entry, good.file, sshSignature) && refused(good.entry, good.file, ""),
                       "Language feed: a file signed with a trusted key is taken, one by ssh-keygen too; an unknown "
                       "key or no signature is refused");
    {
        std::string changed = body;
        changed[changed.size() - 2] ^= 1;
        Feed::Entry asSent = good.entry;
        asSent.sha256 = SCMiner::GameFiles::sha256(changed);
        allPassed &= check(refused(asSent, changed, good.signature),
                           "Language feed: one changed byte is refused by the signature, the index matching it or not");
    }
    {
        Feed::Entry size = good.entry, hash = good.entry;
        size.size += 1;
        hash.sha256 = SCMiner::GameFiles::sha256("another");
        allPassed &= check(refused(size, good.file, good.signature) && refused(hash, good.file, good.signature),
                           "Language feed: a file whose size or sha256 is not the index's is refused");
    }
    {
        const Offered plugin = offered("de", date, body, "bedrock-plugin");
        allPassed &= check(refused(plugin.entry, plugin.file, plugin.signature) &&
                               !P::signedBy("0123abcd  main.lua\n", good.signature, keys),
                           "Language feed: a signature of another namespace is refused, and a language file's passes "
                           "for no plugin");
    }
    {
        Feed::Entry french = good.entry;
        french.code = "fr";
        allPassed &= check(refused(french, good.file, good.signature),
                           "Language feed: a file signed for another language is refused");
    }
    {
        const Offered later = offered("de", "2026-12-24 13:39", body);
        allPassed &= check(refused(later.entry, later.file, later.signature),
                           "Language feed: a file whose # Date: line is not the signed date is refused");
    }
    {
        const Offered row = offered("de", date, body + "%d files\t%s Dateien\n");
        allPassed &= check(refused(row.entry, row.file, row.signature),
                           "Language feed: one row Bedrock cannot use refuses the whole file");
    }
}

void checkLangFeedIndex(bool& allPassed) {
    const std::string one =
        "{\"code\": \"zh-CN\", \"date\": \"2026-12-24 13:38\", \"file\": \"zh-CN.tsv\", \"sig\": \"zh-CN.tsv.sig\", "
        "\"size\": 12, \"sha256\": \"" + std::string(64, 'a') + "\", \"new\": [1]}";
    const auto with = [&one](const std::string& from, const std::string& to) {
        std::string other = one;
        other.replace(other.find(from), from.size(), to);
        return other;
    };
    const auto read = [](const std::string& list, std::size_t* count) {
        std::vector<Feed::Entry> entries;
        std::string why;
        const bool ok = Feed::readIndex("{\"languages\": [" + list + "], \"more\": 1}", entries, why);
        if (count != nullptr) *count = entries.size();
        return ok;
    };
    std::size_t count = 0;
    const std::string mixed = one + "," + with("zh-CN\"", "../x\"") + "," + with("13:38", "13.38") + "," +
                              with("\"zh-CN.tsv\"", "\"../zh-CN.tsv\"") + "," +
                              with("\"zh-CN.tsv.sig\"", "\"https://y/s\"") + "," + with("12,", "5000000,") + ",7";
    const bool passed = read(mixed, &count) && count == 1;
    std::string many = one;
    for (int i = 1; i < 64; i++) many += "," + one;
    const bool entries = read(many, &count) && count == 64 && !read(many + "," + one, nullptr);
    const bool bytes = !read(one + std::string(64u << 10, ' '), nullptr);
    std::vector<Feed::Entry> none;
    std::string why;
    const bool notIndex = !Feed::readIndex("{\"plugins\": []}", none, why) && !Feed::readIndex("<html>", none, why);
    allPassed &= check(passed && entries && bytes && notIndex,
                       "Language feed: the index - unknown keys and entries out of form passed over; more than 64 "
                       "entries or 64 KB, or no list of languages, refused" +
                           std::string(passed ? "" : " (form)") + (entries ? "" : " (entries)") +
                           (bytes ? "" : " (bytes)") + (notIndex ? "" : " (no index)"));
}

void checkLangFeedChoice(bool& allPassed, const std::vector<SCMiner::Plugins::Key>& keys) {
    using From = Feed::File::From;
    TempFolder folder("lang_feed_choice");
    const std::filesystem::path data = folder.path() / "data", program = folder.path() / "program";
    const std::filesystem::path own = data / "lang" / "xx.tsv", shipped = program / "lang" / "xx.tsv",
                                feed = data / "lang" / "feed" / "xx.tsv";
    const auto put = [&](const std::string& date, const char* text) {
        const Offered o = offered("xx", date, datedFile(date, text));
        writeFile(feed, o.file);
        writeFile(feed.string() + ".sig", o.signature);
    };
    const auto from = [&](std::string* why = nullptr) { return Feed::fileFor("xx", data, program, keys, why).from; };
    const bool none = from() == From::None;
    put("2026-12-24 13:38", "feed");
    const bool feedAlone = from() == From::Feed;
    writeFile(shipped, datedFile("2026-12-24 13:37", "program"));
    const bool newerFeed = from() == From::Feed;
    writeFile(shipped, datedFile("2026-12-24 13:39", "program"));
    const bool newerProgram = from() == From::Program;
    writeFile(shipped, datedFile("2026-12-24 13:38", "program"));
    const bool tie = from() == From::Program;
    writeFile(shipped, "Edit ship\tprogram\n");
    const bool undated = from() == From::Feed;
    allPassed &= check(none && feedAlone && newerFeed && newerProgram && tie && undated,
                       "Language feed: the newer of the taken file and the program's by their # Date: lines - no "
                       "line is the oldest, a tie the program's" +
                           std::string(newerFeed && feedAlone ? "" : " (feed)") + (newerProgram ? "" : " (program)") +
                           (tie ? "" : " (tie)") + (undated ? "" : " (undated)"));
    writeFile(own, "Edit ship\town\n");
    const bool ownWins = from() == From::Own;
    std::filesystem::remove(own);
    allPassed &= check(ownWins, "Language feed: the player's own lang/<code>.tsv wins over both, dated or not");
    writeFile(feed, datedFile("2026-12-24 13:38", "changed"));
    std::string why;
    const bool broken = from(&why) == From::Program && !why.empty();
    allPassed &= check(broken, "Language feed: a taken file whose signature no longer holds is passed over, and why "
                               "is said");
}

// The rows of the taken file and the program's together, as choose() reads what fileFor gives it
void checkLangFeedRows(bool& allPassed, const std::vector<SCMiner::Plugins::Key>& keys) {
    namespace Lang = SCMiner::Lang;
    using SCMiner::tr;
    TempFolder folder("lang_feed_rows");
    const std::filesystem::path data = folder.path() / "data", program = folder.path() / "program";
    const std::string earlier = "2026-12-24 13:38", later = "2026-12-25 08:00";
    const auto put = [&](const std::string& feedDate, const std::string& feedRows, const std::string& programDate,
                         const std::string& programRows) {
        const Offered o = offered("xx", feedDate, "# Date: " + feedDate + "\n" + feedRows);
        writeFile(data / "lang" / "feed" / "xx.tsv", o.file);
        writeFile(data / "lang" / "feed" / "xx.tsv.sig", o.signature);
        writeFile(program / "lang" / "xx.tsv", "# Date: " + programDate + "\n" + programRows);
    };
    const auto read = [&] {
        const Feed::File file = Feed::fileFor("xx", data, program, keys);
        Lang::use(file.bytes, "xx", file.under);
        return file;
    };
    const auto is = [](const wchar_t* english, const wchar_t* shown) { return std::wstring(tr(english)) == shown; };

    put(later, "Edit ship\tfeed\n", earlier, "Edit ship\tprogram\nSettings\tprogram's alone\n");
    read();
    const bool programKept = is(L"Settings", L"program's alone");
    put(earlier, "Edit ship\tfeed\nSettings\tfeed's alone\n", later, "Edit ship\tprogram\n");
    read();
    allPassed &= check(programKept && is(L"Settings", L"feed's alone"),
                       "Language feed: a text only the older of the two files has a row for is taken from it, the "
                       "program's or the server's");
    put(later, "Edit ship\tfeed\n", earlier, "Edit ship\tprogram\n");
    const Feed::File newerFeed = read();
    const bool feedRow = is(L"Edit ship", L"feed") && newerFeed.date == later;
    put(earlier, "Edit ship\tfeed\n", later, "Edit ship\tprogram\n");
    const Feed::File newerProgram = read();
    allPassed &= check(feedRow && is(L"Edit ship", L"program") && newerProgram.date == later,
                       "Language feed: a text both files have takes the newer file's row, and the date is the newer's");
    put(earlier, "Edit ship\tfeed\n", earlier, "Edit ship\tprogram\n");
    read();
    allPassed &= check(is(L"Edit ship", L"program"),
                       "Language feed: of two files of the same date the program's rows are taken");
    put(earlier, "Edit ship\tfeed\n%d files\t%d Dateien\n", later, "Edit ship\t\n%d files\t%s Dateien\n");
    read();
    allPassed &= check(is(L"Edit ship", L"feed") && is(L"%d files", L"%d Dateien"),
                       "Language feed: an empty row or one that cannot be used in the newer file leaves the older's "
                       "translation");
    put(later, "Edit ship\tfeed\nSettings\tfeed's\n", earlier, "Edit ship\tprogram\nSettings\tprogram's\n");
    writeFile(data / "lang" / "xx.tsv", "Edit ship\town\n");
    read();
    const wchar_t* settings = L"Settings";
    allPassed &= check(is(L"Edit ship", L"own") && tr(settings) == settings,
                       "Language feed: the player's own file is read alone - no row of the other two");
    {
        // 15,000 texts each, none in both
        std::string first, second;
        for (int i = 0; i < 15000; i++) {
            first += "a" + std::to_string(i) + "\tx\n";
            second += "b" + std::to_string(i) + "\tx\n";
        }
        const Lang::Read both = Lang::use(first, "xx", second);
        allPassed &= check(both.texts == 20000 && is(L"b4999", L"x") && is(L"b5000", L"b5000"),
                           "Language feed: no more texts are read of two files together than of one");
    }
    Lang::none();
}

// Lang's own calls (the app's trusted keys: the test key in developer builds alone)
void checkLangFeedInUse(bool& allPassed) {
    namespace Lang = SCMiner::Lang;
    TempFolder folder("lang_feed_use");
    const std::filesystem::path data = folder.path() / "data", program = folder.path() / "program";
    const Offered o = offered("yy", "2026-12-24 13:38",
                              "# Translated by: Feed\n" + datedFile("2026-12-24 13:38", "from the server"));
    const wchar_t* english = L"Edit ship";
    // (changed after signing: neither chosen nor offered)
    writeFile(data / "lang" / "feed" / "zz.tsv", datedFile("2026-12-24 13:38", "changed"));
    writeFile(data / "lang" / "feed" / "zz.tsv.sig", o.signature);
    const bool brokenUnused = !Lang::choose("zz", data, program) && SCMiner::tr(english) == english;
    writeFile(data / "lang" / "feed" / "yy.tsv", o.file);
    writeFile(data / "lang" / "feed" / "yy.tsv.sig", o.signature);
#ifdef BEDROCK_DEV_TOOLS
    bool used = Lang::choose("yy", data, program) && std::wstring(SCMiner::tr(english)) == L"from the server" &&
                Lang::available(data, program) == std::vector<std::string>{"yy"} &&
                Lang::translatorOf("yy", data, program) == L"Feed";
    // ...over an older one beside the program: its own rows stay, the translator is the newer file's
    writeFile(program / "lang" / "yy.tsv",
              "# Translated by: Program\n" + datedFile("2026-12-23 09:00", "shipped") + "Settings\tshipped\n");
    used = used && Lang::choose("yy", data, program) && std::wstring(SCMiner::tr(english)) == L"from the server" &&
           std::wstring(SCMiner::tr(L"Settings")) == L"shipped" &&
           Lang::translatorOf("yy", data, program) == L"Feed";
#else
    const bool used = !Lang::choose("yy", data, program) && SCMiner::tr(english) == english &&
                      Lang::available(data, program).empty() && Lang::translatorOf("yy", data, program).empty();
#endif
    Lang::none();
    allPassed &= check(used && brokenUnused,
                       "Language feed: a taken file is chosen with the program's rows under it, offered, and thanks "
                       "its translator - one signed with the test key in a developer build alone, one changed after "
                       "signing by none");
}

void checkLangFeedLook(bool& allPassed, const std::vector<SCMiner::Plugins::Key>& keys) {
    TempFolder folder("lang_feed_look");
    const std::filesystem::path data = folder.path() / "data", program = folder.path() / "program";
    const std::filesystem::path feed = data / "lang" / "feed" / "de.tsv";
    const std::string date = "2026-12-24 13:38";
    writeFile(program / "lang" / "de.tsv", datedFile(date, "program"));
    Server server;
    const auto look = [&](const char* code = "de") {
        server.asked.clear();
        return Feed::look("https://x/lang/index.json", code, data, program, keys, server.fetch());
    };
    const auto says = [](const Feed::Outcome& out, const char* part) {
        return out.lines.size() == 1 && out.lines[0].find(part) != std::string::npos;
    };
    bool notNewer = true;
    for (const char* stale : {"2026-12-24 13:38", "2026-12-23 09:00"}) {
        server.offer(offered("de", stale, datedFile(stale, "server")));
        const Feed::Outcome out = look();
        notNewer = notNewer && out.taken.empty() && says(out, "up to date") && server.asked.size() == 1 &&
                   !std::filesystem::exists(feed);
    }
    allPassed &= check(notNewer, "Language feed: a file of an older or the same date is not fetched");
    const Offered newer = offered("de", "2026-12-25 08:00", datedFile("2026-12-25 08:00", "server"));
    server.offer(newer);
    const Feed::Outcome taken = look();
    const Feed::Outcome again = look();
    allPassed &= check(taken.taken == "2026-12-25 08:00" && taken.inUseNextStart &&
                           says(taken, "de 2026-12-25 08:00: taken, in use from the next start") &&
                           readFile(feed) == newer.file && readFile(feed.string() + ".sig") == newer.signature &&
                           again.taken.empty() && says(again, "up to date") &&
                           readFile(program / "lang" / "de.tsv") == datedFile(date, "program") &&
                           !std::filesystem::exists(data / "lang" / "de.tsv"),
                       "Language feed: a newer file is written to lang/feed with its signature, once; no other file "
                       "is touched");
    // what fails changes nothing
    Offered bad = offered("de", "2026-12-26 08:00", datedFile("2026-12-26 08:00", "bad"));
    bad.signature = newer.signature;
    server.offer(bad);
    const Feed::Outcome refused = look();
    server.files.erase("https://x/lang/de.tsv");
    const Feed::Outcome missing = look();
    server.files.clear();
    const Feed::Outcome noList = look();
    const Feed::Outcome noCode = (server.offer(newer), look("fr"));
    allPassed &= check(says(refused, "de 2026-12-26 08:00: refused - ") && says(missing, "not fetched") &&
                           says(noList, "list not available") && says(noCode, "fr: the server has no file") &&
                           readFile(feed) == newer.file && readFile(feed.string() + ".sig") == newer.signature,
                       "Language feed: a refused file, a failed request or a language the server lacks says so and "
                       "changes nothing");
    // the player's own file stays in use, and the taken one is not asked for again
    writeFile(data / "lang" / "de.tsv", "Edit ship\tmine\n");
    server.offer(offered("de", "2026-12-27 08:00", datedFile("2026-12-27 08:00", "server")));
    const Feed::Outcome besides = look();
    const Feed::Outcome nothing = look();
    allPassed &= check(besides.taken == "2026-12-27 08:00" && !besides.inUseNextStart &&
                           says(besides, "your own lang/de.tsv stays in use") && nothing.taken.empty() &&
                           server.asked.size() == 1 && readFile(data / "lang" / "de.tsv") == "Edit ship\tmine\n",
                       "Language feed: beside the player's own file a newer one is taken once and said not to be in "
                       "use");
}

// ---- Settings' list of the server's languages ----

// Several languages in the fake server's index
void offerAll(Server& server, const std::vector<Offered>& all) {
    std::string list;
    for (const Offered& o : all) {
        const std::string one = indexOf(o);
        const std::size_t open = one.find('[') + 1;
        list += (list.empty() ? "" : ", ") + one.substr(open, one.rfind(']') - open);
        server.files["https://x/lang/" + o.entry.file] = o.file;
        server.files["https://x/lang/" + o.entry.sig] = o.signature;
    }
    server.files["https://x/lang/index.json"] = "{\"languages\": [" + list + "]}";
}

void checkLangListChips(bool& allPassed) {
    using Codes = std::vector<std::string>;
    const auto gui = std::make_unique<SCMiner::MinerGUI>();
    gui->setLanguages({"de", "zh-CN"}, "de");
    gui->setServerLanguages({"fr", "de", "zh_cn", "en", "pseudo", "es", "fr"});
    const bool merged = gui->languagesOffered() == Codes{"de", "es", "fr", "zh-CN"} && gui->languageOnServer("es") &&
                        gui->languageOnServer("fr") && !gui->languageOnServer("de") &&
                        !gui->languageOnServer("zh-CN") && gui->languageChosen() == "de";
    gui->setServerLanguages({"it"});
    const bool replaced = gui->languagesOffered() == Codes{"de", "it", "zh-CN"} && !gui->languageOnServer("fr");
    gui->setLanguages({}, std::string());
    gui->setServerLanguages({"fr"});
    const bool alone = gui->languagesOffered() == Codes{"fr"};
    allPassed &= check(merged && replaced && alone,
                       "Language list: Settings offers the server's languages there is no file of in the codes' "
                       "order, each once, English left to its own first chip");
}

void checkLangListAsking(bool& allPassed, const std::vector<SCMiner::Plugins::Key>& keys) {
    using Ask = Feed::Ask;
    const std::string url = "https://x/lang/index.json";
    const auto start = std::chrono::steady_clock::now();
    Feed::Schedule s;
    const auto next = [&](const std::string& address, bool updateCheck, const char* code, bool shown, int minute) {
        return Feed::nextAsk(s, start + std::chrono::minutes(minute), std::chrono::minutes(60), address, updateCheck,
                             code, shown);
    };
    s.picked = "fr";
    bool nothing = next("", true, "de", true, 0) == Ask::Nothing && next(url, false, "de", true, 0) == Ask::Nothing;
    s = Feed::Schedule{};
    nothing = nothing && next("", true, "", true, 0) == Ask::Nothing && next(url, false, "", true, 0) == Ask::Nothing &&
              next(url, true, "", false, 0) == Ask::Nothing && next(url, true, "en", false, 0) == Ask::Nothing;
    allPassed &= check(nothing, "Language list: nothing is asked without the server's address or with update checks "
                                "off, nor with English chosen while Settings does not show the languages");

    TempFolder folder("lang_list_ask");
    const std::filesystem::path data = folder.path() / "data", program = folder.path() / "program";
    const std::string date = "2026-12-24 13:38";
    Server server;
    offerAll(server, {offered("de", date, datedFile(date, "de")), offered("fr", date, datedFile(date, "fr"))});
    const auto run = [&](const char* code, bool shown, int minute) {
        const Ask ask = next(url, true, code, shown, minute);
        if (ask != Ask::Nothing) {
            Feed::answered(s, Feed::request(ask, s, url, code, data, program, keys, server.fetch()));
        }
        return ask;
    };
    const auto indexAsked = [&] { return std::count(server.asked.begin(), server.asked.end(), url); };
    const bool english = run("", true, 0) == Ask::Index && s.listed.size() == 2 && run("", true, 59) == Ask::Nothing &&
                         server.asked.size() == 1 && run("", true, 60) == Ask::Index && server.asked.size() == 2;
    const bool later = run("de", false, 61) == Ask::ChosenFile && indexAsked() == 2 && server.asked.size() == 4 &&
                       std::filesystem::exists(data / "lang" / "feed" / "de.tsv") && run("de", true, 62) == Ask::Nothing;
    s = Feed::Schedule{};
    server.asked.clear();
    const bool shared = run("de", false, 0) == Ask::Index && s.listed.size() == 2 && run("de", true, 1) == Ask::Nothing &&
                        indexAsked() == 1;
    server.files.clear();
    const bool kept = run("de", true, 60) == Ask::Index && s.listed.size() == 2;
    allPassed &= check(english && later && shared && kept,
                       "Language list: one index for the feed and Settings, at most once an hour; a language chosen "
                       "since takes its file from it, a failed request keeps it" +
                           std::string(english ? "" : " (english)") + (later ? "" : " (later)") +
                           (shared ? "" : " (shared)") + (kept ? "" : " (kept)"));
}

void checkLangListPick(bool& allPassed, const std::vector<SCMiner::Plugins::Key>& keys) {
    using Taken = Feed::Taken;
    TempFolder folder("lang_list_pick");
    const std::filesystem::path data = folder.path() / "data", program = folder.path() / "program";
    const std::filesystem::path file = data / "lang" / "feed" / "xx.tsv";
    const std::string date = "2026-12-24 13:38", later = "2026-12-24 13:39";
    const Offered good = offered("xx", date, "# Translated by: Feed\n" + datedFile(date, "picked"));
    Server server;
    const auto pick = [&](const Offered& o, const std::filesystem::path& into) {
        offerAll(server, {o});
        return Feed::takePicked("https://x/lang/index.json", {o.entry}, "xx", into, program, keys, server.fetch());
    };
    const auto refused = [&](const Offered& o) {
        const Feed::Outcome out = pick(o, data);
        return out.result == Taken::Refused && out.taken.empty() && !std::filesystem::exists(file) &&
               !std::filesystem::exists(file.string() + ".sig");
    };
    Offered byte = good;
    byte.file[byte.file.size() - 2] ^= 1;
    byte.entry.sha256 = SCMiner::GameFiles::sha256(byte.file);
    Offered signature = good;
    signature.signature = offered("xx", date, datedFile(date, "other")).signature;
    Offered indexDate = good;
    indexDate.entry.date = later;
    const bool checks = refused(byte) && refused(signature) && refused(indexDate) &&
                        refused(offered("xx", later, datedFile(date, "picked")));
    Offered gone = good;
    gone.entry.file = "gone.tsv";
    offerAll(server, {good});
    const bool notFetched =
        Feed::takePicked("https://x/lang/index.json", {gone.entry}, "xx", data, program, keys, server.fetch()).result ==
            Taken::NotFetched &&
        Feed::takePicked("https://x/lang/index.json", {}, "xx", data, program, keys, server.fetch()).result ==
            Taken::NotFetched &&
        !std::filesystem::exists(file);
    writeFile(folder.path() / "blocked", "a file where the folder should be");
    const bool notWritten = pick(good, folder.path() / "blocked").result == Taken::NotWritten;
    const Feed::Outcome taken = pick(good, data);
#ifdef BEDROCK_DEV_TOOLS
    const bool thanked = taken.translator == L"Feed";
#else
    const bool thanked = taken.translator.empty();
#endif
    allPassed &= check(checks && notFetched && notWritten && taken.result == Taken::Yes && taken.taken == date &&
                           thanked && readFile(file) == good.file && readFile(file.string() + ".sig") == good.signature,
                       "Language list: a picked language's file is written only when every check holds - a changed "
                       "byte, a wrong signature or a wrong date is refused and nothing written" +
                           std::string(checks ? "" : " (checks)") + (notFetched ? "" : " (not fetched)") +
                           (notWritten ? "" : " (not written)"));
}

// A click to the card's answer, as the app runs it (Application::languagePicked and languageAnswered)
void checkLangListClick(bool& allPassed, const std::vector<SCMiner::Plugins::Key>& keys) {
    using SCMiner::Application;
    using Codes = std::vector<std::string>;
    const void* before = SCMiner::Lang::mark();
    SCMiner::Lang::none();
    TempFolder folder("lang_list_click");
    const std::filesystem::path data = folder.path() / "data", program = folder.path() / "program";
    const std::string date = "2026-12-24 13:38", url = "https://x/lang/index.json";
    const Offered xx = offered("xx", date, datedFile(date, "xx")), yy = offered("yy", date, datedFile(date, "yy"));
    Offered bad = xx;
    bad.signature = yy.signature;
    Server server;
    const auto gui = std::make_unique<SCMiner::MinerGUI>();
    Feed::Schedule s;
    s.listed = {xx.entry, yy.entry};
    s.due = std::chrono::steady_clock::time_point::max();
    Codes chosen;
    const auto choose = [&](const std::string& code) { chosen.push_back(code); };
    gui->setLanguages({"de"}, "de");
    gui->setServerLanguages({"xx", "yy"});
    gui->setLanguageCallback([&](const std::string& code) { Application::languagePicked(*gui, s, code, choose); });
    const auto next = [&] {
        return Feed::nextAsk(s, std::chrono::steady_clock::now(), std::chrono::minutes(60), url, true, "de", true);
    };
    const auto fetchPicked = [&](const Offered& o) {
        offerAll(server, {o});
        return Feed::request(Feed::Ask::PickedFile, s, url, "de", data, program, keys, server.fetch());
    };
    const auto answer = [&](const Feed::Outcome& out) { Application::languageAnswered(*gui, s, out, choose); };

    gui->languageClicked(1);
    const bool waiting = next() == Feed::Ask::PickedFile && chosen.empty() && gui->languageChosen() == "de" &&
                         gui->languageChipName("xx") == L"xx  \u00B7  loading\u2026" &&
                         gui->languageChipName("de") == L"Deutsch" && gui->languageChipName("") == L"English";
    answer(fetchPicked(bad));
    const bool failed = chosen.empty() && gui->languageChosen() == "de" && gui->languageChipName("xx") == L"xx" &&
                        gui->languageFailedLine() == L"xx: the downloaded file did not pass the check" &&
                        next() != Feed::Ask::PickedFile;
    gui->languageClicked(1);
    const bool cleared = gui->languageFailedLine().empty();
    answer(fetchPicked(xx));
    const bool taken = cleared && chosen == Codes{"xx"} && gui->languageChosen() == "xx" &&
                       !gui->languageOnServer("xx") && s.picked.empty();
    // another clicked while one loads: that one is the choice, the one that arrives only offered
    gui->languageClicked(2);
    const Feed::Outcome late = fetchPicked(yy);
    gui->languageClicked(0);
    answer(late);
    const bool away = chosen == Codes{"xx", "de"} && gui->languageChosen() == "de" && !gui->languageOnServer("yy") &&
                      gui->languagesOffered() == Codes{"de", "xx", "yy"};
    SCMiner::Lang::back(before);
    allPassed &= check(waiting && failed && taken && away,
                       "Language list: a server's language picked in Settings says it is loading and is chosen only "
                       "once its file is taken; after a failure the choice stays and a line says why" +
                           std::string(waiting ? "" : " (waiting)") + (failed ? "" : " (failed)") +
                           (taken ? "" : " (taken)") + (away ? "" : " (clicked away)"));
}

// The start with a language only the server's file is there for
void checkLangListStart(bool& allPassed, const std::vector<SCMiner::Plugins::Key>& keys) {
    namespace Lang = SCMiner::Lang;
    TempFolder folder("lang_list_start");
    const std::filesystem::path data = folder.path() / "data", program = folder.path() / "program";
    const std::filesystem::path file = data / "lang" / "feed" / "xx.tsv";
    const std::string date = "2026-12-24 13:38";
    const Offered o = offered("xx", date, datedFile(date, "at the start"));
    const void* before = Lang::mark();
    writeFile(file, o.file);
    writeFile(file.string() + ".sig", o.signature);
    bool used = Feed::fileFor("xx", data, program, keys).from == Feed::File::From::Feed;
#ifdef BEDROCK_DEV_TOOLS
    used = used && Lang::choose("xx", data, program) && std::wstring(SCMiner::tr(L"Edit ship")) == L"at the start";
#endif
    std::string broken = o.signature;
    broken[broken.size() / 2] = broken[broken.size() / 2] == 'A' ? 'B' : 'A';
    writeFile(file.string() + ".sig", broken);
    const bool passedOver = Feed::fileFor("xx", data, program, keys).from == Feed::File::From::None &&
                            !Lang::choose("xx", data, program) && Lang::available(data, program).empty();
    Lang::back(before);
    allPassed &= check(used && passedOver, "Language list: a language with the server's file alone is used at the "
                                           "start while its signature holds, not with a broken one");
}

}  // namespace

void checkLanguageFeed(bool& allPassed) {
    const std::vector<SCMiner::Plugins::Key> keys = {SCMiner::Plugins::publicKeyOf(SCMiner::Plugins::testSeed())};
    checkLangFeedSignature(allPassed, keys);
    checkLangFeedIndex(allPassed);
    checkLangFeedChoice(allPassed, keys);
    checkLangFeedRows(allPassed, keys);
    checkLangFeedInUse(allPassed);
    checkLangFeedLook(allPassed, keys);
    checkLangListChips(allPassed);
    checkLangListAsking(allPassed, keys);
    checkLangListPick(allPassed, keys);
    checkLangListClick(allPassed, keys);
    checkLangListStart(allPassed, keys);

    const std::string url = "https://x/lang/index.json";
    allPassed &= check(Feed::indexUrlBeside("https://x/bedrock/bedrock-latest.txt") ==
                               "https://x/bedrock/lang/index.json" &&
                           Feed::indexUrlBeside("").empty() && Feed::indexUrlBeside("http://x/a.txt").empty() &&
                           Feed::asks(url, true, "zh-CN") && !Feed::asks("", true, "zh-CN") &&
                           !Feed::asks(url, false, "zh-CN") && !Feed::asks(url, true, "") &&
                           !Feed::asks(url, true, "en"),
                       "Language feed: asked only with an address beside the update manifest, update checks on and "
                       "a language other than English");

    // Settings' line on the file of the language in use (English words: no language chosen for this check)
    {
        using SCMiner::MinerGUI;
        const void* before = SCMiner::Lang::mark();
        SCMiner::Lang::none();
        const bool ok =
            MinerGUI::languageFileLine("2026-12-24 13:38", false) == L"Language file of 2026-12-24" &&
            MinerGUI::languageFileLine("2026-12-24 13:38", true) ==
                L"Language file of 2026-12-24  \u00B7  newer one from the next start" &&
            MinerGUI::languageFileLine("", false).empty() &&
            MinerGUI::languageFileLine("", true) == L"Newer language file from the next start";
        SCMiner::Lang::back(before);
        allPassed &= check(ok, "Language feed: Settings says the date of the file in use, and after a newer one was "
                               "taken that it is from the next start");
    }

    // SCMINER_LANG_KEYS: a developer's own key; a release build never reads it
    {
        TempFolder folder("lang_feed_keys");
        const std::filesystem::path file = folder.path() / "throwaway.pub";
        writeFile(file, "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIKuB0u968KHEH+4KKYtirskyp9kD6NeMoJVTVeXiUVfj throwaway\n");
        const char* before = std::getenv("SCMINER_LANG_KEYS");
        const std::string kept = before != nullptr ? before : "";
        setVariable("SCMINER_LANG_KEYS", file.string().c_str());
        const std::vector<SCMiner::Plugins::Key> with = Feed::trustedKeys();
        setVariable("SCMINER_LANG_KEYS", before != nullptr ? kept.c_str() : nullptr);
        const std::size_t plugins = SCMiner::Plugins::trustedKeys().size();
#ifdef BEDROCK_DEV_TOOLS
        const bool ok = with.size() == plugins + 1 && with.back()[0] == 0xab && with.back()[31] == 0xe3;
#else
        const bool ok = with.size() == plugins && plugins == 1;
#endif
        allPassed &= check(ok, "Language feed: the plugins' keys are trusted, and SCMINER_LANG_KEYS in a developer "
                               "build alone");
    }
}

}  // namespace selftest_detail
