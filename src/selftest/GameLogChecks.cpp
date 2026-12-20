// The self-test of the ship off Game.log: where the player is and what they fly, which
// hull, the fit that waits for a replacement, the loadout a HUD shows. And where
// Game.log is.
#include "SelfTestSupport.h"
#include "GameLogPlaces.h"
#include "WholeFile.h"

#include <cwctype>
#ifdef _WIN32
#include <windows.h>
#endif

namespace selftest_detail {

// Where Game.log is (GameLogPlaces): the launcher's log and the one it moved
// aside, a folder named outside ASCII, the clues in their order, and a running
// program's exe off the process list - the way the game's is found while it is
// minimised.
void checkGameLogPlaces(bool& allPassed) {
    namespace P = SCMiner::GameLogPlaces;
    namespace fs = std::filesystem;
    const TempFolder temp("bedrock-gamelog-selftest");
    std::error_code ec;
    // two installs: LIVE under a folder with brackets in its name, the PTU
    // under one with an a-umlaut in it, written in UTF-8
    const fs::path live = temp.path() / "Games (SSD)" / "StarCitizen" / "LIVE";
    const fs::path ptu = temp.path() / P::fromUtf8("Spiele") / P::fromUtf8("St\xC3\xA4r Citizen") / "PTU";
    fs::create_directories(live / "Bin64", ec);
    fs::create_directories(ptu, ec);
    writeFile(live / "Game.log", "<LIVE>\n");
    writeFile(ptu / "Game.log", "<PTU>\n");
    // the launcher's lines as its log has them: JSON, the backslashes doubled
    const auto launched = [](const fs::path& folder) {
        std::string doubled;
        for (char c : P::toUtf8(folder)) {
            doubled += c;
            if (c == '\\') doubled += '\\';
        }
        return "{ \"t\":\"2026-11-27 20:56:56.279\", \"[main][info] \": \"[Launcher::launch] Launching Star Citizen "
               "LIVE from (" + doubled + ")\"  },\n";
    };
    const std::string other = "{ \"t\":\"2026-11-27 21:00:00.000\", \"[main][info] \": \"[Library] Games refreshed\" },\n";
    const fs::path logs = temp.path() / "rsilauncher" / "logs";
    fs::create_directories(logs, ec);
    {
        // the log just moved aside: nothing launched since, two launches before
        writeFile(logs / "log.log", other);
        writeFile(logs / "log.old.log", launched(ptu) + other + launched(live) + other);
        const fs::path fromOld = P::launchedFrom(logs);
        writeFile(logs / "log.log", other + launched(ptu) + other);
        const fs::path fromNew = P::launchedFrom(logs);
        allPassed &= check(fromOld == live && fromNew == ptu,
                           "the launcher's log.log names the folder it last started the game from, a folder with "
                           "brackets in its name too; with no start in it since the launcher moved it aside at 5 MB, "
                           "log.old.log does");
    }
    {
        P::Clues pinned;
        pinned.pinned = P::toUtf8(ptu / "Game.log");
        P::Clues launcher;
        launcher.launcherLogs = logs;   // log.log: the PTU
        allPassed &= check(P::locate(pinned) == ptu / "Game.log" && P::locate(launcher) == ptu / "Game.log",
                           "a Game.log in a folder named with an umlaut is found from gamelog= and from the launcher's "
                           "log - both are UTF-8, not the ANSI code page");
    }
    {
        P::Clues all;
        all.pinned = P::toUtf8(ptu / "Game.log");
        all.exes = {live / "Bin64" / "StarCitizen.exe"};
        all.launcherLogs = logs;
        all.foundBefore = P::toUtf8(live / "Game.log");
        const fs::path first = P::locate(all);
        all.pinned.clear();
        all.launcherLogs.clear();
        all.foundBefore = P::toUtf8(ptu / "Game.log");
        const fs::path byExe = P::locate(all);
        all.exes.clear();
        const fs::path before = P::locate(all);
        all.foundBefore = P::toUtf8(temp.path() / "gone" / "Game.log");
        const fs::path none = P::locate(all);
        allPassed &= check(first == ptu / "Game.log" && byExe == live / "Game.log" && before == ptu / "Game.log" &&
                               none.empty(),
                           "Game.log comes from gamelog=, else from the running game's exe (<channel>\\Bin64), else "
                           "from the launcher's log, else from where it was found the last time; one that is gone is "
                           "passed over");
    }
    {
        // The channel played last writes the newest log: the PTU's, left ten
        // hours before LIVE's was written, is not the running game's - its
        // last seat is no one's (Application::seated)
        const fs::path root = temp.path() / "RSI" / "StarCitizen";
        for (const char* channel : {"LIVE", "PTU", "EPTU", "TECH-PREVIEW"}) fs::create_directories(root / channel, ec);
        const fs::path liveLog = root / "LIVE" / "Game.log", ptuLog = root / "PTU" / "Game.log";
        writeFile(liveLog, "<LIVE>\n");
        writeFile(ptuLog, "<PTU>\n");
        writeFile(root / "TECH-PREVIEW" / "Game.log", "<TECH-PREVIEW>\n");
        const auto now = fs::file_time_type::clock::now();
        fs::last_write_time(root / "TECH-PREVIEW" / "Game.log", now - std::chrono::hours(20), ec);
        fs::last_write_time(ptuLog, now - std::chrono::hours(10), ec);
        fs::last_write_time(liveLog, now, ec);
        const std::chrono::seconds slack = P::WRITTEN_SINCE_SLACK;
        const fs::path sincePtu = P::writtenSince(ptuLog, slack);
        const fs::path sinceLive = P::writtenSince(liveLog, slack);
        // LIVE's written ten seconds after the PTU's: within the slack
        fs::last_write_time(liveLog, now - std::chrono::hours(10) + std::chrono::seconds(10), ec);
        const fs::path withinSlack = P::writtenSince(ptuLog, slack);
        const fs::path gone = P::writtenSince(root / "HOTFIX" / "Game.log", slack);
        allPassed &= check(!sincePtu.empty() && fs::equivalent(sincePtu, liveLog, ec) && sinceLive.empty() &&
                               withinSlack.empty() && gone.empty(),
                           "a Game.log another channel's beside it has been written since is not the running game's: "
                           "the PTU's, left ten hours before LIVE's, is not - LIVE's, the newest, is, and so is one "
                           "written within half a minute of the other; a channel's folder without a log counts for "
                           "nothing, and a log that is not there has no other written since");
    }
    {
        // Started before the game, Bedrock follows the channel the launcher
        // started last; every half minute the running game's log is followed
        // instead (Application::followRunningGame). The game's exe decides,
        // else the log another channel's was written after
        const fs::path root = temp.path() / "Install" / "StarCitizen";
        fs::create_directories(root / "LIVE" / "Bin64", ec);
        fs::create_directories(root / "PTU" / "Bin64", ec);
        const fs::path liveLog = root / "LIVE" / "Game.log", ptuLog = root / "PTU" / "Game.log";
        writeFile(liveLog, "<LIVE>\n");
        writeFile(ptuLog, "<PTU>\n");
        const auto now = fs::file_time_type::clock::now();
        fs::last_write_time(liveLog, now - std::chrono::hours(2), ec);
        fs::last_write_time(ptuLog, now - std::chrono::hours(2), ec);
        const std::chrono::seconds slack = P::WRITTEN_SINCE_SLACK;
        const fs::path equal = P::runningGameLog(liveLog, {}, slack);
        fs::last_write_time(ptuLog, now, ec);
        const fs::path newer = P::runningGameLog(liveLog, {}, slack);
        const fs::path fromNewer = P::runningGameLog(ptuLog, {}, slack);
        const fs::path liveExe = root / "LIVE" / "Bin64" / "StarCitizen.exe";
        const fs::path byExe = P::runningGameLog(ptuLog, {liveExe}, slack);
        const fs::path exeFollowed = P::runningGameLog(liveLog, {liveExe}, slack);
        const fs::path exeNoLog = P::runningGameLog(liveLog, {temp.path() / "Other" / "Bin64" / "StarCitizen.exe"}, slack);
        const fs::path none = P::runningGameLog({}, {liveExe}, slack);
        allPassed &= check(equal.empty() && !newer.empty() && fs::equivalent(newer, ptuLog, ec) && fromNewer.empty() &&
                               !byExe.empty() && fs::equivalent(byExe, liveLog, ec) && exeFollowed.empty() &&
                               !exeNoLog.empty() && fs::equivalent(exeNoLog, ptuLog, ec) && none.empty(),
                           "the channel followed gives way to the running game's: to the log beside the game's exe, "
                           "else to another channel's log written since - LIVE's to the PTU's written two hours "
                           "later, never while both were written alike, never back; the exe's own channel stays "
                           "however new another log is");
    }
    {
        // ...and a library switched to another channel's log keeps what it
        // read in the one before: a backup read and not yet saved (saved
        // every fiftieth) goes to that channel's file first
        const fs::path root = temp.path() / "Switch";
        const fs::path live = root / "LIVE", ptu = root / "PTU";
        fs::create_directories(live / "logbackups", ec);
        fs::create_directories(ptu, ec);
        fs::create_directories(root / "data", ec);
        const auto received = [](const char* name) {
            return std::string("<2026-11-18T10:00:00.000Z> [Notice] <SHUDEvent_OnNotification> Added notification "
                               "\"Received Blueprint: ") + name + ": \" [3] to queue. New queue size: 1\n";
        };
        writeFile(live / "logbackups" / "Game Build(1) 01.log", received("FS-9 LMG"));
        writeFile(live / "logbackups" / "Game Build(1) 02.log", "<nothing>\n");
        writeFile(live / "Game.log", "<LIVE>\n");
        writeFile(ptu / "Game.log", "<PTU>\n");
        const auto now = fs::file_time_type::clock::now();
        fs::last_write_time(live / "logbackups" / "Game Build(1) 01.log", now - std::chrono::hours(3), ec);
        fs::last_write_time(live / "logbackups" / "Game Build(1) 02.log", now - std::chrono::hours(2), ec);
        SCMiner::AppPaths::useDataFolder(root / "data");
        {
            SCMiner::BlueprintLibrary lib;
            lib.load();
            lib.setGameLog(live / "Game.log");
            lib.poll();   // the older backup, unsaved: one more waits
            lib.setGameLog(ptu / "Game.log");
        }
        SCMiner::AppPaths::useDataFolder({});
        std::string kept;
        SCMiner::WholeFile::read(root / "data" / SCMiner::BlueprintLibrary::FILE_NAME, kept);
        allPassed &= check(kept.find("FS-9 LMG") != std::string::npos && kept.find("history_until") != std::string::npos,
                           "a library switched from LIVE's log to the PTU's saves what it read of LIVE's backups "
                           "and had not saved yet to LIVE's file first");
    }
#ifdef _WIN32
    {
        wchar_t own[1024] = {};
        GetModuleFileNameW(nullptr, own, 1024);
        const fs::path self(own);
        std::wstring name = self.filename().wstring();
        for (wchar_t& c : name) c = (wchar_t)towupper(c);
        const std::vector<fs::path> found = P::runningExes(name);
        bool listed = false;
        for (const fs::path& exe : found) listed = listed || fs::equivalent(exe, self, ec);
        allPassed &= check(listed, "the process list gives a running program's exe by its name in any case - the way "
                                   "the game's is found while it is minimised, or has no window yet");
    }
#endif
}

// Where Game.log is under Linux, through the running game itself (GameLogPlaces::procGameLogs): the log a process
// named StarCitizen.exe has open, else the one beside its exe - its command line's first word in its own Wine
// prefix. On a made-up /proc tree, where there are symlinks; the Windows path's place in a prefix and the clue order
// with such logs on both.
void checkGameLogOffProc(bool& allPassed) {
    namespace P = SCMiner::GameLogPlaces;
    namespace fs = std::filesystem;
    {
        const std::string prefix = "/home/player/Games/star citizen";
        const std::string game = "\\Roberts Space Industries\\StarCitizen\\LIVE\\Bin64\\StarCitizen.exe";
        const std::string unixGame = "/Roberts Space Industries/StarCitizen/LIVE/Bin64/StarCitizen.exe";
        const bool onC =
            P::inWinePrefix(prefix, "C:\\Program Files" + game) == prefix + "/dosdevices/c:/Program Files" + unixGame;
        const bool onD =
            P::inWinePrefix(prefix + "/", "d:\\Games" + game) == prefix + "/dosdevices/d:/Games" + unixGame;
        const bool asUnix = P::inWinePrefix(prefix, "/opt/sc" + unixGame) == "/opt/sc" + unixGame;
        const bool nowhere = P::inWinePrefix(prefix, "StarCitizen.exe").empty() &&
                             P::inWinePrefix("", "C:\\Program Files" + game).empty();
        allPassed &= check(onC && onD && asUnix && nowhere,
                           "a Windows path of the game's lies in its Wine prefix behind the drive's link in "
                           "dosdevices, C: as c:; a unix path stays as it is, one without a drive or a prefix has no "
                           "place");
    }
    const TempFolder temp("bedrock-gamelog-proc-selftest");
    std::error_code ec;
    {
        const fs::path root = temp.path() / "Clues" / "StarCitizen";
        const fs::path liveLog = root / "LIVE" / "Game.log", ptuLog = root / "PTU" / "Game.log";
        writeFile(liveLog, "<LIVE>\n");
        writeFile(ptuLog, "<PTU>\n");
        P::Clues clues;
        clues.logs = {temp.path() / "gone" / "Game.log", ptuLog};
        clues.foundBefore = P::toUtf8(liveLog);
        const fs::path byLog = P::locate(clues);
        clues.pinned = P::toUtf8(liveLog);
        const fs::path pinned = P::locate(clues);
        const std::chrono::seconds slack(30);
        const fs::path switched = P::runningGameLog(liveLog, {}, slack, {ptuLog});
        const fs::path liveExe = root / "LIVE" / "Bin64" / "StarCitizen.exe";
        const fs::path stays = P::runningGameLog(ptuLog, {liveExe}, slack, {ptuLog});
        allPassed &= check(byLog == ptuLog && pinned == liveLog && !switched.empty() &&
                               fs::equivalent(switched, ptuLog, ec) && stays.empty(),
                           "the running game's logs off /proc count where its exes do: after gamelog=, before the log "
                           "found the last time, one that is gone passed over; the channel followed gives way to "
                           "theirs, and stays when it is theirs");
    }
#ifndef _WIN32
    {
        // a process as /proc shows it: its name, its command line and environment (each word ending in a NUL), its
        // open files as links in fd/
        const auto process = [&](const fs::path& proc, const std::string& pid, const std::string& comm,
                                 const std::vector<std::string>& words, const std::vector<std::string>& environment,
                                 const std::vector<fs::path>& open) {
            const fs::path dir = proc / pid;
            fs::create_directories(dir / "fd", ec);
            writeFile(dir / "comm", comm + "\n");
            std::string cmdline, env;
            for (const std::string& word : words) cmdline += word + '\0';
            for (const std::string& word : environment) env += word + '\0';
            writeFile(dir / "cmdline", cmdline);
            writeFile(dir / "environ", env);
            for (size_t i = 0; i < open.size(); i++) fs::create_symlink(open[i], dir / "fd" / std::to_string(i), ec);
        };
        // a channel's folder: the exe in Bin64 and its log
        const auto install = [&](const fs::path& channel) {
            writeFile(channel / "Bin64" / "StarCitizen.exe", "MZ");
            writeFile(channel / "Game.log", "<" + P::toUtf8(channel.filename()) + ">\n");
            return channel / "Game.log";
        };
        // a Wine prefix with C: in drive_c and D: on a disk elsewhere, the default prefix ~/.wine of a HOME, and two
        // installs in no prefix at all
        const fs::path prefix = temp.path() / "prefix", games = temp.path() / "mnt" / "games";
        const fs::path home = temp.path() / "home", wine = home / ".wine";
        for (const fs::path& p : {prefix, wine}) {
            fs::create_directories(p / "dosdevices", ec);
            fs::create_directories(p / "drive_c", ec);
            fs::create_symlink("../drive_c", p / "dosdevices" / "c:", ec);
        }
        fs::create_directories(games, ec);
        fs::create_symlink(games, prefix / "dosdevices" / "d:", ec);
        const fs::path rsi = fs::path("drive_c") / "Program Files" / "Roberts Space Industries" / "StarCitizen";
        const fs::path liveLog = install(prefix / rsi / "LIVE");
        const fs::path ptuLog = install(games / "StarCitizen" / "PTU");
        const fs::path eptuLog = install(wine / rsi / "EPTU");
        const fs::path oddLog = install(temp.path() / "odd place" / "LIVE");
        const fs::path unixLog = install(temp.path() / "unix games" / "StarCitizen" / "HOTFIX");
        const std::string inPrefix = "WINEPREFIX=" + P::toUtf8(prefix);
        const std::string live = "\\Roberts Space Industries\\StarCitizen\\LIVE\\Bin64\\StarCitizen.exe";
        const auto found = [&](const std::vector<fs::path>& logs, const std::vector<fs::path>& expected) {
            bool all = logs.size() == expected.size();
            for (const fs::path& log : expected) {
                bool in = false;
                for (const fs::path& f : logs) in = in || fs::equivalent(f, log, ec);
                all = all && in;
            }
            return all;
        };
        {
            const fs::path proc = temp.path() / "proc-open";
            process(proc, "4242", "StarCitizen.exe", {"C:\\Program Files" + live, "-no_login_dialog"}, {inPrefix},
                    {"/dev/null", oddLog, "socket:[4711]"});
            process(proc, "77", "bash", {"/bin/bash"}, {inPrefix}, {ptuLog});
            allPassed &= check(found(P::procGameLogs(proc), {oddLog}),
                               "under Linux the Game.log a process named StarCitizen.exe has open is the game's, "
                               "wherever it lies and before the one beside its exe; a process of another name with a "
                               "log open is no game");
        }
        {
            const fs::path proc = temp.path() / "proc-exe";
            process(proc, "100", "StarCitizen.exe", {"C:\\PROGRAM FILES" + live}, {"HOME=/nowhere", inPrefix},
                    {"/dev/null"});
            process(proc, "200", "StarCitizen.exe", {"D:\\StarCitizen\\PTU\\Bin64\\StarCitizen.exe"}, {inPrefix}, {});
            process(proc, "300", "StarCitizen.exe",
                    {"C:\\Program Files\\Roberts Space Industries\\StarCitizen\\EPTU\\Bin64\\StarCitizen.exe"},
                    {"HOME=" + P::toUtf8(home)}, {});
            allPassed &= check(found(P::procGameLogs(proc), {liveLog, ptuLog, eptuLog}),
                               "else the game's log is the one beside the exe its command line names, in its own Wine "
                               "prefix - WINEPREFIX, else ~/.wine of its HOME: C: through dosdevices, D: to a disk "
                               "elsewhere, a name in another case as Wine finds it");
        }
        {
            const fs::path proc = temp.path() / "proc-links";
            const fs::path backup = temp.path() / "odd place" / "LIVE" / "logbackups" / "Game Build(13468618) 01.log";
            writeFile(backup, "<backup>\n");
            process(proc, "600", "StarCitizen.exe", {P::toUtf8(unixLog.parent_path() / "Bin64" / "StarCitizen.exe")},
                    {}, {backup, P::toUtf8(oddLog) + " (deleted)"});
            process(proc, "700", "StarCitizen.exe", {"C:\\Program Files" + live}, {}, {});
            allPassed &= check(found(P::procGameLogs(proc), {unixLog}),
                               "an open file that is not Game.log - a backup, a log deleted - counts for nothing; a "
                               "command line with a unix path needs no prefix, one with a Windows path and no prefix "
                               "to read leads nowhere");
        }
    }
#endif
}

void checkGenerationOffHead(bool& allPassed) {
    // --- Which game a channel runs, off its Game.log's own head, the way the
    //     app sets its readers each round (RockFeed: the panel; GameLogFeed:
    //     the signatures and the ships' hardpoints - library_.liveGameVersion()
    //     / 10000). The heads as LIVE 4.10.3 (13220821) and the 5.0 PTU
    //     (13359551) wrote them on 6 Dec 2026, lines a player's log has
    //     before any other: 3.1 on LIVE beside the PTU follows each. ---
    namespace fs = std::filesystem;
    std::error_code ec;
    const TempFolder temp("bedrock_selftest_generation");
    const fs::path live = temp.path() / "StarCitizen" / "LIVE", ptu = temp.path() / "StarCitizen" / "PTU";
    fs::create_directories(live, ec);
    fs::create_directories(ptu, ec);
    fs::create_directories(temp.path() / "data", ec);
    const auto head = [](const char* stamp, const char* build, const char* version, const char* environment,
                         const char* env) {
        const std::string at = std::string("<") + stamp + "> ";
        return at + "BackupNameAttachment=\" Build(" + build + ") 06 Dec 26 (13 09 26)\"  -- used by backup system\r\n" +
               at + "Log started on Sun Dec  6 12:09:33 2026\r\n" + at + "Running 64 bit version\r\n" + at +
               "FileVersion: " + version + "\r\n" + at + "ProductVersion: " + version + "\r\n" + at +
               "[Trace] Environment:   " + environment + "\r\n" + at + "[Trace] @env_session:  '" + env + "'\r\n" +
               at + "[Trace] @host_session: 'local_shard'\r\n";
    };
    writeFile(live / "Game.log",
              head("2026-12-06T12:09:33.979Z", "13220821", "4.10.201.48085", "PUB", "pub-sc-alpha-4100-13165946"));
    writeFile(ptu / "Game.log", head("2026-12-06T15:28:17.922Z", "13359551", "5.0.203.55743", "PTU",
                                     "ptu-sc-alpha-500-13359551-13189109"));
    // what the app sets off a generation: the signatures in Nyx, on the
    // ground and at no place (Nyx I's own rocks only from 5.0), and the
    // Golem's mount (the Pitman alone from 5.0)
    const auto signatures = [](int generation) {
        SCMiner::SignatureAnalyzer a;
        a.setSystemFilter("NYX");
        a.setGround(SCMiner::SignatureAnalyzer::Ground::Surface);
        a.setGameGeneration(generation);
        std::string out;
        for (const auto& r : a.analyzeSignature(7200)) {
            if (r.difference >= 1.0) continue;
            out += (out.empty() ? "" : ", ") + r.name + " x" + std::to_string(r.clusterSize);
        }
        return out;
    };
    const SCMiner::MiningShip* golem = SCMiner::shipById("golem");
    const SCMiner::MiningLaser* pitman = SCMiner::laserById("drak_golem_s1");
    const auto otherHeads = [&](int generation) {
        const int before = SCMiner::fitsGeneration();
        SCMiner::setFitsGeneration(generation);
        int taken = 0;
        for (int i = 0; golem && i < SCMiner::MINING_LASER_COUNT; i++) {
            const SCMiner::MiningLaser& l = SCMiner::MINING_LASERS[i];
            if (l.size == 1 && &l != pitman && SCMiner::laserFits(l, *golem)) taken++;
        }
        SCMiner::setFitsGeneration(before);
        return taken;
    };
    std::vector<int> versions;
    SCMiner::AppPaths::useDataFolder(temp.path() / "data");
    {
        SCMiner::BlueprintLibrary lib;
        lib.load();
        // LIVE, then the PTU, then LIVE again - the channel followed changes
        // with the game started
        for (const fs::path& log : {live, ptu, live}) {
            lib.setGameLog(log / "Game.log");
            const int unread = lib.liveGameVersion();
            for (int i = 0; i < 20; i++) lib.poll();
            versions.push_back(unread);
            versions.push_back(lib.liveGameVersion());
        }
    }
    SCMiner::AppPaths::useDataFolder({});
    const int liveGen = versions[1] / 10000, ptuGen = versions[3] / 10000;
    const std::string onLive = signatures(liveGen), onPtu = signatures(ptuGen);
    const int headsLive = otherHeads(liveGen), headsPtu = otherHeads(ptuGen);
    char seen[200];
    std::snprintf(seen, sizeof(seen), " (got %d/%d, %d/%d, %d/%d; Nyx 7200: %s | %s; Golem's other S1 heads %d | %d)",
                  versions[0], versions[1], versions[2], versions[3], versions[4], versions[5], onLive.c_str(),
                  onPtu.c_str(), headsLive, headsPtu);
    allPassed &= check(versions == std::vector<int>{0, 41000, 0, 50000, 0, 41000} &&
                           onLive == "Bexalite x2" && onPtu == "Bexalite x2, Bexalite x4" && headsLive > 0 &&
                           headsPtu == 0,
                       "LIVE 4.10's Game.log head (13220821) makes the game 4.10 - no place with rocks of its own, every "
                       "S1 head on the Golem; the 5.0 PTU's head makes it 5.0, LIVE's again 4.10 - each unknown until "
                       "its head is read" +
                           std::string(seen));
}

void checkShipOffLog(bool& allPassed) {
    // Where the player is and what they fly, off Game.log: the four line
    // shapes the 4.10 log has for it, and one that says nothing
    {
        std::string sys, ship;
        bool leaving = false;
        const bool a = SCMiner::GameState::parseLine(
            "<2026-09-10T16:15:24.983Z> [Notice] <Calculate Route> [ItemNavigation][CL][22520] | NOT AUTH | "
            "AEGS_Idris_P_815000000303[815000000303]|CSCItemNavigation::CalculateRoute|Projected Start Location "
            "is Nyx for route to destination levski_all-001 [Team_CGP4][QuantumTravel]", &sys, &ship, &leaving);
        allPassed &= check(a && sys == "Nyx" && ship.empty(),
                           "a route line names the system, not the ship (got " + sys + ", " + ship + ")");
        sys.clear(); ship.clear();
        const bool p = SCMiner::GameState::parseLine(
            "<2026-09-10T14:34:38.704Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL][22520] "
            "| NOT AUTH | ANVL_Asgard_822000000505[822000000505]|CSCItemNavigation::OnPlayerSelectedQuantumTarget|"
            "Player has selected point LOC_RR_S3_L3 as their destination, routing locally [Team_CGP4][QuantumTravel]",
            &sys, &ship, &leaving);
        allPassed &= check(p && ship == "Anvil Asgard" && !leaving && sys.empty(),
                           "a quantum target the player picked names the player's ship (got " + ship + ")");
        sys.clear(); ship.clear();
        const bool q = SCMiner::GameState::parseLine(
            "<2026-09-10T15:05:14.000Z> [Notice] <Local Route Guard - Server Rerouted> [ItemNavigation][CL][22520] "
            "| NOT AUTH | VNCL_Stinger_800000000001[800000000001]|CSCItemNavigation::OnServerRerouted|...",
            &sys, &ship, &leaving);
        allPassed &= check(!q && ship.empty(), "a route the server replicates for another ship names nothing");
        const bool b = SCMiner::GameState::parseLine(
            "<2026-09-10T14:30:23.381Z> Loading screen for Pyro : SC_Frontend closed after 44.25 seconds",
            &sys, &ship, &leaving);
        allPassed &= check(b && sys == "Pyro" && ship.empty(), "the loading screen names the system");
        const bool c = SCMiner::GameState::parseLine(
            "<2026-09-10T14:53:43.531Z> [Notice] <Vehicle Control Flow> CVehicleMovementBase::ClearDriver: Local "
            "client node [200000000001] releasing control token for 'MISC_Prospector_824000000606' [824000000606] "
            "[Team_CGP4][Vehicle]", &sys, &ship, &leaving);
        allPassed &= check(c && ship == "MISC Prospector" && leaving, "leaving the seat names the ship");
        sys.clear(); ship.clear(); leaving = false;
        const bool j = SCMiner::GameState::parseLine(
            "<2026-09-10T14:53:19.373Z> [Notice] <SHUDEvent_OnNotification> Added notification \"You have joined "
            "channel 'MISC Prospector : Someone'.\" [7] to queue [Team_HUD][HUD]", &sys, &ship, &leaving);
        allPassed &= check(j && ship == "MISC Prospector" && !leaving, "boarding a ship names it by its crew channel");
        const bool l = SCMiner::GameState::parseLine(
            "<2026-09-10T15:07:38.737Z> [Notice] <UpdateNotificationItem> Notification \"You have left the channel "
            "'Aegis Idris-P : Someone'.\"", &sys, &ship, &leaving);
        allPassed &= check(l && ship == "Aegis Idris-P" && leaving, "leaving a ship names it by its crew channel");
        // A ship's name can hold a quote: the Golem in both 5.0 and 4.10
        // logs is "Drake Golem Teach's Special", and its channel went
        // unread - the scan log kept the Prospector before it
        sys.clear(); ship.clear(); leaving = true;
        const bool golem = SCMiner::GameState::parseLine(
            "<2026-11-17T14:51:32.378Z> [Notice] <SHUDEvent_OnNotification> Added notification \"You have joined "
            "channel 'Drake Golem Teach's Special : Someone'.", &sys, &ship, &leaving);
        const std::string golemShip = ship;
        sys.clear(); ship.clear(); leaving = false;
        const bool moleLeft = SCMiner::GameState::parseLine(
            "<2026-11-17T14:34:52.895Z> [Notice] <UpdateNotificationItem> Notification \"You have left the channel "
            "'Argo MOLE Teach's Special : Someone'.", &sys, &ship, &leaving);
        const char* golemHud = SCMiner::hudShipOf(0, golemShip, true);
        allPassed &= check(golem && golemShip == "Drake Golem Teach's Special" &&
                               SCMiner::GameState::model(golemShip) == "Golem" &&
                               SCMiner::RockScans::shipKind(golemShip) == "golem" && golemHud &&
                               std::string(golemHud) == "golem" && moleLeft && ship == "Argo MOLE Teach's Special" &&
                               leaving && SCMiner::GameState::model(ship) == "MOLE",
                           "a ship's name with a quote in it is read whole off its crew channel: the Golem Teach's "
                           "Special boarded, the MOLE of that edition left (got '" + golemShip + "', '" + ship + "')");
        {
            // ...and so the ship changes from the Prospector to it, as on 17 Nov
            SCMiner::GameState flown;
            for (const char* line :
                 {"<2026-11-17T14:37:45.327Z> [Notice] <SHUDEvent_OnNotification> Added notification \"You have "
                  "joined channel 'MISC Prospector : Someone'.",
                  "<2026-11-17T14:51:32.378Z> [Notice] <SHUDEvent_OnNotification> Added notification \"You have "
                  "joined channel 'Drake Golem Teach's Special : Someone'.",
                  "<2026-11-17T14:51:57.452Z> [Notice] <Failed to get starmap route data!> [ItemNavigation][CL][11380] "
                  "| NOT AUTH | DRAK_Golem_Teach_876257603438[876257603438]|CSCItemNavigation::"
                  "GetStarmapRouteSegmentData|No Route loaded! [Team_CGP4][QuantumTravel]"}) {
                SCMiner::GameState::Event event;
                if (SCMiner::GameState::parse(line, &event)) flown.apply(event);
            }
            allPassed &= check(SCMiner::GameState::model(flown.ship()) == "Golem" && flown.inSeat() &&
                                   flown.boardings() == 2,
                               "from the Prospector into the Golem Teach's Special: the ship is the Golem, seated, "
                               "the second boarding (got " + flown.ship() + ")");
        }
        {
            // Back to the main menu out of the Prospector's seat (17 Nov,
            // 14:47:44): out of the seat, the ship still named - and boarding
            // it again after the way back in is a boarding of its own
            SCMiner::GameState menu;
            auto feed = [&](const char* line) {
                SCMiner::GameState::Event event;
                if (SCMiner::GameState::parse(line, &event)) menu.apply(event);
            };
            const char* const BOARD = "<2026-11-17T14:37:45.327Z> [Notice] <SHUDEvent_OnNotification> Added "
                                      "notification \"You have joined channel 'MISC Prospector : Someone'.";
            feed(BOARD);
            const bool seated = menu.inSeat();
            feed("<2026-11-17T14:47:44.878Z> Loading screen for Frontend_Main : SC_Frontend closed after 6.55 seconds");
            const bool outInMenu = !menu.inSeat() && menu.ship() == "MISC Prospector";
            feed("<2026-11-17T14:48:48.713Z> Loading screen for Nyx : SC_Frontend closed after 50.89 seconds");
            const bool spawned = !menu.inSeat() && menu.system() == "Nyx";
            feed(BOARD);
            allPassed &= check(seated && outInMenu && spawned && menu.inSeat() && menu.boardings() == 2,
                               "the main menu ends the seat, not the ship's name; the same ship boarded after the "
                               "way back in is the second boarding (got " + std::to_string(menu.boardings()) + ")");
        }
        allPassed &= check(!SCMiner::GameState::parseLine(
                               "<2026-09-10T15:07:38.737Z> [Notice] <SHUDEvent_OnNotification> Added notification "
                               "\"You have joined channel 'Global'.\"", &sys, &ship, &leaving),
                           "a channel without an owner is not a ship");
        allPassed &= check(SCMiner::GameState::maker("DRAK_Golem") == "Drake" &&
                           SCMiner::GameState::label("DRAK_Golem") == "Drake Golem" &&
                           SCMiner::GameState::label("AEGS_Idris_P") == "Aegis Idris P" &&
                           SCMiner::GameState::maker("Drake Golem") == "Drake" &&
                           SCMiner::GameState::label("MISC Prospector") == "MISC Prospector",
                           "ship classes and display names read as maker and model");
        allPassed &= check(!SCMiner::GameState::parseLine(
                               "<2026-09-10T16:15:24.983Z> [Notice] <Update Inventory Location> Player [x] is changing location.",
                               &sys, &ship, &leaving),
                           "a line that says nothing says nothing");
    }

    // Which hull: a target picked in it names it by its id, and so does its
    // seat left; boarding names only the kind, and the hull is unknown until
    // the next pick - it may be the other Prospector
    {
        SCMiner::GameState::Event left;
        SCMiner::GameState::parse(
            "<2026-09-10T14:53:43.531Z> [Notice] <Vehicle Control Flow> CVehicleMovementBase::ClearDriver: Local "
            "client node [200000000001] releasing control token for 'MISC_Prospector_824000000606' [824000000606] "
            "[Team_CGP4][Vehicle]", &left);
        allPassed &= check(left.hull == "824000000606" && left.leaving, "leaving the seat names the hull by its id");
        SCMiner::GameState seat;
        auto feed = [&](const std::string& line) {
            SCMiner::GameState::Event event;
            if (SCMiner::GameState::parse(line, &event)) seat.apply(event);
        };
        auto pickIn = [](const std::string& id) {
            return "<2026-09-27T09:15:47.965Z> [Notice] <Player Selected Quantum Target - Local> [ItemNavigation][CL]"
                   "[4888] | NOT AUTH | MISC_Prospector_" + id + "[" + id + "]|CSCItemNavigation::"
                   "OnPlayerSelectedQuantumTarget|Player has selected point pyro5c as their destination, routing "
                   "locally [Team_CGP4][QuantumTravel]";
        };
        feed(pickIn("840000000707"));
        const std::string picked = seat.hull();
        feed("<2026-09-27T09:40:00.000Z> [Notice] <Vehicle Control Flow> CVehicleMovementBase::ClearDriver: Local "
             "client node [200000000001] releasing control token for 'MISC_Prospector_840000000707' [840000000707] "
             "[Team_CGP4][Vehicle]");
        const std::string gotOut = seat.hull();
        feed("<2026-09-27T09:42:00.000Z> [Notice] <SHUDEvent_OnNotification> Added notification \"You have joined "
             "channel 'MISC Prospector : Someone'.\" [7] to queue [Team_HUD][HUD]");
        const std::string boarded = seat.hull();
        feed(pickIn("810000000202"));
        const std::string other = seat.hull();
        feed("<2026-09-27T09:50:00.000Z> [Notice] <SHUDEvent_OnNotification> Added notification \"You have joined "
             "channel 'Argo MOLE : Someone'.\" [7] to queue [Team_HUD][HUD]");
        allPassed &= check(picked == "840000000707" && gotOut == "840000000707" && boarded.empty() &&
                               other == "810000000202" && seat.hull().empty() && seat.ship() == "Argo MOLE",
                           "the hull is known from a target picked in it until the next boarding (got " + picked +
                               ", " + gotOut + ", '" + boarded + "', " + other + ")");
        // ...and each boarding counts, so that two of one kind boarded one after
        // the other are two seats to the loadout read off the HUD
        allPassed &= check(seat.boardings() == 3,
                           "sitting down in the first, again after leaving it, and in the MOLE are three boardings (got " +
                               std::to_string(seat.boardings()) + ")");

        // A ship destroyed with the player in it: the one line 4.10 writes for it
        SCMiner::GameState::Event died;
        SCMiner::GameState::parse(
            "<2026-05-31T13:30:44.823Z> [Notice] <[ActorState] Dead> [ACTOR STATE][CSCActorControlStateDead::"
            "PrePhysicsUpdate] Actor 'Someone' [200000000001] ejected from zone 'ARGO_MOLE_812345678901' "
            "[812345678901] to zone 'OOC_Stanton_3b_Wala' [200000000002] due to previous zone being in a destroyed "
            "vehicle with detached interior. [Team_ActorTech][Actor]", &died);
        seat.apply(died);
        SCMiner::GameState::Event walked;
        SCMiner::GameState::parse(
            "<2026-05-31T13:31:00.000Z> [Notice] <[ActorState] Dead> Actor 'Someone' [200000000001] ejected from "
            "zone 'OOC_Stanton_3b_Wala' [200000000002] to zone 'Somewhere' [3]", &walked);
        allPassed &= check(died.lost == "812345678901" && seat.lostHulls().size() == 1 &&
                               seat.lostHulls().back() == "812345678901" && walked.lost.empty(),
                           "a hull destroyed with the player in it is named by its id, and nothing else is");
    }

    // ...and the fit that flew it waits for the replacement: the next hull of
    // its kind no fit knows is the claimed one
    {
        using SCMiner::MinerGUI;
        const SCMiner::MiningShip* prospector = SCMiner::shipById("prospector");
        const SCMiner::MiningShip* mole = SCMiner::shipById("mole");
        std::vector<MinerGUI::ShipFit> fits(3);
        fits[0].ship = prospector; fits[0].name = "Fast"; fits[0].hulls = {"111111111111"};
        fits[1].ship = prospector; fits[1].name = "Wide"; fits[1].hulls = {"222222222222"};
        fits[2].ship = mole; fits[2].name = "MOLE"; fits[2].hulls = {"333333333333"};
        const int gone = MinerGUI::fitLosingHull(fits, "111111111111");
        const int mismatch = MinerGUI::takeReplacement(fits, mole, "444444444444");        // another kind
        const int known = MinerGUI::takeReplacement(fits, prospector, "222222222222");     // the other one
        const int claimed = MinerGUI::takeReplacement(fits, prospector, "555555555555");
        const int again = MinerGUI::takeReplacement(fits, prospector, "666666666666");     // nothing waits now
        allPassed &= check(gone == 0 && mismatch < 0 && known < 0 && claimed == 0 && again < 0 &&
                               fits[0].hulls == std::vector<std::string>{"555555555555"} && !fits[0].lost &&
                               fits[1].hulls == std::vector<std::string>{"222222222222"},
                           "a lost Prospector's fit takes the next unknown Prospector hull, and only that one");
        MinerGUI::fitLosingHull(fits, "555555555555");
        MinerGUI::fitLosingHull(fits, "222222222222");
        allPassed &= check(MinerGUI::takeReplacement(fits, prospector, "777777777777") < 0 && fits[0].lost &&
                               fits[1].lost,
                           "two lost of one kind: no guess, the player picks as before");
        std::ostringstream written;
        MinerGUI::LoadoutFile file;
        file.fits = fits;
        MinerGUI::writeLoadoutFile(written, file);
        std::istringstream again2(written.str());
        const MinerGUI::LoadoutFile back = MinerGUI::readLoadoutFile(again2);
        allPassed &= check(back.fits.size() == 3 && back.fits[0].lost && back.fits[1].lost && !back.fits[2].lost,
                           "lost=1 is kept in loadout.txt, for a claim in another session");
    }

    // ...and the loadout a one-seat ship's HUD shows picks the fit that has it:
    // two Prospectors told apart by their heads, not by a hull the log may
    // not name before the next quantum jump
    {
        using SCMiner::MinerGUI;
        const SCMiner::MiningShip* prospector = SCMiner::shipById("prospector");
        const SCMiner::MiningShip* golem = SCMiner::shipById("golem");
        const SCMiner::MiningLaser* helix = laserNamed("Helix I Mining Laser");
        const SCMiner::MiningLaser* hofstede = laserNamed("Hofstede-S1 Mining Laser");
        const SCMiner::MiningLaser* pitman = laserNamed("Pitman Mining Laser");
        const SCMiner::MiningModule* focus3 = moduleNamed("Focus III Module");
        const SCMiner::MiningModule* rieger3 = moduleNamed("Rieger-C3 Module");
        std::vector<MinerGUI::ShipFit> fits(3);
        fits[0].ship = prospector; fits[0].name = "Helix"; fits[0].heads = {SCMiner::MiningLoadout{helix, {focus3, rieger3}}};
        fits[1].ship = prospector; fits[1].name = "Hofstede"; fits[1].heads = {SCMiner::MiningLoadout{hofstede, {}}};
        fits[2].ship = golem; fits[2].name = "Golem"; fits[2].heads = {SCMiner::MiningLoadout{pitman, {}}};
        const int helixFit = MinerGUI::fitForSeen(fits, 1, prospector, helix, {rieger3, focus3});
        const int hofstedeFit = MinerGUI::fitForSeen(fits, 0, prospector, hofstede, {});
        const int short1 = MinerGUI::fitForSeen(fits, 0, prospector, helix, {focus3});
        const int notGolem = MinerGUI::fitForSeen(fits, 0, golem, helix, {focus3, rieger3});
        const int golemFit = MinerGUI::fitForSeen(fits, 0, golem, pitman, {});
        allPassed &= check(helix && hofstede && pitman && focus3 && rieger3 && helixFit == 0 && hofstedeFit == 1 &&
                               short1 < 0 && notGolem < 0 && golemFit == 2,
                           "the HUD's laser and modules pick the fit that has them, in any order, and no other");

        // ...and where no fit has what the HUD shows, the ship flown takes it
        // for its own: a module swapped on the ship is swapped in its fit.
        // Which fit that is:
        const SCMiner::MiningModule* surge = moduleNamed("Surge Module");
        const SCMiner::MiningLaser* lancet = laserNamed("Lancet MH1 Mining Laser");
        fits[0].hulls = {"111111111111"};
        fits[1].hulls = {"222222222222"};
        fits[1].last = true;
        // the hull's, where the log has named it - whichever is chosen, however little they share
        const int byHull = MinerGUI::fitToAdapt(fits, 1, prospector, "111111111111", hofstede, {surge});
        // two Prospectors and no hull named: not guessed, though one is the
        // other with a module swapped - a guess would overwrite the other ship
        const int bySwap = MinerGUI::fitToAdapt(fits, 1, prospector, "", helix, {focus3, surge});
        const int byChoice = MinerGUI::fitToAdapt(fits, 0, prospector, "", lancet, {});
        // a hull neither has flown: a ship of its own, put on the list
        const int newHull = MinerGUI::fitToAdapt(fits, 0, prospector, "333333333333", helix, {focus3, surge});
        // the one Prospector there is takes it, with a hull named or not
        const std::vector<MinerGUI::ShipFit> one = {fits[0], fits[2]};
        const int onlyOne = MinerGUI::fitToAdapt(one, 1, prospector, "", helix, {focus3, surge});
        const int onlyOneNew = MinerGUI::fitToAdapt(one, 1, prospector, "333333333333", lancet, {});
        // a Prospector's hull is no Golem's, and with no fit of the kind there is none to take it
        const int ofKind = MinerGUI::fitToAdapt(fits, 0, golem, "111111111111", pitman, {surge});
        const int noneOfKind = MinerGUI::fitToAdapt({fits[0], fits[1]}, 0, golem, "", pitman, {});
        allPassed &= check(surge && lancet && byHull == 0 && bySwap == MinerGUI::FIT_UNSURE &&
                               byChoice == MinerGUI::FIT_UNSURE && newHull == -1 && onlyOne == 0 && onlyOneNew == 0 &&
                               ofKind == 2 && noneOfKind == -1,
                           "a loadout no fit has is the flown ship's: by its hull, or the one of its kind - of "
                           "several, with no hull named, none (got " + std::to_string(byHull) + ", " +
                               std::to_string(bySwap) + ", " + std::to_string(byChoice) + ", " + std::to_string(newHull) +
                               ", " + std::to_string(onlyOne) + ", " + std::to_string(onlyOneNew) + ", " +
                               std::to_string(ofKind) + ", " + std::to_string(noneOfKind) + ")");
        // ...and of two that carry the same, neither is the one for sure
        {
            std::vector<MinerGUI::ShipFit> twins = {fits[0], fits[0], fits[2]};
            twins[1].name = "Helix 2";
            twins[1].hulls = {"222222222222"};
            allPassed &= check(MinerGUI::fitsWithSeen(twins, prospector, helix, {rieger3, focus3}) == 2 &&
                                   MinerGUI::fitsWithSeen(fits, prospector, helix, {rieger3, focus3}) == 1 &&
                                   MinerGUI::fitOfHull(twins, prospector, "222222222222") == 1 &&
                                   MinerGUI::fitOfHull(twins, golem, "222222222222") == -1 &&
                                   MinerGUI::fitOfHull(twins, prospector, "") == -1,
                               "two fits that carry the same are counted as two, and a hull names its own fit");
        }

        // What it takes: the modules as the HUD lists them, the crafted
        // laser's figure kept while the laser is - aside with it when another
        // is fitted, and back when it returns
        using Modules = std::vector<const SCMiner::MiningModule*>;
        MinerGUI::ShipFit flown = fits[0];   // Helix I with Focus III and Rieger-C3
        flown.heads[0].craftedPower = 21.72f;
        const bool swapped = MinerGUI::fitTakes(flown, *helix, {focus3, surge}) && flown.heads[0].laser == helix &&
                             flown.heads[0].modules == Modules{focus3, surge} &&
                             flown.heads[0].craftedPower == 21.72f && flown.crafted.empty();
        const bool aside = MinerGUI::fitTakes(flown, *hofstede, {}) && flown.heads[0].laser == hofstede &&
                           flown.heads[0].modules.empty() && flown.heads[0].craftedPower == 0.0f &&
                           flown.crafted.size() == 1 && flown.crafted[0].first == helix;
        // (as loadout.txt keeps it)
        std::ostringstream written;
        MinerGUI::LoadoutFile file;
        file.fits = {flown};
        MinerGUI::writeLoadoutFile(written, file);
        std::istringstream again(written.str());
        const MinerGUI::LoadoutFile read = MinerGUI::readLoadoutFile(again);
        const bool kept = read.fits.size() == 1 && read.fits[0].crafted.size() == 1 &&
                          read.fits[0].crafted[0].first == helix &&
                          std::abs(read.fits[0].crafted[0].second - 21.72f) < 0.01f;
        // An active module the HUD's list lost - not firing, the Head column
        // cannot say - stays on the ship while the head has a slot for it;
        // a list that fills the head is the whole of it
        {
            MinerGUI::ShipFit withSurge = fits[0];
            withSurge.heads[0].modules = {focus3, surge};
            const bool kept = MinerGUI::fitTakes(withSurge, *helix, {focus3}) &&
                              withSurge.heads[0].modules == Modules{focus3, surge};
            const bool full = MinerGUI::fitTakes(withSurge, *helix, {focus3, rieger3}) &&
                              withSurge.heads[0].modules == Modules{focus3, rieger3};
            MinerGUI::ShipFit otherLaser = fits[0];
            otherLaser.heads[0].modules = {surge};
            const bool newLaser = MinerGUI::fitTakes(otherLaser, *lancet, {}) && otherLaser.heads[0].modules.empty();
            allPassed &= check(kept && full && newLaser,
                               "an active module the HUD's list lost stays on the ship while there is a slot for "
                               "it - not when the list fills the head, nor on another laser");
        }
        // ...and picked by hand on the card, the same: the Lancet does not
        // take the Helix's figure, and the Helix gets it back
        {
            std::vector<std::pair<const SCMiner::MiningLaser*, float>> kept;
            SCMiner::MiningLoadout head{helix, {focus3}};
            head.craftedPower = 28.84f;
            MinerGUI::putLaser(kept, head, lancet);
            const bool lancetBare = head.laser == lancet && head.craftedPower == 0.0f && kept.size() == 1;
            head.craftedPower = 12.5f;   // typed in for the Lancet
            MinerGUI::putLaser(kept, head, helix);
            const bool helixBack = head.laser == helix && head.craftedPower == 28.84f && kept.size() == 1 &&
                                   kept[0].first == lancet && kept[0].second == 12.5f;
            MinerGUI::putLaser(kept, head, helix);   // the same laser again changes nothing
            allPassed &= check(lancetBare && helixBack && head.craftedPower == 28.84f,
                               "a laser picked on the card leaves the last one's crafted figure aside, and the "
                               "one that returns gets its own back");
        }
        const bool back = MinerGUI::fitTakes(flown, *helix, {rieger3}) && flown.heads[0].craftedPower == 21.72f &&
                          flown.crafted.empty() && flown.heads[0].modules == Modules{rieger3};
        allPassed &= check(swapped && aside && kept && back,
                           "the fit takes the HUD's modules; a crafted laser's bonus stays with its laser, aside "
                           "while another is fitted - in loadout.txt too - and back with it");

        // What a ship of the kind cannot carry changes nothing: the Golem's
        // own laser on a Prospector, more modules than the head has slots,
        // and a ship of three heads at all
        MinerGUI::ShipFit threeHeads;
        threeHeads.ship = SCMiner::shipById("mole");
        threeHeads.heads.assign(3, SCMiner::MiningLoadout{});
        const bool refused = !MinerGUI::fitTakes(flown, *pitman, {}) &&
                             !MinerGUI::fitTakes(flown, *hofstede, {focus3, rieger3}) &&
                             !MinerGUI::fitTakes(threeHeads, *helix, {}) && flown.heads[0].laser == helix &&
                             threeHeads.heads[0].laser == nullptr;
        allPassed &= check(refused, "a reading no ship of the kind could carry changes no fit: the Golem's own "
                                    "laser on a Prospector, more modules than slots, a MOLE");

        // ...but the Golem's head is not part of the ship: its gimbal takes
        // every S1 head, from the HUD too, and the Pitman it came with back.
        // The Pitman goes on no other ship, so only a Golem is told of it.
        {
            bool everyS1 = true;
            for (int i = 0; i < SCMiner::MINING_LASER_COUNT; i++) {
                const SCMiner::MiningLaser& l = SCMiner::MINING_LASERS[i];
                if (l.size == 1) everyS1 = everyS1 && SCMiner::laserFits(l, *golem);
            }
            MinerGUI::ShipFit golemFit = fits[2];
            const bool swaps = MinerGUI::fitTakes(golemFit, *helix, {focus3}) && golemFit.heads[0].laser == helix &&
                               golemFit.heads[0].modules == Modules{focus3} &&
                               MinerGUI::fitTakes(golemFit, *pitman, {}) && golemFit.heads[0].laser == pitman;
            SCMiner::RockStats rock;
            rock.mass = 9000.0f;
            rock.resistance = 20.0f;
            auto suggests = [&](const SCMiner::MiningShip* asking) {
                for (const SCMiner::LaserSuggestion& p : SCMiner::suggestLasers(rock, 1, asking)) {
                    if (p.laser == pitman) return true;
                }
                return false;
            };
            allPassed &= check(everyS1 && swaps && !SCMiner::laserFits(*pitman, *prospector) && suggests(golem) &&
                                   !suggests(prospector) && !suggests(nullptr),
                               "the Golem takes every S1 head, from its HUD too, and the Pitman back; the Pitman "
                               "goes on no other ship and is suggested to a Golem only");
        }

        // ...from Star Citizen 5.0 on (PTU 13329268) the Golem's gimbal asks
        // for DRAK_Golem too: it takes the Pitman alone, from its HUD as
        // well, and no other head is suggested to it. The Prospector keeps
        // its other heads, and in 4.10 the Golem takes every S1 head again.
        {
            const int before = SCMiner::fitsGeneration();
            SCMiner::setFitsGeneration(5);
            bool pitmanAlone = SCMiner::laserFits(*pitman, *golem);
            for (int i = 0; i < SCMiner::MINING_LASER_COUNT; i++) {
                const SCMiner::MiningLaser& l = SCMiner::MINING_LASERS[i];
                if (l.size == 1 && &l != pitman) pitmanAlone = pitmanAlone && !SCMiner::laserFits(l, *golem);
            }
            MinerGUI::ShipFit golemFit = fits[2];
            const bool keeps = !MinerGUI::fitTakes(golemFit, *helix, {focus3}) && golemFit.heads[0].laser == pitman;
            SCMiner::RockStats rock;
            rock.mass = 9000.0f;
            rock.resistance = 20.0f;
            const std::vector<SCMiner::LaserSuggestion> toGolem = SCMiner::suggestLasers(rock, 1, golem);
            const bool pitmanSuggested = toGolem.size() == 1 && toGolem[0].laser == pitman;
            const bool prospectorSame = SCMiner::laserFits(*helix, *prospector);
            SCMiner::setFitsGeneration(4);
            const bool every410 = SCMiner::laserFits(*helix, *golem) && SCMiner::suggestLasers(rock, 1, golem).size() > 1;
            SCMiner::setFitsGeneration(before);
            allPassed &= check(pitmanAlone && keeps && pitmanSuggested && prospectorSame && every410,
                               "from Star Citizen 5.0 the Golem takes the Pitman alone, from its HUD too, and is "
                               "suggested no other head; the Prospector keeps its other heads, and in 4.10 the Golem "
                               "takes every S1 head again");
        }

        // ...and from 5.0 on (PTU 13359551) the Pitman asks for a mining
        // mount alone: it goes on every S1 gimbal, so the Prospector and the
        // Hyun are offered it among their S1 heads - in their lists and among
        // the suggestions, the Prospector from its HUD as well - while the
        // Golem keeps taking the Pitman alone and the MOLE's S2 turrets never
        // take it. In 4.10 it is the Golem's alone again.
        {
            const SCMiner::MiningShip* hyun = SCMiner::shipById("hyun");
            const SCMiner::MiningShip* mole = SCMiner::shipById("mole");
            SCMiner::RockStats rock;
            rock.mass = 9000.0f;
            rock.resistance = 20.0f;
            auto suggested = [&](const SCMiner::MiningShip& asking) {
                for (const SCMiner::LaserSuggestion& p : SCMiner::suggestLasers(rock, asking.size, &asking)) {
                    if (p.laser == pitman) return true;
                }
                return false;
            };
            auto headsTaken = [&](const SCMiner::MiningShip& ship) {
                int n = 0;
                for (int i = 0; i < SCMiner::MINING_LASER_COUNT; i++) {
                    n += SCMiner::laserFits(SCMiner::MINING_LASERS[i], ship) ? 1 : 0;
                }
                return n;
            };
            bool five = false, four = false;
            const int before = SCMiner::fitsGeneration();
            if (hyun && mole) {
                SCMiner::setFitsGeneration(5);
                const int prospectorHeads = headsTaken(*prospector), hyunHeads = headsTaken(*hyun);
                MinerGUI::ShipFit prospectorFit = fits[0];
                const bool fromHud = MinerGUI::fitTakes(prospectorFit, *pitman, {}) &&
                                     prospectorFit.heads[0].laser == pitman;
                const std::vector<SCMiner::LaserSuggestion> toGolem = SCMiner::suggestLasers(rock, 1, golem);
                five = SCMiner::laserFits(*pitman, *prospector) && suggested(*prospector) &&
                       SCMiner::laserFits(*pitman, *hyun) && suggested(*hyun) && fromHud &&
                       SCMiner::laserFits(*pitman, *golem) && headsTaken(*golem) == 1 && toGolem.size() == 1 &&
                       toGolem[0].laser == pitman && !SCMiner::laserFits(*pitman, *mole) && !suggested(*mole);
                SCMiner::setFitsGeneration(4);
                four = !SCMiner::laserFits(*pitman, *prospector) && !suggested(*prospector) &&
                       !SCMiner::laserFits(*pitman, *hyun) && !suggested(*hyun) &&
                       headsTaken(*prospector) == prospectorHeads - 1 && headsTaken(*hyun) == hyunHeads - 1 &&
                       SCMiner::laserFits(*pitman, *golem) && suggested(*golem) && !SCMiner::laserFits(*pitman, *mole);
            }
            SCMiner::setFitsGeneration(before);
            allPassed &= check(five && four,
                               "from Star Citizen 5.0 the Pitman goes on every S1 gimbal: the Prospector and the Hyun "
                               "are offered it among their S1 heads, the Prospector takes it from its HUD, the Golem "
                               "takes it alone, the MOLE never; in 4.10 it is the Golem's alone");
        }

        // ...and no mount takes a head of another size: each one's record gives
        // the same MinSize as MaxSize - S2 on the MOLE's turrets, S1 on the
        // Prospector's and the Golem's gimbals - so the MOLE's list holds no S1
        // head and none is suggested to it, nor an S2 head to the others
        {
            const SCMiner::MiningShip* mole = SCMiner::shipById("mole");
            bool exact = mole != nullptr;
            int onMole = 0, onProspector = 0, onGolem = 0;
            for (int i = 0; exact && i < SCMiner::MINING_LASER_COUNT; i++) {
                const SCMiner::MiningLaser& l = SCMiner::MINING_LASERS[i];
                const bool m = SCMiner::laserFits(l, *mole);
                const bool p = SCMiner::laserFits(l, *prospector);
                const bool g = SCMiner::laserFits(l, *golem);
                exact = m == (l.size == 2) && p == (l.size == 1 && &l != pitman) && g == (l.size == 1);
                onMole += m ? 1 : 0;
                onProspector += p ? 1 : 0;
                onGolem += g ? 1 : 0;
            }
            SCMiner::RockStats rock;
            rock.mass = 30000.0f;
            rock.resistance = 40.0f;
            bool sized = exact;
            int named = 0;
            for (int pass = 0; sized && pass < 3; pass++) {
                const SCMiner::MiningShip* asking = pass == 0 ? mole : pass == 1 ? prospector : golem;
                for (const SCMiner::LaserSuggestion& s : SCMiner::suggestLasers(rock, asking->size, asking)) {
                    sized = sized && s.laser && SCMiner::laserFits(*s.laser, *asking);
                    named++;
                }
            }
            allPassed &= check(exact && sized && onMole > 0 && onProspector > 0 && named > 0,
                               "a mount takes its own size only: the MOLE " + std::to_string(onMole) +
                                   " S2 heads and no S1, the Prospector " + std::to_string(onProspector) +
                                   " and the Golem " + std::to_string(onGolem) +
                                   " S1 heads, and only those suggested (" + std::to_string(named) + ")");
        }

        // ...and whose HUD it is: by the scan panel's labels, and with no
        // panel up by the ship the log has the player sitting in
        using SCMiner::hudShipOf;
        auto is = [](const char* got, const char* want) {
            return want ? got && std::string(got) == want : got == nullptr;
        };
        const bool whose = is(hudShipOf('L', "", false), "prospector") && is(hudShipOf('M', "Drake Golem", true), "prospector") &&
                           is(hudShipOf('G', "", false), "golem") && is(hudShipOf('H', "", false), "golem") &&
                           is(hudShipOf('K', "MISC Prospector", true), nullptr) &&   // a MOLE's panel is a MOLE's
                           is(hudShipOf(0, "MISC Prospector", true), "prospector") &&
                           is(hudShipOf(0, "Drake Golem", true), "golem") &&
                           is(hudShipOf(0, "MISC Prospector", false), nullptr) &&   // out of the seat
                           is(hudShipOf(0, "Argo MOLE", true), nullptr) && is(hudShipOf(0, "", true), nullptr);
        allPassed &= check(whose, "the HUD is the Prospector's or the Golem's by the panel's labels, and with no panel "
                                  "up by the ship the log has the player sitting in - never a MOLE's");
        // ...and a 5.0 panel, the same for every ship, as no panel: the log
        // decides (on 17 November 2026 the loadout went unread beside every
        // 5.0 panel, hudShipOf('5') being nobody's)
        const bool fiveNone = is(hudShipOf(SCMiner::FIVE_PANEL, "Drake Golem Teach's Special", true), "golem") &&
                              is(hudShipOf(SCMiner::FIVE_PANEL, "MISC Prospector", true), "prospector") &&
                              is(hudShipOf(SCMiner::FIVE_PANEL, "MISC Prospector", false), nullptr) &&
                              is(hudShipOf(SCMiner::FIVE_PANEL, "Argo MOLE", true), nullptr) &&
                              is(hudShipOf(SCMiner::FIVE_PANEL, "", true), nullptr);
        allPassed &= check(fiveNone, "a 5.0 panel names no ship: beside one the log's seat says whose HUD it is - the "
                                     "Golem's or the Prospector's, nobody's out of the seat or in a MOLE");

        // ...and the ship a panel shows the player in, where the game's log
        // has no seat to say it (16 November 2026: no crew channel line for
        // three hours, a MOLE and a Golem boarded without one)
        using SCMiner::panelShipOf;
        const bool panelShips = is(panelShipOf('L'), "prospector") && is(panelShipOf('M'), "prospector") &&
                                is(panelShipOf('K'), "mole") && is(panelShipOf('P'), "mole") &&
                                is(panelShipOf('Q'), "mole") && is(panelShipOf('T'), "mole") &&
                                is(panelShipOf('W'), "mole") && is(panelShipOf('G'), "golem") &&
                                is(panelShipOf('H'), "golem") && is(panelShipOf(0), nullptr) &&
                                is(panelShipOf('F'), nullptr) && is(panelShipOf('5'), nullptr);
        allPassed &= check(panelShips, "a panel's label column names its ship: L and M the Prospector, K, P, Q, T "
                                       "and W the MOLE, G and H the Golem, and nothing else one");
        using SCMiner::panelsWanted;
        const bool wanted = panelsWanted("", false) && panelsWanted("", true) &&
                            !panelsWanted("Anvil Asgard", true) && panelsWanted("Anvil Asgard", false) &&
                            panelsWanted("Argo MOLE", true) && panelsWanted("Drake Golem", true) &&
                            panelsWanted("Greycat ROC", true);
        allPassed &= check(wanted, "a panel is looked for everywhere but in the seat of a ship that cannot mine - "
                                   "also once out of that seat, where the log may not name the next ship");
        // ...and the Gatac Hyun's (4.10 from 21 November 2026; PTU 5.0 on
        // 22 November, where the 5.0 line looked for none in its seat): one
        // S1 head on its mining arm, any but the Golem's Pitman, the Arbor
        // MH1 from the factory, as nothing reads its head off its HUD
        {
            const SCMiner::MiningShip* hyun = SCMiner::shipById("hyun");
            const SCMiner::MiningLaser* arbor = SCMiner::laserById("grin_arbor_s1");
            const SCMiner::MiningLaser* arborTwo = SCMiner::laserById("grin_arbor_s2");
            const SCMiner::MiningLaser* pitman = SCMiner::laserById("drak_golem_s1");
            allPassed &= check(hyun && hyun->heads == 1 && hyun->size == 1 && !hyun->ownLaser && arbor &&
                                   arborTwo && pitman && hyun->stockLaser &&
                                   std::string(hyun->stockLaser) == arbor->id && SCMiner::laserFits(*arbor, *hyun) &&
                                   !SCMiner::laserFits(*pitman, *hyun) && !SCMiner::laserFits(*arborTwo, *hyun) &&
                                   panelsWanted("Gatac Hyun", true) && panelsWanted("Hyun", true) &&
                                   is(hudShipOf(SCMiner::FIVE_PANEL, "Gatac Hyun", true), nullptr),
                               "the Gatac Hyun: one S1 head, any but the Golem's Pitman, the Arbor MH1 from the "
                               "factory; its panels are looked for in its seat, its head is not read off its HUD");
            // ...and its panel read in its lettering (setPanelHyun) by any
            // name of it the seat gives
            allPassed &= check(SCMiner::hyunShip("Gatac Hyun") && SCMiner::hyunShip("Hyun") &&
                                   SCMiner::hyunShip("GAMA_Hyun_8132") && !SCMiner::hyunShip("MISC Prospector") &&
                                   !SCMiner::hyunShip(""),
                               "the Gatac Hyun's seat by any of its names - Gatac Hyun, Hyun, GAMA_Hyun_<id> - "
                               "and no other");
        }
        {
            SCMiner::PanelShipWitness w;
            // two sure MOLE panels: its fit, once
            const bool firstOnly = is(w.look('Q', false), nullptr) && is(w.look('Q', false), "mole") &&
                                   is(w.look('T', false), nullptr) && is(w.look('Q', false), nullptr);
            // looks without a panel leave the count; a Golem panel starts it
            // over, and two of them name the Golem
            const bool gaps = is(w.look('G', false), nullptr) && is(w.look(0, false), nullptr) &&
                              is(w.look('H', false), "golem");
            // a single panel of another ship between two is not two in a row
            const bool row = is(w.look('Q', false), nullptr) && is(w.look('G', false), nullptr) &&
                             is(w.look('Q', false), nullptr) && is(w.look('Q', false), "mole");
            // a seat the log names: nothing, and the next stretch out of
            // the seat names its ship afresh
            const bool seat = is(w.look('Q', true), nullptr) && is(w.look('Q', true), nullptr) &&
                              is(w.look('Q', false), nullptr) && is(w.look('Q', false), "mole");
            // a panel no ship is known by leaves the count
            SCMiner::PanelShipWitness v;
            const bool unknown = is(v.look('L', false), nullptr) && is(v.look('5', false), nullptr) &&
                                 is(v.look('M', false), "prospector");
            allPassed &= check(firstOnly && gaps && row && seat && unknown,
                               "with no seat in the log, two sure panels of one ship in a row switch to its fit, "
                               "once - a fit picked by hand afterwards stays - and a seat the log names starts over");
        }
    }
}

}  // namespace selftest_detail
