// The self-test of the language layer (Lang.h): a language file read - its
// escapes, columns, doubles and placeholders -, the lookups, pointers that stay
// good over a change of language, where the file is found, and the pseudo
// language of developer builds. The texts here are made up.
#include "SelfTestSupport.h"

#include "Lang.h"

#include <chrono>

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
        const bool ok = read.texts == 10 && read.untranslated == 1 && read.withoutTab == 1 && read.twice == 1 &&
                        read.refused == 3 && Lang::code() == "de";
        allPassed &= check(ok, "Language: a file read - BOM and comment skipped, 10 texts taken, 1 left empty, 1 line "
                               "without a tab, 1 key twice, 3 refused for their placeholders (got " +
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
        const std::vector<std::string> found = Lang::placeholders(L"%d %ls  %+.2f %% %lld %-8s 5 % x");
        const bool ok = tr(ordered) == ordered && tr(kind) == kind && tr(percent) == percent &&
                        std::wstring(tr(L"%.1f %% of %d")) == L"%.0f %% von %d" &&
                        std::wstring(tr(L"100 % sure")) == L"100 % sicher" &&
                        found == std::vector<std::string>{"d", "ls", "f", "%%", "lld", "s", "%"};
        allPassed &= check(ok, "Language: a translation whose placeholders differ from its key's in kind or order, "
                               "or that loses a doubled percent sign, is not taken; other digits in one are");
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
        TempFolder folder("bedrock_selftest_lang");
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
    {
        const std::string kept = Lang::configured();
        Lang::configure("selftest-no-such-file");
        const bool remembered = Lang::configured() == "selftest-no-such-file" && Lang::code().empty();
        Lang::configure("..\\x");
        const bool refused = Lang::configured().empty();
        Lang::configure(kept);
        Lang::none();
        allPassed &= check(remembered && refused,
                           "Language: region_config.txt's language is kept for the next save even without its file, "
                           "and not kept when it is no file name");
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

    Lang::back(before);
}

}  // namespace selftest_detail
