// The self-test of the language layer (Lang.h): a language file read - its
// escapes, columns, doubles and placeholders -, the lookups, pointers that stay
// good over a change of language, where the file is found, and the pseudo
// language of developer builds. The texts here are made up.
#include "SelfTestSupport.h"

#include "Lang.h"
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

}  // namespace selftest_detail
