// The self-test of the Settings' boxes that reach outside Bedrock: Game
// Telemetry in the game's settings files, Bedrock opened with the RSI
// Launcher, and the language for the next start.
#include "SelfTestSupport.h"
#include "GameTelemetry.h"
#include "Lang.h"
#include "LauncherStart.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace selftest_detail {

void checkGameTelemetry(bool& allPassed) {
    namespace T = SCMiner::GameTelemetry;
    namespace G = SCMiner::GameFiles;
    // ---- the settings file: read, set where it is, put in where it is not ----
    {
        // as the game writes it: one space in, the names in byte order, CRLF
        const std::string game = "<Attributes Version=\"35\">\r\n"
                                 " <Attr name=\"ADSMouseSensitivity\" value=\"0.2\"/>\r\n"
                                 " <Attr name=\"GForceHeadBobScale\" value=\"0\"/>\r\n"
                                 " <Attr name=\"Gamma\" value=\"1\"/>\r\n"
                                 " <Attr name=\"HDR\" value=\"0\"/>\r\n"
                                 "</Attributes>\r\n";
        const std::string on = T::withValue(game, T::OPTION, "1");
        const std::string want = "<Attributes Version=\"35\">\r\n"
                                 " <Attr name=\"ADSMouseSensitivity\" value=\"0.2\"/>\r\n"
                                 " <Attr name=\"GForceHeadBobScale\" value=\"0\"/>\r\n"
                                 " <Attr name=\"GameTelemetryEnabled\" value=\"1\"/>\r\n"
                                 " <Attr name=\"Gamma\" value=\"1\"/>\r\n"
                                 " <Attr name=\"HDR\" value=\"0\"/>\r\n"
                                 "</Attributes>\r\n";
        allPassed &= check(on == want, "Game Telemetry: the option put into the game's settings file as the game writes "
                                       "it - between GForceHeadBobScale and Gamma, one space in, CRLF");
        std::string value;
        const std::string off = T::withValue(on, T::OPTION, "0");
        allPassed &= check(T::valueOf(on, T::OPTION, value) && value == "1" && T::valueOf(off, T::OPTION, value) &&
                               value == "0" && off.size() == on.size() && !T::valueOf(game, T::OPTION, value),
                           "Game Telemetry: the option read back, and turned off in place where it is there");
        const std::string lf = "<Attributes Version=\"35\">\n <Attr name=\"ADSMouseSensitivity\" value=\"0.2\"/>\n"
                               "</Attributes>\n";
        allPassed &= check(T::withValue(lf, "Zoom", "2") ==
                                   "<Attributes Version=\"35\">\n <Attr name=\"ADSMouseSensitivity\" value=\"0.2\"/>\n"
                                   " <Attr name=\"Zoom\" value=\"2\"/>\n</Attributes>\n" &&
                               T::withValue("<Profile/>", T::OPTION, "1").empty() &&
                               T::withValue("", T::OPTION, "1").empty(),
                           "Game Telemetry: a name after all the others goes last, with the file's own line ends; "
                           "anything that is not a settings file is left alone");
    }
    // ---- the game's exe: whether it has the option, read in pieces ----
    namespace fs = std::filesystem;
    const TempFolder temp("bedrock_selftest_telemetry");
    const fs::path& root = temp.path();
    {
        const std::string mark = T::EXE_MARK;
        writeFile(root / "with.exe", std::string(10, 'x') + mark + std::string(40, 'y'));
        writeFile(root / "without.exe", std::string(300, 'x') + "server.game.telemetry" + std::string(30, 'y'));
        allPassed &= check(T::exeHasOption(root / "with.exe") && T::exeHasOption(root / "with.exe", 16) &&
                               T::exeHasOption(root / "with.exe", 7) && !T::exeHasOption(root / "without.exe", 16) &&
                               !T::exeHasOption(root / "nothing.exe"),
                           "Game Telemetry: a game's exe has the option where its console variable is in it - found "
                           "across the seam of two pieces too");
    }
    // ---- a game folder: the channels looked at, the option written ----
    {
        const std::string settings = "<Attributes Version=\"35\">\r\n"
                                     " <Attr name=\"GForceHeadBobScale\" value=\"0\"/>\r\n"
                                     " <Attr name=\"Gamma\" value=\"1\"/>\r\n"
                                     "</Attributes>\r\n";
        const fs::path game = root / "StarCitizen";
        const fs::path ptuFile = game / "PTU" / "user" / "client" / "0" / "Profiles" / "default" / "attributes.xml";
        writeFile(game / "LIVE" / "Bin64" / "StarCitizen.exe", std::string(64, 'L'));
        writeFile(game / "LIVE" / "user" / "client" / "0" / "Profiles" / "default" / "attributes.xml", settings);
        writeFile(game / "PTU" / "Bin64" / "StarCitizen.exe", std::string(64, 'P') + T::EXE_MARK);
        writeFile(ptuFile, settings);
        const fs::path backups = root / "backups";
        T::Cache cache;
        std::vector<T::Channel> seen = T::look(game / "PTU", cache);
        allPassed &= check(seen.size() == 2 && seen[0].name == "LIVE" && !seen[0].hasOption && seen[1].name == "PTU" &&
                               seen[1].hasOption && !seen[1].on && !seen[1].external && cache.exes.size() == 2,
                           "Game Telemetry: each channel with a game in it, and which game has the option");

        std::vector<G::Channel> channels = G::channels(game / "PTU");
        const G::Channel* ptu = nullptr;
        for (const G::Channel& c : channels) {
            if (c.name == "PTU") ptu = &c;
        }
        std::string why;
        const bool refused = ptu && !T::apply(*ptu, true, backups, true, why) && why == "Star Citizen is running" &&
                             readFile(ptuFile) == settings && G::backups(backups, "PTU").empty();
        allPassed &= check(refused, "Game Telemetry: nothing written while Star Citizen runs - it writes the file over");

        why.clear();
        const bool wrote = ptu && T::apply(*ptu, true, backups, false, why);
        std::string value;
        const std::string now = readFile(ptuFile);
        const std::vector<G::Backup> kept = G::backups(backups, "PTU");
        std::string was;
        if (kept.size() == 1) {
            std::string why2;
            const G::Set files = G::backupFiles(backups, "PTU", kept[0].id, why2);
            const auto at = files.find(T::SETTINGS_FILE);
            if (at != files.end()) was = at->second.data;
        }
        allPassed &= check(wrote && T::valueOf(now, T::OPTION, value) && value == "1" &&
                               now == T::withValue(settings, T::OPTION, "1") && kept.size() == 1 && was == settings,
                           "Game Telemetry: turned on in the PTU's settings file, a backup of the files as they were "
                           "first (" + why + ")");

        seen = T::look(game / "PTU", cache);
        const bool again = ptu && T::apply(*ptu, true, backups, false, why) && G::backups(backups, "PTU").size() == 1;
        allPassed &= check(seen.size() == 2 && seen[1].on && again,
                           "Game Telemetry: a look says it is on; asked again, nothing is written and no backup made");

        const bool offWrote = ptu && T::apply(*ptu, false, backups, false, why);
        allPassed &= check(offWrote && T::valueOf(readFile(ptuFile), T::OPTION, value) && value == "0" &&
                               G::backups(backups, "PTU").size() == 2,
                           "Game Telemetry: turned off again, with a backup before");

        // the LIVE game patched to a build that has it: the exe is read again
        writeFile(game / "LIVE" / "Bin64" / "StarCitizen.exe", std::string(80, 'L') + T::EXE_MARK);
        writeFile(game / "LIVE" / "user" / "client" / "0" / "Profiles" / "default" / "attributes.xml",
                  T::withValue(T::withValue(settings, T::OPTION, "1"), T::ACCESS, "1"));
        seen = T::look(game / "PTU", cache);
        allPassed &= check(seen.size() == 2 && seen[0].hasOption && seen[0].on && seen[0].external,
                           "Game Telemetry: a game updated is read again; the access for other PCs is seen");
    }
}

void checkLauncherStart(bool& allPassed) {
    namespace L = SCMiner::LauncherStart;
    const std::wstring exe = L"C:\\Games\\Bedrock\\Bedrock.exe";
    const std::wstring command = L::commandFor(exe);
    allPassed &= check(command == L"\"C:\\Games\\Bedrock\\Bedrock.exe\" --with-launcher" && L::exeOf(command) == exe &&
                           L::exeOf(L"  \"C:\\Games\\Bedrock\\Bedrock.exe\"   --with-launcher ") == exe,
                       "RSI Launcher: the startup entry is Bedrock's exe, quoted, with its flag");
    allPassed &= check(L::exeOf(L"\"C:\\Games\\Bedrock\\Bedrock.exe\"").empty() &&
                           L::exeOf(L"C:\\Games\\Bedrock\\Bedrock.exe --with-launcher").empty() &&
                           L::exeOf(L"\"C:\\Games\\Bedrock\\Bedrock.exe\" --with-launcher --debug").empty() &&
                           L::exeOf(L"\"\" --with-launcher").empty() && L::exeOf(L"").empty(),
                       "RSI Launcher: an entry by the name that is not Bedrock's waiter is not taken for one");
    allPassed &= check(L::opensNow(true, false, false) && !L::opensNow(true, true, false) &&
                           !L::opensNow(true, false, true) && !L::opensNow(false, false, false) &&
                           !L::opensNow(false, true, false),
                       "RSI Launcher: Bedrock opened as the launcher starts, not while it runs on, nor a second time");
#ifdef _WIN32
    // Windows' list, in a key of the test's own
    const std::wstring key = L"Software\\Bedrock-SelfTest\\Run";
    const bool written = L::setEntry(command, key) && L::entry(key) == command;
    const bool taken = L::setEntry(std::wstring(), key) && L::entry(key).empty() && L::setEntry(std::wstring(), key);
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Bedrock-SelfTest");
    allPassed &= check(written && taken && L::available(),
                       "RSI Launcher: the entry written into a startup list and read back, then taken away");
#endif
}

void checkLanguageChoice(bool& allPassed) {
    namespace L = SCMiner::Lang;
    namespace fs = std::filesystem;
    const TempFolder temp("bedrock_selftest_languages");
    const fs::path data = temp.path() / "data", program = temp.path() / "program";
    writeFile(data / "lang" / "fr.tsv", "");
    writeFile(data / "lang" / "de.tsv", "");
    writeFile(program / "lang" / "de.tsv", "");
    writeFile(program / "lang" / "zh-CN.tsv", "");
    writeFile(program / "lang" / "pseudo.tsv", "");
    writeFile(program / "lang" / "x y.tsv", "");
    writeFile(program / "lang" / "readme.txt", "");
    fs::create_directories(program / "lang" / "ja.tsv");
    allPassed &= check(L::available(data, program) == std::vector<std::string>{"de", "fr", "zh-CN"} &&
                           L::available(temp.path() / "none", temp.path() / "none").empty(),
                       "Languages offered in Settings: every lang/<code>.tsv of both folders, once each, sorted - no "
                       "pseudo, no name that is not a code, no folder");
    allPassed &= check(L::nameOf("de") == L"Deutsch" && L::nameOf("zh-CN") == L"\u7B80\u4F53\u4E2D\u6587" &&
                           L::nameOf("en") == L"English" && L::nameOf("xx") == L"xx",
                       "Languages offered in Settings: each in its own words, the code where the list has none");
    // who translated a language: the line among the comments at the head of
    // the file choose() reads
    writeFile(program / "lang" / "zh-CN.tsv", "\xEF\xBB\xBF# Simplified Chinese\r\n#  translated BY:  Stiyl-Magnus \r\nOK\t\xE5\xA5\xBD\n");
    writeFile(program / "lang" / "de.tsv", "# Translated by: the program folder's\n");
    writeFile(data / "lang" / "fr.tsv", "# French\nDone\tFini\n# Translated by: after the first text\n");
    writeFile(data / "lang" / "it.tsv", "# Translated by: Mi\xE2\x80\xAEr\x07" "a\n");
    writeFile(data / "lang" / "nl.tsv", "# Translated by: " + std::string(60, 'n') + "\n");
    allPassed &= check(L::translatorOf("zh-CN", data, program) == L"Stiyl-Magnus" &&
                           L::translatorOf("de", data, program).empty() && L::translatorOf("fr", data, program).empty() &&
                           L::translatorOf("it", data, program) == L"Mira" &&
                           L::translatorOf("nl", data, program) == std::wstring(47, L'n') + L"\u2026" &&
                           L::translatorOf("ja", data, program).empty() && L::translatorOf("../de", data, program).empty(),
                       "Languages offered in Settings: the translator's name from the file's head (BOM, CR LF, any "
                       "case), only from the file that is read, never after the first text, no control or direction "
                       "sign, cut after 48 signs");
    // the choice is kept for the next start; the language in use stays
    const std::string was = L::configured(), inUse = L::code();
    L::remember("de");
    const bool kept = L::configured() == "de" && L::code() == inUse;
    L::remember("../de");
    const bool refused = L::configured().empty() && L::code() == inUse;
    L::remember(was);
    allPassed &= check(kept && refused && L::configured() == was,
                       "Language chosen in Settings: kept for region_config.txt, the language in use unchanged; a "
                       "code that is no file name is English");
}

}  // namespace selftest_detail
