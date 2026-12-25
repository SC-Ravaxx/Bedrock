// What comes off the game's log: finding it, the game state and the place, the
// library's round, the game's texts, contracts, gadgets and ranks.
#include "AppInternal.h"
#include "Lang.h"
#include "FileTimes.h"
#include "GameLogPlaces.h"
#include "MissionBook.h"

namespace SCMiner {

std::filesystem::path Application::locateGameLog() const {
    // In the order GameLogPlaces::locate takes them: pinned by hand, the
    // running game's exe (off the process list, so a minimised game counts;
    // Linux: its log, off /proc),
    // the launcher's word on where it last started the game (log.log, else
    // log.old.log), the Wine prefixes, and the log found the last time
    GameLogPlaces::Clues clues;
    clues.pinned = gameLogOverride_;
    clues.foundBefore = gameLogFound_;
#ifdef _WIN32
    clues.exes = GameLogPlaces::gameExes();
    wchar_t appdata[1024] = {};
    const DWORD length = GetEnvironmentVariableW(L"APPDATA", appdata, 1024);
    if (length > 0 && length < 1024) clues.launcherLogs = std::filesystem::path(appdata) / "rsilauncher" / "logs";
#else
    clues.logs = GameLogPlaces::gameLogs();
    // Linux: the game runs in a Wine prefix, and the prefix is wherever
    // Steam, Lutris or Bottles put it. The usual places, and of the logs
    // found the one written to last - the one the running game writes.
    std::error_code ec;
    const char* home = std::getenv("HOME");
    if (home && *home) {
        const std::filesystem::path h(home);
        const std::filesystem::path inPrefix =
            std::filesystem::path("drive_c") / "Program Files" / "Roberts Space Industries" / "StarCitizen";
        std::vector<std::filesystem::path> prefixes;
        for (const auto& steam : {h / ".steam" / "steam" / "steamapps" / "compatdata",
                                  h / ".local" / "share" / "Steam" / "steamapps" / "compatdata",
                                  h / ".var" / "app" / "com.valvesoftware.Steam" / "data" / "Steam" / "steamapps" / "compatdata"}) {
            for (const auto& entry : std::filesystem::directory_iterator(steam, ec)) {
                if (entry.is_directory(ec)) prefixes.push_back(entry.path() / "pfx");
            }
        }
        for (const auto& lutris : {h / "Games", h / ".local" / "share" / "lutris" / "runners" / "wine"}) {
            for (const auto& entry : std::filesystem::directory_iterator(lutris, ec)) {
                if (entry.is_directory(ec)) prefixes.push_back(entry.path());
            }
        }
        for (const auto& bottles : {h / ".var" / "app" / "com.usebottles.bottles" / "data" / "bottles" / "bottles",
                                    h / ".local" / "share" / "bottles" / "bottles"}) {
            for (const auto& entry : std::filesystem::directory_iterator(bottles, ec)) {
                if (entry.is_directory(ec)) prefixes.push_back(entry.path());
            }
        }
        prefixes.push_back(h / ".wine");
        std::filesystem::path newest;
        std::filesystem::file_time_type newestTime{};
        for (const auto& prefix : prefixes) {
            for (const char* channel : {"LIVE", "PTU", "EPTU", "HOTFIX", "TECH-PREVIEW"}) {
                const std::filesystem::path log = prefix / inPrefix / channel / "Game.log";
                if (!std::filesystem::exists(log, ec)) continue;
                const auto written = std::filesystem::last_write_time(log, ec);
                if (newest.empty() || written > newestTime) {
                    newest = log;
                    newestTime = written;
                }
            }
        }
        clues.scanned = newest;
    }
#endif
    return GameLogPlaces::locate(clues);
}

// ...and kept for the next start: written with region_config.txt, which is
// rewritten on every close. Not written here - at the start the file would
// get live=0 before the scan is back on.
void Application::followGameLog() {
    const std::filesystem::path log = locateGameLog();
    library_.setGameLog(log);
    if (!log.empty()) gameLogFound_ = GameLogPlaces::toUtf8(log);
}

// "STANTON" -> "tanton", for the place line's "Stanton - Daymar"
static std::string toLowerRest(const std::string& word) {
    std::string rest = word.size() > 1 ? word.substr(1) : std::string();
    for (char& c : rest) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return rest;
}

// "2026-09-27T09:27:53": a moment in the spelling the game log uses, UTC
static std::string utcStamp(std::chrono::system_clock::time_point at) {
    using namespace std::chrono;
    const auto secs = floor<seconds>(at);
    const auto day = floor<days>(secs);
    const year_month_day ymd{day};
    const hh_mm_ss<seconds> tod{secs - day};
    char text[32] = {};
    std::snprintf(text, sizeof(text), "%04d-%02u-%02uT%02d:%02d:%02d", static_cast<int>(ymd.year()),
                  static_cast<unsigned>(ymd.month()), static_cast<unsigned>(ymd.day()),
                  static_cast<int>(tod.hours().count()), static_cast<int>(tod.minutes().count()),
                  static_cast<int>(tod.seconds().count()));
    return text;
}

void Application::loadPlaceOverride() {
    std::ifstream in(AppPaths::file(PLACE_OVERRIDE_FILE));
    if (!in) return;
    std::string name, stamp;
    std::getline(in, name);
    std::getline(in, stamp);
    while (!name.empty() && (name.back() == '\r' || name.back() == ' ')) name.pop_back();
    while (!stamp.empty() && (stamp.back() == '\r' || stamp.back() == ' ')) stamp.pop_back();
    // Only a place the tables still know: one renamed or dropped between
    // versions would otherwise pin the app to something that does not exist.
    if (!name.empty() && !placeByLogName(name, "").known()) return;
    placeOverride_ = name;
    // When it was set: the second line. Older files have the name alone,
    // and the file's own time on disk stands in for it.
    if (!name.empty() && (stamp.size() != 19 || stamp[10] != 'T')) {
        std::error_code ec;
        const auto written = std::filesystem::last_write_time(AppPaths::file(PLACE_OVERRIDE_FILE), ec);
        stamp = ec ? std::string() : utcStamp(FileTimes::systemTimeOf(written));
    }
    placeOverrideStamp_ = name.empty() ? std::string() : stamp;
    if (gui_) gui_->setPlaceOverride(placeOverride_);
}

void Application::setPlaceOverride(const std::string& placeName) {
    placeOverride_ = placeName;
    placeOverrideStamp_ = placeName.empty() ? std::string() : utcStamp(std::chrono::system_clock::now());
    std::ofstream out(AppPaths::file(PLACE_OVERRIDE_FILE), std::ios::trunc);
    if (out) out << placeOverride_ << "\n" << placeOverrideStamp_ << "\n";
    placeLine_.clear();       // force the block below to recompute and repaint
    placeOre_ = "\x01";
    applyGameState();
    std::cout << "\nPlace set by hand: "
              << (placeOverride_.empty() ? "no - following the game log" : placeOverride_)
              << std::endl;
}

// What Game.log says, into the app: the system onto the buttons and the
// filter, the ship into the header and the scan log. The log sets the
// system when IT changes; a button pressed by hand holds until then.
void Application::applyGameState() {
    // A place set by hand holds until the game itself says otherwise: a
    // line written AFTER the setting that names another place the tables
    // know, or another system, hands the place back to the log. Otherwise a
    // stale setting keeps showing the wrong place and filters the ores by
    // it. A line written before the setting says nothing: it is what the
    // setting overruled.
    if (!placeOverride_.empty() && !gameState_.namedStamp().empty() &&
        gameState_.namedStamp() > placeOverrideStamp_ &&
        contradictsHandPlace(placeOverride_, gameState_.namedPlace(), gameState_.namedSystem())) {
        std::cout << "\nPlace set by hand (" << placeOverride_ << ") handed back to the game log, which put the ship "
                  << (gameState_.namedPlace().empty() ? "in " + gameState_.namedSystem()
                                                      : "at " + gameState_.namedPlace())
                  << " at " << gameState_.namedStamp() << " UTC" << std::endl;
        placeOverride_.clear();
        placeOverrideStamp_.clear();
        std::ofstream out(AppPaths::file(PLACE_OVERRIDE_FILE), std::ios::trunc);
        if (gui_) gui_->setPlaceOverride("");
    }
    // The log spells the system "Nyx", the buttons spell it "NYX", and the
    // app compares against the buttons' spelling - whether a button is lit
    // is a plain string compare. So the buttons' spelling it is; with the
    // log's, the filter works but no button lights.
    std::string system = gameState_.system();
    for (char& c : system) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (!system.empty() && system != logSystem_) {
        logSystem_ = system;
        if (system != currentSystem_) {
            currentSystem_ = system;
            analyzer_.setSystemFilter(system);
            std::cout << "\nSystem from Game.log: " << system << std::endl;
            if (gui_) {
                gui_->setCurrentSystem(system);
                reshowSignature();
            }
        }
    }
    // Where exactly, for the header, the scan log and the ore filter: the
    // place the log names, with the ore tables' location under it when
    // they have one (GamePlaces). A system button pressed by hand lifts
    // the place filter until the log names a new place - the button is
    // the wider choice, and the player made it on purpose.
    {
        // A place set by hand wins over the log, and over the system the log
        // last named with it: someone who says "I am at Lyria" has said
        // Stanton too. Nothing else about the log is switched off - the ship,
        // the seat and the system all keep coming from it.
        const bool byHand = !placeOverride_.empty();
        const GamePlace place = byHand
            ? placeByLogName(placeOverride_, gameState_.system())
            : placeByLogName(gameState_.place(), gameState_.system());
        // A place that knows its own system settles the question, by hand or
        // not: "Nyx - Bloom" is not a place, and the half that is certain is
        // the one the tables can name.
        const std::string shownSystem = !place.system.empty() ? place.system : system;
        const std::string pretty = shownSystem.empty()
            ? std::string()
            : shownSystem.substr(0, 1) + toLowerRest(shownSystem);
        std::string line;
        if (place.known()) {
            line = pretty.empty() ? place.name : pretty + " - " + place.name;
        } else if (!pretty.empty()) {
            // Out in open space between the bodies - which is what a route
            // starting from the system itself means. The system is all the
            // log says, and saying it beats the line vanishing; when the log
            // has actually said "open space", the line says so too.
            line = gameState_.inSpace() ? englishNote(TR_NOOP("{0} - Open space"), {pretty}) : pretty;
        }
        // (a crew of the player's on the Community page says where, so)
        crewPlace_ = line;
        if (byHand && !line.empty()) line = englishNote(TR_NOOP("{0} (set manually)"), {line});
        const std::string ore = place.known() ? place.oreLocation : std::string();
        if (line != placeLine_ || ore != placeOre_) {
            placeLine_ = line;
            placeOre_ = ore;
            // The place's ores, the rocks around a station or city (Levski:
            // the Glaciem Ring's) and the ground under the ship - a body,
            // open space, or no idea; a station or a belt the tables know
            // counts as space too
            standAt(analyzer_, place, gameState_.inSpace());
            using Ground = SignatureAnalyzer::Ground;
            const Ground ground = analyzer_.ground();
            if (gui_) {
                gui_->setPlace(line, analyzer_.placeFilter(), ground == Ground::Space);
                // ...and the place itself, for the gear's shops, nearest first
                gui_->setWhereAt(place.known() ? place.name : std::string(), pretty);
                reshowSignature();
            }
            std::cout << "\nYou are at: " << (line.empty() ? "unknown" : line)
                      << (analyzer_.placeFilter().empty() ? "" : " - ores of " + analyzer_.placeFilter() + " only")
                      << std::endl;
        }
    }
    // The quantum route plotted, for the Aaron Halo (MinerGUI::setRoute):
    // where it set off and where it goes, as places
    if (gui_) {
        const GamePlace start = placeByLogName(gameState_.routeStart(), gameState_.system());
        const GamePlace end = gameState_.target().empty() ? GamePlace()
                                                          : placeByDestination(gameState_.target(), gameState_.system(), gameState_.generation());
        gui_->setRoute(start.known() ? start.name : std::string(), end.known() ? end.name : std::string());
    }
    applyShip();
}

// The ship sat in (seatShip(): Game Telemetry, else the log) into the scan
// log, the header and the window's fit, and the loadout read again when the
// seat changed. Called by applyGameState on the log's word and by
// takeTelemetrySeat on Game Telemetry's, which names the ship sooner.
void Application::applyShip() {
    const std::string label = GameState::label(seatShip());
    shipModel_ = GameState::model(seatShip());
    shipLabel_ = label;
    // Hulls lost with the player in them, before the ship: a replacement the
    // same lines name is then already waited for
    const auto& lost = gameState_.lostHulls();
    if (lost.size() < lostHullsPassed_) lostHullsPassed_ = 0;   // a new log, read from the start
    for (; lostHullsPassed_ < lost.size(); lostHullsPassed_++) {
        if (gui_) gui_->shipLost(lost[lostHullsPassed_]);
    }
    if (gui_) gui_->setShip(shipModel_, seated(), gameState_.hull());
    // Sat down, got up, boarded another: the loadout is read on the next look,
    // live mode on or not. Left to the looks alone, a ship change made with
    // live mode off could leave the last ship's reading settled for good.
    const std::string logSeat = seatKey();
    if (logSeat != loadoutLogSeat_) {
        loadoutLogSeat_ = logSeat;
        loadoutLookAgain();
    }
    const std::string announce = label.empty() ? "" : label + (seated() ? "" : " (not seated)");
    if (announce != logShipLabel_) {
        logShipLabel_ = announce;
        std::cout << "\nShip from Game.log: " << (announce.empty() ? "unknown" : announce) << std::endl;
    }
}

// Whether the log followed is still the running game's (logWrittenSince_):
// where it changes, the seat does, and the window's ship line says so
void Application::watchLogLeftBehind() {
    const auto now = std::chrono::steady_clock::now();
    if (now - logSinceChecked_ < std::chrono::seconds(2)) return;
    logSinceChecked_ = now;
    const std::filesystem::path since =
        GameLogPlaces::writtenSince(gameState_.gameLog(), GameLogPlaces::WRITTEN_SINCE_SLACK);
    if (since == logWrittenSince_) return;
    logWrittenSince_ = since;
    if (since.empty()) {
        std::cout << "\n[game log] " << gameState_.gameLog().string() << " is the running game's again" << std::endl;
    } else {
        std::cout << "\n[game log] " << since.string() << " has been written since " << gameState_.gameLog().string()
                  << ": that is not the running game's log, and its seat counts for nothing" << std::endl;
    }
    applyShip();
}

void Application::followRunningGame(std::chrono::steady_clock::time_point now) {
    if (now - runningGameChecked_ < std::chrono::seconds(30)) return;
    runningGameChecked_ = now;
    const std::filesystem::path followed = library_.gameLog();
    if (followed.empty()) return;   // looked for every half minute in pollLibrary
    if (!gameLogOverride_.empty() && followed == GameLogPlaces::fromUtf8(gameLogOverride_)) return;
    const std::filesystem::path running =
        GameLogPlaces::runningGameLog(followed, GameLogPlaces::gameExes(), GameLogPlaces::WRITTEN_SINCE_SLACK,
                                      GameLogPlaces::gameLogs());
    if (running.empty()) return;
    std::cout << "\n[game log] the running game writes " << running.string() << ", not " << followed.string()
              << " - following it" << std::endl;
    // As at a start in that channel: its library, read from its start (the
    // one left saves first); the game state, the seat and the game's
    // generation follow from the log in pollLibrary, the window is told
    // anew, and the channel's own game texts are written
    library_.setGameLog(running);
    gameLogFound_ = GameLogPlaces::toUtf8(running);
    libraryPushed_ = false;
    ranksPushed_ = false;
    contractsPushed_ = false;
    telemetryRefusedShown_ = -1;
    logSinceChecked_ = {};
    gameTextsDue_ = true;
    gameTextsDueAt_ = now;
    writeSessionInfo();
}

void Application::pollLibrary() {
    // A backup per 15 ms while the history is read, else the live log every
    // two seconds - quicker than anyone walks from a hand-in to the bench
    const auto now = std::chrono::steady_clock::now();
    const auto wait = std::chrono::milliseconds(library_.historyPending() ? 15 : 2000);
    if (libraryPushed_ && now - lastLibraryPoll_ < wait) return;
    lastLibraryPoll_ = now;
    if (library_.gameLog().empty() && ++libraryLooks_ % 15 == 0) {
        // The game may have started since - look again every half minute
        followGameLog();
    }
    // ...and a game started since in another channel than the one followed,
    // with that channel's refinery orders
    followRunningGame(now);
    followRefineryChannel();
    const bool changed = library_.poll();
    if (changed || !libraryPushed_) pushLibrary();
    // ...and what was traded at the terminals, out of the same logs
    if (gui_ && library_.trades().changes() != tradesSeen_) {
        tradesSeen_ = library_.trades().changes();
        gui_->setTrades(library_.trades().trades());
    }
    // ...and the ranks out of the same logs: once they have all been read,
    // and again with every contract taken or finished
    {
        const bool known = !library_.gameLog().empty() && !library_.historyPending();
        const bool moved = library_.ranksChanged();
        if (known != ranksKnown_ || (known && moved) || !ranksPushed_) pushRanks();
        // ...and the contracts of the moment: one taken, one over. A game
        // that was closed takes its contracts with it and its log says
        // nothing of it, it only stops - so a log not written to for a
        // quarter of an hour has nothing running (the engine writes its
        // terrain statistics every ten minutes, whatever the player does).
        const long long written = library_.liveLogEpoch();
        const bool quiet = written > 0 && (long long)std::time(nullptr) - written > 15 * 60;
        if (moved || library_.runningChanges() != runningSeen_ || quiet != sessionQuiet_ || !contractsPushed_) {
            sessionQuiet_ = quiet;
            pushContracts();
        }
        if (gui_) gui_->tickContracts();
        if (gui_) gui_->tickStartCards();
    }
    if (changed) {
        // A blueprint just received: the game's texts are rewritten for its
        // next start. A few seconds' grace, since hand-ins come several at once.
        gameTextsDue_ = true;
        gameTextsDueAt_ = now + std::chrono::seconds(5);
    }
    serviceGameTexts();
    keepGameTextsFresh();
    serviceLanguageFiles();
    serviceUex();
    serviceUexReports();
    serviceDatarunner();
    serviceUexMarket();
    serviceUexShops();
    serviceWalletGoalShips();
    serviceShopLists();
    // The same log, read for where the player is and what they fly
    if (gameState_.gameLog() != library_.gameLog()) {
        gameState_.setGameLog(library_.gameLog());
        applyGameState();
    } else if (gameState_.poll()) {
        applyGameState();
    }
    // ...as long as it is the running game's
    watchLogLeftBehind();
    // ...and which game it is of, by its header: a place's own rocks (Nyx
    // I's) count from 5.0 on - SignatureAnalyzer::setGameGeneration
    if (const int generation = library_.liveGameVersion() / 10000; generation != analyzer_.gameGeneration()) {
        analyzer_.setGameGeneration(generation);
        std::cout << "\nSignatures of game " << (generation > 0 ? std::to_string(generation) : std::string("unknown"))
                  << (generation > 0 && generation < 5 ? ": no place has rocks of its own" : "") << std::endl;
        reshowSignature();
    }
    // ...and so do the ships' hardpoints (MiningAdvice.h, setFitsGeneration)
    setFitsGeneration(analyzer_.gameGeneration());
    if (gameState_.gadgetChanges() != gadgetChangesSeen_) applyGadget();
    // ...and the player's handle off its login
    followHandle(now);
    // Ask again once an hour. Only from UpToDate: a check in flight must
    // not be started twice, a version already found must not be forgotten
    // before it is fetched, and a check that failed is the player's to
    // retry - retrying it behind their back is how a broken network turns
    // into a request every hour that nobody asked for.
    if (updater_.enabled() && updater_.state() == Updater::State::UpToDate &&
        now - lastUpdateCheck_ >= std::chrono::minutes(UPDATE_RECHECK_MINUTES)) {
        lastUpdateCheck_ = now;
        updater_.checkInBackground();
    }
    if (gui_) {
        // one copy of the release: its version and notes from the same check
        const Updater::Release latest = updater_.latest();
        gui_->setUpdateStatus(updater_.enabled() ? (int)updater_.state() : -1,
                              latest.version,
                              updater_.state() == Updater::State::Failed
                                  ? updater_.couldNotSay()
                                  : latest.notes,
                              updater_.percent());
    }
}

// The two boxes in the Blueprints window: the marks on the contracts, and the
// names - class and grade before the components', tracking signal and size
// before the missiles'. Either ticked, the game's texts are written at once
// and again whenever the library changes; both unticked, Bedrock's file is
// taken away and the game shows its own texts from its next start, or those of
// the language pack that was there. Either way the choice is gametexts= and
// gamenames= in region_config.txt, written at once.
void Application::setGameTextsWanted(bool wanted) {
    gameTextsWanted_ = wanted;
    gameTextsChosen();
}

void Application::setGameNamesWanted(bool wanted) {
    gameNamesWanted_ = wanted;
    gameTextsChosen();
}

void Application::gameTextsChosen() {
    saveRegionConfig();
    // a write in flight finishes first - it must not land after a removal
    if (gameTextsJob_.busy()) takeGameTexts();
    const bool wanted = gameTextsWanted_ || gameNamesWanted_;
    if (wanted) {
        gameTextsDue_ = true;
        gameTextsDueAt_ = std::chrono::steady_clock::now();
        gameTextsNote_ = library_.gameLog().empty() ? TR_NOOP("Awaiting game folder") : TR_NOOP("Writing...");
        serviceGameTexts();
    } else if (library_.gameLog().empty()) {
        gameTextsNote_.clear();
    } else {
        // ...on every channel there is: one written while the PTU was played
        // would otherwise stay there, out of sight, as old as it is
        const std::filesystem::path followed = library_.gameLog().parent_path();
        for (const auto& channel : GameTexts::channelsBeside(followed)) {
            const GameTexts::Outcome taken = GameTexts::remove(channel);
            if (channel == followed) gameTextsNote_ = taken.note;
        }
    }
    std::cout << "\nGame texts: contracts " << (gameTextsWanted_ ? "on" : "off") << ", names "
              << (gameNamesWanted_ ? "on" : "off") << (gameTextsNote_.empty() ? "" : " - " + gameTextsNote_)
              << std::endl;
    if (gui_) {
        gui_->setGameTexts(gameTextsWanted_, gameTextsNote_);
        gui_->setGameNames(gameNamesWanted_);
    }
}

// A write's outcomes, waited for where it is not done yet: each channel's for
// the console, the followed one's for the window
void Application::takeGameTexts() {
    // (an exception in the job: not written, and why - as a write that failed says)
    std::string why;
    const std::optional<std::vector<GameTexts::Outcome>> came = gameTextsJob_.take("[game texts] write", &why);
    const std::vector<GameTexts::Outcome> done = came.value_or(std::vector{GameTexts::Outcome{false, why}});
    for (size_t i = 0; i < done.size(); i++) {
        std::cout << "\nGame texts: " << gameTextsFolders_[i].filename().string() << " - " << done[i].note << std::endl;
    }
    gameTextsNote_ = done.front().note;
}

// Collects a write that has finished, and starts one that is owed: only once
// the whole library is known (the old logs read), and off the UI thread - the
// first write of a game build reads the game's text out of Data.p4k.
void Application::serviceGameTexts() {
    if (gameTextsJob_.ready()) {
        takeGameTexts();
        if (gui_) gui_->setGameTexts(gameTextsWanted_, gameTextsNote_);
    }
    if (!(gameTextsWanted_ || gameNamesWanted_) || !gameTextsDue_ || gameTextsJob_.busy()) return;
    if (library_.gameLog().empty() || library_.historyPending()) return;
    if (std::chrono::steady_clock::now() < gameTextsDueAt_) return;
    gameTextsDue_ = false;
    std::vector<bool> owned(CRAFT_BLUEPRINT_COUNT);
    for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) owned[b] = library_.owned(b);
    gameTextsFolders_ = GameTexts::foldersOf(library_.gameLog().parent_path(), GameTexts::PATCH_OVER);
    const bool marks = gameTextsWanted_, names = gameNamesWanted_;
    const bool going = gameTextsJob_.start([folders = gameTextsFolders_, owned, marks, names]() {
        return GameTexts::writeEach(folders, owned, marks, names);
    });
    if (!going) gameTextsDue_ = true;   // no thread to be had: still owed, to the next round
}

// A patch moves the game's text on, and Bedrock's file - which the game reads
// in place of its own - stays on the build it was written from until it is
// written again: at Bedrock's next start, or with the next blueprint. What
// the patch added or changed is missing from the game until then, and on a
// channel Bedrock does not follow at the moment (the PTU while the log is
// LIVE's) until it is played with Bedrock open.
// So every half minute: on the channel followed, and on HOTFIX beside LIVE -
// the same library -, the file is written anew, out of the patched game; on
// any other it is taken away - that channel's library is not the one at hand -
// and the game shows its own text there until it is played with Bedrock open
// again, rather than an old one. A HOTFIX the last write did not have yet, put
// in since or still being patched then, gets its file as well.
void Application::keepGameTextsFresh() {
    const auto now = std::chrono::steady_clock::now();
    if (now - lastGameTextsCheck_ < std::chrono::seconds(30)) return;
    lastGameTextsCheck_ = now;
    if (library_.gameLog().empty()) return;
    const std::filesystem::path followed = library_.gameLog().parent_path();
    const bool wanted = gameTextsWanted_ || gameNamesWanted_;
    const auto writeAnew = [&] {
        gameTextsDue_ = true;
        gameTextsDueAt_ = now;
    };
    for (const auto& channel : GameTexts::channelsBeside(followed)) {
        const long long patch = GameTexts::outdatedSince(channel, GameTexts::PATCH_OVER);
        if (patch == 0) continue;
        long long& answered = gameTextsAnswered_[channel.string()];
        if (answered == patch) continue;
        answered = patch;
        if (wanted && GameTexts::oneLibrary(channel, followed)) {
            std::cout << "\nGame texts: " << channel.filename().string()
                      << " was updated - written anew from its own text" << std::endl;
            writeAnew();
        } else {
            const GameTexts::Outcome taken = GameTexts::remove(channel);
            std::cout << "\nGame texts: " << channel.filename().string() << " was updated - " << taken.note << std::endl;
        }
    }
    const std::vector<std::filesystem::path> folders = GameTexts::foldersOf(followed, GameTexts::PATCH_OVER);
    const bool joined = std::any_of(folders.begin(), folders.end(), [this](const std::filesystem::path& folder) {
        return std::find(gameTextsFolders_.begin(), gameTextsFolders_.end(), folder) == gameTextsFolders_.end();
    });
    if (wanted && joined) writeAnew();
}

// The log's words in the languages the game has files for, and the scan panel's
// labels in the one it reads: a pack put in, or written into, is there from the
// game's next start. So every half minute, and a file is read once a version
// of it.
void Application::serviceLanguageFiles() {
    if (languageJob_.ready()) {
        if (std::optional<LanguageLook> look = languageJob_.take("[language files] look")) {
            library_.learnWords(look->words);
            panelLabelsFile_ = std::move(look->panel);
        }
        if (const PanelLabels& labels = panelLabelsFile_.labels; labels != panelLabels()) {
            setPanelLabels(labels);
            std::cout << "[rock] the scan panel's labels: "
                      << (labels == PanelLabels{} ? "the game's own" : labels[0] + ", " + labels[1] + ", " + labels[2])
                      << std::endl;
        }
    }
    const auto now = std::chrono::steady_clock::now();
    if (languageJob_.busy() || library_.gameLog().empty() || now - lastLanguageLook_ < std::chrono::seconds(30)) return;
    lastLanguageLook_ = now;
    const std::filesystem::path channel = library_.gameLog().parent_path();
    languageJob_.start([channel, known = library_.wordFiles(), last = panelLabelsFile_]() {
        return LanguageLook{LogWords::look(channel, known), panelLabelsFile(channel, last)};
    });
}

void Application::pushLibrary() {
    if (!gui_) return;
    std::string note;
    if (library_.gameLog().empty()) {
        note = TR_NOOP("No Game.log found - Tick manually, or set gamelog=<path> in region_config.txt");
    } else if (library_.historyPending()) {
        note = englishNote(TR_NOOP("Reading old game logs, {0} so far"), {std::to_string(library_.historyRead())});
    } else {
        note = englishNote(TR_NOOP("From game log ({0})"), {library_.channel()});
    }
    // Say that the evidence is being kept, and where. The game prunes its own
    // logbackups folder; once it has, this file is the only thing left that
    // says what was received.
    if (library_.archived() > 0) {
        note = englishNote(TR_NOOP("{0}  -  {1} lines kept in blueprint_log_backup.txt"),
                           {note, std::to_string(library_.archived())});
    }
    // ...and what was concluded rather than read: a contract that paid
    // nothing had nothing left to give (see ContractScan)
    if (library_.assumedCount() > 0) {
        note = englishNote(TR_NOOP("{0}  -  {1} from contracts without payout"),
                           {note, std::to_string(library_.assumedCount())});
    }
    gui_->setOwnedBlueprints(library_.stamps(), note);
    libraryPushed_ = true;
}

// The contracts of the moment, for the window: what is running in the game,
// and what of the player's own still blocks them after they finished it
// (MissionBook::blockLeft). A gathering order newly taken is said in the log
// once.
void Application::pushContracts() {
    runningSeen_ = library_.runningChanges();
    contractsPushed_ = true;
    if (!gui_) return;
    std::vector<MinerGUI::ContractNow> list;
    for (const auto& r : library_.runningContracts()) {
        if (sessionQuiet_) break;      // the game is closed: nothing runs
        const RepContract* c = Reputation::contract(r.contract);
        if (!c) continue;
        MinerGUI::ContractNow now;
        now.contract = c;
        now.running = true;
        now.shared = r.shared;
        list.push_back(now);
        if (c->oreCount > 0 && ordersSaid_.insert(r.mission).second) {
            std::cout << "\n[order] " << c->title << (r.shared ? " (shared)" : "") << " wants";
            for (int k = 0; k < c->oreCount; k++) {
                const OrderOre& ore = ORDER_ORES[c->oreFirst + k];
                std::cout << (k ? (c->oreChoice ? " or " : ", ") : " ") << ore.least;
                if (ore.most > ore.least) std::cout << "-" << ore.most;
                std::cout << (ore.scu ? " SCU " : " ") << ore.name;
            }
            std::cout << std::endl;
        }
    }
    const long long nowUtc = (long long)std::time(nullptr);
    for (const auto& [key, e] : library_.contracts()) {
        (void)key;
        if (!e.completed) continue;
        const long long at = Reputation::epochOf(e.stamp);
        if (at < 0 || at > nowUtc + 300) continue;
        const RepContract* c = Reputation::contract(e.contract);
        if (!c || !MissionBook::blockLeft(*c, at, nowUtc)) continue;
        MinerGUI::ContractNow done;
        done.contract = c;
        done.finishedAt = at;
        list.push_back(done);
    }
    gui_->setContractsNow(std::move(list));
}

// A mining gadget stuck on a rock in the game, or taken off it again
// (GameState::gadgetOnRock): the rock view takes it from there. One the log
// put on a rock more than ten minutes ago - its tail, read at the start,
// reaches back - says nothing of the rock in front now.
void Application::applyGadget() {
    gadgetChangesSeen_ = gameState_.gadgetChanges();
    const std::string& cls = gameState_.gadgetOnRock();
    const MiningGadget* gadget = nullptr;
    if (cls.size() > 14) {
        // "Mining_Gadget_SHIN_Sabir" is "shin_sabir" in the tables
        std::string id = cls.substr(14);
        for (char& ch : id) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        gadget = gadgetById(id.c_str());
    }
    long long age = 0;
    if (const long long at = Reputation::epochOf(gameState_.gadgetStamp()); at > 0) {
        age = (std::max)(0LL, (long long)std::time(nullptr) - at);
    }
    const bool stale = gadget && age > 10 * 60;
    std::cout << "\n[gadget] ";
    if (cls.empty()) std::cout << "off the rock";
    else std::cout << cls << " on " << (gameState_.gadgetRock().empty() ? "a rock" : gameState_.gadgetRock());
    if (!cls.empty() && !gadget) std::cout << " - not one of the tables'";
    if (stale) std::cout << " - " << age / 60 << " min ago, left alone";
    std::cout << std::endl;
    if (gui_) gui_->setGadgetPlaced(stale ? nullptr : gadget, gameState_.gadgetRock(), age);
}

// The handle the log's last login gave (GameHandle): the game writes it once
// early in the log, so a log is read from its start - not from the tail the
// game state takes up -, a step a round, and the window told when it changes
void Application::followHandle(std::chrono::steady_clock::time_point now) {
    if (gameHandle_.log() != library_.gameLog()) {
        gameHandle_.follow(library_.gameLog());
        handlePolled_ = {};
    }
    if (now - handlePolled_ < std::chrono::seconds(2)) return;
    handlePolled_ = now;
    if (gameHandle_.poll() && gui_) gui_->setCrewHandle(gameHandle_.handle());
}

void Application::pushRanks() {
    ranksKnown_ = !library_.gameLog().empty() && !library_.historyPending();
    ranksPushed_ = true;
    if (gui_) gui_->setRanks(library_.standings(), ranksKnown_, library_.countsFrom());
}

}  // namespace SCMiner
