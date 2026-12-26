// The self-test of the blueprints: the log's blueprint lines, contracts that paid
// nothing and the ranks they prove; the blueprint list by contract, the crafted
// item's number, contract cards and names, the quality slider's marks.
#include "SelfTestSupport.h"
#include "LogWords.h"
#include "MissionBook.h"
#include "TextTools.h"
#include "WholeFile.h"

namespace selftest_detail {

namespace {

// What the log says with a language pack in the game: the words of a blueprint received in a colour, a ship part's
// class, size and grade round its name, the pack's own tails behind a contract's title
void checkPackWords(bool& allPassed) {
    using SCMiner::BlueprintLibrary;
    using SCMiner::ContractScan;
    const auto said = [](const char* time, const char* text) {
        return gamelog::at("2026-12-20", time) + "[Notice] <SHUDEvent_OnNotification> Added notification \"" + text +
               ": \" [85] to queue. New queue size: 1, MissionId: [00000000-0000-0000-0000-000000000000]";
    };
    std::string name, stamp;
    const int marlin = blueprintRow("Marlin");
    BlueprintLibrary library;
    ContractScan scan;
    library.feedLine(gamelog::at("2026-12-20", "10:00:00") + "[Trace] @env_session:  'pub-sc-alpha-5000-13468618'",
                     scan);
    library.feedLine(said("10:00:10", "Contract Complete: Ship In Distress"), scan);
    library.feedLine(said("10:00:12", "<EM4>Received Blueprint: Marlin [BP]</EM4>"), scan);
    library.feedLine(said("10:05:00", "Something later"), scan);
    const std::string other = said("10:06:00", "<EM4>Not Received Blueprint: Marlin</EM4>");
    allPassed &= check(marlin >= 0 && library.owned(marlin) && library.sourceOf(marlin) == "log" &&
                           library.assumedCount() == 0 && !BlueprintLibrary::parseReceived(other, name, stamp),
                       "a blueprint received in a language pack's colour is in the library, and its contract has paid");

    // every name of the table, in each class and form; and the table's own names, whole
    const std::pair<const char*, const char*> classes[] = {{"CIV", "Civilian"}, {"CMP", "Competition"},
                                                           {"IND", "Industrial"}, {"MIL", "Military"},
                                                           {"STL", "Stealth"}};
    const auto letters = [](const std::string& text) {
        std::string out;
        for (const char c : SCMiner::TextTools::lowerAscii(text)) {
            if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')) out += c;
        }
        return out;
    };
    int behind = 0, front = 0, cut = 0;
    for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
        const std::string own = SCMiner::CRAFT_BLUEPRINTS[b].name, bare = BlueprintLibrary::normalise(own);
        if (letters(own) != letters(bare)) cut++;
        for (const auto& [abbreviation, word] : classes) {
            if (BlueprintLibrary::normalise(own + " " + word + " D") != bare) behind++;
            if (BlueprintLibrary::normalise(std::string(abbreviation) + "-3A \"" + own + "\"") != bare) front++;
        }
    }
    allPassed &= check(behind == 0 && BlueprintLibrary::normalise("Tundra Military D Camo") == "tundra military d camo",
                       "a pack's class and grade behind a ship part's name are not the name's: Tundra Military D (" +
                           std::to_string(behind) + " names lost)");
    allPassed &= check(front == 0, "...nor before it: CMP-1B \"ZeroRush\" (" + std::to_string(front) + " names lost)");
    allPassed &= check(cut == 0 && BlueprintLibrary::normalise("FBL-8a Arms Secondwind") == "fbl 8a arms secondwind",
                       "...and no blueprint's own name is cut for one: FBL-8a Arms Secondwind (" + std::to_string(cut) +
                           " cut)");

    allPassed &= check(ContractScan::bareTitle("Out of Salvage <EM4>[-190500/400/2400 Rep]</EM4>") == "Out of Salvage",
                       "a contract's title comes off the log without the reputation a pack says it costs");
    allPassed &= check(ContractScan::bareTitle("Stock Taking | Lorville > Area18 <EM4>[200 Rep]</EM4>") ==
                               "Stock Taking" &&
                           ContractScan::bareTitle("Getting Our Goods Back | to Area18 <EM4>[200 Rep]</EM4>") ==
                               "Getting Our Goods Back" &&
                           ContractScan::bareTitle("Reclusive Bounty: Ana Tolya | High Risk <EM4>[BP]</EM4>") ==
                               "Reclusive Bounty: Ana Tolya | High Risk",
                       "...and without the route a pack writes after it; a bar of the game's own stays");
}

// A library at its next start, no log there, only the line it kept (blueprint_log_backup.txt): Ship In Distress
// completed at 10:00, one of its four blueprints received in the same minute
void checkAssumedInOneMinute(bool& allPassed) {
    using SCMiner::BlueprintLibrary;
    using SCMiner::ContractScan;
    const int marlin = blueprintRow("Marlin");
    const auto at = [](const char* time) { return gamelog::at("2026-12-20", time); };
    const std::string note = "[Notice] <SHUDEvent_OnNotification> Added notification \"";
    const std::string queued = ": \" [4] to queue. New queue size: 1";
    struct Start {
        std::string saved, again;   // the library's file, before the start and saved after it
        std::string source;         // where Marlin came from, after it
        int assumed = 0;
        bool doubted = false;
    };
    const auto nextStart = [&](const auto& play, const std::string& kept) {
        const TempFolder temp("one_minute");
        const DataFolder ownData(temp.made());
        const std::filesystem::path file = temp.path() / BlueprintLibrary::FILE_NAME;
        Start next;
        {
            BlueprintLibrary library;
            library.load();
            play(library);
            library.save();
        }
        next.saved = readFile(file);
        writeFile(temp.path() / BlueprintLibrary::ARCHIVE_NAME, kept + "\n");
        BlueprintLibrary library;
        library.load();
        next.assumed = library.assumedCount();
        next.source = marlin >= 0 ? library.sourceOf(marlin) : std::string();
        next.doubted = library.doubted().count("ship in distress") == 1;
        library.save();
        next.again = readFile(file);
        return next;
    };

    // a version that passed the pack's words by: a contract that paid nothing, all four assumed
    int four = 0;
    const Start right = nextStart(
        [&four](BlueprintLibrary& library) {
            const SCMiner::ContractPayout* payout = ContractScan::payoutFor("Ship In Distress");
            if (payout) four = library.assume({"Ship In Distress", payout, "2026-12-20 10:00"});
        },
        at("10:00:12") + note + "<EM4>Received Blueprint: Marlin [BP]</EM4>" + queued);
    allPassed &= check(four == 4 && right.assumed == 0 && right.source == "log" && right.doubted,
                       "a library that took a contract for one that paid nothing, a pack's words passed by, comes "
                       "right at its next start by the line it kept: the one received stays, the guesses go");

    // ...and no pack: Marlin first, then the contract, which paid nothing
    const std::string before = at("10:00:02") + gamelog::receivedBlueprint("Marlin");
    int three = 0;
    const Start same = nextStart(
        [&](BlueprintLibrary& library) {
            ContractScan scan;
            library.feedLine(at("10:00:00") + "[Trace] @env_session:  'pub-sc-alpha-5000-13468618'", scan);
            library.feedLine(before, scan);
            library.feedLine(at("10:00:10") + note + "Contract Complete: Ship In Distress" + queued, scan);
            library.feedLine(at("10:05:00") + note + "Something later" + queued, scan);
            three = library.assumedCount();
        },
        before);
    allPassed &= check(three == 3 && same.assumed == 3 && same.source == "log" && !same.doubted &&
                           same.again == same.saved,
                       "...a blueprint received before the contract in the same minute takes back nothing: that "
                       "library is saved byte for byte as it was");
}

// The log of a game in another language: the phrases of its notifications and the blueprints' names, by the text keys of
// its language file (LogWords)
void checkOtherLanguageLog(bool& allPassed) {
    using SCMiner::BlueprintLibrary;
    using SCMiner::ContractScan;
    using SCMiner::GameTexts;
    using SCMiner::LogWords;
    const std::string mission = "11111111-2222-3333-4444-555555555555";
    const auto said = [&mission](const char* time, const std::string& text) {
        return gamelog::at("2026-12-20", time) + "[Notice] <SHUDEvent_OnNotification> Added notification \"" + text +
               ": \" [85] to queue. New queue size: 1, MissionId: [" + mission + "], ObjectiveId: []";
    };
    const std::string header = gamelog::at("2026-12-20", "10:00:00") + "[Trace] @env_session:  'pub-sc-alpha-5000-13468618'";
    // the game's text and a pack's: a name of its own, one that is another blueprint's in English, one for two of them
    const std::string english = "\xEF\xBB\xBFitem_a=Marlin\r\nitem_b=Antium Core Jet\r\nitem_c=Balor HCH Helmet Purple\r\n"
                                "item_d=Balor HCH Helmet Violet\r\nitem_e=A mission of no blueprint\r\n";
    const std::string file = "\xEF\xBB\xBF" "crafting_hud_notification_received_blueprint=<EM4>Plan Re\xC3\xA7u : %s</EM4>\n"
                             "mobiGlas_ui_MissionEvent_Activated,P=Contrat Accept\xC3\xA9 :  %s\n"
                             "mobiGlas_ui_MissionEvent_Complete=Contrat termin\xC3\xA9 : %s\n"
                             "mobiGlas_ui_MissionEvent_Fail=\xC3\x89" "chec du contrat : %s\n"
                             "item_a=Voilier\xC3\xA9\nitem_b=Antium Helmet Jet\nitem_c=Casque Violet\nitem_d=Casque Violet\n";
    const LogWords::Language french = LogWords::of(file, english);
    LogWords words;
    words.take(LogWords::Learnt{{{"a file", "1 2"}}, {french}});

    const auto nameIn = [&](const std::string& notification) {
        std::string name, stamp;
        return BlueprintLibrary::parseReceived(said("10:00:10", notification), name, stamp, words) ? name : std::string("-");
    };
    allPassed &= check(nameIn("<EM4>Plan Re\xC3\xA7u : Voilier\xC3\xA9</EM4>") == "Marlin" &&
                           nameIn("Plan Re\xC3\xA7u : Ind/1/B Voilier\xC3\xA9") == "Marlin" &&
                           nameIn("Bauplan erhalten: Marlin") == "Marlin" && nameIn("Plan : Voilier\xC3\xA9") == "-",
                       "a blueprint received in another language is read by its file's words, and its name led back to the "
                       "game's English by the text key, Bedrock's prefix before it or not");
    allPassed &= check(nameIn("Plan Re\xC3\xA7u : Antium Helmet Jet") == "Antium Core Jet" &&
                           nameIn("Received Blueprint: Antium Helmet Jet") == "Antium Helmet Jet",
                       "...a name that is another blueprint's in English goes by the language of its line");
    allPassed &= check(nameIn("Plan Re\xC3\xA7u : Casque Violet") == "Casque Violet" && blueprintRow("Casque Violet") < 0,
                       "...and one that two blueprints have there is no one's");

    const auto phrase = [&english](const std::string& received) {
        return LogWords::of("crafting_hud_notification_received_blueprint=" + received + "\n", english).phrases[LogWords::RECEIVED];
    };
    allPassed &= check(phrase("Plano: %s") == "Plano:" && phrase("\xE5\x9B\xBE\xEF\xBC\x9A%s") == "\xE5\x9B\xBE\xEF\xBC\x9A" &&
                           phrase("Plan %s").empty() && phrase("Plan: %s re\xC3\xA7u").empty() && phrase("Plan").empty(),
                       "...words that no colon ends before the name, or that go on behind it, are not taken for a phrase");

    // the same contract, taken, finished and paid nothing, in the words of four files
    const auto run = [&](const LogWords& known, const char* accepted, const char* complete, bool marker) {
        BlueprintLibrary library;
        ContractScan scan;
        scan.speaks(&known);
        std::vector<ContractScan::Unpaid> unpaid;
        std::vector<std::string> lines = {header};
        if (marker) lines.push_back(gamelog::at("2026-12-20", "10:01:00") + gamelog::objectiveMarker(mission, "Gen", "Contract"));
        lines.push_back(said("10:01:01", std::string(accepted) + " Ship In Distress"));
        const size_t taken = lines.size();
        lines.push_back(said("10:05:00", std::string(complete) + " Ship In Distress"));
        lines.push_back(said("10:09:00", "Something later"));
        std::string story;
        for (size_t i = 0; i < lines.size(); i++) {
            scan.line(lines[i], unpaid);
            if (i + 1 == taken) story += std::to_string(scan.running().size()) + " running, ";
        }
        for (const auto& e : scan.rankEvents()) story += e.completed ? "completed " : "accepted ";
        return story + std::to_string(scan.running().size()) + " left, " + std::to_string(unpaid.size()) + " unpaid";
    };
    const std::string inEnglish = run(LogWords::builtIn(), "Contract Accepted:", "Contract Complete:", true);
    allPassed &= check(inEnglish == "1 running, accepted completed 0 left, 0 unpaid" &&
                           run(words, "Contrat Accept\xC3\xA9 :", "Contrat termin\xC3\xA9 :", true) == inEnglish &&
                           run(LogWords::builtIn(), "Auftrag angenommen:", "Auftrag abgeschlossen:", true) == inEnglish &&
                           run(LogWords::builtIn(), "Vertrag Akzeptiert:", "Vertrag abgeschlossen:", true) == inEnglish,
                       "a contract taken and finished in another language is read as in English (" + inEnglish + ")");
    const std::string byTitle = run(LogWords::builtIn(), "Contract Accepted:", "Contract Complete:", false);
    allPassed &= check(byTitle == "0 running, 0 left, 1 unpaid" &&
                           run(LogWords::builtIn(), "Auftrag angenommen:", "Auftrag abgeschlossen:", false) == byTitle &&
                           run(LogWords::builtIn(), "Vertrag Akzeptiert:", "Vertrag abgeschlossen:", false) ==
                               "0 running, 0 left, 0 unpaid",
                       "a contract that paid no blueprint is known by that in a language whose words for a blueprint are "
                       "known, and in no other (" + byTitle + ")");

    // a game folder with a log of it, and the library reading that before and after the words are known
    const TempFolder root("otherlanguage"), data("otherlanguage_data");
    const DataFolder ownData(data.made());
    const std::filesystem::path live = root.path() / "LIVE", pack = live / "data" / "Localization" / "french_(france)" / "global.ini";
    writeFile(live / "logbackups" / "one.log", header + "\n" + said("10:00:10", "Plan Re\xC3\xA7u : Voilier\xC3\xA9") + "\n");
    writeFile(live / "Game.log", header + "\n");
    writeFile(live / "Data.p4k", "p4k");
    std::error_code ec;
    writeFile(GameTexts::keptText(live), english);
    writeFile(std::filesystem::path(GameTexts::keptText(live)).replace_extension(".txt"),
              "3 " + std::to_string((long long)std::filesystem::last_write_time(live / "Data.p4k", ec).time_since_epoch().count()));
    writeFile(pack, file);
    writeFile(live / "data" / "Localization" / "english" / "global.ini",
              "crafting_hud_notification_received_blueprint=Received Blueprint: %s\r\n"
              "mobiGlas_ui_MissionEvent_Activated=Contract Accepted:  %s\r\nmobiGlas_ui_MissionEvent_Complete=Contract "
              "Complete: %s\r\nmobiGlas_ui_MissionEvent_Fail=Contract Failed: %s\r\n");
    const LogWords::Learnt learnt = LogWords::look(live, {});
    const LogWords::Learnt again = LogWords::look(live, learnt.files);
    writeFile(pack, file + "item_z=Neu\n");
    const LogWords::Learnt changed = LogWords::look(live, learnt.files);
    allPassed &= check(learnt.files.size() == 2 && learnt.languages.size() == 1 &&
                           learnt.languages[0].names == french.names && again.files.empty() && again.languages.empty() &&
                           changed.files.size() == 1 && changed.languages.size() == 1,
                       "the game's language files are read once a version, and an English one teaches nothing");

    const int marlin = blueprintRow("Marlin");
    BlueprintLibrary library;
    const auto readAll = [&library] {
        do library.poll(); while (library.historyPending());
    };
    library.setGameLog(live / "Game.log");
    readAll();
    const bool before = library.owned(marlin);
    const std::string savedBefore = readFile(data.path() / library.fileName());
    library.learnWords(learnt);
    const bool readsAgain = library.historyPending();
    readAll();
    const bool after = library.owned(marlin), kept = library.archived() == 1;
    library.learnWords(changed);
    allPassed &= check(!before && savedBefore.find("words\t") == std::string::npos && readsAgain && after && kept &&
                           !library.historyPending(),
                       "logs read before a language was known are read once more when its words turn up, its lines kept, and "
                       "not again");
    BlueprintLibrary next;   // the next start, the pack gone and the logs with it
    std::filesystem::remove_all(live / "data", ec);
    std::filesystem::remove_all(live / "logbackups", ec);
    std::filesystem::remove(data.path() / next.fileName(), ec);
    next.load();
    next.setGameLog(live / "Game.log");
    allPassed &= check(next.owned(marlin) && next.sourceOf(marlin) == "log",
                       "...a language once known stays known: the kept lines are read back after its pack is gone");
}

}  // namespace

void checkBlueprintLog(bool& allPassed) {
    // --- Blueprint library: the log line, and the names as the log writes them ---
    {
        std::string name, stamp;
        const bool event = SCMiner::BlueprintLibrary::parseReceived(
            "<2026-08-30T21:17:49.987Z> [Notice] <SHUDEvent_OnNotification> Added notification "
            "\"Received Blueprint: Arclight \"Stormfall\" Pistol: \" [85] to queue. New queue size: 3, "
            "MissionId: [00000000-0000-0000-0000-000000000000], ObjectiveId: [] [Team_CoreGameplayFeatures]",
            name, stamp);
        allPassed &= check(event && name == "Arclight \"Stormfall\" Pistol" && stamp == "2026-08-30 21:17",
                           "a Received Blueprint line yields name and time (got: " + name + " / " + stamp + ")");
        allPassed &= check(!SCMiner::BlueprintLibrary::parseReceived(
                               "<2026-08-30T21:17:49.987Z>    \"Received Blueprint: FS-9 LMG: \" [83]", name, stamp),
                           "a queue dump line is not an event");
        allPassed &= check(SCMiner::BlueprintLibrary::normalise("Ind/1/B Guardian") == "guardian",
                           "the class/size/grade prefix of a ship part is dropped");
        allPassed &= check(SCMiner::BlueprintLibrary::normalise("Monde Arms <EM4>[BP]</EM4>") == "monde arms",
                           "the HUD markup of older logs is dropped");
        allPassed &= check(SCMiner::BlueprintLibrary::normalise("Oracle\xC2\xA0Helmet") == "oracle helmet",
                           "a no-break space reads as a space");
        allPassed &= check(SCMiner::BlueprintLibrary::normalise("Antium Core Moss Camo ") ==
                               SCMiner::BlueprintLibrary::normalise("Antium Core Moss Camo"),
                           "a trailing space does not make a different name");
        allPassed &= check(SCMiner::BlueprintLibrary::normalise("FS-9 Magazine (75 cap)") == "fs 9 magazine 75 cap",
                           "punctuation folds to spaces");
    }

    // --- Contracts that paid nothing: a contract sure to pay out a
    //     blueprint while one is missing pays none once it has none left, so
    //     the rest of its set is owned. Only on logs of 4.10 on, only when no
    //     blueprint follows within the window, and a contract the log proves
    //     wrong assumes nothing any more ---
    {
        using SCMiner::BlueprintLibrary;
        using SCMiner::ContractScan;
        allPassed &= check(ContractScan::bareTitle("Ship In Distress <EM4>[300 Rep] [BP]*</EM4>") == "Ship In Distress" &&
                               ContractScan::bareTitle("Deep space hit <EM4>[BP]</EM4>") == "Deep space hit" &&
                               ContractScan::bareTitle("Crew Hasn't Checked In [60/100 Rep]*") == "Crew Hasn't Checked In" &&
                               ContractScan::bareTitle("Master Rank - Direct Grade B Cargo Haul \xC2\xB7 Lorville > Area18 "
                                                       "<EM4>[BP]</EM4>") == "Master Rank - Direct Grade B Cargo Haul" &&
                               ContractScan::bareTitle("Red Wind Seeking New Haulers \xC2\xB7 to Area18") ==
                                   "Red Wind Seeking New Haulers" &&
                               ContractScan::bareTitle("Deep space hit \xC2\xB7 Easy \xC2\xB7 50 STD <EM4>[BP]</EM4>") ==
                                   "Deep space hit" &&
                               ContractScan::bareTitle("Rookie Hauler Needed for Small Shipment \xC2\xB7 Easy\xE2\x80\x93Hard "
                                                       "\xC2\xB7 50\xE2\x80\x93" "1,000 HAUL \xC2\xB7 0\xE2\x80\x93" "50 AFF "
                                                       "\xC2\xB7 Gaslight, ... > Canard View") ==
                                   "Rookie Hauler Needed for Small Shipment",
                           "a contract's title comes off the log without Bedrock's marks - how hard, what it brings, the "
                           "route - and the reputation a pack writes");
        allPassed &= check(ContractScan::titleMatches("Take Outlaws at {*} Offline", "take outlaws at Rat's Nest offline") &&
                               !ContractScan::titleMatches("Take Outlaws at {*} Offline", "Take Outlaws at Rat's Nest") &&
                               ContractScan::payoutFor("Ship In Distress") != nullptr &&
                               ContractScan::payoutFor("Deep space hit") == nullptr &&
                               ContractScan::payoutFor("Additional Resources For Research") == nullptr,
                           "only a contract sure to pay has a payout: not one whose pool goes by region, not a 25 % roll");

        const int marlin = blueprintRow("Marlin"), rn7 = blueprintRow("RN-7s"), lawson = blueprintRow("Lawson Mining Laser");
        auto at = [](const char* time) { return gamelog::at("2026-08-27", time); };
        auto complete = [](const char* title) {
            return std::string("[Notice] <SHUDEvent_OnNotification> Added notification \"Contract Complete: ") + title +
                   ": \" [12] to queue. New queue size: 1, MissionId: [11111111-2222-3333-4444-555555555555]";
        };
        const std::string v410 = "[Trace] @env_session:  'pub-sc-alpha-4100-12519617'";
        const std::string later = "[Notice] <Update Inventory Location> Player is changing location.";

        BlueprintLibrary lib;
        ContractScan scan;
        lib.feedLine(at("22:00:00") + v410, scan);
        lib.feedLine(at("22:10:00") + gamelog::receivedBlueprint("Marlin"), scan);
        lib.feedLine(at("22:47:00") + complete("Ship In Distress <EM4>[300 Rep] [BP]*</EM4>"), scan);
        lib.feedLine(at("22:47:50") + later, scan);
        allPassed &= check(lawson >= 0 && lib.owned(lawson) && lib.sourceOf(lawson) == "assumed: Ship In Distress" &&
                               lib.sourceOf(marlin) == "log" && lib.assumedCount() == 3,
                           "Ship In Distress paid nothing: the three of its set not received are assumed owned (" +
                               std::to_string(lib.assumedCount()) + ")");
        lib.feedLine(at("23:30:00") + gamelog::receivedBlueprint("RN-7s"), scan);
        lib.feedLine(at("23:40:00") + complete("Ship In Distress [300 Rep]*"), scan);
        lib.feedLine(at("23:41:00") + later, scan);
        allPassed &= check(lib.sourceOf(rn7) == "log" && !lib.owned(lawson) && lib.assumedCount() == 0 &&
                               lib.doubted().count("ship in distress") == 1,
                           "...RN-7s came later all the same: the contract's guesses go, and it guesses no more");

        BlueprintLibrary older, paid, twice;
        ContractScan s1, s2, s3;
        older.feedLine(at("22:00:00") + "[Trace] @env_session:  'pub-sc-alpha-490-12232306'", s1);
        older.feedLine(at("22:47:00") + complete("Ship In Distress [300 Rep]*"), s1);
        older.feedLine(at("22:47:50") + later, s1);
        paid.feedLine(at("22:00:00") + v410, s2);
        paid.feedLine(at("22:47:00") + complete("Ship In Distress [300 Rep]*"), s2);
        paid.feedLine(at("22:47:01") + gamelog::receivedBlueprint("Marlin"), s2);
        paid.feedLine(at("22:47:50") + later, s2);
        twice.feedLine(at("22:00:00") + v410, s3);
        twice.feedLine(at("22:47:00") + complete("Ship In Distress [300 Rep]*"), s3);
        twice.feedLine(at("22:47:10") + complete("Ship In Distress [300 Rep]*"), s3);
        twice.feedLine(at("22:47:11") + gamelog::receivedBlueprint("Marlin"), s3);
        twice.feedLine(at("22:48:00") + later, s3);
        allPassed &= check(older.assumedCount() == 0 && paid.assumedCount() == 0 && twice.assumedCount() == 0 &&
                               twice.finishFile(s3) == 0,
                           "nothing is assumed from a log of 4.9, a contract that paid, or two at once with one blueprint");

        // The contract the objective marker names: Eliminate Fuel Stores pays
        // out of one pool in Pyro I, Monox and Bloom and out of another in
        // Pyro IV, Pyro V and Terminus. By the title nothing is sure, by the
        // contract its whole pool is.
        auto marker = [](const char* mission, const char* contract) {
            return gamelog::objectiveMarker(mission, "CitizensForProsperity_DestroyItems", contract,
                                            "8b18d982-1e25-41a5-b159-e7e4ea5c9620",
                                            "objectiveId [2a2bd487-7482-5841-9a54-d616df63de71], "
                                            "markerEntityId [85661]");
        };
        auto completeOf = [](const char* title, const char* mission) {
            return std::string("[Notice] <SHUDEvent_OnNotification> Added notification \"Contract Complete: ") + title +
                   ": \" [235] to queue. New queue size: 1, MissionId: [" + mission + "], ObjectiveId: []";
        };
        auto pays = [](const SCMiner::ContractPayout* p, int row) {
            if (!p || row < 0) return false;
            const std::string rows = std::string(",") + p->rows + ",";
            return rows.find("," + std::to_string(row) + ",") != std::string::npos;
        };
        const char* regionA = "CFP_Pyro_RegionA_E_1AsteroidBase_Criminals_BombingRun";
        const auto* monox = ContractScan::payoutForContract(std::string("CitizensForProsperity_DestroyItems/") + regionA);
        const auto* terminus = ContractScan::payoutForContract(
            "CitizensForProsperity_DestroyItems/CFP_Pyro_RegionC_E_1AsteroidBase_Criminals_BombingRun");
        const int legs = blueprintRow("ADP-mk4 Legs Woodland"), shotgun = blueprintRow("BR-2 Shotgun"), pab = blueprintRow("PAB-1 Arms");
        allPassed &= check(ContractScan::payoutFor("Eliminate Fuel Stores") == nullptr &&
                               pays(monox, legs) && !pays(monox, pab) && pays(terminus, pab) && !pays(terminus, legs) &&
                               ContractScan::payoutForContract("CitizensForProsperity_DestroyItems/nothing") == nullptr,
                           "Eliminate Fuel Stores is sure by the contract, not by the title: one pool in "
                           "Pyro I, Monox and Bloom, another in Pyro IV, Pyro V and Terminus");

        BlueprintLibrary named, unnamed;
        ContractScan s4, s5;
        const char* mission = "8243b854-f258-4aef-8d1f-3cc19c43a756";
        const char* title = "Eliminate Fuel Stores <EM4>[BP]</EM4>";
        named.feedLine(at("14:00:00") + v410, s4);
        named.feedLine(at("14:47:50") + gamelog::receivedBlueprint("BR-2 Shotgun"), s4);
        named.feedLine(at("14:52:47") + marker(mission, regionA), s4);
        named.feedLine(at("15:00:43") + completeOf(title, mission), s4);
        named.feedLine(at("15:01:30") + later, s4);
        unnamed.feedLine(at("14:00:00") + v410, s5);
        unnamed.feedLine(at("14:47:50") + gamelog::receivedBlueprint("BR-2 Shotgun"), s5);
        unnamed.feedLine(at("15:00:43") + completeOf(title, mission), s5);
        unnamed.feedLine(at("15:01:30") + later, s5);
        allPassed &= check(legs >= 0 && named.owned(legs) &&
                               named.sourceOf(legs) == "assumed: Eliminate Fuel Stores" &&
                               named.sourceOf(shotgun) == "log" && pab >= 0 && !named.owned(pab) &&
                               named.assumedCount() == 13 && unnamed.assumedCount() == 0,
                           "...completed in Monox, the marker in the log, no blueprint: the 13 of its pool not "
                           "received are assumed owned, none of the other region's; without the marker none (" +
                               std::to_string(named.assumedCount()) + ", " + std::to_string(unnamed.assumedCount()) + ")");
    }

    // --- The player's rank with each outfit: their own contracts
    //     out of the log, by the very contract the objective marker names; one
    //     shared by somebody else is not theirs, a PTU log in LIVE's folder is
    //     not LIVE's; the rank is the best lower bound of what is proven ---
    {
        using SCMiner::BlueprintLibrary;
        using SCMiner::ContractScan;
        namespace Rep = SCMiner::Reputation;
        const SCMiner::RepContract* covalex = Rep::contract("Covalex_Hauling/HaulCargo_AToB_Interstellar_Bulk_Plas_Scr_Cob");
        const SCMiner::RepContract* redWind = Rep::contract("RedWind_Hauling/HaulCargo_AToB_Interstellar_Bulk_Plas_Scr_Cob");
        allPassed &= check(covalex && redWind && covalex->ladder >= 0 && covalex->rank != redWind->rank,
                           "a contract is known by its generator and its name: the same name is a Master haul of "
                           "Covalex's and a Rookie one of Red Wind's");
        const SCMiner::RepContract* plain = Rep::contract("Adagio_Generator/Adaigo_Stanton1_Lawful_Salvage_Hard");
        allPassed &= check(plain && Rep::contract("Adagio_Generator/Adaigo_Stanton1_Lawful_Salvage_Hard_2") == plain &&
                               !Rep::contract("Adagio_Generator/Adaigo_Stanton1_Lawful_Salvage_Hardest_2"),
                           "the number the game puts after a contract's name is no part of it");

        // A contract of Citizens For Prosperity at Contractor that adds to its Standing
        int cfp = -1, ladder = Rep::ladderByGuid("d31bd373-35ab-4ea4-b0a7-0ccc867ef082");
        for (int f = 0; f < SCMiner::REP_FACTION_COUNT; f++) {
            if (std::string(SCMiner::REP_FACTIONS[f].name) == "Citizens For Prosperity") cfp = f;
        }
        std::string key;
        int award = 0;
        for (int c = 0; c < SCMiner::REP_CONTRACT_COUNT && key.empty(); c++) {
            const SCMiner::RepContract& rc = SCMiner::REP_CONTRACTS[c];
            if (rc.faction != cfp || rc.ladder != ladder || rc.rank != 2) continue;
            for (int k = 0; k < rc.awardCount; k++) {
                const SCMiner::RepAward& a = SCMiner::REP_AWARDS[rc.awardFirst + k];
                if (a.faction == cfp && a.ladder == ladder && a.amount > 0) {
                    key = rc.key;
                    award = a.amount;
                }
            }
        }
        const size_t slash = key.find('/');
        const std::string gen = key.substr(0, slash), name = slash == std::string::npos ? "" : key.substr(slash + 1);
        auto at = [](const char* time) { return gamelog::at("2026-10-01", time); };
        auto marker = [&](const char* mission) { return gamelog::objectiveMarker(mission, gen, name); };
        auto note = [](const char* kind, const char* mission) {
            return gamelog::contractNote(kind, "Some Contract", mission);
        };
        const char* own = "11111111-1111-1111-1111-111111111111";
        const char* shared = "22222222-2222-2222-2222-222222222222";
        const char* unnamed = "33333333-3333-3333-3333-333333333333";
        ContractScan scan;
        BlueprintLibrary lib;
        lib.feedLine(at("10:00:00") + "[Trace] @env_session:  'pub-sc-alpha-4100-12519617'", scan);
        lib.feedLine(at("10:01:00") + marker(own), scan);
        lib.feedLine(at("10:01:00") + note("Accepted", own), scan);
        lib.feedLine(at("10:02:00") + "[Notice] <MissionShared> Received share push message: ownerId[1] - missionId[" +
                         shared + "] [Team_GameServices][Missions]",
                     scan);
        lib.feedLine(at("10:02:01") + marker(shared), scan);
        lib.feedLine(at("10:02:02") + note("Accepted", shared), scan);
        lib.feedLine(at("10:03:00") + note("Accepted", unnamed), scan);
        lib.feedLine(at("10:20:00") + note("Complete", own), scan);
        lib.feedLine(at("10:40:00") + note("Complete", shared), scan);
        lib.finishFile(scan);
        int taken = 0, done = 0;
        for (const auto& [k, e] : lib.contracts()) {
            (void)k;
            (e.completed ? done : taken)++;
        }
        allPassed &= check(!key.empty() && taken == 1 && done == 1 && lib.contracts().begin()->second.contract == key &&
                               lib.contracts().begin()->second.version == 41000,
                           "the player's own contract is read off the log, taken and finished; one shared with them "
                           "and one no marker names are not (" + std::to_string(taken) + " taken, " +
                               std::to_string(done) + " finished)");
        SCMiner::Standing cfpStanding;
        for (const auto& st : lib.standings()) {
            if (st.faction == cfp && st.ladder == ladder) cfpStanding = st;
        }
        allPassed &= check(cfpStanding.rank == 2 && cfpStanding.anchorRank == 2 &&
                               cfpStanding.reputation == Rep::rankMin(ladder, 2) + award && cfpStanding.completions == 1,
                           "a Contractor contract taken proves Contractor, and what was finished after it adds on (" +
                               std::to_string(cfpStanding.reputation) + ")");

        // A shared contract outlasts the game: after a restart the next log
        // says "Contract Accepted" for it again, without the share. Read in
        // order, or the later log first, it counts for nothing.
        {
            const std::string envLine = "[Trace] @env_session:  'pub-sc-alpha-4100-12519617'";
            auto withShare = [&](BlueprintLibrary& into, ContractScan& s) {
                into.feedLine(at("10:00:00") + envLine, s);
                into.feedLine(at("10:02:00") + "[Notice] <MissionShared> Received share push message: ownerId[1] - "
                                               "missionId[" + shared + "] [Team_GameServices][Missions]",
                              s);
                into.feedLine(at("10:02:01") + marker(shared), s);
                into.feedLine(at("10:02:02") + note("Accepted", shared), s);
                into.finishFile(s);
            };
            auto namedAgain = [&](BlueprintLibrary& into, ContractScan& s, bool finish) {
                into.feedLine(at("11:00:00") + envLine, s);
                into.feedLine(at("11:01:00") + marker(shared), s);
                into.feedLine(at("11:01:00") + note("Accepted", shared), s);
                if (!finish) return;
                into.feedLine(at("11:30:00") + note("Complete", shared), s);
                into.finishFile(s);
            };
            auto counted = [&](const BlueprintLibrary& of) {
                int n = 0;
                for (const auto& [k, e] : of.contracts()) {
                    (void)k;
                    n += e.mission == shared;
                }
                return n;
            };
            ContractScan one, two;
            BlueprintLibrary inOrder;
            withShare(inOrder, one);
            namedAgain(inOrder, two, false);
            const bool runsShared = two.running().size() == 1 && two.running()[0].shared;
            two.reset();
            namedAgain(inOrder, two, true);
            allPassed &= check(counted(inOrder) == 0 && runsShared,
                               "a shared contract the next log takes again is still not the player's own, and runs "
                               "as shared (" + std::to_string(counted(inOrder)) + " counted)");

            ContractScan three, four;
            BlueprintLibrary laterFirst;
            namedAgain(laterFirst, three, true);
            const int before = counted(laterFirst);
            withShare(laterFirst, four);
            allPassed &= check(before == 2 && counted(laterFirst) == 0,
                               "the later log read first: its share, found after, takes the contract back (" +
                                   std::to_string(before) + " -> " + std::to_string(counted(laterFirst)) + ")");

            BlueprintLibrary kept;
            std::istringstream archive(std::string("accepted\t2026-10-01T11:01:00.000\t") + shared + "\t" + key +
                                       "\t41000\ncompleted\t2026-10-01T11:30:00.000\t" + shared + "\t" + key +
                                       "\t41000\naccepted\t2026-10-01T10:01:00.000\t" + own + "\t" + key +
                                       "\t41000\nshared\t2026-10-01T10:02:00.000\t" + shared + "\n");
            kept.readRankArchive(archive);
            allPassed &= check(kept.contracts().size() == 1 && kept.contracts().begin()->second.mission == own,
                               "contract_log_backup.txt: a share line below a contract's lines takes them back (" +
                                   std::to_string(kept.contracts().size()) + " kept)");
        }

        // The same, from before the wipe, counts for nothing; a rank set
        // later counts on from itself
        std::vector<SCMiner::RankEvent> events;
        for (const auto& [k, e] : lib.contracts()) {
            (void)k;
            events.push_back(e);
        }
        std::vector<SCMiner::RankEvent> old = events;
        for (auto& e : old) e.version = 40700;
        const std::vector<SCMiner::Standing> before = Rep::standings(old, {}, Rep::LIVE_WIPE);
        SCMiner::RankSetting set{SCMiner::REP_FACTIONS[cfp].guid, SCMiner::REP_LADDERS[ladder].guid,
                                 Rep::rankMin(ladder, 4), "2026-10-01T10:10:00.000"};
        long long afterSet = -1;
        int setRank = -1;
        for (const auto& st : Rep::standings(events, {set}, Rep::LIVE_WIPE)) {
            if (st.faction == cfp && st.ladder == ladder) {
                afterSet = st.reputation;
                setRank = st.rank;
            }
        }
        allPassed &= check(before.empty() && setRank == 4 && afterSet == Rep::rankMin(ladder, 4) + award,
                           "contracts of a game before the wipe count for nothing, and a rank set by hand counts on "
                           "from itself, the contract taken before it no more");

        // A PTU log in LIVE's folder: its blueprints are not LIVE's
        BlueprintLibrary live;
        ContractScan ptuScan, pubScan;
        live.feedLine(at("09:00:00") + "[Trace] @env_session:  'ptu-sc-alpha-470-11414557'", ptuScan);
        live.feedLine(at("09:10:00") + gamelog::receivedBlueprint("Testudo Arms Nightveil"), ptuScan);
        live.finishFile(ptuScan);
        live.feedLine(at("11:00:00") + "[Trace] @env_session:  'pub-sc-alpha-470-11638371'", pubScan);
        live.feedLine(at("11:10:00") + gamelog::receivedBlueprint("Marlin"), pubScan);
        live.finishFile(pubScan);
        const int nightveil = blueprintRow("Testudo Arms Nightveil"), marlin = blueprintRow("Marlin");
        allPassed &= check(nightveil >= 0 && !live.owned(nightveil) && live.owned(marlin),
                           "a blueprint received in a PTU log that lay in LIVE's folder is not LIVE's");
    }
    [&] {
        // A blueprint received while the build had no row for it is saved as "log (no row in this
        // build)"; once a data update brings the row, the library takes it as the log's - the source
        // the rules about the log go by (finishLogCheck, assume) - and saves it so
        namespace fs = std::filesystem;
        const TempFolder temp("no_row");
        const fs::path& root = temp.made();
        const int lmg = blueprintRow("FS-9 LMG");
        {
            std::ofstream out(root / SCMiner::BlueprintLibrary::FILE_NAME, std::ios::binary);
            out << "payouts\t1\nranks\t1\nshares\t1\ntrades\t1\n"
                << "owned\t2026-11-29T10:00:00\tFS-9 LMG\tlog (no row in this build)\n"
                << "owned\t2026-11-29T10:05:00\tMade-Up Blueprint Of No Build\tlog (no row in this build)\n";
        }
        const DataFolder ownData(root);
        std::string source, saved;
        bool unknownKept = false;
        {
            SCMiner::BlueprintLibrary lib;
            lib.load();
            source = lmg >= 0 ? lib.sourceOf(lmg) : std::string();
            unknownKept = lib.unknownNames().count("Made-Up Blueprint Of No Build") == 1;
            lib.save();
        }
        SCMiner::WholeFile::read(root / SCMiner::BlueprintLibrary::FILE_NAME, saved);
        allPassed &= check(lmg >= 0 && source == "log" && unknownKept &&
                               saved.find("FS-9 LMG\tlog") != std::string::npos &&
                               saved.find("FS-9 LMG\tlog (") == std::string::npos &&
                               saved.find("Made-Up Blueprint Of No Build\tlog (no row in this build)") != std::string::npos,
                           "Blueprint library: a blueprint saved while the build had no row for it is the log's once "
                           "the build has the row (source \"" + source + "\"); one still without a row stays as it was");
    }();
    // The blueprints every player has from the start, the game's own list:
    // owned in a library no log has named them in; ticked off by hand, one
    // stays off, and the file keeps that tick and nothing of the others
    [&] {
        namespace fs = std::filesystem;
        std::vector<std::string> starters;
        for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
            if (SCMiner::CRAFT_BLUEPRINTS[b].knownFromStart) starters.push_back(SCMiner::CRAFT_BLUEPRINTS[b].name);
        }
        std::sort(starters.begin(), starters.end());
        const std::vector<std::string> game = {"Field Recon Suit Arms",   "Field Recon Suit Core",
                                               "Field Recon Suit Helmet", "Field Recon Suit Legs",
                                               "P4-AR Magazine (40 cap)", "P4-AR Rifle",
                                               "S-38 Magazine (20 cap)",  "S-38 Pistol"};
        const TempFolder temp("starters");
        const fs::path& root = temp.made();
        const DataFolder ownData(root);
        const int rifle = blueprintRow("P4-AR Rifle"), pistol = blueprintRow("S-38 Pistol");
        bool fresh = false, offHolds = false, onAgain = false;
        {
            SCMiner::BlueprintLibrary lib;
            lib.load();
            fresh = rifle >= 0 && pistol >= 0 && lib.owned(rifle) && lib.sourceOf(rifle) == "start" &&
                    lib.stamps()[rifle] == "(start)" && lib.ownedCount() == (int)starters.size();
            lib.setByHand(rifle, false);
        }
        std::string file;
        SCMiner::WholeFile::read(root / SCMiner::BlueprintLibrary::FILE_NAME, file);
        {
            SCMiner::BlueprintLibrary lib;
            lib.load();
            offHolds = !lib.owned(rifle) && lib.owned(pistol) && lib.ownedCount() == (int)starters.size() - 1;
            lib.setByHand(rifle, true);
            onAgain = lib.sourceOf(rifle) == "hand";
        }
        const bool fileKeepsTick = file.find("not-owned\t") != std::string::npos &&
                                   file.find("\tstart") == std::string::npos &&
                                   file.find("S-38 Pistol") == std::string::npos;
        allPassed &= check(starters == game && fresh && offHolds && onAgain && fileKeepsTick,
                           "the " + std::to_string(starters.size()) +
                               " blueprints every player has from the start are owned without a log; ticked off by "
                               "hand, one stays off; the file keeps the tick, not them");
    }();
    checkPackWords(allPassed);
    checkAssumedInOneMinute(allPassed);
    checkOtherLanguageLog(allPassed);
}

void checkCraftingCards(bool& allPassed) {
    // --- The blueprint list can be narrowed to what a contract hands out ---
    {
        int dropped = 0;
        for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
            if (SCMiner::CRAFT_BLUEPRINTS[b].srcCount) dropped++;
        }
        allPassed &= check(dropped > 0 && dropped < SCMiner::CRAFT_BLUEPRINT_COUNT,
                           "both halves of the contract filter hold something (" +
                               std::to_string(dropped) + " dropped, " +
                               std::to_string(SCMiner::CRAFT_BLUEPRINT_COUNT - dropped) + " not)");
        // Every named source has to be a row that exists, or the filter
        // would offer a recipe whose card then shows nothing
        bool inRange = true;
        for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
            const auto& bp = SCMiner::CRAFT_BLUEPRINTS[b];
            if (bp.srcCount && bp.srcFirst + bp.srcCount > SCMiner::CRAFT_SOURCE_COUNT) inRange = false;
        }
        allPassed &= check(inRange, "every blueprint's contracts point into the source table");
    }

    // --- The Blueprints search: each word typed narrows the list on its own,
    // wherever in the recipe it stands ---
    {
        auto found = [](const std::wstring& typed) {
            std::vector<std::string> names;
            for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
                if (SCMiner::MinerGUI::craftFinds(b, typed)) names.push_back(SCMiner::CRAFT_BLUEPRINTS[b].name);
            }
            std::sort(names.begin(), names.end());
            return names;
        };
        const std::vector<std::string> pieces = {"Defiance Arms Tactical", "Defiance Core Tactical",
                                                 "Defiance Helmet Tactical", "Defiance Legs Tactical"};
        const std::vector<std::string> tactical = found(L"defiance tactical");
        allPassed &= check(tactical == pieces, "the Blueprints search takes each word on its own: 'defiance tactical' "
                                               "finds the four Defiance Tactical pieces (" +
                                                   std::to_string(tactical.size()) + ")");
        const size_t defiance = found(L"defiance").size();
        allPassed &= check(found(L"Tactical  DEFIANCE") == pieces && defiance > pieces.size(),
                           "...in any order and case, out of " + std::to_string(defiance) + " for 'defiance' alone");
        allPassed &= check(found(L"northrock defiance") == pieces,
                           "...and a word of who hands it out goes with one of its name: 'northrock defiance'");
        const size_t spaced = found(L"Bit Zeros").size();
        allPassed &= check(spaced > 0 && spaced == found(L"BitZeros").size() &&
                               found(L" - ").size() == (size_t)SCMiner::CRAFT_BLUEPRINT_COUNT,
                           "...an outfit found with or without its space (" + std::to_string(spaced) +
                               "), and a search of no letters leaves every blueprint");
    }

    // --- The Grind Planner's search the same way: each word in a mission of
    // the set - its title or its outfit - or in a blueprint it pays out ---
    {
        using G = SCMiner::MinerGUI;
        const std::vector<int> tactical = G::grindFinds(L"defiance tactical");
        bool pays = !tactical.empty();
        for (int row : tactical) {
            const SCMiner::CraftSource& src = SCMiner::CRAFT_SOURCES[row];
            bool piece = false;
            for (int k = 0; k < src.poolCount; k++) {
                const std::string item = SCMiner::CRAFT_POOL_ITEMS[src.poolFirst + k];
                piece = piece || (item.find("Defiance") != std::string::npos && item.find("Tactical") != std::string::npos);
            }
            pays = pays && piece;
        }
        allPassed &= check(pays && G::grindFinds(L"Tactical  DEFIANCE") == tactical,
                           "the Grind Planner's search takes each word on its own: 'defiance tactical' finds the sets "
                           "that pay out a Defiance Tactical piece (" + std::to_string(tactical.size()) + "), in any order");
        const std::vector<int> pair = G::grindFinds(L"northrock defiance");
        const std::vector<int> outfit = G::grindFinds(L"northrock"), defiance = G::grindFinds(L"defiance");
        std::vector<int> both;
        for (int row : outfit) {
            if (std::find(defiance.begin(), defiance.end(), row) != defiance.end()) both.push_back(row);
        }
        allPassed &= check(!pair.empty() && pair == both,
                           "...a word of a mission's outfit with one of a blueprint the set pays out: 'northrock "
                           "defiance' is what both find alone (" + std::to_string(pair.size()) + ")");
    }

    // --- A new pick on the left keeps only the filters the bar still draws
    // for it. Competition carried over to Trousers, which have no class,
    // emptied the list with no CLASS row left to take it back ---
    {
        using G = SCMiner::MinerGUI;
        const auto typeOf = [](const char* name) {
            for (int t = 0; t < SCMiner::CRAFT_TYPE_COUNT; t++) {
                if (std::string(SCMiner::CRAFT_TYPES[t]) == name) return t;
            }
            return -1;
        };
        int competition = -1;
        for (int k = 0; k < SCMiner::CRAFT_CLASS_COUNT; k++) {
            if (std::string(SCMiner::CRAFT_CLASSES[k]) == "Competition") competition = k;
        }
        G::CraftFilters picked;
        picked.itemClass = competition;
        const G::CraftFilters onTrousers = G::craftFiltersKept(G::craftOffer(-1, typeOf("Trousers"), -1), picked);
        const G::CraftFilters onCoolers = G::craftFiltersKept(G::craftOffer(-1, typeOf("Cooler"), -1), picked);
        allPassed &= check(competition >= 0 && onTrousers.itemClass == -1 && onCoolers.itemClass == competition,
                           "Competition picked on the shields goes back to Any on Trousers, which have no class, "
                           "and stays on Cooler");

        const G::CraftOffer lasers = G::craftOffer(-1, typeOf("Mining Laser"), -1);
        G::CraftFilters shieldOnly;   // a grade and a size no mining laser comes in
        shieldOnly.grade = 'B';
        shieldOnly.size = 4;
        G::CraftFilters laserToo;
        laserToo.grade = 'A';
        laserToo.size = 2;
        G::CraftFilters contract;
        contract.contract = 1;
        const G::CraftFilters gone = G::craftFiltersKept(lasers, shieldOnly);
        const G::CraftFilters stay = G::craftFiltersKept(lasers, laserToo);
        const G::CraftFilters beams = G::craftFiltersKept(G::craftOffer(-1, typeOf("Tractor Beam"), -1), contract);
        allPassed &= check(gone.grade == 0 && gone.size == -1 && stay.grade == 'A' && stay.size == 2 &&
                               beams.contract == 0,
                           "...grade B and size 4 go on Mining Laser while A and 2 stay, and Has contract goes on "
                           "Tractor Beam, which no contract hands out");

        int clothing = -1;
        for (int k = 0; k < 3; k++) {
            if (std::wstring(G::typeGroups()[k].title) == L"ARMOR & CLOTHING") clothing = k;
        }
        const G::CraftOffer worn = G::craftOffer(-1, -1, clothing);
        allPassed &= check(clothing >= 0 && worn.classes.empty() && !worn.sizes.empty() && worn.sizes.back() < 4 &&
                               G::craftFiltersKept(worn, picked).itemClass == -1,
                           "...a whole group offers what its own items come in: ARMOR & CLOTHING no class and no "
                           "size 4, so the class goes there too");

        // Every pick there is, every value of every filter: one still in
        // force leaves something to show. Counted here from the recipes
        // themselves, not from the bar's offer.
        int picks = 0, emptied = 0;
        const auto sweep = [&](int material, int type, int group) {
            picks++;
            const G::CraftOffer offer = G::craftOffer(material, type, group);
            const auto any = [&](const std::function<bool(const SCMiner::CraftBlueprint&)>& with) {
                for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
                    const SCMiner::CraftBlueprint& c = SCMiner::CRAFT_BLUEPRINTS[b];
                    if (type >= 0 && c.type != type) continue;
                    if (group >= 0 && !G::typeInGroup(c.type, group)) continue;
                    bool uses = material < 0;
                    for (int s = 0; s < c.count && !uses; s++) {
                        uses = SCMiner::CRAFT_SLOTS[c.first + s].material == material;
                    }
                    if (uses && with(c)) return true;
                }
                return false;
            };
            for (char grade : std::string("ABCD")) {
                G::CraftFilters f;
                f.grade = grade;
                if (G::craftFiltersKept(offer, f).grade &&
                    !any([&](const SCMiner::CraftBlueprint& c) { return c.grade == grade; })) {
                    emptied++;
                }
            }
            for (int size = 0; size <= 12; size++) {
                G::CraftFilters f;
                f.size = size;
                if (G::craftFiltersKept(offer, f).size >= 0 &&
                    !any([&](const SCMiner::CraftBlueprint& c) { return c.size == size; })) {
                    emptied++;
                }
            }
            for (int k = 0; k < SCMiner::CRAFT_CLASS_COUNT; k++) {
                G::CraftFilters f;
                f.itemClass = k;
                if (G::craftFiltersKept(offer, f).itemClass >= 0 &&
                    !any([&](const SCMiner::CraftBlueprint& c) { return c.itemClass == k; })) {
                    emptied++;
                }
            }
            G::CraftFilters f;
            f.contract = 1;
            if (G::craftFiltersKept(offer, f).contract &&
                !any([](const SCMiner::CraftBlueprint& c) { return c.srcCount > 0; })) {
                emptied++;
            }
        };
        sweep(-1, -1, -1);
        for (int t = 0; t < SCMiner::CRAFT_TYPE_COUNT; t++) sweep(-1, t, -1);
        for (int k = 0; k < 3; k++) sweep(-1, -1, k);
        for (int m = 0; m < SCMiner::CRAFT_MATERIAL_COUNT; m++) sweep(m, -1, -1);
        allPassed &= check(emptied == 0, "...and after any of the " + std::to_string(picks) +
                                             " picks on the left, a filter still in force leaves blueprints to show");
    }

    // --- One number for the crafted item: each value by what the item is for ---
    {
        // A blueprint's Avg. Q from a quality per material - each a band
        // value of its material - or -2 when the blueprint is not shaped so
        const auto avgOf = [](const std::string& blueprint,
                              const std::vector<std::pair<std::string, int>>& byMaterial) {
            for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
                const auto& bp = SCMiner::CRAFT_BLUEPRINTS[b];
                if (blueprint != bp.name) continue;
                if (bp.count != (int)byMaterial.size() || bp.count > 8) return -2;
                int q[8] = {0, 0, 0, 0, 0, 0, 0, 0};
                for (int s = 0; s < bp.count; s++) {
                    const auto& mat = SCMiner::CRAFT_MATERIALS[SCMiner::CRAFT_SLOTS[bp.first + s].material];
                    int want = -1;
                    for (const auto& [name, quality] : byMaterial) {
                        if (name == mat.name) want = quality;
                    }
                    if (want < 0 || SCMiner::snapToBand(mat, want) != want) return -2;
                    q[s] = want;
                }
                return SCMiner::craftAverageQuality(bp, q, 8);
            }
            return -2;
        };
        // The case a player sent (his tool says 958, by amount): damage 3,
        // shared by Gold and Carinite by how far each moves it, the three
        // recoil values 1 each
        allPassed &= check(avgOf("Parallax Energy Assault Rifle",
                                 {{"Carinite", 959}, {"Gold", 916}, {"Tungsten", 964}}) == 951,
                           "Parallax from Carinite 959, Gold 916 and Tungsten 964 comes out at Avg. Q 951");
        // Pieces and SCU in one recipe, and damage that quality moves 7.5 %
        // against recoil's 40 %: the lenses still count as much as the frame
        allPassed &= check(avgOf("Lumin V SMG", {{"Riccite", 965}, {"Copper", 958}, {"Aphorite", 523}}) == 815,
                           "Lumin V SMG from Riccite 965, Copper 958 and Aphorite 523 comes out at Avg. Q 815");
        // A quantum drive is taken for its speed and fuel, not its Integrity
        // (Beryl at 963: its band from 950 as the game gives Beryl, Aslarite's)
        allPassed &= check(avgOf("Agni", {{"Agricium", 588}, {"Tungsten", 964}, {"Beryl", 963}}) == 910,
                           "Agni with speed 964 and fuel 963 at Integrity 588 comes out at Avg. Q 910");
        // ...and what each slot counts, as the i beside the quality lists
        // it: Gold and Carinite share the Parallax's damage by how far each
        // moves it, half of its 3 each. (The game files name Carinite's Impact
        // Force twice and leave the second empty.)
        {
            bool shared = false;
            for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
                const auto& bp = SCMiner::CRAFT_BLUEPRINTS[b];
                if (std::string(bp.name) != "Parallax Energy Assault Rifle" || bp.count != 3) continue;
                SCMiner::CraftSlotCount c[3];
                if (!SCMiner::craftSlotCounts(bp, c)) break;
                double tungsten = -1, gold = -1, carinite = -1;
                for (int s = 0; s < 3; s++) {
                    const std::string mat = SCMiner::CRAFT_MATERIALS[SCMiner::CRAFT_SLOTS[bp.first + s].material].name;
                    if (mat == "Tungsten") tungsten = c[s].total;
                    if (mat == "Gold") gold = c[s].total;
                    if (mat == "Carinite") carinite = c[s].total;
                }
                shared = std::abs(tungsten - 3) < 0.01 && std::abs(gold - 1.5) < 0.01 && std::abs(carinite - 1.5) < 0.01;
            }
            allPassed &= check(shared, "Parallax: the Frame counts 3, Gold and Carinite 1.5 each - the two share the damage");
        }
        // A power plant's Power Pips go by whole points, each step's from its
        // first quality on; the slot that adds up to 2 weighs twice the one
        // that adds 1
        {
            bool points = false, weights = false;
            for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
                const auto& bp = SCMiner::CRAFT_BLUEPRINTS[b];
                if (std::string(bp.name) != "Bolide" || bp.count != 3) continue;
                const auto pips = [&](int slot, const std::vector<std::pair<int, int>>& want) {
                    const auto& e = SCMiner::CRAFT_EFFECTS[SCMiner::CRAFT_SLOTS[bp.first + slot].effFirst];
                    return std::string(SCMiner::CRAFT_STAT_NAMES[e.stat]) == "Power Pips" &&
                           std::all_of(want.begin(), want.end(), [&](const std::pair<int, int>& w) {
                               return SCMiner::effectPoints(e, w.first) == w.second && SCMiner::effectFactor(e, w.first) == 1.0;
                           });
                };
                points = pips(1, {{1, -2}, {249, -2}, {250, -1}, {499, -1}, {500, 0}, {699, 0}, {700, 1}, {900, 2}, {1000, 2}}) &&
                         pips(2, {{1, -1}, {399, -1}, {400, 0}, {899, 0}, {900, 1}, {1000, 1}});
                SCMiner::CraftSlotCount c[3];
                weights = SCMiner::craftSlotCounts(bp, c) && std::abs(c[0].total - 1) < 0.01 &&
                          std::abs(c[1].total - 2) < 0.01 && std::abs(c[2].total - 1) < 0.01;
            }
            allPassed &= check(points, "a power plant's Power Pips by whole points: Bolide's Voltage Regulator -2 below 250 "
                                       "to +2 from 900, its Stator Cores -1 below 400 and +1 from 900");
            allPassed &= check(weights, "...its Voltage Regulator counts 2, its Stator Cores and its Shell 1 each");
        }
        // A value the game files name on a slot and do nothing to has no say
        // there (an armor's Support Structure, beside a Carapace that moves the
        // same one); one they cannot be trusted on hides the number
        {
            int idle = 0, broken = 0;
            bool noSay = true, hidden = true;
            for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
                const auto& bp = SCMiner::CRAFT_BLUEPRINTS[b];
                if (bp.count > 8) continue;
                int all[8] = {700, 700, 700, 700, 700, 700, 700, 700};
                bool idleSlot = false, brokenSlot = false;
                for (int s = 0; s < bp.count; s++) {
                    const auto& slot = SCMiner::CRAFT_SLOTS[bp.first + s];
                    const auto* first = SCMiner::CRAFT_EFFECTS + slot.effFirst;
                    brokenSlot |= std::any_of(first, first + slot.effCount, SCMiner::effectDataBroken);
                    if (slot.effCount && std::all_of(first, first + slot.effCount, SCMiner::effectLeftEmpty)) {
                        idleSlot = true;
                        all[s] = 1;
                    }
                }
                const int avg = SCMiner::craftAverageQuality(bp, all, 8);
                if (brokenSlot) {
                    broken++;
                    hidden &= avg == -1;
                } else if (idleSlot) {
                    idle += avg == 700;
                    noSay &= avg == 700 || avg == -1;     // -1: no slot of it moves anything
                }
            }
            allPassed &= check(noSay && idle > 400, "a slot whose value the game files leave empty has no say in the Avg. Q (" +
                                                        std::to_string(idle) + " blueprints)");
            allPassed &= check(hidden && broken > 0, "a blueprint with a value not to be trusted shows no Avg. Q (" +
                                                         std::to_string(broken) + ")");
        }
        // ...and as a letter along the game's quality bands, the top two as S
        bool letters = true;
        const std::pair<int, char> edges[] = {{1000, 'S'}, {950, 'S'}, {949, 'A'}, {900, 'A'}, {899, 'B'},
                                              {800, 'B'},  {799, 'C'}, {700, 'C'}, {699, 'D'}, {600, 'D'},
                                              {599, 'E'},  {400, 'E'}, {399, 'F'}, {0, 'F'}};
        for (const auto& [quality, want] : edges) {
            if (SCMiner::craftQualityGrade(quality) != want) letters = false;
        }
        allPassed &= check(letters, "Avg. Q as a letter: S from 950, A from 900, then one band each down to F below 400");
        // ...and a blueprint at one quality throughout is at that quality
        bool flat = true;
        for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
            const int all[8] = {700, 700, 700, 700, 700, 700, 700, 700};
            if (SCMiner::CRAFT_BLUEPRINTS[b].count > 8) continue;
            const int avg = SCMiner::craftAverageQuality(SCMiner::CRAFT_BLUEPRINTS[b], all, 8);
            if (avg != 700 && avg != -1) flat = false;
        }
        allPassed &= check(flat, "a blueprint made of quality 700 throughout averages 700");
    }

    // --- The contract card: the wait after a run comes from respawnTime ---
    {
        int found = -1;
        for (int i = 0; i < SCMiner::CRAFT_SOURCE_COUNT; i++) {
            const auto& c = SCMiner::CRAFT_SOURCES[i];
            if (std::string(c.title) == "Orange Level Contract: Destroy Outlaw Threat" &&
                std::string(c.faction) == "Foxwell Enforcement" && std::string(c.standing) == "Contractor") {
                found = i;
                break;
            }
        }
        allPassed &= check(found >= 0 && SCMiner::CRAFT_SOURCES[found].respawn == 5 &&
                               SCMiner::CRAFT_SOURCES[found].respawnVar == 2 &&
                               SCMiner::CRAFT_SOURCES[found].cooldown == 0,
                           "Destroy Outlaw Threat is offered again 5 min (+/-2) after it ends, with no personal block");
        int withRespawn = 0;
        for (int i = 0; i < SCMiner::CRAFT_SOURCE_COUNT; i++) {
            if (SCMiner::CRAFT_SOURCES[i].respawn) withRespawn++;
        }
        allPassed &= check(withRespawn > SCMiner::CRAFT_SOURCE_COUNT / 2,
                           "most contracts carry a respawn time (" + std::to_string(withRespawn) + " of " +
                               std::to_string(SCMiner::CRAFT_SOURCE_COUNT) + ")");
    }

    // --- Every contract is named. A title can be nothing but a slot into
    //     the outfit's own strings - "[CONTRACTOR|BLACKBOXRECOVERTITLEEASY]"
    //     - which the generator fills from the organization record ---
    {
        int bare = 0, bitZeros = 0;
        for (int i = 0; i < SCMiner::CRAFT_SOURCE_COUNT; i++) {
            const std::string t = SCMiner::CRAFT_SOURCES[i].title;
            if (t.size() > 2 && t.front() == '[' && t.back() == ']' && t.find('|') != std::string::npos &&
                t.find(']') == t.size() - 1) {
                bare++;
            }
            if (t == "Getting To the Bottom of It" && std::string(SCMiner::CRAFT_SOURCES[i].faction) == "Bit Zeros") {
                bitZeros++;
            }
        }
        allPassed &= check(bare == 0, "no contract is named only by an outfit slot (" + std::to_string(bare) + " are)");
        allPassed &= check(bitZeros > 0, "Bit Zeros' Easy black box run is named Getting To the Bottom of It");
        // The first rung of a ladder is marked: the game offers it to a
        // newcomer and its standing's other rung to everyone else, so the
        // planner puts the other rung in front
        bool introFlag = false, otherFlag = true;
        for (int i = 0; i < SCMiner::CRAFT_SOURCE_COUNT; i++) {
            const std::string t = SCMiner::CRAFT_SOURCES[i].title;
            if (t == "Data Transfer") introFlag = introFlag || SCMiner::CRAFT_SOURCES[i].intro;
            if (t == "Pick Up, Put Down") otherFlag = otherFlag && !SCMiner::CRAFT_SOURCES[i].intro;
        }
        allPassed &= check(introFlag && otherFlag,
                           "Data Transfer is Bit Zeros' intro rung and Pick Up, Put Down is not");
        // A contract with more than one pool says so: Foxwell's Orange
        // Protect-and-Escort run in Nyx pays out of coolers AND repeaters
        bool coolersWithRepeaters = false;
        for (int i = 0; i < SCMiner::CRAFT_SOURCE_COUNT && !coolersWithRepeaters; i++) {
            const SCMiner::CraftSource& c = SCMiner::CRAFT_SOURCES[i];
            if (std::string(c.faction) != "Foxwell Enforcement" ||
                std::string(c.title).rfind("Orange Lvl. Contract: Protect", 0) != 0 ||
                std::string(c.system).find("Nyx") == std::string::npos) {
                continue;
            }
            bool ownCooler = false;
            for (int k = 0; k < c.poolCount; k++) {
                ownCooler = ownCooler || std::string(SCMiner::CRAFT_POOL_ITEMS[c.poolFirst + k]) == "Frost-Star SL";
            }
            if (!ownCooler) continue;
            for (int k = 0; k < c.otherCount; k++) {
                const SCMiner::CraftPoolRun& run = SCMiner::CRAFT_OTHER_POOLS[c.otherFirst + k];
                for (int j = 0; j < run.count; j++) {
                    if (std::string(SCMiner::CRAFT_POOL_ITEMS[run.first + j]) == "CF-117 Bulldog Repeater") {
                        coolersWithRepeaters = true;
                    }
                }
            }
        }
        allPassed &= check(coolersWithRepeaters,
                           "Foxwell's Orange escort run in Nyx pays out of its coolers and its repeaters both");
    }

    // --- A contract's tab and legality are the game's own: the contract
    //     manager's tab, and the Illegal flag of template, handler and
    //     contract. The debug name misleads: Headhunters' "Deep space hit"
    //     (HH_..._Criminals_EliminateSpecific) hunts criminals and is
    //     lawful, their "Defend [LOCATION] From Mercs" is not ---
    {
        int tabbed = 0;
        bool hitSeen = false, hitLawful = true, defendSeen = false, defendUnlawful = true;
        for (int i = 0; i < SCMiner::CRAFT_SOURCE_COUNT; i++) {
            const SCMiner::CraftSource& c = SCMiner::CRAFT_SOURCES[i];
            if (c.type[0]) tabbed++;
            if (std::string(c.faction) != "Headhunters") continue;
            if (std::string(c.title) == "Deep space hit") {
                hitSeen = true;
                hitLawful = hitLawful && !c.illegal && std::string(c.type) == "Mercenary";
            }
            if (std::string(c.title) == "Defend [LOCATION] From Mercs") {
                defendSeen = true;
                defendUnlawful = defendUnlawful && c.illegal;
            }
        }
        allPassed &= check(tabbed > SCMiner::CRAFT_SOURCE_COUNT * 9 / 10,
                           "contracts are filed under a tab of the contract manager (" + std::to_string(tabbed) +
                               " of " + std::to_string(SCMiner::CRAFT_SOURCE_COUNT) + ")");
        allPassed &= check(hitSeen && hitLawful, "Headhunters' Deep space hit is a lawful Mercenary contract");
        allPassed &= check(defendSeen && defendUnlawful, "Headhunters' Defend [LOCATION] From Mercs is unlawful");
    }
}

void checkMissionBook(bool& allPassed) {
    // --- The Missions window's Database: every contract on offer once,
    //     with or without blueprints. Eradicate UEE Threat pays out none, so
    //     the Grind Planner never listed it - the Database has it, with the
    //     game's own facts ---
    namespace B = SCMiner::MissionBook;
    using SCMiner::REP_CONTRACTS;
    using SCMiner::MISSION_FACTS;
    const auto& book = B::all();
    int titled = 0, listed = 0;
    for (int i = 0; i < SCMiner::REP_CONTRACT_COUNT; i++) {
        titled += *REP_CONTRACTS[i].title && MISSION_FACTS[i].offered ? 1 : 0;
    }
    for (const auto& e : book) listed += (int)e.contracts.size();
    allPassed &= check(sizeof(MISSION_FACTS) / sizeof(MISSION_FACTS[0]) == (size_t)SCMiner::REP_CONTRACT_COUNT &&
                           titled == listed && book.size() > 700,
                       "the Database holds every named contract the game offers once (" + std::to_string(listed) + " in " +
                           std::to_string(book.size()) + " missions)");
    B::Filter f;
    f.query = "Eradicate UEE";
    const std::vector<int> found = B::pick(f);
    bool eradicate = false, career = false;
    if (found.size() == 1) {
        const auto& e = book[(size_t)found[0]];
        const auto& c = REP_CONTRACTS[e.lowest];
        eradicate = e.contractor == "InterSec Defense Solutions" && e.type == "Mercenary" && e.legal == 1 &&
                    e.where == "Nyx" && e.recipes == 0 && e.craftSource < 0 && B::rankName(e.lowest) == "Head Contractor" &&
                    e.gainLow == 300 && e.gainHigh == 300 && e.gainLadder == c.ladder &&
                    MISSION_FACTS[e.lowest].ships == 6 && MISSION_FACTS[e.lowest].briefing > 0;
        // its handler's rungs: Terminate UEE Threat below it, Draw Out Maulers above
        const std::vector<int> rungs = B::career(e.lowest);
        int terminate = -1, self = -1, maulers = -1;
        for (int k = 0; k < (int)rungs.size(); k++) {
            const std::string t = REP_CONTRACTS[rungs[(size_t)k]].title;
            if (t.rfind("Terminate UEE Threat", 0) == 0) terminate = k;
            if (t.rfind("Eradicate UEE Threat", 0) == 0) self = k;
            if (t == "Draw Out Maulers") maulers = k;
        }
        career = terminate >= 0 && self > terminate && maulers > self;
    }
    allPassed &= check(eradicate, "Eradicate UEE Threat: InterSec's, Mercenary, lawful, Nyx, Head Contractor, "
                                  "+300 Standing, 6 ships at a time, no blueprints");
    allPassed &= check(career, "Eradicate UEE Threat's career: Terminate UEE Threat below it, Draw Out Maulers above");
    // a word of the title finds both outfits' Eradicate missions; the one
    // that pays out blueprints counts them
    f.query = "eradicate";
    bool both = false;
    const std::vector<int> two = B::pick(f);
    if (two.size() == 2) {
        const auto& a = book[(size_t)two[0]];
        const auto& b = book[(size_t)two[1]];
        both = a.title == "Eradicate All Traces of Headhunter Data" && a.contractor == "Citizens For Prosperity" &&
               a.recipes > 0 && a.craftSource >= 0 && b.title.rfind("Eradicate UEE Threat", 0) == 0;
    }
    allPassed &= check(both, "\"eradicate\" finds CFP's Eradicate All Traces of Headhunter Data (with blueprints) "
                             "and InterSec's Eradicate UEE Threat");
    // the filters: Stanton has no Eradicate UEE Threat, nor do the unlawful
    // ones; Unverified keeps Headhunters' Defend [LOCATION] From Mercs
    f.query = "Eradicate UEE";
    f.systems = 1;
    const bool stanton = B::pick(f).empty();
    f.systems = 7;
    f.legal = 2;
    const bool unlawful = B::pick(f).empty();
    f.query = "Defend";
    f.contractors = {"Headhunters"};
    bool defend = false;
    for (int i : B::pick(f)) defend = defend || B::shownTitle(book[(size_t)i].title) == "Defend [location] From Mercs";
    allPassed &= check(stanton && unlawful && defend,
                       "the Database's SYSTEM, LEGAL and FROM filters (Unverified: Headhunters' Defend [location] From Mercs)");
    // Vaughn's bounties by the names his own strings give them, three to a
    // tier, and in Nyx a fourth, the one against the People's Alliance. And no
    // name without a word outside its slots: 16 of the notice boards' read
    // "[TITLE]" until their sub-contracts' names were read
    B::Filter any;
    any.query = "Uncomplicated";
    const std::vector<int> task = B::pick(any);
    const auto vaughnHas = [&](const std::string& title) {
        return std::any_of(task.begin(), task.end(), [&](int i) {
            return book[(size_t)i].contractor == "Vaughn" && book[(size_t)i].title == title;
        });
    };
    const std::string basic = "A Basic Task / An Uncomplicated Task / A Straightforward Task";
    const bool named = task.size() == 2 && vaughnHas(basic) && vaughnHas(basic + " / Splintering the Alliance");
    const bool slotsOnly = std::any_of(book.begin(), book.end(), [](const SCMiner::MissionEntry& e) {
        int depth = 0;
        return std::none_of(e.title.begin(), e.title.end(), [&](char c) {
            depth += (c == '[') - (c == ']');
            return depth == 0 && std::isalnum((unsigned char)c);
        });
    });
    allPassed &= check(named && !slotsOnly, "Vaughn's bounties named as in game (A Basic Task / An Uncomplicated Task / "
                                            "A Straightforward Task, in Nyx Splintering the Alliance too); every mission's "
                                            "name has words of its own, none is [TITLE]");
    // The search takes each word on its own, in whichever field: two words
    // find what both find alone
    {
        const auto picked = [](const std::string& typed) {
            B::Filter w;
            w.query = typed;
            return B::pick(w);
        };
        bool defends = false;
        for (int i : picked("mercs defend")) {
            defends = defends || (book[(size_t)i].contractor == "Headhunters" &&
                                  B::shownTitle(book[(size_t)i].title) == "Defend [location] From Mercs");
        }
        allPassed &= check(defends, "the Database's search takes each word on its own: 'mercs defend' finds "
                                    "Headhunters' Defend [location] From Mercs");
        const std::vector<int> pair = picked("headhunters mercs");
        const std::vector<int> outfit = picked("headhunters"), title = picked("mercs");
        std::vector<int> both;
        for (int i : outfit) {
            if (std::find(title.begin(), title.end(), i) != title.end()) both.push_back(i);
        }
        allPassed &= check(!pair.empty() && pair == both && picked(" - ").size() == book.size(),
                           "...an outfit's word and a title's: 'headhunters mercs' is what both find alone (" +
                               std::to_string(pair.size()) + "), and a search of no letters keeps every mission");
    }
    // The game's titles where the files keep them out of the usual way: under
    // a key with a hyphen (cfp_defend-xenothreat_title_001), or on the handler
    // for every contract under it that names none. Missed, a contract went by
    // its debug name - CFP_Pyro_RegionB_E_ChainElimAll_1Cluster
    {
        const auto entryOf = [&](const std::string& key) -> const SCMiner::MissionEntry* {
            for (const auto& e : book) {
                for (int i : e.contracts) {
                    if (key == REP_CONTRACTS[i].key) return &e;
                }
            }
            return nullptr;
        };
        static const struct {
            const char* debug;
            const char* shown;
        } CFP_BLOOM[] = {
            {"CFP_Pyro_RegionB_E_ChainElimAll_1Cluster", "Defend [location] from Outlaws"},
            {"CFP_Pyro_RegionB_H_CFPXSOutposts_XT_EliminateAll", "Protect [location] from XenoThreat Raid"},
            {"CFP_Pyro_RegionB_M_ChainElimAll_1Cluster_XTAttack", "Protect [location] from XenoThreat Attack"},
            {"CFP_Pyro_RegionB_VH_CFPOutposts_XT_EliminateAll", "Protect [location] from XenoThreat Incursion"},
        };
        int gameTitled = 0;
        for (const auto& c : CFP_BLOOM) {
            const SCMiner::MissionEntry* e = entryOf(std::string("CitizensForProsperity_Mercenary_FPS/") + c.debug);
            if (e && e->contractor == "Citizens For Prosperity" && B::shownTitle(e->title) == c.shown) gameTitled++;
        }
        allPassed &= check(gameTitled == 4, "Citizens For Prosperity's Defend and Protect contracts in Bloom go by the game's "
                                            "titles, not their debug names: Defend [location] from Outlaws, Protect [location] "
                                            "from XenoThreat Raid, Attack and Incursion");
        // ...and no contract goes by its debug name, in the Database or the
        // Grind Planner, save two the files give no title in words: one names
        // a key the game's texts lack (cfp_EliminateAllFF_Title_001), MW_CH3
        // of Foxwell's test handler none. (The Imperial Cartography Center's
        // 55 ICC_ names are of contracts the game does not offer.)
        static const char* const UNTITLED[] = {"CFP_Pyro_EliminateAll_FrontierFighters", "MW_CH3"};
        const auto untitled = [&](const std::string& debug) {
            return std::find(std::begin(UNTITLED), std::end(UNTITLED), debug) != std::end(UNTITLED);
        };
        std::vector<std::string> debugNames;
        int byDebugName = 0;
        for (const auto& e : book) {
            for (int i : e.contracts) {
                const std::string key = REP_CONTRACTS[i].key;
                const std::string debug = key.substr(key.find('/') + 1);
                debugNames.push_back(debug);
                if (e.title == debug && !untitled(debug)) {
                    byDebugName++;
                }
            }
        }
        std::sort(debugNames.begin(), debugNames.end());
        for (int s = 0; s < SCMiner::CRAFT_SOURCE_COUNT; s++) {
            const std::string title = SCMiner::CRAFT_SOURCES[s].title;
            if (std::binary_search(debugNames.begin(), debugNames.end(), title)) byDebugName++;
        }
        allPassed &= check(byDebugName == 0, "no mission in the Database or the Grind Planner goes by a debug name, save "
                                             "two the files give no title in words (CFP_Pyro_EliminateAll_FrontierFighters, "
                                             "MW_CH3)");
        // What the files say elsewhere than in the contract's own entry.
        // Covalex's hauls within Stanton stand in the mission broker: unread
        // they were missing here, and the game does not keep the waits written
        // there. The ship heists ask for the rank of Headhunters or Citizens
        // For Prosperity and went by it; who they are from is in their text
        const auto contractOf = [](const std::string& key) {
            for (int i = 0; i < SCMiner::REP_CONTRACT_COUNT; i++) {
                if (key == REP_CONTRACTS[i].key) return i;
            }
            return -1;
        };
        const int haul = contractOf("Covalex_Hauling/HaulCargo_AToB_Gas_Hydrogen_Stanton4_SmallGrade");
        const int heist = contractOf("Unaffiliated_Generator/UnafilliatedHH_Pyro_RegionA_E_1AsteroidBase_Criminals_ShipHeist");
        const bool haulRead = haul >= 0 && MISSION_FACTS[haul].offered && MISSION_FACTS[haul].cooldown == 0 &&
                              MISSION_FACTS[haul].abandonCd == 0 && std::string(MISSION_FACTS[haul].where) == "Stanton" &&
                              std::string(REP_CONTRACTS[haul].title) == "Rookie Rank - Direct Small Cargo Haul";
        allPassed &= check(haulRead && heist >= 0 && std::string(MISSION_FACTS[heist].contractor) == "Bit Zeros",
                           "Covalex's hauls within Stanton are in the Database, by their rank and with no wait after them; "
                           "the ship heists in Pyro are Bit Zeros'");
        // A handler's title and briefing go to every contract under it that
        // names none, and a contract's own still wins: Adagio's salvage claims
        // are one mission in all three systems, the Hard ones with a briefing
        // of their own
        B::Filter claims;
        claims.query = "salvage rights";
        claims.contractors = {"Adagio Holdings"};
        // (5.0 adds Adagio's own offers, "Salvage Rights Available: [SHIP]")
        std::vector<int> claim;
        for (int c : B::pick(claims)) {
            if (B::shownTitle(book[(size_t)c].title) == "Claim #[CLAIMNUMBER]: [ship] Salvage Rights") claim.push_back(c);
        }
        bool handed = false;
        if (claim.size() == 1) {
            const SCMiner::MissionEntry& e = book[(size_t)claim[0]];
            std::vector<uint16_t> plainBriefings, hardBriefings;
            for (int i : e.contracts) {
                const std::string key = REP_CONTRACTS[i].key;
                const bool hard = key.size() > 5 && key.compare(key.size() - 5, 5, "_Hard") == 0;
                (hard ? hardBriefings : plainBriefings).push_back(MISSION_FACTS[i].briefing);
            }
            const uint16_t handlers = plainBriefings.empty() ? 0 : plainBriefings.front();
            bool briefed = handlers > 0 && hardBriefings.size() == 3;
            for (uint16_t b : plainBriefings) briefed = briefed && b == handlers;
            for (uint16_t b : hardBriefings) briefed = briefed && b > 0 && b != handlers;
            handed = B::shownTitle(e.title) == "Claim #[CLAIMNUMBER]: [ship] Salvage Rights" && e.contracts.size() == 15 &&
                     e.where == "Stanton, Pyro, Nyx" && briefed;
        }
        allPassed &= check(handed, "Adagio's salvage claims go by the title and briefing their handler gives: Claim "
                                   "#[CLAIMNUMBER]: [ship] Salvage Rights, 15 contracts in Stanton, Pyro and Nyx, the Hard "
                                   "ones with a briefing of their own");
    }
    // What blocks a contract once it is done, each over the one before: its
    // handler's defaultAvailability (15 minutes for Ling's relocation at the
    // guild's board), the handler's contractParams (30 for the same in the
    // mobiGlas), the contract's own paramOverrides. Read off the first alone,
    // the relocation had 15 in both, the intel no block, the evaluation could
    // be done again
    {
        const auto factsOf = [](const std::string& key) {
            for (int i = 0; i < SCMiner::REP_CONTRACT_COUNT; i++) {
                if (key == REP_CONTRACTS[i].key) return MISSION_FACTS[i];
            }
            return SCMiner::MissionFacts{};
        };
        const int mobiGlas = factsOf("LingFamilyHauling_Delivery/"
                                     "ITG_S_LingFamilyHauling_Delivery_Nyx_RelocatePersonalEffects_Small").cooldown;
        const int board = factsOf("LingFamilyHauling_CareerBoard/"
                                  "CB_ITG_L_LingFamilyHauling_Delivery_Nyx_RelocatePersonalEffects_Small").cooldown;
        allPassed &= check(mobiGlas == 30 && board == 15, "Ling Cargo Relocation is blocked for 30 min once done in the "
                                                          "mobiGlas, for 15 at the guild's board");
        allPassed &= check(factsOf("InterSec_RecoverData/IDS_RecoverEncryptedData").cooldown == 60,
                           "Retrieve Additional Smuggler Intel is blocked for 60 min once done");
        allPassed &= check(factsOf("EckhartSecurity_KillNPC/EckhartSecurity_Mercenary_Intro").onceOnly,
                           "Eckhart's Security Contractor Evaluation can be done only once");
    }
    // The card of a mission says it for all of its contracts. By the one
    // asking for the lowest rank Ling's relocation had 15 minutes, and three
    // missions with contracts that come again were once only
    {
        const auto mission = [&](const std::string& giver, const std::string& title) {
            const auto found = std::find_if(book.begin(), book.end(), [&](const SCMiner::MissionEntry& e) {
                return e.contractor == giver && e.title == title;
            });
            return found == book.end() ? nullptr : &*found;
        };
        const auto* relocation = mission("Ling Family Hauling", "Ling Cargo Relocation");
        const B::Terms blocked = relocation ? B::termsOf(*relocation) : B::Terms{};
        allPassed &= check(blocked.cooldown.low == 15 && blocked.cooldown.high == 30 && blocked.abandon.low == 15 &&
                               blocked.abandon.high == 15 && !blocked.onceOnly,
                           "Ling Cargo Relocation's card: blocked 15-30 min after completing it, 15 after abandoning it");
        bool again = true;
        for (const auto* m : {mission("Adagio Holdings", "Claim #[CLAIMNUMBER]: [SHIP] Salvage Rights"),
                              mission("Citizens For Prosperity", "Call for Help: [LOCATION]"),
                              mission("Hockrow Agency", "Jorrit Dossier: Project Hyperion")}) {
            again = again && m && MISSION_FACTS[m->lowest].onceOnly && !B::termsOf(*m).onceOnly;
        }
        const auto* evaluation = mission("Eckhart Security", "Security Contractor Evaluation");
        allPassed &= check(again && evaluation && B::termsOf(*evaluation).onceOnly,
                           "a mission is once only where all of its contracts are: Eckhart's evaluation, not Adagio's "
                           "Claim #, CFP's Call for Help or Hockrow's Project Hyperion");
        // A row of a recipe stands for those of them that pay the blueprint:
        // it blocks as they do, within what the mission's card says
        int ambush = 0, helpAgain = 0, astray = 0;
        for (int i = 0; i < SCMiner::CRAFT_SOURCE_COUNT; i++) {
            const SCMiner::CraftSource& s = SCMiner::CRAFT_SOURCES[i];
            const std::string title = s.title;
            if (title == "Dangerous Ambush" && s.cooldown == 15 && s.cooldownMax == 60) ambush++;
            if (title == "Call for Help: [LOCATION]" && !s.onceOnly) helpAgain++;
            const auto* m = mission(s.faction, title);
            const B::Terms terms = m ? B::termsOf(*m) : B::Terms{};
            if (!m || s.cooldown < terms.cooldown.low || s.cooldownMax > terms.cooldown.high ||
                s.cooldown > s.cooldownMax || (terms.onceOnly && !s.onceOnly)) {
                astray++;
            }
        }
        allPassed &= check(ambush > 0 && helpAgain > 0 && astray == 0,
                           "a recipe's contracts block as their mission's card says: Eckhart's Dangerous Ambush 15-60 min, "
                           "Call for Help not once only where a contract of it comes again (" +
                               std::to_string(astray) + " rows astray)");
    }
    // One the player finished is told of as long as it blocks them. Dropped
    // after three hours, a block of days was forgotten the same day
    {
        const auto blocking = [](int minutes) -> const SCMiner::RepContract& {
            int i = 0;
            while (i < SCMiner::REP_CONTRACT_COUNT - 1 && MISSION_FACTS[i].cooldown != minutes) i++;
            return REP_CONTRACTS[i];
        };
        constexpr long long NOW = 1798000000, HOUR = 3600;
        const auto left = [&](int minutes, long long ago) { return B::blockLeft(blocking(minutes), NOW - ago, NOW); };
        allPassed &= check(left(2880, 5 * HOUR) == 43 * HOUR && left(2880, 47 * HOUR) == HOUR && !left(2880, 49 * HOUR) &&
                               left(45, HOUR / 2) == HOUR / 4 && left(45, 45 * 60 + 59) == -59 &&
                               !left(45, 45 * 60 + 60) && !left(45, 2 * HOUR) && !left(0, 10),
                           "a finished contract is told of for as long as it blocks: one of two days still after five "
                           "hours, one of 45 minutes not after two, one that blocks nobody not at all");
    }
    // 5.0 switched contracts off by their handler alone. Logs from before
    // name them, so the tables keep them - the window and the recipes do not
    {
        const auto* escort = SCMiner::Reputation::contract("EckhartSecurity_EscortShips/EckhartSecurity_EscortShips_Nyx_Medium");
        const bool known = escort && escort->awardCount > 0 && !MISSION_FACTS[escort - REP_CONTRACTS].offered;
        // ...and one that a second handler offers is offered
        const auto* decoy = SCMiner::Reputation::contract("UnitedWayfarersClub/Refueling_Decoy_Stanton");
        const bool second = decoy && MISSION_FACTS[decoy - REP_CONTRACTS].offered;
        int hidden = 0;
        std::set<std::string> missions;
        for (const auto& e : book) {
            missions.insert(e.title + '\x1f' + e.contractor);
            for (int c : e.contracts) hidden += MISSION_FACTS[c].offered ? 0 : 1;
            for (int c : B::career(e.lowest)) hidden += MISSION_FACTS[c].offered ? 0 : 1;
        }
        for (const auto& s : SCMiner::CRAFT_SOURCES) hidden += missions.count(std::string(s.title) + '\x1f' + s.faction) ? 0 : 1;
        const bool gone = escort && !missions.count(std::string(escort->title) + '\x1f' + "Eckhart Security");
        allPassed &= check(known && second && gone && hidden == 0,
                           "a contract the game does not offer is known by its name, for older logs, and in no mission, "
                           "career or recipe: Eckhart's escorts (" + std::to_string(hidden) + " shown)");
        // ...and what it paid by its title, as the logs from before the marker
        // line name it: gen_game_texts.py makes the payout tables of every
        // contract the files know
        const auto paid = [](const char* title) { return SCMiner::ContractScan::payoutFor(title) != nullptr; };
        allPassed &= check(paid("Executive Protection Detail") && paid("Red Level Contract: Support VIP Clients") &&
                               paid("Ore Scan Needed"),
                           "a title the game does not offer any more still says what it paid, for older logs: escorts of "
                           "Eckhart and Foxwell, Recco Battaglia's ore scan");
    }
}

void checkQualitySlider(bool& allPassed) {
    // The quality slider's marks stay reachable: the magnet takes the
    // nearest of the three, and an arrow key stops on one rather than
    // stepping over it
    {
        using G = SCMiner::MinerGUI;
        allPassed &= check(G::magnetQuality(496, 1, 1000, 10) == 500 &&
                               G::magnetQuality(504, 1, 1000, 10) == 500,
                           "the pointer beside the 500 mark reads as 500");
        allPassed &= check(G::magnetQuality(480, 1, 1000, 10) == 480,
                           "...and twenty away from it is still 480");
        allPassed &= check(G::magnetQuality(6, 1, 1000, 10) == 1 &&
                               G::magnetQuality(995, 1, 1000, 10) == 1000,
                           "...and the two ends pull as well");
        allPassed &= check(G::magnetQuality(497, 490, 1000, 10) == 500,
                           "a slot that starts at 490 still has its 500");
        allPassed &= check(G::stepQuality(498, 1, 1000, true, false) == 500,
                           "an arrow key stops on 500 instead of stepping to 503");
        allPassed &= check(G::stepQuality(503, 1, 1000, false, false) == 500,
                           "...from the other side too");
        allPassed &= check(G::stepQuality(500, 1, 1000, true, false) == 505 &&
                               G::stepQuality(500, 1, 1000, false, false) == 495,
                           "...and the press after it carries on past");
        allPassed &= check(G::stepQuality(490, 1, 1000, true, true) == 500,
                           "a big step stops on the mark it would jump over");
        allPassed &= check(G::stepQuality(998, 1, 1000, true, false) == 1000 &&
                               G::stepQuality(3, 1, 1000, false, false) == 1,
                           "...and neither end can be stepped past");
    }
}

// The Blueprints list in the Cockpit look: its heads are the old lines
// without their separators, a total's unit stands apart, and a recipe row's
// figures end left of the stepper's room, kept in every row
void checkBlueprintList(bool& allPassed) {
    using G = SCMiner::MinerGUI;
    allPassed &= check(G::craftWords(L"BUILT WITH  \u00B7  ") == L"BUILT WITH" &&
                           G::craftWords(L"  \u00B7  Lowest first") == L"Lowest first" &&
                           G::craftWords(L"  \u00B7  ").empty(),
                       "a Blueprints head is said without the separator it was joined with");
    const auto hours = G::craftFigure(L"2 h 14 min"), bare = G::craftFigure(L"15");
    allPassed &= check(hours.first == L"2 h 14" && hours.second == L"min" && bare.first == L"15" &&
                           bare.second.empty(),
                       "a shopping list's total time keeps its last word as the unit");
    const G::CraftColumns at = G::craftColumns(866.0f, 1.0f);
    allPassed &= check(at.actions - at.stepper == 88.0f && at.contracts < at.stepper && at.time < at.contracts,
                       "a recipe row's time and contracts end left of the stepper's room");
}

// A recipe's page holds every slot of every recipe: one that does not fit the
// window is left out without a word
void checkBlueprintRecipe(bool& allPassed) {
    Gdiplus::Bitmap picture(1, 1, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&picture);
    std::string over;
    for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
        if (!SCMiner::MinerGUI::craftRecipeFits(g, b)) {
            over = SCMiner::CRAFT_BLUEPRINTS[b].name;
            break;
        }
    }
    allPassed &= check(over.empty(), "every recipe's result and slots fit the Blueprints window" +
                                         (over.empty() ? std::string() : " - " + over));
}

// The headings of the Blueprints list hold every component type of the data, each under one only. A type no list
// named stood under the last heading: fuel nozzles, mining lasers and trousers under HANDHELD in 3.1.1
void checkComponentGroups(bool& allPassed) {
    using G = SCMiner::MinerGUI;
    const auto typeOf = [](const char* name) {
        for (int t = 0; t < SCMiner::CRAFT_TYPE_COUNT; t++) {
            if (std::string(SCMiner::CRAFT_TYPES[t]) == name) return t;
        }
        return -1;
    };
    std::string homeless, stale;
    for (int t = 0; t < SCMiner::CRAFT_TYPE_COUNT; t++) {
        int under = 0;
        for (int g = 0; g < 3; g++) under += G::typeInGroup(t, g) ? 1 : 0;
        if (under != 1) homeless += std::string(" ") + SCMiner::CRAFT_TYPES[t];
    }
    int ship = -1, clothing = -1, handheld = -1;
    for (int g = 0; g < 3; g++) {
        const auto& group = G::typeGroups()[g];
        for (int i = 0; i < group.count; i++) {
            if (typeOf(group.names[i]) < 0) stale += std::string(" ") + group.names[i];
        }
        const std::wstring title = group.title;
        if (title == L"SHIP") ship = g;
        if (title == L"ARMOR & CLOTHING") clothing = g;
        if (title == L"HANDHELD") handheld = g;
    }
    allPassed &= check(homeless.empty(), "every component type of the blueprints is under exactly one heading" +
                                             (homeless.empty() ? std::string() : " - not:" + homeless));
    allPassed &= check(stale.empty(), "...and every name under a heading is a type the blueprints have" +
                                          (stale.empty() ? std::string() : " - not:" + stale));
    const auto under = [&](const char* type, int group) { return group >= 0 && G::typeInGroup(typeOf(type), group); };
    allPassed &= check(under("Fuel Nozzle", ship) && under("Mining Laser", ship) && under("Trousers", clothing) &&
                           under("Gadget", handheld),
                       "fuel nozzles and mining lasers are under SHIP, trousers under ARMOR & CLOTHING, the mining "
                       "gadgets under HANDHELD");
    const int pioneer = blueprintRow("BP_CRAFT_COOL_S04_CNOU_Pioneer");
    allPassed &= check(pioneer >= 0 && SCMiner::CRAFT_BLUEPRINTS[pioneer].type == typeOf("Cooler") &&
                           SCMiner::CRAFT_BLUEPRINTS[pioneer].size == 4,
                       "the Pioneer's cooler, whose item the game files lack, is an S4 cooler by its key");
}

void checkGrindRowWords(bool& allPassed) {
    // --- A set's row in the Grind Planner: how far up its ladder, and what is open of it ---
    using G = SCMiner::MinerGUI;
    auto says = [](const G::GrindWords& w, const wchar_t* ranks, const wchar_t* available, bool locked) {
        return w.ranks == ranks && w.available == available && w.locked == locked;
    };
    allPassed &= check(says(G::grindWords(5, L"Applicant", L"Veteran Contractor", 3, true),
                            L"Applicant \u2192 Veteran Contractor", L"3 of 5 available", false) &&
                           says(G::grindWords(2, L"Master", L"Master", 0, true), L"Master", L"None of 2 available yet",
                                true) &&
                           says(G::grindWords(3, L"Master", L"Master", 0, false), L"Master", L"None offered anymore",
                                true) &&
                           says(G::grindWords(4, L"Master", L"Master", 4, false), L"Master", L"All 4 available", false),
                       "a set's row names its ladder's ends, one rank once, and counts what is open of it");
    allPassed &= check(says(G::grindWords(1, L"Master", L"Master", 1, false), L"Master", L"Available", false) &&
                           says(G::grindWords(1, L"Master", L"Master", 0, true), L"Master", L"Not available yet", true) &&
                           says(G::grindWords(1, L"", L"", 0, false), L"", L"No longer offered", true) &&
                           says(G::grindWords(3, L"Master", L"Master", -1, false), L"Master", L"", false) &&
                           G::alsoPaysWords(1) == L"also pays 1 more set" &&
                           G::alsoPaysWords(4) == L"also pays 4 more sets",
                       "...one mission says whether it can be taken, unknown ranks say nothing, and what else a run "
                       "pays into is counted");
    allPassed &= check(G::scrollShowing(0, 5, 48, 300, 500) == 5 && G::scrollShowing(0, 4, 48, 300, 500) == 0 &&
                           G::scrollShowing(3, 3, 48, 900, 500) == 3 && G::scrollShowing(5, 2, 48, 900, 500) == 5,
                       "a row opened too far down to show whole comes up to the top of the list");
}

}  // namespace selftest_detail
