// The self-test of the Settings' boxes that reach outside Bedrock: Game
// Telemetry in the game's settings files, Bedrock opened with the RSI
// Launcher, and the language for the next start; and the box for the
// label under the game's signal marker.
#include "SelfTestSupport.h"
#include "../gui/GuiInternal.h"
#include "LabelSetting.h"
#include "TypeSetting.h"
#include "WindowSize.h"
#include "GameTelemetry.h"
#include "Lang.h"
#include "LauncherStart.h"
#include "WholeFile.h"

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
        // the passphrase the game made (5.0 PTU 13461600 keeps it so)
        const auto with = [&](const std::string& passphrase) { return T::withValue(game, T::PASSPHRASE, passphrase); };
        const std::string longest(T::PASSPHRASE_MOST, 'q');
        allPassed &= check(T::passphraseIn(with("otter-lamp-quartz")) == "otter-lamp-quartz" &&
                               T::passphraseIn(with("a&amp;b&quot;c&lt;d&gt;e&apos;f")) == "a&b\"c<d>e'f" &&
                               T::passphraseIn(with(longest)) == longest && T::passphraseIn(with(longest + "q")).empty() &&
                               T::passphraseIn(with(" otter")).empty() && T::passphraseIn(with("otter\tlamp")).empty() &&
                               T::passphraseIn(with("otter&nbsp;lamp")).empty() && T::passphraseIn(with("")).empty() &&
                               T::passphraseIn(game).empty(),
                           "Game Telemetry: the passphrase the game made read out of its settings file, XML's escapes "
                           "undone; none, or one no client could send - over 128 characters, a space at an end, not "
                           "printable ASCII -, is none");
        // ...and which goes with a call: the game's own; one typed into the
        // Settings once the game turned its own down - or the call without
        // one, where it has none -; the game's again once the typed one is
        // turned down too, or the game has made a new one
        allPassed &= check(T::passphraseToSend("game-one", "typed-one", false, "") == "game-one" &&
                               T::passphraseToSend("game-one", "typed-one", true, "game-one") == "typed-one" &&
                               T::passphraseToSend("game-one", "typed-one", true, "typed-one") == "game-one" &&
                               T::passphraseToSend("game-two", "typed-one", true, "game-one") == "game-two" &&
                               T::passphraseToSend("", "typed-one", false, "").empty() &&
                               T::passphraseToSend("", "typed-one", true, "") == "typed-one" &&
                               T::passphraseToSend("game-one", "", true, "game-one") == "game-one" &&
                               T::passphraseToSend("game-one", "typed one ", true, "game-one") == "game-one" &&
                               T::passphraseToSend("game-one", "typed-\xC3\xBC", true, "game-one") == "game-one",
                           "Game Telemetry: the passphrase a call sends - the game's own; the one typed into the "
                           "Settings once the game turned that down, or the call without one; the game's again once "
                           "the typed one is turned down too, or the game has a new one; a typed one no client could "
                           "send, never");
    }
    // ---- the game's exe: whether it has the option, read in pieces ----
    namespace fs = std::filesystem;
    const TempFolder temp("telemetry");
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
    // ---- a passphrase typed into the Settings, kept sealed ----
    {
        const fs::path kept = root / T::TYPED_FILE;
        const bool written = SCMiner::WholeFile::writeSealed(kept, "otter-lamp-quartz");
        std::string bytes;
        SCMiner::WholeFile::read(kept, bytes);
#ifdef _WIN32
        const bool sealed = !bytes.empty() && bytes.find("otter-lamp-quartz") == std::string::npos;
#else
        const bool sealed = (fs::status(kept).permissions() & (fs::perms::group_all | fs::perms::others_all)) ==
                            fs::perms::none;
#endif
        fs::path fresh = kept;
        fresh += ".new";
        allPassed &= check(written && sealed && SCMiner::WholeFile::readSealed(kept) == "otter-lamp-quartz" &&
                               !fs::exists(fresh) && SCMiner::WholeFile::readSealed(root / "none.dat").empty(),
                           "Game Telemetry: a passphrase typed into the Settings kept sealed - not as it is in its "
                           "file under Windows, its owner's alone under Linux -, and read back as it was; none where "
                           "there is no file");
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

        // the passphrase the game made, in a channel's own settings file
        writeFile(ptuFile, T::withValue(readFile(ptuFile), T::PASSPHRASE, "otter-lamp-quartz"));
        const G::Channel* live = nullptr;
        for (const G::Channel& c : channels) {
            if (c.name == "LIVE") live = &c;
        }
        allPassed &= check(ptu && T::passphrase(*ptu) == "otter-lamp-quartz" && live && T::passphrase(*live).empty(),
                           "Game Telemetry: a channel's passphrase read out of its own settings file - the PTU's; "
                           "LIVE's has none");
    }
}

// The launcher held once found (LauncherStart::HeldProgram), with a program of
// the test's own that is never let run: a command prompt started suspended
static void checkHeldProgram(bool& allPassed) {
#ifdef _WIN32
    wchar_t shell[MAX_PATH] = {};
    GetSystemDirectoryW(shell, MAX_PATH);
    const std::wstring exe = std::wstring(shell) + L"\\cmd.exe";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    const bool started = CreateProcessW(exe.c_str(), nullptr, nullptr, nullptr, FALSE,
                                        CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi) != 0;
    int walks = 0;
    DWORD running = pi.dwProcessId;
    SCMiner::LauncherStart::HeldProgram program([&] { walks++; return running; });
    const bool found = started && program.up();
    const int first = walks;   // the walks of the look that found it
    const bool held = found && program.up() && walks == first;
    running = 0;
    const bool stays = program.up() && walks == first;
    // a stand-in whose second walk names nothing: a launcher gone between the walk and the open
    int movedWalks = 0;
    SCMiner::LauncherStart::HeldProgram moved([&] { return ++movedWalks == 1 ? pi.dwProcessId : DWORD{0}; });
    const bool notHeld = started && moved.up() && movedWalks == 2 && !moved.up() && movedWalks == 3;
    if (started) {
        TerminateProcess(pi.hProcess, 0);
        WaitForSingleObject(pi.hProcess, 5000);
    }
    const bool gone = !program.up() && walks == first + 1 && !program.up() && walks == first + 2;
    if (started) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    allPassed &= check(held && stays && gone,
                       "RSI Launcher: the launcher found is held and the process list not walked again while it "
                       "runs; once it ends the list is walked at once, and at every look while there is none");
    allPassed &= check(notHeld,
                       "RSI Launcher: the launcher is held only once a second walk after the open names its id "
                       "again; otherwise it is looked for again at the next look");
#else
    (void)allPassed;
#endif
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
    checkHeldProgram(allPassed);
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
    const TempFolder temp("languages");
    const fs::path data = temp.path() / "data", program = temp.path() / "program";
    writeFile(data / "lang" / "fr.tsv", "");
    writeFile(data / "lang" / "de.tsv", "");
    writeFile(program / "lang" / "de.tsv", "");
    writeFile(program / "lang" / "zh-CN.tsv", "");
    writeFile(program / "lang" / "pseudo.tsv", "");
    writeFile(program / "lang" / "x y.tsv", "");
    writeFile(program / "lang" / "readme.txt", "");
    std::error_code ec;
    fs::create_directories(program / "lang" / "ja.tsv", ec);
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

// Settings > General's WINDOW SIZE (WindowSize.h): Ctrl + and Ctrl - from notch
// to notch, also from a size the slider set between two; the slider's ends and
// steps, and every size where it is read back
void checkWindowSize(bool& allPassed) {
    namespace W = SCMiner::WindowSize;
    allPassed &= check(W::nextNotch(100, 1) == 110 && W::nextNotch(100, -1) == 90 && W::nextNotch(125, 1) == 150 &&
                           W::nextNotch(150, -1) == 125 && W::nextNotch(250, 1) == 250 && W::nextNotch(80, -1) == 80,
                       "Window size: Ctrl + and Ctrl - step from notch to notch and stay at either end");
    allPassed &= check(W::nextNotch(115, 1) == 125 && W::nextNotch(115, -1) == 110 && W::nextNotch(135, 1) == 150 &&
                           W::nextNotch(135, -1) == 125 && W::nextNotch(240, 1) == 250 && W::nextNotch(85, -1) == 80,
                       "Window size: from a size the slider set between two notches, Ctrl + and Ctrl - go to the next "
                       "notch up or down");
    bool steps = true, back = true;
    for (int i = 0; i <= 200; i++) {
        const int size = W::atSlider(i / 200.0);
        steps = steps && size >= W::MIN && size <= W::MAX && size % W::STEP == 0;
    }
    for (int size = W::MIN; size <= W::MAX; size += W::STEP) back = back && W::atSlider(W::onSlider(size)) == size;
    allPassed &= check(W::atSlider(0.0) == 80 && W::atSlider(1.0) == 250 && W::atSlider(-0.5) == 80 &&
                           W::atSlider(2.0) == 250 && steps && back && W::onSlider(30) == 0.0 && W::onSlider(400) == 1.0,
                       "Window size: the slider runs from 80 to 250 % in steps of 5, and every size sits on it where "
                       "it is read back");
    // The size before anyone sets one, by the screen Bedrock is on: a 1080 px
    // screen gets 100 % also beside a 1440 px main screen (MinerGUI::defaultUiScale)
    allPassed &= check(W::defaultFor(96, 1080) == 100 && W::defaultFor(96, 1299) == 100 && W::defaultFor(96, 1440) == 125 &&
                           W::defaultFor(96, 1999) == 125 && W::defaultFor(96, 2160) == 150,
                       "Window size: a screen Windows does not scale starts at 100 % below 1300 px, 125 % below 2000, "
                       "150 % above");
    allPassed &= check(W::defaultFor(144, 2160) == 100 && W::defaultFor(120, 1440) == 100,
                       "Window size: ...and a screen Windows scales itself at 100 %");
}

// Settings > Overlay's box for the label under the game's signal marker: its
// line in region_config.txt there and back, a click switching it, and its
// words in their row where Windows shows it
void checkMarkerLabelTick(bool& allPassed) {
    namespace S = SCMiner::LabelSetting;
    using SCMiner::MinerGUI;
    // ---- its line: written as the app writes region_config.txt, read back as
    //      it reads it, from the app's value before the file is read ----
    [&] {
        const TempFolder temp("markerlabel_tick");
        const std::filesystem::path file = temp.made() / "region_config.txt";
        bool ok = S::configLine(true) == "marker_label=1" && S::configLine(false) == "marker_label=0";
        for (int was = 0; was <= 2; was++) {   // off, on, and a file from before the box: no line
            std::vector<std::string> written = {"ease=1"};
            if (was < 2) written.push_back(S::configLine(was == 1));
            written.push_back("targetping=0");
            bool on = S::DEFAULT_ON;
            const int lines = readBackConfig(file, written, S::readConfigLine, on);
            ok &= lines == (was < 2 ? 1 : 0) && on == (was != 0);
        }
        bool on = true, kept = true;
        ok &= S::readConfigLine("marker_label=0\r", on) && !on;
        ok &= S::readConfigLine("marker_label=yes", on) && !on;
        ok &= !S::readConfigLine("marker_labels=0", kept) && !S::readConfigLine("targetping=0", kept) && kept;
        allPassed &= check(ok, "marker label: its box survives a save and a load of region_config.txt - marker_label=0 "
                               "off, 1 on, no line on - and no other key is taken for it");
    }();
    // ---- a click on the box: the app is asked for the other state and saves it ----
    {
        bool app = true;
        std::vector<std::string> saved;
        const MinerGUI::MarkerLabelCallback tell = [&](bool on) {
            app = on;
            saved.push_back(S::configLine(on));
        };
        const MinerGUI::SettingsHit box{Gdiplus::RectF(0, 0, 10, 10), MinerGUI::HIT_MARKER_LABEL, 0};
        const MinerGUI::SettingsHit captures{Gdiplus::RectF(0, 0, 10, 10), 17, 0};
        MinerGUI::markerLabelClicked(box, app, tell);
        const bool wentOff = !app && saved == std::vector<std::string>{"marker_label=0"};
        MinerGUI::markerLabelClicked(box, app, tell);
        const bool cameOn = app && saved.size() == 2 && saved[1] == "marker_label=1";
        MinerGUI::markerLabelClicked(captures, app, tell);
        MinerGUI::markerLabelClicked(box, app, nullptr);
        allPassed &= check(wentOff && cameOn && app && saved.size() == 2,
                           "marker label: a click on its box in Settings > Overlay switches it - ticked to off, "
                           "unticked to on, each saved - and a click on the box for screen captures does not");
    }
#ifdef _WIN32
    // ---- its words in their row as GDI+ lays them out (lineWidth, the text
    //      check's rule): the row is Windows' only, no WSL shot shows it ----
    {
        namespace D = SCMiner::gui_detail;
        const GdiplusRun gdiplus;
        const bool started = gdiplus.started;
        bool fit = started;
        std::string widths;
        if (started) {
            // the window's faces as markFamily and textFamily pick them (the
            // first of the language's list that Windows has) - not those two
            // themselves: they keep their family for good, and GDI+ ends here
            std::vector<std::unique_ptr<Gdiplus::FontFamily>> held;
            const auto face = [&](D::Face which) -> const Gdiplus::FontFamily* {
                for (const std::wstring& name : D::facesFor(SCMiner::Lang::code(), which)) {
                    auto family = std::make_unique<Gdiplus::FontFamily>(name.c_str());
                    if (family->IsAvailable()) {
                        held.push_back(std::move(family));
                        return held.back().get();
                    }
                }
                return Gdiplus::FontFamily::GenericSansSerif();
            };
            const Gdiplus::FontFamily* mark = face(D::Face::Mark);
            Gdiplus::Bitmap sheet(8, 8, PixelFormat32bppARGB);
            Gdiplus::Graphics g(&sheet);
            D::prepareGraphics(g);
            for (const int percent : {100, 110, 125}) {
                const float unit = (float)percent / 100.0f;
                // a row's words: Semibold 13
                Gdiplus::Font title(mark, 13.0f * unit, Gdiplus::FontStyleRegular,
                                    Gdiplus::UnitPixel);
                const float room = MinerGUI::overlayTickWordsRoom(unit);
                const float t = D::lineWidth(g, MinerGUI::MARKER_LABEL_TICK, title);
                fit &= t > 0 && t <= room;
                widths += std::string(widths.empty() ? "" : ", ") + std::to_string(percent) + " %: " +
                          std::to_string((int)std::ceil(t)) + " of " +
                          std::to_string((int)std::floor(room)) + " px";
            }
        }
        allPassed &= check(fit, "marker label: its words fit their row in Settings > Overlay at 100, 110 and 125 % "
                                "as GDI+ lays them out (" + widths + ")");
    }
#endif
}

void checkSettingsPanels(bool& allPassed) {
    // --- The Settings' panels in the Cockpit look: their height, which of two places takes a click where one
    //     lies in another, and where the card behind an info mark goes ---
    using G = SCMiner::MinerGUI;
    allPassed &= check(G::settingsPanelHeight(1.0f, 40) == 77 && G::settingsPanelHeight(1.0f, 80) == 117 &&
                           G::settingsPanelHeight(2.0f, 40) == 154,
                       "Settings: a panel of one setting's line is 77 px high, of two 117, at the window's scale");
    const auto first = [](const std::vector<G::SettingsHit>& hits, float x, float y) {
        for (const G::SettingsHit& hit : hits) {
            if (hit.rect.Contains(x, y)) return hit.kind;
        }
        return -1;
    };
    const auto middle = [](const Gdiplus::RectF& r) { return Gdiplus::PointF(r.X + r.Width / 2, r.Y + r.Height / 2); };
    Gdiplus::Bitmap sheet(1300, 800, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&sheet);
    SCMiner::gui_detail::prepareGraphics(g);
    {
        auto gui = std::make_unique<G>();
        const Gdiplus::RectF row(0, 100, 488, 40);
        gui->drawSettingRow(g, row, L"Share rock scans", true, 9, L"words behind the i");
        const auto hits = gui->settingsHits();
        const bool marked = hits.size() == 2 && hits[0].kind != 9 && hits[1].kind == 9;
        const Gdiplus::PointF at = marked ? middle(hits[0].rect) : Gdiplus::PointF();
        allPassed &= check(marked && first(hits, at.X, at.Y) == hits[0].kind && first(hits, 470, 120) == 9 &&
                               first(hits, 20, 105) == 9,
                           "Settings: a click on a line's info mark stays with the mark, anywhere else on the line "
                           "it switches");
    }
    {
        auto gui = std::make_unique<G>();
        gui->setTargetSound("sonar_ping.wav");
        const float bottom = gui->drawScanPanel(g, 0, 0);
        const auto hits = gui->settingsHits();
        bool own = hits.size() == 3;
        for (const G::SettingsHit& hit : hits) {
            const Gdiplus::PointF at = middle(hit.rect);
            // (the whole line switches the sound; its two buttons take their own clicks)
            if (hit.kind != 18) own &= first(hits, at.X, at.Y) == hit.kind && hit.rect.GetBottom() <= bottom;
        }
        allPassed &= check(own && first(hits, 20, 50) == 18,
                           "Settings > SCAN: Choose sound and Use default take their own clicks, the rest of the "
                           "line switches the sound");
    }
    const Gdiplus::RectF high(600, 100, 20, 20), low(1190, 670, 20, 20);
    const Gdiplus::RectF under = G::hintPlace(high, 300, 60, 1220, 700, 1.0f);
    const Gdiplus::RectF over = G::hintPlace(low, 300, 60, 1220, 700, 1.0f);
    allPassed &= check(under.Y > high.GetBottom() && over.GetBottom() < low.Y && over.GetRight() <= 1220 &&
                           under.X >= 0,
                       "Settings: the card behind an info mark lies below it, above it at the page's foot, inside "
                       "the page");
}

}  // namespace selftest_detail
