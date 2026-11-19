// Tools for the game's files and logs and for Bedrock's own data: the game's
// texts and names written, a backup put back and made again, payouts, trades
// and ranks read off the logs, UEX's prices, a Game.log replayed (every build)
// and the Blueprints window's filters walked. No screen or panel reading here.

#include <iostream>
#include "DevSwitch.h"
#include <iomanip>
#include <sstream>
#include <algorithm>
#include <chrono>
#include <thread>
#include <fstream>
#include <string>
#include <vector>
#include <filesystem>
#include <map>
#include <array>
#include <functional>
#include <cstring>
#include <Windows.h>
#include <opencv2/opencv.hpp>
#include "Application.h"
#include "GameState.h"
#include "GamePlaces.h"
#include "ScanPanel.h"
#include "PanelShapes.h"
#include "TextLineReader.h"
#include "LoadoutReader.h"
#include "RockContents.h"
#include "MiningHardware.h"
#include "DevTools.h"
#include "DevShots.h"
#include "SelfTest.h"
#include "OCREngine.h"
#include "MiningLocations.h"
#include "AppPaths.h"
#include "Updater.h"
#include "resource.h"
#include "RefineryData.h"
#include "RefiningData.h"
#include "CraftingData.h"
#include "BlueprintLibrary.h"
#include "GameTexts.h"
#include "NoteBook.h"
#include "DataBackup.h"
#include "GameFiles.h"
#include "DevCommands.h"

#ifdef BEDROCK_DEV_TOOLS

// --gametexts <channel folder> <out file> [owned rows]: the global.ini that
// the box in the Blueprints window would put into the game, written where
// asked instead - nothing in the game's folder is touched, user.cfg neither.
// The owned blueprints are the library's, or, given a file of CRAFT_BLUEPRINTS
// rows (one number a line), those: that is how the output is compared byte
// for byte with the reference gen_game_texts.py's tokens make in Python.
int runGameTexts(const std::string& channel, const std::string& outFile, const std::string& ownedFile) {
    std::vector<bool> owned(SCMiner::CRAFT_BLUEPRINT_COUNT, false);
    if (!ownedFile.empty()) {
        std::ifstream in(ownedFile);
        int row = 0;
        while (in >> row) {
            if (row >= 0 && row < SCMiner::CRAFT_BLUEPRINT_COUNT) owned[row] = true;
        }
    } else {
        SCMiner::BlueprintLibrary library;
        library.load();
        for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) owned[b] = library.owned(b);
    }
    std::string text, note;
    int marked = 0;
    const auto t0 = std::chrono::steady_clock::now();
    if (!SCMiner::GameTexts::build(channel, owned, text, marked, note)) {
        std::cout << "not built: " << note << std::endl;
        return 1;
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    std::ofstream out(outFile, std::ios::binary);
    out.write(text.data(), (std::streamsize)text.size());
    std::cout << marked << " texts marked, " << text.size() << " bytes, " << ms << " ms -> " << outFile << std::endl;
    return out.good() ? 0 : 1;
}

// --gamenames <global.ini> <out file>: that file with the names the box
// beside it puts in - a component's class, size and grade, a missile's
// tracking signal and size - and nothing else; no channel, no archive. How
// the names are compared byte for byte with a reference made in Python, on
// a game text taken out with unp4k.
int runGameNames(const std::string& inFile, const std::string& outFile) {
    std::ifstream in(inFile, std::ios::binary);
    if (!in) {
        std::cout << "cannot read " << inFile << std::endl;
        return 1;
    }
    std::ostringstream read;
    read << in.rdbuf();
    std::string text;
    int named = 0;
    SCMiner::GameTexts::compose(read.str(), [](int) { return false; }, text, false, true, &named);
    std::ofstream out(outFile, std::ios::binary);
    out.write(text.data(), (std::streamsize)text.size());
    std::cout << named << " names, " << text.size() << " bytes -> " << outFile << std::endl;
    return out.good() ? 0 : 1;
}

// --backupcheck <backup> <folder>: a backup put back the way the Restore
// button puts it back - into <folder>, never the player's own data - and
// that folder backed up again the way the Back up button would today. Says
// what came back and what was left out, whether every file came back byte
// for byte, and what the backup made today weighs. Blackbox backups in it go
// to <folder>/SC Keybind Backups; which ones a backup takes today comes from
// Blackbox's folder (BEDROCK_BLACKBOX_ROOT, else SC Blackbox's settings).
int runBackupCheck(const std::string& backupFile, const std::string& folder) {
    namespace fs = std::filesystem;
    namespace DB = SCMiner::DataBackup;
    std::ifstream in(backupFile, std::ios::binary);
    if (!in.is_open()) {
        std::cout << "cannot read " << backupFile << std::endl;
        return 1;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<DB::Entry> entries;
    std::string error, aside;
    if (!DB::read(text, entries, error)) {
        std::cout << "refused: " << error << std::endl;
        return 1;
    }
    size_t kept = 0, keptBytes = 0;
    for (const auto& e : entries) {
        const bool carried = DB::carried(e.path);
        const bool blackbox = !carried && e.path.rfind(std::string(DB::BLACKBOX) + "/", 0) == 0;
        std::cout << (carried ? "  put back " : blackbox ? "  blackbox " : "  left out ") << std::setw(10)
                  << e.bytes.size() << "  " << e.path << std::endl;
        if (carried) {
            kept++;
            keptBytes += e.bytes.size();
        }
    }
    if (!DB::restore(fs::path(folder), entries, aside, error)) {
        std::cout << "restore refused: " << error << std::endl;
        return 1;
    }
    int same = 0, differ = 0;
    for (const auto& e : entries) {
        if (!DB::carried(e.path)) continue;
        std::ifstream back(fs::path(folder) / fs::path(e.path), std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(back)), std::istreambuf_iterator<char>());
        if (bytes == e.bytes) same++;
        else {
            differ++;
            std::cout << "  DIFFERS: " << e.path << std::endl;
        }
    }
    if (DB::blackboxBackups(entries) > 0) {
        std::string bbError;
        const auto bb = DB::restoreBlackbox(fs::path(folder) / DB::BLACKBOX, entries, bbError);
        std::cout << DB::blackboxBackups(entries) << " Blackbox backups: " << bb.added << " added to "
                  << folder << "/" << DB::BLACKBOX << ", " << bb.there << " there already" << (bbError.empty() ? "" : ", ")
                  << bbError << std::endl;
    }
    const std::string again = DB::write(DB::collect(fs::path(folder)));
    std::cout << entries.size() << " files in the backup (" << text.size() << " bytes), " << kept
              << " put back (" << keptBytes << " bytes), " << same << " byte for byte, " << differ
              << " not; what was in the folder went to " << DB::ASIDE << "/" << aside << std::endl;
    std::cout << "backed up again today: " << again.size() << " bytes" << std::endl;
    // ...and the Blackbox backups it would take along today
    const auto blackbox = DB::collectBlackbox(SCMiner::GameFiles::where().root);
    std::string last;
    size_t blackboxBytes = 0;
    for (const auto& e : blackbox) {
        blackboxBytes += e.bytes.size();
        const size_t a = e.path.find('/'), b = e.path.find('/', a + 1), c = e.path.find('/', b + 1);
        const std::string name = e.path.substr(a + 1, c - a - 1);
        if (name != last) std::cout << "  blackbox today " << name << std::endl;
        last = name;
    }
    std::cout << "Blackbox today: " << DB::blackboxBackups(blackbox) << " backups, " << blackbox.size()
              << " files, " << blackboxBytes << " bytes" << std::endl;
    return differ == 0 ? 0 : 2;
}

// --payouts <channel folder>: the game's logs read the way the library reads
// them - into a fresh library, nothing loaded, nothing saved - and what the
// contracts that paid nothing add: each blueprint assumed owned and from
// which contract, and each contract the rule failed for. The player's own
// library is not touched.
int runPayouts(const std::string& channel) {
    namespace fs = std::filesystem;
    std::vector<std::pair<fs::file_time_type, fs::path>> logs;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::path(channel) / "logbackups", ec)) {
        if (entry.path().extension() == ".log") logs.push_back({fs::last_write_time(entry.path(), ec), entry.path()});
    }
    std::sort(logs.begin(), logs.end());
    const fs::path live = fs::path(channel) / "Game.log";
    if (fs::exists(live, ec)) logs.push_back({fs::last_write_time(live, ec), live});

    SCMiner::BlueprintLibrary library;
    SCMiner::ContractScan scan;
    int ofNow = 0;
    for (const auto& [when, path] : logs) {
        (void)when;
        std::ifstream in(path, std::ios::binary);
        std::string line;
        scan.reset();
        bool counted = false;
        while (std::getline(in, line)) {
            while (!line.empty() && line.back() == '\r') line.pop_back();
            library.feedLine(line, scan);
            if (!counted && scan.ruleHolds()) {
                counted = true;
                ofNow++;
            }
        }
        library.finishFile(scan);
    }
    std::cout << logs.size() << " logs, " << ofNow << " of them from 4.10 on; " << library.ownedCount()
              << " blueprints owned by them, " << library.assumedCount() << " of those assumed" << std::endl;
    for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
        const std::string source = library.sourceOf(b);
        if (source.rfind("assumed: ", 0) != 0) continue;
        std::cout << "  assumed  " << library.stamps()[b].substr(0, 16) << "  " << SCMiner::CRAFT_BLUEPRINTS[b].name
                  << "  <- " << source.substr(9) << std::endl;
    }
    for (const auto& title : library.doubted()) std::cout << "  doubted  " << title << std::endl;
    return 0;
}

namespace {
void printStandings(std::vector<SCMiner::Standing> all);
}  // namespace

// --trades <channel folder>: what was bought and sold at the commodity
// terminals, read out of the game's logs the way the library reads them -
// into a fresh book, nothing loaded, nothing saved. What, how much, for how
// much, at which shop and where; nothing of the player's own names.
int runTrades(const std::string& channel) {
    namespace fs = std::filesystem;
    std::vector<std::pair<fs::file_time_type, fs::path>> logs;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::path(channel) / "logbackups", ec)) {
        if (entry.path().extension() == ".log") logs.push_back({fs::last_write_time(entry.path(), ec), entry.path()});
    }
    std::sort(logs.begin(), logs.end());
    const fs::path live = fs::path(channel) / "Game.log";
    if (fs::exists(live, ec)) logs.push_back({fs::last_write_time(live, ec), live});

    SCMiner::TradeBook book;
    int with = 0;
    for (const auto& [when, path] : logs) {
        (void)when;
        std::ifstream in(path, std::ios::binary);
        const std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (!SCMiner::TradeBook::hasRequest(data)) continue;
        with++;
        book.replay(data);
    }
    int refused = 0;
    for (const SCMiner::Trade& trade : book.trades()) {
        const char* name = SCMiner::TradeBook::nameOf(trade.resource);
        char text[160];
        std::snprintf(text, sizeof(text), "%s  %-6s %9.2f SCU  %-26s %12.0f aUEC  %9.0f / SCU  ", trade.stamp.substr(0, 19).c_str(),
                      trade.sold ? "sold" : "bought", trade.scu, name[0] ? name : trade.resource.c_str(), trade.total,
                      trade.perScu());
        std::cout << text << trade.shop << "  -  " << (trade.place.empty() ? "?" : trade.place)
                  << (trade.refused ? "  (refused)" : "") << std::endl;
        if (trade.refused) refused++;
    }
    std::cout << logs.size() << " logs, " << with << " with a trade in them: " << book.count() << " requests, " << refused
              << " of them refused" << std::endl;
    return 0;
}

// --uexprobe <folder>: the Ore Finder's prices the way the app gets them -
// the lists kept in <folder>, fetched where they are too old - and what came
// of it: how old, what went wrong, and the best five for a few ores
int runUexProbe(const std::string& folder) {
    const auto started = std::chrono::steady_clock::now();
    const SCMiner::Application::UexOutcome out = SCMiner::Application::loadUex(folder);
    const long long ms = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - started).count();
    std::cout << "took " << ms << " ms; prices "
              << (out.prices ? std::to_string(((long long)std::time(nullptr) - out.fetchedAt) / 60) + " min old"
                             : std::string("none"))
              << (out.note.empty() ? std::string() : "; note: " + out.note)
              << (out.placesNote.empty() ? std::string() : "; " + out.placesNote)
              << (out.tokenRefused ? "; UEX turned the app token away, asked without it" : "") << std::endl;
    if (!out.prices) return 1;
    std::vector<std::string> ores;
    for (const auto& m : SCMiner::MINERAL_SIGNATURES) ores.push_back(m.name);
    std::cout << "sells highest: " << out.prices->mostValuable(ores) << std::endl;
    // ...and the marketplace, for an ore players pay for quality
    std::cout << SCMiner::Application::uexMarketForProbe(folder, "Ouratite");
    for (const auto& ore : ores) {
        const auto& offers = out.prices->offersFor(ore);
        std::cout << ore << ": " << offers.size() << std::endl;
        for (const auto& o : offers) {
            std::cout << "    " << (long long)o.price << "  " << o.terminal << "  |  " << o.place << "  |  "
                      << ((long long)std::time(nullptr) - o.reported) / 3600 << " h" << std::endl;
        }
    }
    return 0;
}

// --ranks <channel folder>: the player's rank with each outfit, read out of
// the game's logs the way the library reads them - into a fresh library,
// nothing loaded, nothing saved. Per outfit and ladder only; nothing of the
// player's own names. For comparing with what they know their ranks to be.
int runRanks(const std::string& channel) {
    namespace fs = std::filesystem;
    std::vector<std::pair<fs::file_time_type, fs::path>> logs;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fs::path(channel) / "logbackups", ec)) {
        if (entry.path().extension() == ".log") logs.push_back({fs::last_write_time(entry.path(), ec), entry.path()});
    }
    std::sort(logs.begin(), logs.end());
    const fs::path live = fs::path(channel) / "Game.log";
    if (fs::exists(live, ec)) logs.push_back({fs::last_write_time(live, ec), live});

    SCMiner::BlueprintLibrary library;
    SCMiner::ContractScan scan;
    std::map<std::string, int> envs;
    for (const auto& [when, path] : logs) {
        (void)when;
        std::ifstream in(path, std::ios::binary);
        std::string line;
        scan.reset();
        while (std::getline(in, line)) {
            while (!line.empty() && line.back() == '\r') line.pop_back();
            library.feedLine(line, scan);
        }
        envs[scan.env().empty() ? "(no header)" : scan.env()]++;
        library.finishFile(scan);
    }
    int accepted = 0, completed = 0, unknown = 0, before = 0;
    for (const auto& [key, e] : library.contracts()) {
        (void)key;
        (e.completed ? completed : accepted)++;
        if (!SCMiner::Reputation::contract(e.contract)) unknown++;
        if (e.version < library.countsFrom()) before++;
    }
    std::cout << logs.size() << " logs:";
    for (const auto& [env, n] : envs) std::cout << " " << n << " " << env;
    std::cout << "; the player's own contracts: " << accepted << " taken, " << completed << " finished, " << before
              << " of them before " << SCMiner::Reputation::versionName(library.countsFrom()) << ", " << unknown
              << " this build does not know; " << library.ownedCount() << " blueprints owned by them" << std::endl;
    printStandings(library.standings());
    return 0;
}

namespace {
void printStandings(std::vector<SCMiner::Standing> all) {
    std::sort(all.begin(), all.end(), [](const SCMiner::Standing& a, const SCMiner::Standing& b) {
        const int c = std::strcmp(SCMiner::REP_FACTIONS[a.faction].name, SCMiner::REP_FACTIONS[b.faction].name);
        return c != 0 ? c < 0 : a.ladder < b.ladder;
    });
    for (const auto& s : all) {
        const SCMiner::RepLadder& l = SCMiner::REP_LADDERS[s.ladder];
        std::cout << "  " << std::left << std::setw(34) << SCMiner::REP_FACTIONS[s.faction].name << std::setw(16) << l.name
                  << std::setw(28) << SCMiner::REP_RANKS[l.first + s.rank].name << std::right << std::setw(8)
                  << s.reputation << "  ";
        if (s.anchorRank >= 0) {
            std::cout << "from a " << SCMiner::REP_RANKS[l.first + s.anchorRank].name << " contract taken "
                      << s.anchorStamp.substr(0, 10);
        } else {
            std::cout << "counted since the wipe";
        }
        std::cout << ", +" << s.gained << " from " << s.completions << " finished";
        if (s.proven >= 0) std::cout << "; proven " << SCMiner::REP_RANKS[l.first + s.proven].name;
        if (s.set) std::cout << "; set " << s.setStamp.substr(0, 16);
        std::cout << std::endl;
    }
}
}  // namespace

// --rankcheck <data folder> <channel folder>: the library as the app keeps it,
// in a folder of its own - a copy of the player's, never theirs - read
// against the game's logs to the end, the way a first start of this version
// does: the old logs once more, the other game's lines out, the contracts
// kept. Says what left the library and what the ranks are.
int runRankCheck(const std::string& dataFolder, const std::string& channel) {
    namespace fs = std::filesystem;
    SCMiner::AppPaths::useDataFolder(fs::path(dataFolder));
    SCMiner::BlueprintLibrary library;
    library.load();
    std::vector<int> had;
    for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
        if (library.owned(b)) had.push_back(b);
    }
    const int archivedBefore = library.archived();
    library.setGameLog(fs::path(channel) / "Game.log");
    const auto start = std::chrono::steady_clock::now();
    while (library.historyPending()) library.poll();
    library.poll();
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::cout << library.historyRead() << " logs read in " << std::fixed << std::setprecision(1) << seconds
              << " s; logs checked: " << (library.logsChecked() ? "yes" : "no") << "; owned " << had.size() << " -> "
              << library.ownedCount() << " (" << library.foreignDropped() << " only the other game's logs had)"
              << "; evidence lines " << archivedBefore << " -> " << library.archived() << "; contracts kept "
              << library.contractsKept() << std::endl;
    for (int b : had) {
        if (!library.owned(b)) std::cout << "  no longer owned: " << SCMiner::CRAFT_BLUEPRINTS[b].name << std::endl;
    }
    for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
        if (library.owned(b) && std::find(had.begin(), had.end(), b) == had.end()) {
            std::cout << "  owned now: " << SCMiner::CRAFT_BLUEPRINTS[b].name << " (" << library.sourceOf(b) << ")"
                      << std::endl;
        }
    }
    printStandings(library.standings());
    return 0;
}

#endif  // BEDROCK_DEV_TOOLS

// Replays a Game.log through the state reader and prints every change of
// system, ship or seat with the log's own time stamp: what the app would
// have known, and when - and of the place a rock scan would have been sent
// with (GameState::rockPlace).
int runGameLog(const std::string& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in.is_open()) {
        std::cout << "cannot open " << file << std::endl;
        return 1;
    }
    // The same state machine the app runs, line by line, every change printed
    SCMiner::GameState state;
    std::string line;
    std::string system, ship, place;
    std::string rockAt;
    bool inSeat = false;
    int changes = 0;
    int gadgets = 0;
    // ...and the contracts, the way the library reads them: one taken, one
    // over, and what a gathering order among them wants
    SCMiner::ContractScan scan;
    std::vector<SCMiner::ContractScan::Unpaid> unpaid;
    std::vector<SCMiner::ContractScan::Running> running;
    while (std::getline(in, line)) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string stamp = (line.size() > 20 && line[0] == '<') ? line.substr(1, 19) : std::string(19, ' ');
        const int before = scan.runningChanges();
        scan.line(line, unpaid);
        scan.rankEvents().clear();
        if (scan.runningChanges() != before) {
            const std::vector<SCMiner::ContractScan::Running>& now = scan.running();
            for (const auto& r : now) {
                bool known = false;
                for (const auto& o : running) known = known || o.mission == r.mission;
                if (known) continue;
                const SCMiner::RepContract* c = SCMiner::Reputation::contract(r.contract);
                std::cout << stamp << "  taken   " << r.contract << (r.shared ? "  (shared)" : "");
                if (c && c->oreCount > 0) {
                    std::cout << "  wants";
                    for (int k = 0; k < c->oreCount; k++) {
                        const SCMiner::OrderOre& ore = SCMiner::ORDER_ORES[c->oreFirst + k];
                        std::cout << (k ? (c->oreChoice ? " or " : ", ") : " ") << ore.least << (ore.scu ? " SCU " : " ")
                                  << ore.name;
                    }
                }
                std::cout << (c ? "" : "  (not in this build's tables)") << std::endl;
            }
            for (const auto& o : running) {
                bool still = false;
                for (const auto& r : now) still = still || o.mission == r.mission;
                if (!still) std::cout << stamp << "  over    " << o.contract << std::endl;
            }
            running = now;
        }
        SCMiner::GameState::Event event;
        if (!SCMiner::GameState::parse(line, &event)) continue;
        // The place a rock scan would be sent with: it moves on lines that
        // change nothing else as well (the end of a round of statistics)
        auto rockPlaceChanged = [&] {
            if (state.rockPlace() == rockAt) return;
            rockAt = state.rockPlace();
            std::cout << stamp << "  rock place: " << (rockAt.empty() ? std::string("(none)") : rockAt) << std::endl;
        };
        if (!state.apply(event)) {
            rockPlaceChanged();
            continue;
        }
        if (state.gadgetChanges() != gadgets) {
            gadgets = state.gadgetChanges();
            std::cout << stamp << "  gadget  "
                      << (state.gadgetOnRock().empty() ? std::string("back in the hand")
                                                       : state.gadgetOnRock() + " on " + state.gadgetRock())
                      << std::endl;
        }
        if (state.system() != system) {
            system = state.system();
            changes++;
            std::cout << stamp << "  system  " << system << std::endl;
        }
        if (state.place() != place) {
            place = state.place();
            changes++;
            const SCMiner::GamePlace where = SCMiner::placeByLogName(place, system);
            std::cout << stamp << "  place   "
                      << (place.empty() ? (state.inSpace() ? "(open space)" : "(nowhere named yet)") : place.c_str())
                      << (where.oreLocation.empty() ? "" : "  ores of " + where.oreLocation) << std::endl;
        }
        if (state.ship() != ship || state.inSeat() != inSeat) {
            ship = state.ship();
            inSeat = state.inSeat();
            changes++;
            std::cout << stamp << "  ship    " << SCMiner::GameState::label(ship)
                      << (inSeat ? "" : "  (left the seat)") << std::endl;
        }
        rockPlaceChanged();
    }
    std::cout << changes << " change(s). Now: system " << (system.empty() ? "?" : system)
              << ", place " << (place.empty() ? "?" : place) << ", ship "
              << (ship.empty() ? "?" : SCMiner::GameState::label(ship))
              << (!ship.empty() && !inSeat ? " (left)" : "") << "; " << running.size()
              << " contract(s) still running, " << gadgets << " gadget change(s)" << std::endl;
    return 0;
}

#ifdef BEDROCK_DEV_TOOLS

// Walks the Blueprints window's filters the way a player clicks them, and
// reports any combination the window would offer and then answer with an
// empty list - a class of bug that cannot be found by looking at one
// screen.
int runCraftTest() {
    using namespace SCMiner;
    std::cout << "\n=== Blueprint filter test ===\n" << std::endl;
    std::cout << CRAFT_BLUEPRINT_COUNT << " blueprints, " << CRAFT_TYPE_COUNT << " components, "
              << CRAFT_MATERIAL_COUNT << " materials, " << CRAFT_CLASS_COUNT << " classes" << std::endl;

    // The same rule the window uses, in one place, so the test cannot drift
    auto matches = [](const CraftBlueprint& bp, int type, int material, char grade, int size, int cls) {
        if (type >= 0 && bp.type != type) return false;
        if (grade && bp.grade != grade) return false;
        if (size >= 0 && bp.size != size) return false;
        if (cls >= 0 && bp.itemClass != cls) return false;
        if (material >= 0) {
            bool uses = false;
            for (int s = 0; s < bp.count; s++) {
                if (CRAFT_SLOTS[bp.first + s].material == material) { uses = true; break; }
            }
            if (!uses) return false;
        }
        return true;
    };
    auto count = [&](int type, int material, char grade, int size, int cls) {
        int n = 0;
        for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
            if (matches(CRAFT_BLUEPRINTS[b], type, material, grade, size, cls)) n++;
        }
        return n;
    };

    int empties = 0, checked = 0;

    // Every component, and inside it every grade / size / class the bar would
    // offer. An offered chip that empties the list is the bug being hunted.
    for (int t = -1; t < CRAFT_TYPE_COUNT; t++) {
        std::vector<char> grades;
        std::vector<int> sizes, classes;
        for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
            const CraftBlueprint& bp = CRAFT_BLUEPRINTS[b];
            if (t >= 0 && bp.type != t) continue;
            if (bp.grade && std::find(grades.begin(), grades.end(), bp.grade) == grades.end()) grades.push_back(bp.grade);
            if (bp.size >= 0 && std::find(sizes.begin(), sizes.end(), (int)bp.size) == sizes.end()) sizes.push_back(bp.size);
            if (bp.itemClass >= 0 && std::find(classes.begin(), classes.end(), (int)bp.itemClass) == classes.end()) {
                classes.push_back(bp.itemClass);
            }
        }
        const int total = count(t, -1, 0, -1, -1);
        if (t >= 0 && total == 0) {
            std::cout << "  EMPTY component: " << CRAFT_TYPES[t] << std::endl;
            empties++;
        }
        for (char gr : grades) {
            checked++;
            if (count(t, -1, gr, -1, -1) == 0) {
                std::cout << "  EMPTY: " << (t < 0 ? "any" : CRAFT_TYPES[t]) << " + grade " << gr << std::endl;
                empties++;
            }
        }
        for (int sz : sizes) {
            checked++;
            if (count(t, -1, 0, sz, -1) == 0) {
                std::cout << "  EMPTY: " << (t < 0 ? "any" : CRAFT_TYPES[t]) << " + size " << sz << std::endl;
                empties++;
            }
        }
        for (int cl : classes) {
            checked++;
            if (count(t, -1, 0, -1, cl) == 0) {
                std::cout << "  EMPTY: " << (t < 0 ? "any" : CRAFT_TYPES[t]) << " + " << CRAFT_CLASSES[cl] << std::endl;
                empties++;
            }
        }
    }

    // Every material against every component it really occurs with
    for (int m = 0; m < CRAFT_MATERIAL_COUNT; m++) {
        if (count(-1, m, 0, -1, -1) == 0) {
            std::cout << "  EMPTY material: " << CRAFT_MATERIALS[m].name << std::endl;
            empties++;
        }
        checked++;
    }

    // What the window prints on each row has to be there to print
    int noSlots = 0, badSlot = 0, badStat = 0, badMaterial = 0, longRow = 0;
    for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[b];
        if (bp.count == 0) { noSlots++; continue; }
        if (bp.count > 8) longRow++;   // the detail view keeps eight sliders
        for (int s = 0; s < bp.count; s++) {
            const CraftSlot& slot = CRAFT_SLOTS[bp.first + s];
            if (slot.material >= CRAFT_MATERIAL_COUNT) badMaterial++;
            if (slot.slot >= CRAFT_SLOT_NAME_COUNT) badSlot++;
            // Every value the slot moves, not only the first: 1,263 slots
            // move two or three.
            for (int k = 0; k < slot.effCount; k++) {
              const CraftEffect& eff = CRAFT_EFFECTS[slot.effFirst + k];
              if (eff.stat >= CRAFT_STAT_COUNT) badStat++;
              if (effectMovesStat(eff)) {
                // A moving stat has to sit at stock in the middle and stay
                // inside a sane band at both ends
                const double at500 = effectFactor(eff, CRAFT_QUALITY_BASE);
                const double atMin = effectFactor(eff, CRAFT_QUALITY_MIN);
                const double atMax = effectFactor(eff, CRAFT_QUALITY_MAX);
                // The game does hand out one wide one (a mitigation factor
                // running 9.0 down to 1.1, where lower is better), so the
                // bar is only against numbers that cannot be real
                if (!(atMin > 0.01 && atMin < 100.0) || !(at500 > 0.01 && at500 < 100.0) ||
                    !(atMax > 0.01 && atMax < 100.0)) {
                    std::cout << "  ODD factor " << atMin << "/" << at500 << "/" << atMax << " on "
                              << bp.name << " slot " << s << std::endl;
                    empties++;
                }
              }
            }
        }
    }
    std::cout << "\nrows without a slot: " << noSlots << ", more than 8 slots: " << longRow
              << ", bad material/slot/stat index: " << badMaterial << "/" << badSlot << "/" << badStat
              << std::endl;

    // The ore finder has to know a material before the window offers the jump
    int noPlace = 0;
    for (int m = 0; m < CRAFT_MATERIAL_COUNT; m++) {
        if (locationsFor(CRAFT_MATERIALS[m].locationName, MiningFamily::Ship).empty() &&
            locationsFor(CRAFT_MATERIALS[m].locationName, MiningFamily::ROC).empty() &&
            locationsFor(CRAFT_MATERIALS[m].locationName, MiningFamily::FPS).empty()) {
            std::cout << "  no mining place for " << CRAFT_MATERIALS[m].name << std::endl;
            noPlace++;
        }
    }

    // What the detail view will print, counted so a change that breaks it shows
    int flat = 0, lower = 0;
    for (int i = 0; i < CRAFT_SLOT_COUNT; i++) {
        const CraftSlot& sl = CRAFT_SLOTS[i];
        for (int k = 0; k < sl.effCount; k++) {
            const CraftEffect& e = CRAFT_EFFECTS[sl.effFirst + k];
            if (e.stat >= 0 && !effectMovesStat(e)) flat++;
            if (e.better == 1) lower++;
        }
    }
    std::cout << "slots where quality changes nothing: " << flat << ", where lower is better: " << lower
              << std::endl;

    std::cout << "\n" << checked << " filter combinations checked, " << empties << " empty, "
              << noPlace << " material(s) without a place (they have none in the game data)." << std::endl;
    std::cout << ((empties == 0 && noSlots == 0 && badMaterial == 0 && badSlot == 0 && badStat == 0)
                      ? "=== Filter test PASSED ==="
                      : "=== Filter test FOUND PROBLEMS ===")
              << std::endl;
    // A material with no place is not a fault: two of them are not mined.
    return (empties == 0 && noSlots == 0) ? 0 : 1;
}

#endif  // BEDROCK_DEV_TOOLS
