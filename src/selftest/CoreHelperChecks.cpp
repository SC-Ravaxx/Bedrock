// The self-test of the core's shared helpers: the small rules more than one
// file goes by (TextTools and the like), each pinned on a table of values
// with the cases where the copies it replaced were written differently.
#include "SelfTestSupport.h"
#include "AppPaths.h"
#include "BlueprintLibrary.h"
#include "CsvText.h"
#include "Feedback.h"
#include "FileTimes.h"
#include "GameFiles.h"
#include "GameLogLine.h"
#include "GameState.h"
#include "LocalTime.h"
#include "MiningData.h"
#include "MiniJson.h"
#include "PhoneServer.h"
#include "PluginHost.h"
#include "Plugins.h"
#include "RefineryTerminal.h"
#include "Reputation.h"
#include "UexPrices.h"
#include "UexReports.h"
#include "Updater.h"
#include "Versions.h"
#include "WholeFile.h"
#include "TextTools.h"

namespace selftest_detail {

// Both of Windows' process lists (GameFiles::listedIds), asked for this very
// program by its name: processIds reads the basic one, else the full one
static void checkProcessLists(bool& allPassed) {
#ifdef _WIN32
    namespace Files = SCMiner::GameFiles;
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring name = std::filesystem::path(exe).filename().wstring();
    CharUpperW(&name[0]);
    const std::initializer_list<const wchar_t*> asked = {L"no-such-program-of-bedrock.exe", name.c_str()};
    const auto holdsThis = [](const std::vector<unsigned long>& ids) {
        return std::find(ids.begin(), ids.end(), GetCurrentProcessId()) != ids.end();
    };
    std::vector<unsigned long> full, basic, none = {1};
    const bool gotFull = Files::listedIds(Files::ProcessList::Full, asked, full);
    const bool noneLeft = Files::listedIds(Files::ProcessList::Full, {L"no-such-program-of-bedrock.exe", L""}, none) &&
                          none.empty();
    // (no basic list before Windows 11 24H2)
    const bool gotBasic = Files::listedIds(Files::ProcessList::Basic, asked, basic);
    allPassed &= check(gotFull && holdsThis(full) && noneLeft && (!gotBasic || basic == full) &&
                           Files::processIds(asked) == full,
                       "Processes: the basic list without the threads and the full one give the same ids in the "
                       "same order, this program's among them, and none for a name nothing runs under");
#else
    (void)allPassed;
#endif
}

void checkCoreHelpers(bool& allPassed) {
    namespace Text = SCMiner::TextTools;
    // ---- blanks cut off, case, a line's fields ----
    {
        // two rules were in the copies: every blank std::isspace knows
        // (GameFiles, GamePlaces, WhereToBuy), and space, tab and carriage
        // return alone (BlueprintLibrary, ColourScheme)
        allPassed &= check(Text::trimmed(" \t\r\n\v\f Yela \f\v\n\r\t ") == "Yela" && Text::trimmed("a b") == "a b" &&
                               Text::trimmed(" \t ").empty() && Text::trimmed("").empty() &&
                               Text::trimmed("\xC2\xA0 x \xC2\xA0") == "\xC2\xA0 x \xC2\xA0",
                           "Text tools: trimmed takes every blank off both ends - line ends, form feed and vertical "
                           "tab too - and leaves a no-break space where it is");
        allPassed &= check(Text::trimmedLine(" \t\r key = 1 \r\t ") == "key = 1" &&
                               Text::trimmedLine("\n x \n") == "\n x \n" && Text::trimmedLine("\f x\v") == "\f x\v" &&
                               Text::trimmedLine("\r \t").empty() && Text::trimmedLine("").empty(),
                           "Text tools: trimmedLine takes space, tab and carriage return off a line's ends and "
                           "nothing else");
        // A-Z by arithmetic in two copies, std::tolower in six: the same
        // while the locale is C, and apart at the bytes of UTF-8 when it is not
        allPassed &= check(Text::lowerAscii("AZ az 09 @[\\]^_`{") == "az az 09 @[\\]^_`{" &&
                               Text::lowerAscii("\xC3\x84RGER \xC3\x9C") == "\xC3\x84rger \xC3\x9C" &&
                               Text::lowerAscii("").empty(),
                           "Text tools: lowerAscii turns A to Z and nothing else - not the marks beside them in the "
                           "table, not a byte of UTF-8");
        allPassed &= check(Text::sameAscii("Stanton", "sTANTON") && Text::sameAscii("", "") &&
                               !Text::sameAscii("Pyro", "Pyro ") && !Text::sameAscii("Nyx", "Nyy") &&
                               !Text::sameAscii("a[", "A{") && !Text::sameAscii("@", "`") &&
                               Text::sameAscii("\xC3\x84", "\xC3\x84") && !Text::sameAscii("\xC3\x84", "\xC3\xA4"),
                           "Text tools: sameAscii takes A-Z and a-z for the same letters and nothing else - not [ "
                           "for {, not a longer name, not an umlaut's two cases");
        // the loops this replaced were std::getline's: a table of lines
        // against one, where an empty last field is the case that tells
        using Fields = std::vector<std::string>;
        bool asGetline = true;
        for (const char* line : {"", "a", "a\tb", "a\t", "\t", "\t\t", "\ta", "a\t\tb", "a\t\t", "set\tx\ty\t5\t\t"}) {
            Fields f;
            std::stringstream ss(line);
            std::string part;
            while (std::getline(ss, part, '\t')) f.push_back(part);
            asGetline = asGetline && f == Text::split(line, '\t');
        }
        allPassed &= check(asGetline && Text::split("a\t\tb", '\t') == Fields{"a", "", "b"} &&
                               Text::split("a\t", '\t') == Fields{"a"} && Text::split("\t", '\t') == Fields{""} &&
                               Text::split("", '\t').empty() && Text::split("a,b", '\t') == Fields{"a,b"},
                           "Text tools: split gives a line's fields as a getline loop does - empty ones too, none "
                           "after a separator at the very end, none for an empty line");
    }
    // ---- how far two words are apart ----
    {
        // one rolling row in three readers, two rows swapped in two more:
        // the same counts, and the ends are where they could have differed
        allPassed &= check(Text::editDistance("KITTEN", "SITTING") == 3 && Text::editDistance("SITTING", "KITTEN") == 3 &&
                               Text::editDistance("JCE", "ICE") == 1 && Text::editDistance("FLAW", "LAWN") == 2 &&
                               Text::editDistance("IRON", "IRON") == 0 && Text::editDistance("", "ABC") == 3 &&
                               Text::editDistance("ABC", "") == 3 && Text::editDistance("", "") == 0,
                           "Text tools: KITTEN is three edits from SITTING either way round, JCE one from ICE, and "
                           "an empty word as many as the other has letters");
        allPassed &= check(Text::editsWithin("TRUCTIONPIECES", "CONSTRUCTIONPIECES") == 0 &&
                               Text::editsWithin("MININGMODULES", "XXMINIGMODULESYY") == 1 &&
                               Text::editsWithin("ABC", "XBCX") == 1 && Text::editsWithin("ABC", "ABC") == 0 &&
                               Text::editsWithin("", "ABC") == 0 && Text::editsWithin("ABC", "") == 3 &&
                               Text::editsWithin("", "") == 0,
                           "Text tools: a word is no edit from a text it stands in, one from MINIGMODULES inside a "
                           "longer line, and every letter of it from an empty text");
    }
    // ---- a file's time ----
    {
        namespace fs = std::filesystem;
        namespace Times = SCMiner::FileTimes;
        std::error_code ec;
        const fs::path dir = fs::temp_directory_path(ec) / "bedrock_selftest_corehelpers";
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        const fs::path file = dir / "written.txt";
        { std::ofstream(file) << "x"; }
        const long long now = (long long)std::time(nullptr);
        const long long at = Times::writtenAt(file);
        const auto fileTime = fs::last_write_time(file, ec);
        // the file clock's own count is not Unix time, and the copies went
        // three ways about it: clock_cast, to_sys, and 1601's seconds by hand
        bool byHand = true;
#ifdef _WIN32
        byHand = std::chrono::time_point_cast<std::chrono::seconds>(fileTime).time_since_epoch().count() -
                     11644473600LL == at;
#endif
        allPassed &= check(at > 0 && at >= now - 5 && at <= now + 5 && byHand &&
                               (long long)std::chrono::system_clock::to_time_t(Times::systemTimeOf(fileTime)) == at &&
                               Times::writtenAt(dir / "none.txt") == 0,
                           "File times: a file just written is dated now, in Unix seconds, by its system time and "
                           "by the count from 1601 alike - and one that is not there is 0");
        fs::remove_all(dir, ec);
    }
    // ---- a line of the game's log ----
    {
        namespace Log = SCMiner::GameLogLine;
        // the calendar was written four times; GameState's copy read the
        // figures with atoi and let anything else through, the others took
        // every figure and separator for what it is
        allPassed &= check(Log::daysFromCivil(1970, 1, 1) == 0 && Log::daysFromCivil(1969, 12, 31) == -1 &&
                               Log::daysFromCivil(2000, 3, 1) == 11017 &&
                               Log::daysFromCivil(2028, 3, 1) - Log::daysFromCivil(2028, 2, 28) == 2 &&
                               Log::daysFromCivil(2100, 3, 1) - Log::daysFromCivil(2100, 2, 28) == 1 &&
                               Log::stampSeconds("1970-01-01T00:00:00") == 0 &&
                               Log::stampSeconds("2026-10-02T16:39:32") == 1790959172LL &&
                               Log::stampSeconds("2026-10-02T16:39:32.688") == 1790959172LL &&
                               Log::stampSeconds("2026-11-22T00:00:01") - Log::stampSeconds("2026-11-21T23:59:59") == 2 &&
                               Log::stampSeconds("2026-13-01T00:00:00") == -1 &&
                               Log::stampSeconds("2026-11-00T00:00:00") == -1 &&
                               Log::stampSeconds("2026-11-21 23:59:59") == -1 &&
                               Log::stampSeconds("2026-11-21T23:59:5x") == -1 &&
                               Log::stampSeconds("2026-11-21T23:59") == -1 &&
                               SCMiner::Reputation::epochOf("2026-10-02T16:39:32") == 1790959172LL &&
                               SCMiner::ContractScan::secondsOf("<2026-10-02T16:39:32.688Z> x") == 1790959172LL &&
                               SCMiner::ContractScan::secondsOf("2026-10-02T16:39:32.688Z> x") == -1,
                           "Game log line: a stamp is seconds since 1970 in UTC, milliseconds or not, two seconds "
                           "across midnight - and -1 for a month 13, a day 0, a blank for the T or a letter");
        allPassed &= check(Log::stampIn("<2026-09-30T14:01:53.116Z> [Notice] x") == "2026-09-30T14:01:53.116" &&
                               Log::stampIn("<2026-09-30T14:01:53.116Z") == "2026-09-30T14:01:53.116" &&
                               Log::stampIn("<2026-09-30T14:01:53.116").empty() &&
                               Log::stampIn(" 2026-09-30T14:01:53.116Z> x").empty() &&
                               Log::stampIn("<2026-09-30 14:01:53.116Z> x").empty() && Log::stampIn("").empty(),
                           "Game log line: the stamp a line begins with is the 23 characters in its bracket, and "
                           "none for a line of 24 bytes, without the bracket or without the T");
        std::string env = "x";
        const bool envKept = Log::versionIn("<2026-11-17T23:13:28.643Z> [Trace] @env_session:  'none'", &env) == 0 &&
                             Log::versionIn("sc-alpha-4100-1", &env) == 41000 && env == "x";
        std::string ptu;
        allPassed &= check(Log::versionIn("[Trace] @env_session:  'pub-sc-alpha-4100-12519617'", &env) == 41000 &&
                               env == "pub" && envKept &&
                               Log::versionIn("[Trace] @env_session:  'PTU-sc-alpha-500-13215521'", &ptu) == 50000 &&
                               ptu == "ptu" && Log::versionIn("'pub-sc-alpha-490-12232306'") == 40900 &&
                               Log::versionIn("'pub-sc-alpha-4103-13165946'") == 41003 &&
                               Log::versionIn("'pub-sc-alpha-41-1'") == 0 && Log::versionIn("'pub-sc-alpha-4100'") == 0 &&
                               Log::versionIn("'pub-sc-alpha-1234567-1'") == 0 && Log::versionText(41000) == "4.10.0" &&
                               Log::versionText(40900) == "4.9.0" && Log::versionText(41003) == "4.10.3" &&
                               SCMiner::Reputation::versionName(50000) == "5.0.0" &&
                               SCMiner::Feedback::gameName(41003) == "4.10.3" && SCMiner::Feedback::gameName(0).empty() &&
                               SCMiner::Feedback::gameName(1000000).empty(),
                           "Game log line: the servers' name says the game - 4100 is 4.10.0, 490 4.9.0, PTU's the "
                           "ptu - and two figures, no dash after them or seven figures say none");
    }
    // ---- two stamps either side of midnight UTC ----
    {
        // The player picks a target in one ship, the game plots a route for
        // another, then the player picks in that one: the route is held for
        // the pick and counts when the pick follows within 5 s - at noon and
        // at midnight alike
        auto heldRouteCounts = [](const std::string& pickA, const std::string& routeB, const std::string& pickB) {
            SCMiner::GameState state;
            auto feed = [&](const std::string& line) {
                SCMiner::GameState::Event event;
                if (SCMiner::GameState::parse(line, &event)) state.apply(event);
            };
            auto pick = [](const std::string& at, const std::string& ship) {
                return "<" + at + "Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL][41716] | "
                       "NOT AUTH | " + ship + "|CSCItemNavigation::OnPlayerSelectedQuantumTarget|Player has selected "
                       "point LOC_RR_S2_L4 as their destination, routing locally [Team_CGP4][QuantumTravel]";
            };
            const std::string mole = "ARGO_MOLE_820000000404[820000000404]";
            const std::string prospector = "MISC_Prospector_824000000606[824000000606]";
            feed(pick(pickA, mole));
            feed("<" + routeB + "Z> [Notice] <Calculate Route> [ItemNavigation][CL][41716] | NOT AUTH | " + prospector +
                 "|CSCItemNavigation::CalculateRoute|Projected Start Location is Monox for route to destination "
                 "LOC_RR_S2_L4 [Team_CGP4][QuantumTravel]");
            feed(pick(pickB, prospector));
            return state.place() == "Monox";
        };
        allPassed &= check(heldRouteCounts("2026-11-21T11:59:50.000", "2026-11-21T11:59:59.800",
                                           "2026-11-21T12:00:00.100") &&
                               heldRouteCounts("2026-11-21T23:59:50.000", "2026-11-21T23:59:59.800",
                                               "2026-11-22T00:00:00.100") &&
                               !heldRouteCounts("2026-11-21T23:59:50.000", "2026-11-21T23:59:52.800",
                                                "2026-11-22T00:00:00.100"),
                           "Game log line: a route held for the ship the player picks in next counts across midnight "
                           "UTC as at noon - and not when the pick comes more than 5 seconds later");
    }
    // ---- JSON and CSV text ----
    {
        // four JSON string writers were in the core: three gave these bytes,
        // Feedback's wrote \r and \t as \u000d and \u0009 and escaped DEL
        const std::string raw = "a\"b\\c\n\r\t\x01\x1f\x7f \xC3\xA9";
        const std::string want = "\"a\\\"b\\\\c\\n\\r\\t\\u0001\\u001f\x7f \xC3\xA9\"";
        std::string appended = "x:";
        SCMiner::appendJsonText(appended, raw);
        allPassed &= check(SCMiner::jsonText(raw) == want && appended == "x:" + want &&
                               SCMiner::jsonText("") == "\"\"" && SCMiner::UexReports::jsonText(raw) == want &&
                               SCMiner::PhoneServer::jsonString(raw) == want,
                           "JSON text: a quote, a backslash, a line break, CR and tab are escaped by name, other "
                           "control bytes as \\u00xx, DEL and UTF-8 stand as they are - under every old name alike");
        // ...and none of those three reaches Feedback's writer: its texts are
        // made plain first, so its message bytes stay what they were
        allPassed &= check(SCMiner::Feedback::body(" a\tb\r\nc\x7f ", "N\tM", "3.1.0", 41003, "LIVE + HOTFIX", "windows",
                                                   0) ==
                               "{\"text\":\"a b\\nc\",\"name\":\"N M\",\"version\":\"3.1.0\",\"game\":41003,"
                               "\"channel\":\"LIVE\",\"os\":\"windows\"}",
                           "JSON text: a feedback message with a tab, a CR and a DEL goes out as the same bytes as "
                           "before - a space, a line break and nothing");
        allPassed &= check(SCMiner::csvQuoted("Quantainium, raw") == "\"Quantainium, raw\"" &&
                               SCMiner::csvQuoted("the \"big\" one\r\nhere") == "\"the 'big' one  here\"" &&
                               SCMiner::csvQuoted("") == "\"\"" && SCMiner::csvQuoted("\xC3\xA9'") == "\"\xC3\xA9'\"",
                           "CSV text: a field is quoted, a quote in it made an apostrophe and a line break a space; "
                           "an empty one is two quotes");
    }
    // ---- the process list ----
    {
        // one walk of the list for the game's start, whether it runs and the
        // launcher waiter; the names compared case aside, as _wcsicmp did
        namespace Files = SCMiner::GameFiles;
        bool found = true;
#ifdef _WIN32
        found = Files::processId({L"no-such-program-of-bedrock.exe", L"BEDROCK.EXE"}) != 0;
#endif
        allPassed &= check(found && Files::processId({L"no-such-program-of-bedrock.exe"}) == 0 &&
                               Files::processId({}) == 0,
                           "Processes: a running program is found by any of the names asked for, case aside, and "
                           "one that does not run is not");
    }
    checkProcessLists(allPassed);
    // ---- a part's name without its last words ----
    {
        // the copies all cut only from a longer name: a name that is the
        // tail alone stays whole
        allPassed &= check(SCMiner::nameWithout("Rieger-C3 Module", " Module") == "Rieger-C3" &&
                               SCMiner::nameWithout("Helix I Mining Laser", " Mining Laser") == "Helix I" &&
                               SCMiner::nameWithout("FOCUSIIIMODULE", "MODULE") == "FOCUSIII" &&
                               SCMiner::nameWithout(" Module", " Module") == " Module" &&
                               SCMiner::nameWithout("Surge", " Module") == "Surge" &&
                               SCMiner::nameWithout("Module", " Module") == "Module" &&
                               SCMiner::nameWithout("Rieger-C3 module", " Module") == "Rieger-C3 module" &&
                               SCMiner::nameWithout("", " Module").empty(),
                           "Part names: the last words come off a longer name - Module, Mining Laser - and a name "
                           "that is nothing but them, ends otherwise or in another case stays whole");
    }
    // ---- a file read and written whole ----
    {
        namespace fs = std::filesystem;
        namespace Whole = SCMiner::WholeFile;
        std::error_code ec;
        const fs::path dir = fs::temp_directory_path(ec) / "bedrock_selftest_wholefile";
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        const fs::path file = dir / "bytes.bin";
        const std::string bytes("a\0b\r\n\xC3\xA9\n", 8);
        const bool wrote = Whole::write(file, bytes);
        std::string back = "old", none = "kept";
        const bool read = Whole::read(file, back);
        const bool missing = !Whole::read(dir / "none.bin", none) && none == "kept";
        const bool upTo = Whole::readUpTo(file, 8) == bytes && Whole::readUpTo(file, 7).empty() &&
                          Whole::readUpTo(dir / "none.bin", 100).empty();
        const bool nowhere = !Whole::write(dir / "no-folder" / "x.txt", "x");
        std::string empty = "old";
        const bool emptied = Whole::write(file, "") && Whole::read(file, empty) && empty.empty();
        allPassed &= check(wrote && read && back == bytes && missing && upTo && nowhere && emptied,
                           "Whole files: written and read back byte for byte - a zero, CR LF, UTF-8 - a file over "
                           "the limit or not there read as nothing, and no file written into a folder that is not");
        fs::remove_all(dir, ec);
    }
    // ---- evidence kept when its file cannot be opened at first ----
    [&] {
        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path root = fs::temp_directory_path(ec) / "bedrock_selftest_archive";
        fs::remove_all(root, ec);
        const fs::path live = root / "LIVE" / "Game.log";
        fs::create_directories(live.parent_path(), ec);
        const fs::path archive = root / "data" / SCMiner::BlueprintLibrary::ARCHIVE_NAME;
        // a folder where the file goes: the file cannot be opened
        fs::create_directories(archive, ec);
        auto received = [](const char* time, const char* name) {
            return std::string("<2026-08-27T") + time +
                   ".000Z> [Notice] <SHUDEvent_OnNotification> Added notification \"Received Blueprint: " + name +
                   ": \" [3] to queue. New queue size: 1\n";
        };
        { std::ofstream(live, std::ios::binary) << received("10:00:00", "FS-9 LMG"); }
        SCMiner::AppPaths::useDataFolder(root / "data");
        {
            SCMiner::BlueprintLibrary lib;
            lib.load();
            lib.setGameLog(live);
            for (int i = 0; i < 3; i++) lib.poll();
            fs::remove_all(archive, ec);
            { std::ofstream(live, std::ios::binary | std::ios::app) << received("10:05:00", "Arrowhead Sniper Rifle"); }
            for (int i = 0; i < 3; i++) lib.poll();
        }
        SCMiner::AppPaths::useDataFolder({});
        std::string kept;
        SCMiner::WholeFile::read(archive, kept);
        fs::remove_all(root, ec);
        allPassed &= check(kept.find("Received Blueprint: FS-9 LMG") != std::string::npos &&
                               kept.find("Received Blueprint: Arrowhead Sniper Rifle") != std::string::npos,
                           "Blueprint library: a line whose evidence file could not be opened is written there "
                           "the next time it can be, with the lines after it");
    }();
    // ---- the files that make a plugin: what its signature hashes, what its package carries ----
    [&] {
        namespace P = SCMiner::Plugins;
        const TempFolder temp("bedrock_selftest_pluginfiles");
        const std::filesystem::path folder = temp.path() / "probe";
        writeFile(folder / "plugin.json", "{\"id\":\"probe\",\"version\":\"1\"}");
        writeFile(folder / "main.lua", "-- probe\n");
        writeFile(folder / "data" / "a.json", "{}");
        writeFile(folder / "plugin.sig", "signature");
        const std::string manifest = P::manifestOf(folder);
        std::string why;
        const std::string package = P::pack(folder, std::string("signature"), why);
        std::string names;
        for (size_t at = 0; at < manifest.size();) {
            const size_t end = manifest.find('\n', at), gap = manifest.find("  ", at);
            if (end == std::string::npos || gap == std::string::npos || gap > end) break;
            names += manifest.substr(gap + 2, end - gap - 2) + ";";
            at = end + 1;
        }
        const size_t files = package.find("\"files\":{"), a = package.find("\"data/a.json\":"),
                     b = package.find("\"main.lua\":"), c = package.find("\"plugin.json\":");
        allPassed &= check(names == "data/a.json;main.lua;plugin.json;" && files != std::string::npos && files < a &&
                               a < b && b < c && c != std::string::npos &&
                               package.find("plugin.sig") == std::string::npos,
                           "Plugins: the signature hashes and the package carries the same files of a plugin's "
                           "folder, by their path, plugin.sig not among them");
    }();
    // ---- the plugins' mark of the older logs read, on a first install ----
    [&] {
        namespace P = SCMiner::Plugins;
        namespace fs = std::filesystem;
        std::error_code ec;
        const TempFolder temp("bedrock_selftest_historymark");
        // a plugin that never saves anything: its state folder is not there
        const fs::path game = temp.path() / "game", plugins = temp.path() / "plugins", state = temp.path() / "state";
        const auto now = fs::file_time_type::clock::now();
        for (int i = 1; i <= 60; i++) {
            const fs::path file = game / "logbackups" / ("b" + std::to_string(100 + i) + ".log");
            // the 51st long, so the reading stops after it, before the last ten
            writeFile(file, i == 51 ? std::string(16u << 20, 'x') + "\n" : "<2026-10-01T10:00:00.000Z> MARK\n");
            fs::last_write_time(file, now - std::chrono::minutes(100 - i), ec);
        }
        writeFile(plugins / "hist" / "plugin.json", "{\"id\":\"hist\",\"name\":\"Hist\",\"version\":\"1\"}");
        writeFile(plugins / "hist" / "main.lua", "bedrock.watch('MARK', function(line, old) end, true)\n");
        int done = 0, left = 0;
        {
            P::Host host(plugins, state, "2.7.0", {}, true);
            host.setGameFolder(game);
            host.load();
            for (int i = 0; i < 400 && host.readingHistory("hist", &done) && done < 50; i++) host.tick(1);
        }
        {
            // Bedrock closed and started again
            P::Host host(plugins, state, "2.7.0", {}, true);
            host.setGameFolder(game);
            host.load();
            host.readingHistory("hist", nullptr, &left);
        }
        allPassed &= check(done >= 50 && done < 60 && left == 10,
                           "Plugins: a Bedrock closed half way through a plugin's first read of the older logs "
                           "starts again after the fiftieth backup, though the plugin has saved nothing");
    }();
    // ---- the install header, for the updater and the app's services ----
    allPassed &= check(SCMiner::Updater::installHeader("0123abcd") ==
                               std::vector<std::string>{"X-Bedrock-Install: 0123abcd"} &&
                           SCMiner::Updater::installHeader("").empty(),
                       "Updater: the install header names the install's id, and there is none without an id");
    // ---- UEX's answer envelope and its box sizes ----
    [&] {
        auto read = [](const std::string& json, bool& rows) {
            SCMiner::JsonValue answer;
            std::string why;
            SCMiner::parseJson(json, answer, why);
            why.clear();
            rows = SCMiner::uexRows(answer, why) != nullptr;
            return why;
        };
        bool r1 = true, r2 = true, r3 = true, r4 = false;
        const std::string w1 = read("{\"status\":\"error\",\"data\":[]}", r1), w2 = read("{\"data\":[]}", r2),
                          w3 = read("{\"status\":\"ok\",\"data\":{}}", r3),
                          w4 = read("{\"status\":\"ok\",\"data\":[]}", r4);
        allPassed &= check(!r1 && w1 == "UEX responded: error" && !r2 && w2 == "UEX responded: nothing" && !r3 &&
                               w3 == "Response contained no data" && r4 && w4.empty() &&
                               SCMiner::uexBoxSizes("1,2,x,32,0,") == std::vector<int>{1, 2, 32} &&
                               SCMiner::uexBoxSizes("").empty(),
                           "UEX: an answer's rows are taken with status ok and a data list, else UEX's word or "
                           "the missing data is said; box sizes read off their list, what is no size left out");
    }();
    // ---- the refinery terminal's picture: a grey one is refused ----
    [&] {
        SCMiner::TextLineReader* const lines = panelLines();
        const cv::Mat grey(600, 800, CV_8UC1, cv::Scalar(200));
        allPassed &= check(lines && !SCMiner::findDeliveredNotice(grey, *lines) &&
                               SCMiner::findRefineryBars(grey).empty(),
                           "Refinery terminal: a one-channel picture is no terminal's - no delivered notice, no bars");
    }();
    // ---- the plugins' older logs, read a piece at a time ----
    [&] {
        namespace P = SCMiner::Plugins;
        namespace fs = std::filesystem;
        std::error_code ec;
        const TempFolder temp("bedrock_selftest_historypieces");
        const fs::path game = temp.path() / "game", plugins = temp.path() / "plugins", state = temp.path() / "state";
        // 3 MiB and a bit: B cut by the first piece's end, C at the third's start, D without a line end
        const std::string filler = std::string(999, 'x') + "\n";
        std::string big = "<2026-10-01T10:00:00.000Z> MARK A\n";
        while (big.size() + filler.size() < (1u << 20) - 10) big += filler;
        big += std::string((1u << 20) - 10 - big.size() - 1, 'y') + "\n";
        big += "<2026-10-01T10:00:01.000Z> MARK B\n";
        while (big.size() + filler.size() < (2u << 20)) big += filler;
        big += std::string((2u << 20) - big.size() - 1, 'z') + "\n";
        big += "<2026-10-01T10:00:02.000Z> MARK C\n";
        while (big.size() < (3u << 20)) big += filler;
        big += "<2026-10-01T10:00:03.000Z> MARK D";
        writeFile(game / "logbackups" / "big.log", big);
        writeFile(game / "logbackups" / "next.log", "<2026-10-02T10:00:00.000Z> MARK E\n");
        const auto now = fs::file_time_type::clock::now();
        fs::last_write_time(game / "logbackups" / "big.log", now - std::chrono::hours(48), ec);
        fs::last_write_time(game / "logbackups" / "next.log", now - std::chrono::hours(24), ec);
        writeFile(plugins / "pieces" / "plugin.json", "{\"id\":\"pieces\",\"name\":\"Pieces\",\"version\":\"1\"}");
        writeFile(plugins / "pieces" / "main.lua",
                  "local got = {}\n"
                  "bedrock.watch('MARK', function(line, old) got[#got + 1] = line:match('MARK (%w+)') end, true)\n"
                  "function draw(ui) ui.text(table.concat(got, ',')) end\n");
        std::string seen = "?";
        {
            P::Host host(plugins, state, "2.7.0", {}, true);
            host.setGameFolder(game);
            host.load();
            for (int i = 0; i < 400 && host.readingHistory("pieces"); i++) host.tick(1);
            P::UiState st;
            const auto items = host.draw("pieces", st);
            if (!items.empty()) seen = items[0].text;
        }
        allPassed &= check(seen == "A,B,C,D,E",
                           "Plugins: an older log read in pieces hands the plugin each line it watches once and in "
                           "order - the one a piece's end cuts and the last without a line end too (" + seen + ")");
    }();
    // ---- the live log's whole lines, for GameState and the blueprint library ----
    [&] {
        const TempFolder temp("bedrock_selftest_wholelines");
        const std::filesystem::path log = temp.path() / "Game.log";
        std::string got[3];
        bool read[3] = {};
        std::uintmax_t at = 0;
        // grown in three writes, the second line cut between the first two
        const char* const writes[3] = {"<a> one\n<b> tw", "o\n<c> thr", "ee\n"};
        std::string sofar;
        for (int i = 0; i < 3; i++) {
            sofar += writes[i];
            writeFile(log, sofar);
            read[i] = SCMiner::GameLogLine::wholeLinesFrom(log, at, got[i]);
            at += got[i].size();
        }
        std::string none = "x";
        const bool missing = !SCMiner::GameLogLine::wholeLinesFrom(temp.path() / "nothing.log", 0, none) && none.empty();
        allPassed &= check(read[0] && read[1] && read[2] && got[0] == "<a> one\n" && got[1] == "<b> two\n" &&
                               got[2] == "<c> three\n" && at == sofar.size() && missing,
                           "Game log: what is read off a growing log ends at its last newline - a line written in "
                           "two goes once, whole; a log that cannot be opened is no read");
    }();
    // ---- which mining ship the log names, for every reader that asks ----
    [&] {
        const auto said = [](const char* s) { return std::string(s ? s : "-"); };
        std::string got;
        for (const char* name : {"MISC Prospector", "Argo MOLE Teach's Special", "Drake Golem Teach's Special",
                                 "GAMA_Hyun", "Greycat ROC", "Anvil Arrastra", "RSI Orion", "Drake Cutlass Black",
                                 ""}) {
            const std::string ship = name;
            got += SCMiner::RockScans::shipKind(ship) + "/" + said(SCMiner::hudShipOf(ship, true)) +
                   said(SCMiner::hudShipOf(ship, false)) + "/" + said(SCMiner::gaugeShipOf(ship, true)) +
                   said(SCMiner::gaugeShipOf(ship, false)) + "/" + (SCMiner::hyunShip(ship) ? "h" : "") +
                   (SCMiner::panelsWanted(ship, true) ? "w" : "") + ";";
        }
        allPassed &= check(got == "prospector/prospector-/prospector-/w;"
                                  "mole/--/molemole/w;"
                                  "golem/golem-/golem-/w;"
                                  "hyun/--/--/hw;"
                                  "/--/--/w;/--/--/w;/--/--/w;"
                                  "/--/--/;"
                                  "/--/--/w;",
                           "Ships: the log's ship name read the one way for the rock scans' kind, the HUD, the gauge, "
                           "the Hyun and whether to look for a panel - the MOLE's gauge out of the seat too (" +
                               got + ")");
    }();
    // ---- version numbers: one compare for the updater and the plugin list ----
    {
        // The plugin list's rule for both (the user's decision of 26.11.): the
        // part a suffix cuts counts - the updater read "4.9.5-beta" as 4.9
        // before - and a part not there is 0. order: -1 older, 0 the same, 1 newer
        struct Pair {
            const char* a;
            const char* b;
            int order;
        };
        const Pair pairs[] = {
            {"2.10.1", "2.9.0", 1},     {"4.8.0", "4.8.0", 0},       {"4.9.0", "4.10.0", -1},
            {"3.0", "3.0.0", 0},        {"3", "3.0.1", -1},          {"3.0.1", "3", 1},
            {"4.9.5-beta", "4.9.4", 1}, {"4.9.5-beta", "4.9.5", 0},  {"4.9.0-beta", "4.9.0", 0},
            {"4.9.5-rc1", "4.9.6", -1}, {"4.9.5-beta", "4.9.5.1", -1}, {"", "0", 0},
            {"v2", "0", 0},             {"abc", "0.0.1", -1},
        };
        bool same = true;
        for (const Pair& p : pairs) {
            const int order = SCMiner::Versions::older(p.a, p.b) ? -1 : SCMiner::Versions::older(p.b, p.a) ? 1 : 0;
            same &= order == p.order && SCMiner::Plugins::olderVersion(p.a, p.b) == (order < 0) &&
                    SCMiner::Updater::isNewer(p.a, p.b) == (order > 0);
        }
        // What the updater takes as a version stays its own: a number before the first dot
        const std::string tail = "\nurl=https://example.org/b.zip\nurl_linux=https://example.org/b.AppImage\nsha256=" +
                                 std::string(64, 'a') + "\nsha256_linux=" + std::string(64, 'a') + "\n";
        SCMiner::Updater::Release r;
        same &= SCMiner::Updater::parseManifest("version=4.9.5-beta" + tail, r) &&
                SCMiner::Updater::parseManifest("version=.5" + tail, r) &&
                !SCMiner::Updater::parseManifest("version=4-beta" + tail, r) &&
                !SCMiner::Updater::parseManifest("version=v4.9" + tail, r);
        allPassed &= check(same, "Versions: the updater and the plugin list compare by the full number - 2.10.1 after "
                                 "2.9.0, 3.0 the same as 3.0.0, 4.9.5-beta after 4.9.4 and the same as 4.9.5; the "
                                 "updater's version file still wants a number before the first dot (4-beta, v4.9 refused)");
    }
#ifdef _WIN32
    // `write` called while another handle holds `file` with its first megabyte
    // locked, as a sync client or a virus scanner may: the file opens for
    // writing, but no byte of it can be written - a write that fails where a
    // full disk cannot be built. True where the lock was taken and `write`
    // said no.
    const auto refusedWhileHeld = [](const std::filesystem::path& file, const auto& write) {
        const HANDLE held = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (held == INVALID_HANDLE_VALUE) return false;
        OVERLAPPED from{};
        const bool locked =
            LockFileEx(held, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1u << 20, 0, &from) != 0;
        const bool refused = locked && !write();
        if (locked) UnlockFileEx(held, 0, 1u << 20, 0, &from);
        CloseHandle(held);
        return refused;
    };
#endif
    // ---- a note whose save cannot be written ----
    [&] {
        const TempFolder temp("bedrock_selftest_notesave");
        SCMiner::AppPaths::useDataFolder(temp.path());
        bool saved = false, refused = true;
        std::string kept;
        {
            SCMiner::NoteBook book;
            book.load();
            const int made = book.addNote(0, "Route");
            saved = made >= 0 && book.writeBody(0, made, "kept text");
#ifdef _WIN32
            if (saved) {
                refused = refusedWhileHeld(book.folders()[0].notes[made].path,
                                           [&] { return book.writeBody(0, made, "new text"); }) &&
                          book.lastError() == "Cannot write the note";
            }
#endif
            if (saved) kept = book.body(0, made);
        }
        SCMiner::AppPaths::useDataFolder({});
        allPassed &= check(saved && refused && kept == "kept text",
                           "Notes: a save that cannot be written says so, and the note keeps the text it had");
    }();
    // ---- a whole file that opens but cannot take its bytes ----
    [&] {
        bool refused = true;
#ifdef _WIN32
        const TempFolder temp("bedrock_selftest_heldfile");
        const std::filesystem::path file = temp.path() / "Bedrock notes.txt";
        writeFile(file, "old");
        refused = refusedWhileHeld(file, [&] { return SCMiner::WholeFile::write(file, "BEDROCK NOTES 1\r\n"); });
#else
        // the device that is always full: it opens, and no byte goes in
        std::error_code ec;
        if (std::filesystem::exists("/dev/full", ec)) {
            refused = !SCMiner::WholeFile::write("/dev/full", "BEDROCK NOTES 1\r\n");
        }
#endif
        allPassed &= check(refused, "Whole files: a file that opens but cannot take its bytes - held by another "
                                    "program, on a full disk - is not reported written");
    }();
    // ---- the names Windows reads as devices, for the notes and the languages ----
    {
        bool devices = true, words = true;
        for (const char* name : {"con", "PRN", "Aux", "nuL", "com0", "COM5", "Com9", "lpt0", "LPT4", "lpt9"}) {
            devices &= SCMiner::AppPaths::deviceName(name);
        }
        for (const char* name : {"", "co", "com", "com10", "comx", "lpt", "console"}) {
            words &= !SCMiner::AppPaths::deviceName(name);
        }
        allPassed &= check(devices && words && SCMiner::NoteBook::sanitise("COM5") == "COM5 note" &&
                               SCMiner::NoteBook::sanitise("lpt9") == "lpt9 note" &&
                               SCMiner::NoteBook::sanitise("LPT0") == "LPT0 note" &&
                               SCMiner::NoteBook::sanitise("COM10") == "COM10",
                           "File names: con, prn, aux, nul, com0 to com9 and lpt0 to lpt9 are devices in any case - "
                           "a note so named gets a word more - and com, com10 or console are not");
    }
    // ---- a text written in the system's text mode ----
    [&] {
        const TempFolder temp("bedrock_selftest_textmode");
        std::error_code ec;
        std::filesystem::create_directories(temp.path(), ec);
        const std::string text = "# Bedrock\non=1\r\n\nport=8080\n";
        { std::ofstream(temp.path() / "stream.txt") << text; }
        const bool wrote = SCMiner::WholeFile::write(temp.path() / "whole.txt", SCMiner::WholeFile::textMode(text));
        allPassed &= check(wrote && readFile(temp.path() / "whole.txt") == readFile(temp.path() / "stream.txt") &&
                               SCMiner::WholeFile::textMode("").empty(),
                           "Whole files: a text in the system's text mode is written with the bytes a stream without "
                           "binary gives it - a carriage return before each line end under Windows");
    }();
    // ---- a file read whole up to a limit, told from an empty one ----
    [&] {
        namespace Whole = SCMiner::WholeFile;
        const TempFolder temp("bedrock_selftest_readupto");
        writeFile(temp.path() / "empty.txt", "");
        writeFile(temp.path() / "four.txt", "four");
        std::string empty = "x", four, over = "kept", folder = "kept", none = "kept";
        allPassed &= check(Whole::readUpTo(temp.path() / "empty.txt", 4, empty) && empty.empty() &&
                               Whole::readUpTo(temp.path() / "four.txt", 4, four) && four == "four" &&
                               !Whole::readUpTo(temp.path() / "four.txt", 3, over) && over == "kept" &&
                               !Whole::readUpTo(temp.path(), 4, folder) && folder == "kept" &&
                               !Whole::readUpTo(temp.path() / "none.txt", 4, none) && none == "kept",
                           "Whole files: a file read up to a limit is there and empty, or there whole - one byte "
                           "longer, a folder or none is no read and leaves what was read before");
    }();
    // ---- upper case, the ASCII way ----
    allPassed &= check(Text::upperAscii("az AZ 09 @[\\]^_`{ tech-preview") == "AZ AZ 09 @[\\]^_`{ TECH-PREVIEW" &&
                           Text::upperAscii("\xC3\xA4rger \xC3\xBC") == "\xC3\xA4RGER \xC3\xBC" &&
                           Text::upperAscii("").empty() &&
                           SCMiner::AppPaths::fileChannel("tech-preview") == "TECH-PREVIEW" &&
                           SCMiner::AppPaths::fileChannel("Hotfix").empty(),
                       "Text tools: upperAscii turns a to z and nothing else - not the marks beside them, not a byte "
                       "of UTF-8 - and a channel's files carry its name in it");
    // ---- the count the marks of what was read keep a file's time in ----
    [&] {
        const TempFolder temp("bedrock_selftest_markseconds");
        const std::filesystem::path file = temp.path() / "Game.log";
        writeFile(file, "x");
        long long from1601 = 0;
#ifdef _WIN32
        from1601 = 11644473600LL;   // the seconds from 1601 to 1970
#endif
        const long long since1970 = SCMiner::FileTimes::writtenAt(file);
        allPassed &= check(since1970 > 0 && SCMiner::FileTimes::markSeconds(file) == since1970 + from1601 &&
                               SCMiner::FileTimes::markSeconds(temp.path() / "none.log") == 0,
                           "File times: the marks of what was read count a file's time from 1601 under Windows, as "
                           "the marks stored so far do, from 1970 under Linux - and 0 where there is no file");
    }();
    // ---- a note's pictures ----
    {
        using SCMiner::NoteBook;
        allPassed &= check(NoteBook::isPicture("a.JPG") && NoteBook::isPicture("b.jpeg") &&
                               NoteBook::isPicture("c.Png") && !NoteBook::isPicture("d.gif") &&
                               !NoteBook::isPicture("e.txt") && !NoteBook::isPicture("f") &&
                               !NoteBook::isPicture("jpg"),
                           "Notes: a note's pictures are its .jpg, .jpeg and .png files, in any case, and nothing "
                           "else");
    }
    // ---- a count in a field of Bedrock's own files ----
    allPassed &= check(Text::countIn("7", 9) == 7 && Text::countIn("0", 9) == 0 && Text::countIn(" 12", 99) == 12 &&
                           Text::countIn("+5", 9) == 5 && Text::countIn("12", 9) == -1 &&
                           Text::countIn("-1", 9) == -1 && Text::countIn("3x", 9) == -1 && Text::countIn("", 9) == -1 &&
                           Text::countIn("99999999999999999999", std::numeric_limits<long long>::max()) == -1,
                       "Text tools: a field's count is the whole field in figures, a blank or a plus before them "
                       "taken, 0 to its most - over it, below 0, with a letter after or past a long long it is none");
    // ---- a code point in UTF-8 ----
    {
        std::string utf8;
        for (char32_t c : {0x41u, 0x7Fu, 0x80u, 0x7FFu, 0x800u, 0xFFFFu, 0x10000u, 0x10FFFFu}) {
            Text::appendUtf8(utf8, c);
        }
        allPassed &= check(utf8 == std::string("A\x7F" "\xC2\x80" "\xDF\xBF" "\xE0\xA0\x80" "\xEF\xBF\xBF"
                                               "\xF0\x90\x80\x80" "\xF4\x8F\xBF\xBF"),
                           "Text tools: a code point goes into UTF-8 in one byte to U+007F, two to U+07FF, three to "
                           "U+FFFF and four to U+10FFFF");
    }
    // ---- lower-case hex: the ids and tokens Bedrock draws and is handed back ----
    {
        const std::string a = Text::randomHex(12), b = Text::randomHex(12), id = Text::randomHex(32);
        allPassed &= check(a.size() == 12 && Text::isLowerHex(a) && a != b && id.size() == 32 && Text::isLowerHex(id) &&
                               Text::isLowerHex("0123456789abcdef") && !Text::isLowerHex("") &&
                               !Text::isLowerHex("0A") && !Text::isLowerHex("g") &&
                               SCMiner::Updater::validInstallId(id) && SCMiner::PhoneServer::tokenOk(a) &&
                               !SCMiner::PhoneServer::tokenOk(a.substr(0, 7)),
                           "Text tools: a random id is lower-case hex of the length asked for, and two are not the "
                           "same; hex is 0-9 and a-f alone, and an empty text is none");
    }
    // ---- a service's answer, read strictly ----
    [&] {
        SCMiner::JsonValue answer, one, list;
        const bool object =
            SCMiner::parseObject("{\"ok\":true,\"n\":7,\"f\":1.5,\"big\":4503599627370498,\"s\":\"7\"}", answer);
        long long n = 0, f = 0, big = 0, s = 0;
        std::string text, none = "kept";
        const long long most = SCMiner::JSON_WHOLE_MOST;
        allPassed &= check(object && SCMiner::answerOk(answer) && SCMiner::wholeMember(answer.find("n"), 1, most, n) &&
                               n == 7 && !SCMiner::wholeMember(answer.find("f"), 1, most, f) &&
                               !SCMiner::wholeMember(answer.find("big"), 1, most, big) &&
                               !SCMiner::wholeMember(answer.find("s"), 1, most, s) &&
                               SCMiner::textMember(answer, "s", text) && text == "7" &&
                               !SCMiner::textMember(answer, "n", none) && none == "kept" &&
                               SCMiner::parseObject("{\"ok\":1}", one) && !SCMiner::answerOk(one) &&
                               !SCMiner::parseObject("[1]", list),
                           "JSON text: a service's answer is one object that says ok as a real true; a whole member "
                           "takes 7 and refuses 1.5, 2^52+2 and the string \"7\"");
    }();
    // ---- plain http refused before anything goes out ----
    [&] {
        std::string body = "x", why;
        SCMiner::HttpAnswer answer;
        const bool got = SCMiner::httpsGet("http://example.org/x", {}, body, why);
        const bool posted = SCMiner::httpsPost("http://example.org/x", {}, "{}", answer);
        allPassed &= check(!got && body.empty() && why == "Only https is accepted: http://example.org/x" && !posted &&
                               answer.why == "Only https is accepted: http://example.org/x" && answer.status == 0,
                           "Https: a GET and a POST to plain http are refused before anything goes out, and say so");
    }();
    // ---- SHA-256, for the game files' backups and the update package ----
    allPassed &= check(
        SCMiner::GameFiles::sha256("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" &&
            SCMiner::GameFiles::sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" &&
            SCMiner::GameFiles::sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
                "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1" &&
            SCMiner::GameFiles::sha256(std::string(1000000, 'a')) ==
                "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0",
        "SHA-256: the standard's answers for nothing, abc, the two-block text and a million a's - the one the "
        "update package is checked with");
    // ---- a note whose save failed, as the notes window tells it ----
    [&] {
        using SCMiner::NoteBook;
        const TempFolder temp("bedrock_selftest_noteunsaved");
        SCMiner::AppPaths::useDataFolder(temp.path());
        bool failed = false, reread = false, typed = false, done = false;
        {
            NoteBook book;
            book.load();
            const int made = book.addNote(0, "Route");
            if (made >= 0 && book.writeBody(0, made, "old text")) {
                // a folder with a file in it where the save is written first
                std::filesystem::path blocked = book.folders()[0].notes[made].path;
                blocked += ".new";
                writeFile(blocked / "x", "x");
                failed = !book.writeBody(0, made, "typed") &&
                         NoteBook::saveOf(book.folders()[0].notes[made], false) == NoteBook::Save::Failed;
                book.load();
                const auto& note = book.folders()[0].notes[0];
                reread = book.folders()[0].notes.size() == 1 && note.name == "Route" &&
                         NoteBook::saveOf(note, false) == NoteBook::Save::Failed && book.body(0, 0) == "old text";
                typed = NoteBook::saveOf(note, true) == NoteBook::Save::Failed;
                std::error_code ec;
                std::filesystem::remove_all(blocked, ec);
                done = book.writeBody(0, 0, "typed") && book.body(0, 0) == "typed" &&
                       NoteBook::saveOf(book.folders()[0].notes[0], false) == NoteBook::Save::Done &&
                       NoteBook::saveOf(book.folders()[0].notes[0], true) == NoteBook::Save::Waiting;
            }
        }
        SCMiner::AppPaths::useDataFolder({});
        allPassed &= check(failed && reread && typed && done,
                           "Notes: a note whose save cannot be written is told so in the window - read again from "
                           "disk and typed in too - until a save goes through");
    }();
    // ---- a moment as the player's clock shows it ----
    {
        std::tm local{};
        local.tm_year = 2026 - 1900;
        local.tm_mon = 10;
        local.tm_mday = 26;
        local.tm_hour = 7;
        local.tm_min = 5;
        local.tm_sec = 9;
        local.tm_isdst = -1;
        const std::time_t when = std::mktime(&local);
        namespace Local = SCMiner::LocalTime;
        // the old copies wrote into 16 to 48 bytes; the longest format now is
        // the session folder's
        const std::string fits(63, 'x'), over(64, 'x');
        allPassed &= check(Local::text("%Y-%m-%d %H:%M", when) == "2026-11-26 07:05" &&
                               Local::text("%Y-%m-%d %H%M", when) == "2026-11-26 0705" &&
                               Local::text("session_%Y%m%d_%H%M%S", when) == "session_20261126_070509" &&
                               Local::text(fits.c_str(), when) == fits && Local::text(over.c_str(), when).empty() &&
                               Local::text("", when).empty() && Local::text("%H:%M").size() == 5,
                           "Local time: a moment as the player's clock shows it, in the format asked for, up to 63 "
                           "bytes - a longer text is none");
    }
    // ---- plain sockets: an answer of more than a megabyte ----
    [&] {
        using SCMiner::PhoneServer;
        // noise, so that the picture's PNG stays about as big as its pixels
        PhoneServer::Picture picture;
        picture.width = 1024;
        picture.height = 1024;
        picture.bgra.resize((size_t)picture.width * picture.height * 4);
        std::uint32_t noise = 12345;
        for (size_t i = 0; i < picture.bgra.size(); i++) {
            noise = noise * 1664525u + 1013904223u;
            picture.bgra[i] = i % 4 == 3 ? 255 : (std::uint8_t)(noise >> 24);
        }
        const std::vector<std::uint8_t> png = PhoneServer::png(picture);
        const std::string token = PhoneServer::newToken();
        bool whole = false;
        PhoneServer server;
        if (png.size() > (2u << 20) && server.start(token, 0, true)) {
            const int port = server.port();
            PhoneServer::fetchLocal(port, "/" + token + "/state?view=overlay&w=1170");
            server.publish(PhoneServer::View::Overlay, picture);
            const std::string frame = PhoneServer::fetchLocal(port, "/" + token + "/frame?view=overlay&n=1");
            const size_t body = frame.find("\r\n\r\n");
            whole = frame.rfind("HTTP/1.1 200 OK", 0) == 0 && body != std::string::npos &&
                    frame.compare(body + 4, std::string::npos, std::string(png.begin(), png.end())) == 0;
            server.stop();
        }
        allPassed &= check(whole, "Plain sockets: an answer of more than two megabytes - the phone page's picture - "
                                  "arrives whole, sent a megabyte at a time");
    }();
}

}  // namespace selftest_detail
