// The self-test's one block on what else the game log and the rock panel
// say: gathering orders, contracts running, the Gear page's words, rock figures and
// scans (rock_scans.csv), feedback, panel pictures, the debug zip, text fields and
// gadgets. Kept whole: its checks share their locals.
#include "SelfTestSupport.h"
#include "FieldKeys.h"

namespace selftest_detail {

void checkOrdersAndRockScans(bool& allPassed) {
    // --- More off the game's log: what a gathering order wants
    //     brought, the contracts running right now, and a gadget the log saw
    //     go on a rock - whose figures the panel then prints with it ---
    {
        using SCMiner::BlueprintLibrary;
        using SCMiner::ContractScan;
        namespace Rep = SCMiner::Reputation;
        const std::string generator = "Shubin_ResourceGathering_ShipMining";
        const std::string name = "Shubin_RG_Discovery_ShipMining_Stanton_Torite_Bexalite";
        const SCMiner::RepContract* order = Rep::contract(generator + "/" + name);
        bool torite = false, bexalite = false;
        for (int k = 0; order && k < order->oreCount; k++) {
            const SCMiner::OrderOre& ore = SCMiner::ORDER_ORES[order->oreFirst + k];
            if (std::string(ore.name) == "Torite" && ore.least == 16 && ore.scu) torite = true;
            if (std::string(ore.name) == "Bexalite" && ore.least == 11 && ore.scu) bexalite = true;
        }
        const SCMiner::RepContract* freight =
            Rep::contract("Covalex_Hauling/HaulCargo_AToB_Interstellar_Bulk_PreIce_Tung_Lara");
        allPassed &= check(order && order->oreCount == 2 && torite && bexalite &&
                               std::string(order->title) == "Lrg. Purchase Order: Ship Mined Ore" && freight &&
                               freight->oreCount == 0,
                           "Shubin's large purchase order wants 16 SCU of Torite and 11 of Bexalite; a hauling "
                           "contract's Tungsten is freight, not an order");
        allPassed &= check(Rep::epochOf("2026-10-02T16:39:32.688") == 1790959172LL &&
                               Rep::epochOf("2026-10-02T16:39:32") == 1790959172LL && Rep::epochOf("yesterday") == -1,
                           "a log stamp is a time, with its milliseconds or without");

        auto at = [](const char* time) { return gamelog::at("2026-10-01", time); };
        auto marker = [&](const char* mission, const std::string& contract) {
            return gamelog::objectiveMarker(mission, generator, contract);
        };
        auto note = [](const char* kind, const char* mission) {
            return gamelog::contractNote(kind, "Lrg. Purchase Order: Ship Mined Ore", mission);
        };
        const char* own = "11111111-1111-1111-1111-111111111111";
        const char* shared = "22222222-2222-2222-2222-222222222222";
        ContractScan scan;
        BlueprintLibrary lib;
        lib.feedLine(at("10:00:00") + "[Trace] @env_session:  'pub-sc-alpha-4100-12519617'", scan);
        lib.feedLine(at("10:01:00") + marker(own, name + "_3"), scan);
        lib.feedLine(at("10:01:00") + note("Accepted", own), scan);
        const bool taken = scan.running().size() == 1 && !scan.running()[0].shared &&
                           Rep::contract(scan.running()[0].contract) == order;
        lib.feedLine(at("10:02:00") + "[Notice] <MissionShared> Received share push message: ownerId[1] - missionId[" +
                         shared + "] [Team_GameServices][Missions]",
                     scan);
        lib.feedLine(at("10:02:01") + marker(shared, name), scan);
        lib.feedLine(at("10:02:02") + note("Accepted", shared), scan);
        const bool both = scan.running().size() == 2 && scan.running()[1].shared;
        lib.feedLine(at("10:30:00") + "[Notice] <EndMission> Ending mission for player. MissionId[" + std::string(own) +
                         "] Player[Somebody] PlayerId[1] CompletionType[Abandon] Reason[Player left] "
                         "[Team_MissionFeatures][Missions]",
                     scan);
        const bool givenUp = scan.running().size() == 1 && scan.running()[0].mission == shared;
        lib.feedLine(at("10:40:00") + note("Complete", shared), scan);
        allPassed &= check(taken && both && givenUp && scan.running().empty() && lib.contracts().size() == 1 &&
                               scan.runningChanges() == 4,
                           "a contract taken runs until the log says it is over - given up, or finished - and one "
                           "shared runs as well, without counting as the player's own");

        // What the Gear page's i lists for a gadget: what it helps with, the
        // strongest first, then what it costs - and each of the six does both
        {
            const auto listed = [](const char* id) {
                std::string out;
                bool costs = false;
                for (const SCMiner::GearEffect& e : SCMiner::gadgetEffects(*SCMiner::gadgetById(id))) {
                    if (!e.helps && !costs) {
                        out += " |";
                        costs = true;
                    }
                    char one[64];
                    std::snprintf(one, sizeof one, " %s %+.0f", e.what, e.by);
                    out += one;
                }
                return out;
            };
            bool eachBoth = true;
            for (int i = 0; i < SCMiner::MINING_GADGET_COUNT; i++) {
                const std::vector<SCMiner::GearEffect> effects = SCMiner::gadgetEffects(SCMiner::MINING_GADGETS[i]);
                eachBoth &= !effects.empty() && effects.front().helps && !effects.back().helps;
            }
            allPassed &= check(listed("thcn_boremax") == " Instability -70 Useful ore clustering +30 | Resistance +10" &&
                                   listed("shin_sabir") == " Resistance -50 Optimal charge window +50 | Instability +15" &&
                                   listed("grin_optimax") ==
                                       " Useful ore clustering +60 Resistance -25 | Optimal charge window -30" &&
                                   eachBoth,
                               "a gadget's i lists what it helps with, the strongest first, then what it costs");
        }

        // ...and for a laser head and a module, signed as the game's own
        // descriptions print them (Helix II: Resistance -30 %, Inert Material
        // Level -40 %, Optimal Charge Window Size -40 %; Brandt: Mining Laser
        // Power 135 %, Shatter Damage -30 %, Resistance +15 %, 60 seconds, 5
        // uses). Every head and module says what it is for in the game's
        // words, and an active module how often and how long it runs
        {
            const auto listed = [](const std::vector<SCMiner::GearEffect>& effects) {
                std::string out;
                bool costs = false;
                for (const SCMiner::GearEffect& e : effects) {
                    if (!e.helps && !costs) {
                        out += " |";
                        costs = true;
                    }
                    char one[64];
                    std::snprintf(one, sizeof one, " %s %+g", e.what, e.by);
                    out += one;
                }
                return out;
            };
            const SCMiner::MiningModule& brandt = *SCMiner::moduleById("active_brandt");
            const SCMiner::MiningModule& surge = *SCMiner::moduleById("active_surge");
            const std::string helix = listed(SCMiner::laserEffects(*SCMiner::laserById("thcn_helix_s2")));
            const std::string brandtSays = listed(SCMiner::moduleEffects(brandt));
            const std::string fltr = listed(SCMiner::moduleEffects(*SCMiner::moduleById("passive_fltr_mk1")));
            const std::string overrun = listed(SCMiner::moduleEffects(*SCMiner::moduleById("passive_overrun")));
            int said = 0, timed = 0, moving = 0;
            for (const SCMiner::MiningLaser& l : SCMiner::MINING_LASERS) said += std::strlen(l.blurb) > 40 ? 1 : 0;
            for (const SCMiner::MiningModule& m : SCMiner::MINING_MODULES) {
                said += std::strlen(m.blurb) > 40 ? 1 : 0;
                timed += (m.active ? m.uses > 0 && m.seconds > 0 : m.uses == 0 && m.seconds == 0) ? 1 : 0;
                moving += SCMiner::moduleEffects(m).empty() ? 0 : 1;
            }
            const int all = SCMiner::MINING_LASER_COUNT + SCMiner::MINING_MODULE_COUNT;
            allPassed &= check(helix == " Inert material -40 Resistance -30 | Optimal charge window -40" &&
                                   brandtSays == " Laser power +35 Shatter damage -30 | Resistance +15.5" &&
                                   fltr == " Inert material -20 | Extraction power -15" &&
                                   overrun == " Resistance -24.8 Laser power +2 | Extraction power -15" &&
                                   brandt.uses == 5 && brandt.seconds == 60 && surge.uses == 7 && surge.seconds == 15 &&
                                   said == all && timed == SCMiner::MINING_MODULE_COUNT &&
                                   moving == SCMiner::MINING_MODULE_COUNT,
                               "a head's and a module's i list what they help with, then what they cost, as the "
                               "game signs it; each says what it is for, an active module its uses and seconds (" +
                                   std::to_string(said) + " of " + std::to_string(all) + " with words, Helix II" + helix +
                                   ", Brandt" + brandtSays + ")");
        }

        // ...and Edit ship's module list says the same of a module, in the
        // same words and order, the parts joined by "  ·  ", an active one
        // led by Active
        {
            using SCMiner::MinerGUI;
            const std::wstring dot = L"  \u00B7  ";
            const std::wstring torrent = MinerGUI::moduleListWords(*SCMiner::moduleById("passive_torrent_mk3"));
            const std::wstring surge = MinerGUI::moduleListWords(*SCMiner::moduleById("active_surge"));
            const std::wstring overrun = MinerGUI::moduleListWords(*SCMiner::moduleById("passive_overrun"));
            allPassed &= check(torrent == L"+45 % Optimal charge rate" + dot + L"-1 % Optimal charge window" &&
                                   surge == L"Active" + dot + L"+50 % Laser power" + dot + L"-15.5 % Resistance" + dot +
                                                L"+10 % Instability" &&
                                   overrun == L"-24.8 % Resistance" + dot + L"+2 % Laser power" + dot +
                                                  L"-15 % Extraction power",
                               "Edit ship's module list words a module as the Gear page's i does: Torrent III, Surge "
                               "and Overrun");
        }

        // Figures no rock can have, and the panel's first picture of a rock
        // the game has not finished scanning - each one off his panels
        {
            auto rockOf = [](const char* ore, float mass, float scu, float resistance, float instability) {
                SCMiner::RockStats r;
                r.ore = ore;
                r.mass = mass;
                r.scu = scu;
                r.resistance = resistance;
                r.instability = instability;
                return r;
            };
            using namespace SCMiner::RockScans;
            const SCMiner::RockStats first = rockOf("Lindinium", 7822, 54.75f, 0, 0);       // 30 Oct, 12:38:17
            const SCMiner::RockStats scanned = rockOf("Lindinium", 44059, 54.75f, 53, 581.9f);  // ...12:38:25
            const SCMiner::RockStats ice = rockOf("Ice", 87, 0.61f, 0, 0);
            const SCMiner::RockStats taranite = rockOf("Taranite", 25005, 32.38f, 36, 302.71f);
            const SCMiner::RockStats noScu = rockOf("Lindinium", 7822, 0, 0, 0);
            const bool waits = notScannedYet(first) && !notScannedYet(scanned) && !notScannedYet(ice) &&
                               !notScannedYet(noScu) && !notScannedYet(rockOf("", 7822, 54.75f, 0, 0));
            const bool plausible = impossible(first).empty() && impossible(scanned).empty() &&
                                   impossible(ice).empty() && impossible(taranite).empty() &&
                                   impossible(noScu).empty();
            // an SCU with its comma lost, an Ice of 16.22 SCU read as 10.22,
            // an Iron's mass with its first digits lost
            const bool caught = impossible(rockOf("Stileron", 322, 474.54f, 63, 11.51f)) ==
                                    "more SCU than the largest rock" &&
                                impossible(rockOf("Ice", 2317, 10.22f, 0, 0)) == "heavier than its densest part" &&
                                impossible(rockOf("Iron", 128, 21.3f, 0, 4.1f)) == "lighter than its volume";
            // ...and the same impossible figures eight looks in a row are
            // taken: a patch may have made rocks bigger than Bedrock knows
            LookCheck look;
            const SCMiner::RockStats big = rockOf("Stileron", 9000, 62.0f, 40, 30);
            int waited = 0;
            while (waited < 20 && !look.notTaken(big).empty()) waited++;
            LookCheck flicker;
            bool heldOff = true;
            for (int i = 0; i < 12; i++) {
                heldOff &= !flicker.notTaken(big).empty();
                heldOff &= flicker.notTaken(scanned).empty();
            }
            LookCheck scan;
            bool keepsWaiting = true;
            for (int i = 0; i < 30; i++) keepsWaiting &= scan.notTaken(first) == "not scanned yet";
            allPassed &= check(waits && plausible && caught && waited == 7 && heldOff && keepsWaiting &&
                                   densestPart("Ice") == 1.0 && densestPart("Lindinium") == 19.35,
                               "a rock's first picture before the game has scanned it, and figures no rock can "
                               "have, wait - the same impossible figures on eight looks are taken");
            // A mass read short, 34 for 3,413 kg (17 November 2026, 90 looks
            // on view): the reader kept no SCU with it, as 34 kg fits none,
            // and the volume the panel shows holds it. The rock's own mass is
            // taken against the same volume, and a volume misread small says
            // nothing against a mass.
            LookCheck shortRead;
            const SCMiner::RockStats readShort = rockOf("Beryl", 34, 0, 53, 70.36f);
            const SCMiner::RockStats readWhole = rockOf("Beryl", 3413, 0, 53, 70.36f);
            const bool heldShort = shortRead.notTaken(readShort, 11.27f) == "lighter than the volume shown" &&
                                   shortRead.notTaken(readWhole, 11.27f).empty() &&
                                   shortRead.notTaken(readShort, 0).empty() &&
                                   shortRead.notTaken(readWhole, 1.00f).empty();
            LookCheck stubborn;
            int shortWaited = 0;
            while (shortWaited < 20 && !stubborn.notTaken(readShort, 11.27f).empty()) shortWaited++;
            allPassed &= check(heldShort && shortWaited == 7,
                               "a mass read short - 34 kg for 3413, no SCU kept with it - waits against the volume the "
                               "panel shows; the rock's own mass, and a mass beside a volume misread small, are taken");
        }

        // Nyx I's rocks of 5.0 by their own numbers (RockModel): rocks of the
        // Prospector with its stock Arbor MH1, 15 November 2026, and what the
        // panel said of them
        {
            using namespace SCMiner;
            using namespace SCMiner::RockScans;
            auto rockOf = [](const char* ore, float mass, float scu, float resistance, float instability, bool v5) {
                RockStats r;
                r.ore = ore;
                r.mass = mass;
                r.scu = scu;
                r.resistance = resistance;
                r.instability = instability;
                r.v5 = v5;
                return r;
            };
            auto usual = [](RockStats r) {
                r.v5 = false;
                return r;
            };
            // Copper of 11:47:50, 78 kg to the SCU: lighter than any rock of
            // the usual numbers, a Nyx I rock as it should be
            const RockStats copper = rockOf("Copper", 929, 11.91f, 0, 4.10f, true);
            const RockStats iron = rockOf("Iron", 13919, 18.88f, 0, 15.93f, false);   // Monox, 12 Nov
            const bool weighed = impossible(copper).empty() &&
                                 impossible(usual(copper)) == "lighter than its volume" && v5Fits(usual(copper)) &&
                                 !v5Fits(iron) && std::fabs(usualKgPerScu(copper) - 848.0) < 1.0 &&
                                 std::fabs(usualKgPerScu(iron) - 13919 / 18.88) < 0.1;
            // ...its first picture, the volume as the mass, and SCU past the
            // usual largest rock that its own model still holds
            const RockStats first = rockOf("Copper", 157, 11.91f, 0, 0, true);
            const RockStats big = rockOf("Copper", 6000, 70, 0, 4.0f, true);
            const bool ownRules = notScannedYet(first) && !notScannedYet(usual(first)) && impossible(big).empty() &&
                                  impossible(usual(big)) == "more SCU than the largest rock";
            // EASY: Tin of 13:11:14, 1,255 kg at 0 %. IMPOSSIBLE: Aslarite of
            // 13:13:35, 694 kg at 67 % with the Arbor's +25 % in it
            const MiningLaser* arbor = nullptr;
            for (int i = 0; i < MINING_LASER_COUNT; i++) {
                if (std::string(MINING_LASERS[i].id) == "grin_arbor_s1") arbor = &MINING_LASERS[i];
            }
            const RockStats tin = rockOf("Tin", 1255, 16.20f, 0, 0.87f, true);
            const RockStats aslarite = rockOf("Aslarite", 694, 21.05f, 67, 161.61f, true);
            const float through = arbor ? arbor->fracture * resistanceLetsThrough(67 / 1.25f, 125) : 0;
            const ThrottleAdvice easy =
                throttleFor(tin.mass, arbor, arbor ? arbor->fracture : 0, modelOf(tin).decayPerMass);
            const ThrottleAdvice hard = throttleFor(aslarite.mass, arbor, through, modelOf(aslarite).decayPerMass);
            const ThrottleAdvice asIfUsual = throttleFor(aslarite.mass, arbor, through);
            const bool holds = arbor && easy.possible && std::fabs(easy.toHold - 77.8f) < 0.1f && !hard.possible &&
                               hard.toHold > 111 && hard.toHold < 113 && asIfUsual.possible;
            // ...kept in rock_scans.csv, not sent: the service weighs by the
            // usual numbers
            Recorder recorder;
            recorder.taken(copper, copper, 1794000000, "prospector", "Nyx - Nyx I");
            recorder.gone();
            const std::vector<Scan> kept = recorder.done();
            Scan same = kept.empty() ? Scan() : kept[0];
            same.v5 = false;
            const bool notSent = kept.size() == 1 && kept[0].v5 && !sendable(kept[0]) && sendable(same);
            // ...and which rocks are around, by the rule of the signatures
            SignatureAnalyzer at;
            at.setSystemFilter("NYX");
            at.setPlaceFilter("Nyx I");
            const bool own = at.rocksHere() == SignatureAnalyzer::Rocks::Own;
            at.setPlaceFilter("");
            at.setGround(SignatureAnalyzer::Ground::Unknown);
            const bool either = at.rocksHere() == SignatureAnalyzer::Rocks::Either;
            at.setGround(SignatureAnalyzer::Ground::Space);
            const bool space = at.rocksHere() == SignatureAnalyzer::Rocks::Usual;
            at.setSystemFilter("STANTON");
            at.setGround(SignatureAnalyzer::Ground::Unknown);
            const bool stanton = at.rocksHere() == SignatureAnalyzer::Rocks::Usual;
            allPassed &= check(weighed && ownRules && holds && notSent && own && either && space && stanton,
                               "Nyx I's rocks go by the 5.0 numbers - 13.141 kg to the SCU at density 1 and 1.45 "
                               "taken back per kg: Tin 1,255 kg holds at 78 % of the Arbor MH1, the Aslarite of "
                               "694 kg at 67 % not at all, as the panel said; kept, not sent");
        }

        // The rocks of a session for rock_scans.csv, a line each
        {
            using namespace SCMiner::RockScans;
            auto rockOf = [](const char* ore, float mass, float scu, float resistance, bool colour, float instability) {
                SCMiner::RockStats r;
                r.ore = ore;
                r.mass = mass;
                r.scu = scu;
                r.resistance = resistance;
                r.resistanceAdjusted = colour;
                r.instability = instability;
                return r;
            };
            // a Taranite first seen with a laser on it and its instability
            // not read, then white, then with its range and its list;
            // another rock; the Taranite again
            SCMiner::RockStats taranite = rockOf("Taranite", 25005, 32.38f, 24, true, 302.71f);
            SCMiner::RockStats unread = taranite;
            unread.instability = -1;
            const SCMiner::RockStats lindinium = rockOf("Lindinium", 44059, 54.75f, 53, false, 581.9f);
            Recorder recorder;
            recorder.taken(taranite, unread, 1794000000, "prospector", "Pyro - Pyro II");
            const SCMiner::RockStats white = rockOf("Taranite", 25005, 32.38f, 36, false, 302.71f);
            recorder.taken(white, white, 1794000003, "prospector", "Pyro - Pyro II");
            SCMiner::RockStats ranged = white;
            ranged.distance = 27;
            recorder.taken(ranged, ranged, 1794000004, "prospector", "Pyro - Pyro II");
            recorder.listed(25005, {{"Taranite", false, 9.37f, 957}, {"Taranite", false, 38.51f, 310}, {"", true, 52.11f, 0}});
            const bool open = recorder.done().empty();
            recorder.taken(lindinium, lindinium, 1794000030, "mole", "Pyro - Pyro II");
            recorder.taken(white, white, 1794000060, "prospector", "Pyro - Pyro II");
            recorder.gone();
            const std::vector<Scan> scans = recorder.done();
            const bool two = scans.size() == 2 && scans[0].ore == "Taranite" && scans[1].ore == "Lindinium" &&
                             scans[0].observed == 1794000000 && scans[0].resistance == 36 && !scans[0].inColour &&
                             std::abs(scans[0].instability - 302.71f) < 0.01f && scans[0].rangeMetres == 27 && scans[0].parts.size() == 3 &&
                             scans[1].parts.empty() && scans[1].instability > 581;
            const std::string line = two ? csvLine(scans[0], "2026-11-08 12:54:16") : std::string();
            const bool written =
                line == "2026-11-08 12:54:16,\"Taranite\",25005,32.38,36,white,302.71,27,\"prospector\",\"Pyro - Pyro II\","
                        "\"Taranite 9.37 957; Taranite 38.51 310; inert 52.11\"";
            const bool ships = shipKind("MISC_Prospector") == "prospector" && shipKind("ARGO_MOLE") == "mole" &&
                               shipKind("DRAK_Golem") == "golem" && shipKind("GAMA_Hyun") == "hyun" &&
                               shipKind("GRIN_ROC").empty() &&
                               shipKind("").empty();
            allPassed &= check(open && two && written && ships,
                               "each rock the view took is a line of rock_scans.csv - its own resistance over one a "
                               "laser changed, its range and its list - and a rock looked at again counts once");
            if (!written) std::cout << "    rock_scans.csv line: " << line << std::endl;
        }

        // ...a rock with another rock's SCU on view, a list read after the
        // next rock came, and a look of the same rock back - each once, with
        // what it has (the MOLE's turret, 12 November 2026: 15,223 kg came in
        // once with the 4.73 SCU of the rock before it and once with 5.88)
        {
            using namespace SCMiner::RockScans;
            auto rockOf = [](float mass, float scu, float resistance, float instability) {
                SCMiner::RockStats r;
                r.ore = "Savrilium";
                r.mass = mass;
                r.scu = scu;
                r.resistance = resistance;
                r.instability = instability;
                return r;
            };
            const std::vector<ScanPart> list = {{"Savrilium", false, 11.09f, 580}, {"Savrilium", false, 28.99f, 322},
                                                {"Gold", false, 9.85f, 553}, {"", true, 50.06f, 0}};
            const SCMiner::RockStats before = rockOf(12229, 4.73f, 65, 130.88f);
            const SCMiner::RockStats next = rockOf(15223, 5.88f, 61, 162.09f);
            SCMiner::RockStats chimera = next;
            chimera.scu = 4.73f;
            Recorder recorder;
            const long long t = 1794515246;
            recorder.taken(before, before, t, "mole", "Nyx - Levski");
            recorder.taken(before, before, t + 1, "mole", "Nyx - Levski");
            recorder.taken(chimera, next, t + 59, "mole", "Nyx - Levski");   // the view still held the SCU
            recorder.taken(next, next, t + 60, "mole", "Nyx - Levski");
            recorder.taken(next, next, t + 61, "mole", "Nyx - Levski");
            const bool waits = recorder.done(t + 61).size() == 1 && recorder.holding();
            // the 15,223 kg rock leaves the view, its list comes back while
            // the next is on view, and it is back within the wait
            const SCMiner::RockStats third = rockOf(6069, 4.77f, 43, 54.97f);
            recorder.taken(third, third, t + 70, "mole", "Nyx - Levski");
            recorder.listed(15223, list);
            recorder.taken(next, next, t + 80, "mole", "Nyx - Levski");
            // a settled 15,223 read again as 15,228 with its SCU is that rock
            SCMiner::RockStats misread = next;
            misread.mass = 15228;
            recorder.taken(misread, misread, t + 81, "mole", "Nyx - Levski");
            recorder.gone();
            const bool heldBack = recorder.done(t + 100).size() == 1;   // 6,069 kg: 30 s after its look
            const std::vector<Scan> rest = recorder.done();
            const bool once = rest.size() == 1 && rest[0].mass == 15223 && std::abs(rest[0].scu - 5.88f) < 0.005f &&
                              rest[0].parts.size() == 4 && rest[0].observed == t + 59 && !recorder.holding();
            Recorder late;
            late.taken(before, before, t, "mole", "Nyx - Levski");
            late.taken(next, next, t + 2, "mole", "Nyx - Levski");
            late.listed(12229, list);
            late.gone();
            const std::vector<Scan> both = late.done();
            const bool listedLate = both.size() == 2 && both[0].mass == 12229 && both[0].parts.size() == 4 &&
                                    both[1].parts.empty();
            // ...and a rock back after its wait counts once, its SCU read one
            // numeral off (the MOLE's 54,501 kg rock: 39.56 SCU with its list,
            // then 39.58 under the laser 109 s on)
            Recorder again;
            const SCMiner::RockStats first = rockOf(54501, 39.56f, 64, 502.04f);
            SCMiner::RockStats lasered = rockOf(54501, 39.58f, 22, 184.08f);
            lasered.resistanceAdjusted = true;
            again.taken(first, first, t, "mole", "Nyx - Levski");
            again.listed(54501, list);
            again.gone();
            again.taken(lasered, lasered, t + 109, "mole", "Nyx - Levski");
            again.gone();
            const std::vector<Scan> backAfter = again.done();
            const bool countedOnce = backAfter.size() == 1 && backAfter[0].parts.size() == 4 &&
                                     std::abs(backAfter[0].scu - 39.56f) < 0.005f;
            // two readings alike for one mass, whichever rock is on view by
            // the second; another reading in between starts it again
            ListReadings readings;
            const std::vector<ScanPart> other = {{"Savrilium", false, 11.09f, 580}, {"Savrilium", false, 28.99f, 322},
                                                 {"Gold", false, 9.83f, 553}, {"", true, 50.08f, 0}};
            const bool firstOnly = !readings.confirms(12229, list);
            const bool notAnother = !readings.confirms(15223, list);
            const bool second = readings.confirms(12229, list);
            const bool misreadMass = readings.confirms(12223, list);   // one numeral off
            const bool startsAgain = !readings.confirms(12229, other) && !readings.confirms(12229, list) &&
                                     readings.confirms(12229, list);
            allPassed &= check(waits && heldBack && once && listedLate && countedOnce && firstOnly && notAnother &&
                                   second && misreadMass && startsAgain,
                               "a rock is its ore and mass: an SCU the view held from the rock before does not make "
                               "it two, it waits 30 s off view for a list read late, and two readings alike for one "
                               "mass make the list that rock's");
        }

        // The face reader's looks are summed as one rock until a look is
        // another rock's: its mass off by more than one numeral, and another
        // figure with it
        {
            using namespace SCMiner::RockScans;
            auto rockOf = [](float mass, float scu, float resistance, bool colour, float instability) {
                SCMiner::RockStats r;
                r.mass = mass;
                r.scu = scu;
                r.resistance = resistance;
                r.resistanceAdjusted = colour;
                r.instability = instability;
                return r;
            };
            // the MOLE's turret, 12 November: 12,229 kg and then 15,223 kg,
            // a quarter apart
            const bool turret =
                anotherRock(rockOf(12229, 4.73f, 65, false, 130.88f), rockOf(15223, 5.88f, 61, false, 162.09f));
            // his Stileron of 17 September: 570 kg without its SCU read, then
            // 457 kg at nearly the same instability - the resistance tells
            const bool stileron =
                anotherRock(rockOf(570, 0, 57, false, 12.30f), rockOf(457, 1.09f, 42, false, 12.35f));
            // misreads: one numeral of the mass, or the mass alone off
            const bool numeral =
                !anotherRock(rockOf(21460, 30.12f, 36, false, 302.71f), rockOf(21464, 30.12f, 36, false, 302.71f));
            const bool massAlone =
                !anotherRock(rockOf(17474, 3.35f, 27, false, 50.1f), rockOf(1747, 3.35f, 27, false, 50.1f));
            // a laser on the rock changes its resistance, not the rock
            const bool laser =
                !anotherRock(rockOf(17474, 3.35f, 27, false, 50.1f), rockOf(1747, 3.35f, 9, true, 50.1f));
            // nothing else read on both: a quarter off says it
            const bool byMass = anotherRock(rockOf(1000, 0, -1, false, -1), rockOf(1450, 0, -1, false, -1)) &&
                                !anotherRock(rockOf(1000, 0, -1, false, -1), rockOf(1150, 0, -1, false, -1));
            const bool numerals = oneNumeralApart(21460, 21464, 0) && !oneNumeralApart(6087, 6052, 0) &&
                                  oneNumeralApart(39.56f, 39.58f, 2) && !oneNumeralApart(9, 10, 0) &&
                                  !oneNumeralApart(0, 0, 0);
            allPassed &= check(turret && stileron && numeral && massAlone && laser && byMass && numerals,
                               "a look is another rock's when its mass is more than a misread off and another figure "
                               "is too - not for a quarter off alone");
        }

        // A look of the rock on view that read no SCU keeps the view's: the
        // MOLE's turret, 17 November 2026, 12,868 kg at 25.27 SCU, and the
        // line reader's looks between, which read none
        {
            using namespace SCMiner::RockScans;
            SCMiner::RockStats held;
            held.mass = 12868;
            held.scu = 25.27f;
            held.resistance = 14;
            held.resistanceAdjusted = true;
            held.instability = 22.96f;
            SCMiner::RockStats look = held;
            look.scu = 0;
            keepScu(held, look);
            SCMiner::RockStats own = held;
            own.scu = 25.21f;
            keepScu(held, own);
            SCMiner::RockStats other = look;
            other.mass = 8460;
            other.scu = 0;
            keepScu(held, other);
            SCMiner::RockStats oneOff = look;
            oneOff.mass = 12866;
            oneOff.scu = 0;
            keepScu(held, oneOff);
            allPassed &= check(std::fabs(look.scu - 25.27f) < 0.001f && std::fabs(own.scu - 25.21f) < 0.001f &&
                                   other.scu == 0 && oneOff.scu == 0,
                               "a look of the rock on view that read no SCU keeps the view's SCU - one that read its "
                               "own keeps that, and neither another rock nor a mass one numeral off takes it");
        }

        // A line look whose mass is the view's misread waits for a second
        // look: the MOLE's pilot seat, 17 November 2026, 11,294 kg at 33.38
        // SCU read once as 112,943 - the view showed that mass and lost the
        // SCU - and 8,966 once as 89,667
        {
            using namespace SCMiner::RockScans;
            allPassed &= check(numeralOff(11294, 112943) && numeralOff(11294, 111294) && numeralOff(8966, 89667) &&
                                   numeralOff(8966, 9966) && numeralOff(8966, 966) && !numeralOff(8966, 8966) &&
                                   !numeralOff(8966, 8967) && !numeralOff(8966, 4586) && !numeralOff(11294, 1129400) &&
                                   !numeralOff(0, 8966),
                               "a mass with a numeral more, less or other is the view's misread (112943, 111294 and "
                               "89667 for 11294 and 8966); the same to the kilogram, another rock and two numerals more "
                               "are not");
            SCMiner::RockStats shown;
            shown.mass = 11294;
            shown.scu = 33.38f;
            shown.resistance = 50;
            shown.instability = 513.11f;
            SCMiner::RockStats misread = shown;
            misread.mass = 112943;
            misread.scu = 0;
            misread.instability = 513.44f;
            SCMiner::RockStats same = misread;
            same.mass = 11294;
            SCMiner::RockStats other = misread;
            other.mass = 4586;
            MassCheck view;
            const bool first = view.takes(shown, misread);
            const bool back = view.takes(shown, same);
            const bool again = view.takes(shown, misread);
            const bool twice = view.takes(shown, misread);
            const bool another = view.takes(shown, other);
            allPassed &= check(!first && back && !again && twice && another,
                               "the view holds a look whose mass is its own misread (112943 for 11294) until a second "
                               "look reads the same, and takes the same mass and another rock's at once");
        }

        // A 5.0 look whose mass is one numeral off the rock held is another
        // rock where its instability is off too by more than a misread, and
        // its resistance or SCU as well, each with the same modifier printed:
        // his Hyun recording of 11 December 2026 on Nyx I, 51 kg after 56 kg
        // and 46 kg after another 56 kg - the view held the 56 over them for
        // 5 and 7 s - and 707 kg after 727 kg on 2 December, both at 1 %
        {
            using namespace SCMiner::RockScans;
            auto five = [](float mass, float resistance, float instability) {
                SCMiner::RockStats r;
                r.mass = mass;
                r.resistance = resistance;
                r.instability = instability;
                r.scu = 1.88f;
                r.deltasRead = true;
                r.resistanceDelta = 25;
                r.instabilityDelta = -35;
                r.resistanceAdjusted = true;
                return r;
            };
            const SCMiner::RockStats r56 = five(56, 60, 11.46f), r51 = five(51, 57, 10.60f);
            SCMiner::RockStats r727 = five(727, 1, 1.26f), r707 = five(707, 1, 1.07f);
            r727.scu = 23.92f;
            r707.scu = 20.96f;
            r707.resistanceDelta = 24;
            const bool pairs = anotherRock(r56, r51) && anotherRock(r51, r56) &&
                               anotherRock(five(56, 62, 12.89f), five(46, 47, 7.08f)) && anotherRock(r727, r707);
            // a misread stays the rock: the mass alone off, the resistance or
            // the instability the same, or both one numeral off themselves
            const bool misreads = !anotherRock(r56, five(58, 60, 11.46f)) && !anotherRock(r56, five(51, 60, 10.60f)) &&
                                  !anotherRock(r56, five(51, 57, 11.46f)) && !anotherRock(r56, five(51, 61, 11.40f));
            // ...and the scan's placeholder (no instability yet) one numeral
            // off, whatever its SCU and resistance
            SCMiner::RockStats placeholder = five(58, 0, 0);
            placeholder.scu = 4.43f;
            const bool notYet = !anotherRock(r56, placeholder);
            // another modifier printed (a laser, a module), or figures without
            // them (4.10's): not asked
            SCMiner::RockStats module = r51;
            module.resistanceDelta = 10;
            module.instabilityDelta = -20;
            SCMiner::RockStats older = r51;
            older.deltasRead = false;
            const bool unasked = !anotherRock(r56, module) && !anotherRock(r56, older);
            // the view takes the 51 at once; the 51's misread 5 (its 1 dropped)
            // still waits for a second look, after the 56 as after the 51
            MassCheck view, dropped, dropped56;
            const bool atOnce = view.takes(r56, r51);
            SCMiner::RockStats five5 = r51;
            five5.mass = 5;
            five5.scu = 0;
            const bool waits = !dropped.takes(r51, five5) && !dropped56.takes(r56, five5) && dropped56.takes(r56, five5);
            allPassed &= check(pairs && misreads && notYet && unasked && atOnce && waits,
                               "a 5.0 look whose mass is one numeral off the rock held is another rock when its "
                               "instability is off too, and its resistance or SCU, each beyond a misread with the same "
                               "modifier (51 kg at 57 % and 10.60 after 56 kg at 60 % and 11.46); the view takes it at "
                               "once, and a mass off alone or with one figure stays a misread");
        }

        // ...and the report that shares them with the service
        // (server/refinery/README.md, "Rock scans")
        {
            using namespace SCMiner::RockScans;
            Scan taranite;
            taranite.observed = 1794000000;
            taranite.ore = "Taranite";
            taranite.mass = 25005;
            taranite.scu = 32.38f;
            taranite.resistance = 36;
            taranite.instability = 302.71f;
            taranite.rangeMetres = 27;
            taranite.ship = "prospector";
            taranite.place = "Pyro - Pyro II";
            taranite.parts = {{"Taranite", false, 9.37f, 957}, {"Taranite", false, 38.51f, 310}, {"", true, 52.11f, 0}};
            Scan lindinium;
            lindinium.observed = 1794000030;
            lindinium.ore = "Lindinium";
            lindinium.mass = 44059;
            lindinium.scu = 54.75f;
            lindinium.resistance = 37;
            lindinium.inColour = true;
            lindinium.place = "Nyx / Glaciem Ring";   // a character the service does not take: left out
            const std::string report = body({taranite, lindinium}, "3.0.3", 41002, "LIVE + HOTFIX", "0123456789abcdef");
            const bool same =
                report ==
                "{\"v\":1,\"bedrock\":\"3.0.3\",\"game\":\"4.10.2\",\"channel\":\"LIVE\",\"session\":\"0123456789abcdef\","
                "\"rocks\":[{\"observed\":1794000000,\"ore\":\"Taranite\",\"mass\":25005,\"scu\":32.38,\"resistance\":36,"
                "\"printed\":\"white\",\"instability\":302.71,\"range\":27,\"ship\":\"prospector\",\"place\":\"Pyro - Pyro "
                "II\",\"parts\":[{\"ore\":\"Taranite\",\"percent\":9.37,\"quality\":957},{\"ore\":\"Taranite\",\"percent\":"
                "38.51,\"quality\":310},{\"inert\":true,\"percent\":52.11}]},{\"observed\":1794000030,\"ore\":\"Lindinium\","
                "\"mass\":44059,\"scu\":54.75,\"resistance\":37,\"printed\":\"colour\",\"instability\":-1,\"range\":0,"
                "\"parts\":[]}]}";
            Scan gem = taranite;
            gem.ore = "Hadanite";
            Scan comma = taranite;
            comma.scu = 474.54f;
            Scan oddPart = taranite;
            oddPart.parts[0].quality = 1200;
            const std::string a = newSession(), b = newSession();
            const bool drawn = a.size() == 16 && a.find_first_not_of("0123456789abcdef") == std::string::npos && a != b;
            allPassed &= check(same && sendable(taranite) && sendable(lindinium) && !sendable(gem) && !sendable(comma) &&
                                   !sendable(oddPart) && drawn,
                               "the rocks go to the service as it takes them, and only rocks it takes - a ship ore, "
                               "figures in its ranges");
            if (!same) std::cout << "    report: " << report << std::endl;

            // ...and, where the app knows it, how Bedrock saw each rock: the
            // screen's height, the size of the label column (0 without one)
            // and how its list went - read, tried, or never begun
            Recorder seen;
            SCMiner::RockStats look;
            look.ore = "Taranite";
            look.mass = 25005;
            look.scu = 32.38f;
            look.resistance = 36;
            look.instability = 302.71f;
            seen.taken(look, look, 1794000000, "mole", "Stanton - Yela", 1440, 0.92f);
            seen.tried(25005);
            SCMiner::RockStats lesser = look;
            lesser.mass = 4391;
            lesser.scu = 5.69f;
            seen.taken(lesser, lesser, 1794000100, "mole", "Stanton - Yela", 1080, 0.0f);
            SCMiner::RockStats listedRock = look;
            listedRock.mass = 24031;
            listedRock.scu = 31.12f;
            seen.taken(listedRock, listedRock, 1794000200, "mole", "Stanton - Yela", 1440, 0.93f);
            seen.tried(24031);
            seen.listed(24031, taranite.parts);
            seen.gone();
            const std::vector<Scan> three = seen.done();
            const std::string sent = three.size() == 3 ? body(three, "3.0.3", 41002, "LIVE", "0123456789abcdef") : "";
            const bool told =
                sent.find("\"place\":\"Stanton - Yela\",\"rows\":1440,\"label\":0.92,\"list\":\"tried\",\"parts\":[]") !=
                    std::string::npos &&
                sent.find("\"rows\":1080,\"label\":0.00,\"list\":\"none\",\"parts\":[]") != std::string::npos &&
                sent.find("\"rows\":1440,\"label\":0.93,\"list\":\"read\",\"parts\":[{") != std::string::npos &&
                report.find("\"rows\"") == std::string::npos;
            allPassed &= check(told, "a rock tells the service how Bedrock saw it - the screen's height, the label "
                                     "column's size, how its list went - where the app knows");
            if (!told) std::cout << "    report: " << sent << std::endl;
        }

        // ...and a player's message from the Feedback page, as the service
        // takes it (Feedback.h; server/refinery/README.md, "Feedback")
        {
            namespace F = SCMiner::Feedback;
            const std::string typed = "  The \"rock panel\" reads C:\\ nothing.\r\nSince 4.10.3 \xC3\xA4hnlich.\t(MOLE)\n\n ";
            const std::string sent = F::body(typed, " Rock\nHound ", "3.0.4", 41003, "LIVE + HOTFIX", "windows");
            const bool same = sent ==
                              "{\"text\":\"The \\\"rock panel\\\" reads C:\\\\ nothing.\\nSince 4.10.3 \xC3\xA4hnlich. (MOLE)\","
                              "\"name\":\"Rock Hound\",\"version\":\"3.0.4\",\"game\":41003,\"channel\":\"LIVE\","
                              "\"os\":\"windows\"}";
            // no name given, a game and a channel not known: the name and
            // the channel left out, the game 0
            const bool bare = F::body("a", "  ", "3.0.4", 0, "", "linux") ==
                                  "{\"text\":\"a\",\"version\":\"3.0.4\",\"game\":0,\"os\":\"linux\"}" &&
                              F::body("a", "", "3.0.4", 41003, "SOMETHING-NEW", "linux") ==
                                  "{\"text\":\"a\",\"version\":\"3.0.4\",\"game\":41003,\"os\":\"linux\"}";
            allPassed &= check(same && bare && std::string(F::platform()) ==
#ifdef _WIN32
                                                   "windows",
#else
                                                   "linux",
#endif
                               "a message goes to the service as it takes it - a quote, a backslash, a line break and "
                               "an umlaut in it - and without a name where none was given");
            if (!same) std::cout << "    message: " << sent << std::endl;

            // what does not go, and what is taken out on the way
            std::string most, over, faces;
            for (size_t i = 0; i < F::TEXT_MOST; i++) most += "\xC3\xA4";
            over = most + "b";
            for (size_t i = 0; i < F::TEXT_MOST; i++) faces += "\xF0\x9F\x98\x80";   // four bytes each
            const std::string name40(F::NAME_MOST, 'n');
            const bool empties = F::fault("", "") == F::Fault::Empty && F::fault(" \r\n\t\xC2\xA0 ", "") == F::Fault::Empty &&
                                 F::body(" \n ", "x", "3.0.4", 41003, "LIVE", "windows").empty();
            const bool lengths = F::fault(most, "") == F::Fault::None && F::fault("  " + most + "\n", "") == F::Fault::None &&
                                 F::fault(over, "") == F::Fault::TooLong &&
                                 F::body(over, "", "3.0.4", 41003, "LIVE", "windows").empty() &&
                                 F::fault("a", name40) == F::Fault::None &&
                                 F::fault("a", name40 + "n") == F::Fault::NameTooLong;
            const std::string widest = F::body(faces, std::string(F::NAME_MOST, 'n'), "3.0.4", 41003, "TECH-PREVIEW", "windows");
            const bool fitsBody = !widest.empty() && widest.size() <= F::BODY_MOST && F::characters(faces) == F::TEXT_MOST;
            const bool cleaned = F::message("a\x01" "b\x7F" "c") == "abc" && F::message("a\xC2\x85" "b") == "a\nb" &&
                                 F::message("a\xE2\x80\xA8" "b\x0B" "c\rd") == "a\nb\nc\nd" &&
                                 F::message("a\xFF" "b") == "a\xEF\xBF\xBD" "b" && F::name(" a\r\nb\tc ") == "a b c";
            allPassed &= check(empties && lengths && fitsBody && cleaned,
                               "a message of nothing or of white space alone does not go, nor one over 4,000 characters; "
                               "control characters are taken out, a name is one line of 40 at most");

            const bool statuses = F::outcome(201) == F::Outcome::Sent && F::outcome(200) == F::Outcome::Sent &&
                                  F::outcome(0) == F::Outcome::NoConnection && F::outcome(503) == F::Outcome::NoConnection &&
                                  F::outcome(429) == F::Outcome::Limited && F::outcome(400) == F::Outcome::Refused &&
                                  F::outcome(413) == F::Outcome::Refused && F::outcome(415) == F::Outcome::Refused &&
                                  F::outcome(404) == F::Outcome::Refused;
            allPassed &= check(statuses, "the service's answer to a message: kept at 201 and 200, no connection without an "
                                         "answer or at 5xx, too many at 429, turned down at 400, 413 and 415");

            const std::string dot = "  \xC2\xB7  ";
            const bool along =
                F::sentWith("3.0.4", 41003, true) ==
                    "Sent with it: Bedrock 3.0.4" + dot + "Star Citizen 4.10.3" + dot + "Installation number" &&
                F::sentWith("3.0.4", 0, true) == "Sent with it: Bedrock 3.0.4" + dot + "Installation number" &&
                F::sentWith("3.0.4", 41003, false) == "Sent with it: Bedrock 3.0.4" + dot + "Star Citizen 4.10.3" &&
                F::sentWith("3.0.4", 0, false) == "Sent with it: Bedrock 3.0.4";
            allPassed &= check(along, "the Feedback page names what goes with a message: Bedrock's version, the game's where "
                                      "the log gave it, the installation number where one is sent");

            // ...a bug report's: the size of its zip in the body, what the
            // service answers to it, and the zip's own way (DebugZip.h)
            const std::string withZip = F::body("a", "", "3.0.4", 41003, "LIVE", "windows", 1234567);
            const std::string withoutZip =
                "{\"text\":\"a\",\"version\":\"3.0.4\",\"game\":41003,\"channel\":\"LIVE\",\"os\":\"windows\"}";
            const bool debugKey =
                withZip == "{\"text\":\"a\",\"version\":\"3.0.4\",\"game\":41003,\"channel\":\"LIVE\",\"os\":\"windows\","
                           "\"debug\":1234567}" &&
                F::body("a", "", "3.0.4", 41003, "LIVE", "windows", 0) == withoutZip &&
                F::body("a", "", "3.0.4", 41003, "LIVE", "windows") == withoutZip;
            const std::string widestZip = F::body(faces, name40, "3.0.4", 41003, "TECH-PREVIEW", "windows",
                                                  (std::int64_t)F::DEBUG_MOST);
            allPassed &= check(debugKey && !widestZip.empty() && widestZip.size() <= F::BODY_MOST,
                               "a message with a debug folder says the size of its zip as \"debug\", one without says "
                               "nothing of it");
            if (!debugKey) std::cout << "    message: " << withZip << std::endl;

            const std::string token = "0123456789abcdef0123456789abcdef";
            const F::Answer granted = F::answer("{\"ok\": true, \"stored\": true, \"id\": 42, \"upload\": \"" + token + "\"}");
            const F::Answer refused = F::answer("{\"ok\": true, \"stored\": false,\n \"debug\" : \"refused\"}");
            const F::Answer plain = F::answer("{\"ok\": true, \"stored\": true}");
            const F::Answer shortToken = F::answer("{\"id\": 42, \"upload\": \"" + token.substr(1) + "\"}");
            const F::Answer capitals = F::answer("{\"id\": 42, \"upload\": \"0123456789ABCDEF0123456789ABCDEF\"}");
            bool junk = shortToken.id == 42 && shortToken.upload.empty() && capitals.upload.empty();
            // an id that is no whole number above 0, members of an inner
            // object or inside a string, no object at all
            for (const std::string& text :
                 {std::string("{\"id\": \"42\"}"), std::string("{\"id\": 4.2}"), std::string("{\"id\": -42}"),
                  std::string("{\"id\": 042}"), std::string("{\"id\": 1e3}"), std::string("{\"id\": 42x}"),
                  std::string("{\"id\": 0}"), std::string("{\"id\": 1234567890123456789012}"),
                  "{\"error\": {\"id\": 42, \"upload\": \"" + token + "\", \"debug\": \"refused\"}}",
                  std::string("{\"note\": \"\\\"id\\\": 42, \\\"debug\\\": \\\"refused\\\"\"}"),
                  std::string("[{\"id\": 42}]"), std::string("id: 42"), std::string("{\"debug\": \"Refused\"}"),
                  std::string()}) {
                const F::Answer junkAnswer = F::answer(text);
                junk = junk && junkAnswer.id == 0 && junkAnswer.upload.empty() && !junkAnswer.debugRefused;
            }
            const bool answers = granted.id == 42 && granted.upload == token && !granted.debugRefused &&
                                 refused.debugRefused && refused.id == 0 && refused.upload.empty() && plain.id == 0 &&
                                 plain.upload.empty() && !plain.debugRefused && junk;
            allPassed &= check(answers, "the service's answer to a message gives its number and a token of 32 lowercase hex "
                                        "for the zip, or refuses the zip; a token of 31, an id that is no number, a member "
                                        "of an inner object give nothing");

            const std::vector<std::string> uploadHeaders = F::debugHeaders(token);
            const bool upload =
                F::debugPath(42) == "/v1/feedback/42/debug" && uploadHeaders.size() == 2 &&
                uploadHeaders[0] == "X-Bedrock-Upload: " + token && uploadHeaders[1] == "Content-Type: application/zip" &&
                F::debugOutcome(201) == F::DebugOutcome::Sent && F::debugOutcome(0) == F::DebugOutcome::NoConnection &&
                F::debugOutcome(413) == F::DebugOutcome::TooLarge &&
                F::debugOutcome(500) == F::DebugOutcome::NoConnection &&
                F::debugOutcome(503) == F::DebugOutcome::NoConnection && F::debugOutcome(507) == F::DebugOutcome::Full &&
                F::debugOutcome(400) == F::DebugOutcome::TurnedDown && F::debugOutcome(403) == F::DebugOutcome::TurnedDown &&
                F::debugOutcome(404) == F::DebugOutcome::TurnedDown && F::debugOutcome(409) == F::DebugOutcome::Sent;
            allPassed &= check(upload, "the zip goes to /v1/feedback/<id>/debug with its token; stored at 201 and 409, no "
                                       "connection without an answer or at 5xx, too large at 413, the service full at 507, "
                                       "turned down at 400, 403 and 404");

            // the answer to a message sent again that has its zip: no
            // token, nothing more to send - as strictly read as the rest
            const F::Answer stored = F::answer("{\"ok\": true, \"stored\": false, \"debug\": \"stored\"}");
            bool storedOnly = stored.debugStored && !stored.debugRefused && stored.id == 0 && stored.upload.empty() &&
                              !refused.debugStored && !granted.debugStored && !plain.debugStored;
            for (const std::string& text :
                 {std::string("{\"debug\": \"Stored\"}"), std::string("{\"debug\": \"stored \"}"),
                  std::string("{\"debug\": true}"), std::string("{\"error\": {\"debug\": \"stored\"}}"),
                  std::string("{\"note\": \"\\\"debug\\\": \\\"stored\\\"\"}"), std::string("[{\"debug\": \"stored\"}]")}) {
                storedOnly = storedOnly && !F::answer(text).debugStored;
            }
            allPassed &= check(storedOnly, "the service's answer says \"stored\" where a message sent again has its zip "
                                           "already; \"Stored\", an inner object's or a word in a string do not count");

            // Send, all of it, through a poster that answers as told and
            // notes what it was asked to send: the message, then the zip
            struct Call {
                std::string path;
                std::vector<std::string> headers;
                std::string payload;
            };
            struct Sending {
                F::Result result;
                std::vector<Call> calls;
                std::vector<std::pair<std::int64_t, std::int64_t>> told;
            };
            const std::string zip = "PK\x03\x04" + std::string(3000, 'z');
            const auto sendWith = [&](const std::string& zipBytes, int status, const std::string& said, int uploadStatus) {
                Sending out;
                const std::string body = F::body("a", "", "3.0.4", 41003, "LIVE", "windows", (std::int64_t)zipBytes.size());
                out.result = F::send(
                    body, zipBytes,
                    [&](const std::string& path, const std::vector<std::string>& headers, const std::string& payload,
                        const F::Progress& progress, std::string& answer) {
                        out.calls.push_back({path, headers, payload});
                        if (out.calls.size() == 1) {
                            answer = said;
                            return status;
                        }
                        // the zip, in two pieces
                        const std::int64_t size = (std::int64_t)payload.size();
                        if (progress) {
                            progress(size / 2, size);
                            progress(size, size);
                        }
                        answer = "{\"ok\": true, \"stored\": true}";
                        return uploadStatus;
                    },
                    [&](std::int64_t sentBytes, std::int64_t total) { out.told.push_back({sentBytes, total}); });
                return out;
            };
            const std::string granting = "{\"ok\": true, \"stored\": true, \"id\": 42, \"upload\": \"" + token + "\"}";
            const std::int64_t zipSize = (std::int64_t)zip.size();

            const Sending alone = sendWith("", 201, "{\"ok\": true, \"stored\": true}", 0);
            const bool messageAlone = alone.result.status == 201 && alone.result.debug == F::DebugOutcome::None &&
                                      alone.calls.size() == 1 && alone.calls[0].path == "/v1/feedback" &&
                                      alone.calls[0].headers == std::vector<std::string>{"Content-Type: application/json"} &&
                                      alone.calls[0].payload == withoutZip && alone.told.empty() &&
                                      F::send("", zip, [&](const std::string&, const std::vector<std::string>&,
                                                           const std::string&, const F::Progress&, std::string&) {
                                          return 201;
                                      }).status == 413;
            allPassed &= check(messageAlone, "Send without a debug folder is one request: the message, saying nothing of a zip");

            const Sending upped = sendWith(zip, 201, granting, 201);
            const std::vector<std::pair<std::int64_t, std::int64_t>> steps = {{0, zipSize}, {zipSize / 2, zipSize},
                                                                              {zipSize, zipSize}};
            const bool goesUp =
                upped.result.status == 201 && upped.result.debug == F::DebugOutcome::Sent &&
                upped.result.debugStatus == 201 && upped.calls.size() == 2 &&
                upped.calls[0].payload.find(",\"debug\":" + std::to_string(zipSize) + "}") != std::string::npos &&
                upped.calls[1].path == "/v1/feedback/42/debug" && upped.calls[1].headers == F::debugHeaders(token) &&
                upped.calls[1].payload == zip && upped.told == steps;
            allPassed &= check(goesUp, "Send with a debug folder: the message says its zip's size, the zip goes up after it "
                                       "to the message's number with its token, how far it is told from 0 on");

            bool uploads = true;
            for (const auto& [status, debug] :
                 std::vector<std::pair<int, F::DebugOutcome>>{{409, F::DebugOutcome::Sent},
                                                              {413, F::DebugOutcome::TooLarge},
                                                              {507, F::DebugOutcome::Full},
                                                              {0, F::DebugOutcome::NoConnection},
                                                              {502, F::DebugOutcome::NoConnection},
                                                              {403, F::DebugOutcome::TurnedDown}}) {
                const Sending one = sendWith(zip, 201, granting, status);
                uploads = uploads && one.result.status == 201 && one.result.debug == debug &&
                          one.result.debugStatus == status && one.calls.size() == 2;
            }
            allPassed &= check(uploads, "an upload answered 409 - the message has its zip, one sent again after its answer "
                                        "was lost - counts as sent, as 201 does; 413, 507, none or 5xx, 403 do not");

            // no upload: the answer says the service has the zip, or lets
            // none in, or gives no token; the message did not go
            const Sending again = sendWith(zip, 200, "{\"ok\": true, \"stored\": false, \"debug\": \"stored\"}", 201);
            const Sending turnedAway = sendWith(zip, 201, "{\"ok\": true, \"stored\": true, \"debug\": \"refused\"}", 201);
            const Sending tokenless = sendWith(zip, 201, "{\"ok\": true, \"stored\": true}", 201);
            const Sending both = sendWith(zip, 201,
                                       "{\"ok\": true, \"id\": 42, \"upload\": \"" + token + "\", \"debug\": \"refused\"}", 201);
            bool held = again.result.debug == F::DebugOutcome::Sent && again.calls.size() == 1 &&
                        turnedAway.result.debug == F::DebugOutcome::Refused && turnedAway.calls.size() == 1 &&
                        tokenless.result.debug == F::DebugOutcome::Refused && tokenless.calls.size() == 1 &&
                        both.result.debug == F::DebugOutcome::Refused && both.calls.size() == 1 &&
                        again.told.empty() && turnedAway.told.empty() && tokenless.told.empty();
            for (int status : {0, 429, 400, 413, 503}) {
                const Sending failed = sendWith(zip, status, granting, 201);
                held = held && failed.result.status == status && failed.result.debug == F::DebugOutcome::None &&
                       failed.calls.size() == 1 && failed.told.empty();
            }
            allPassed &= check(held, "no upload where the message's answer says its zip is stored, refuses it or gives no "
                                     "token, nor where the message did not go");

            // what the page shows, for every message outcome and debug
            // folder's
            bool page = true;
            const std::vector<F::DebugOutcome> debugs = {F::DebugOutcome::None,         F::DebugOutcome::Sent,
                                                         F::DebugOutcome::Refused,      F::DebugOutcome::NoConnection,
                                                         F::DebugOutcome::TooLarge,     F::DebugOutcome::Full,
                                                         F::DebugOutcome::TurnedDown};
            const std::vector<F::Shown> whenSent = {F::Shown::Sent,         F::Shown::Sent,
                                                    F::Shown::DebugRefused, F::Shown::DebugNoConnection,
                                                    F::Shown::DebugTooLarge, F::Shown::DebugFull,
                                                    F::Shown::DebugTurnedDown};
            for (size_t i = 0; i < debugs.size(); i++) {
                page = page && F::shown(F::Outcome::Sent, debugs[i]) == whenSent[i] &&
                       F::shown(F::Outcome::NoConnection, debugs[i]) == F::Shown::NoConnection &&
                       F::shown(F::Outcome::Limited, debugs[i]) == F::Shown::Limited &&
                       F::shown(F::Outcome::Refused, debugs[i]) == F::Shown::Refused;
            }
            allPassed &= check(page, "the page shows SENT for a message that went with its debug folder or without one "
                                     "wanted, why the folder did not go where it did not, NOT SENT for a message that did not");

            const bool alongDebug =
                F::sentWith("3.0.4", 41003, true, true) == "Sent with it: Bedrock 3.0.4" + dot + "Star Citizen 4.10.3" + dot +
                                                               "Installation number" + dot + "Debug folder" &&
                F::sentWith("3.0.4", 0, false, true) == "Sent with it: Bedrock 3.0.4" + dot + "Debug folder" &&
                F::sentWith("3.0.4", 41003, true, false) == F::sentWith("3.0.4", 41003, true);
            allPassed &= check(alongDebug, "the Feedback page names the debug folder last among what goes with a message "
                                           "while it is to go, and not otherwise");

            const std::int64_t mb = 1024 * 1024;
            const bool sizes = F::megabytes(0) == 1 && F::megabytes(1) == 1 && F::megabytes(2 * mb - 1) == 1 &&
                               F::megabytes(12 * mb + mb / 2) == 12 && F::megabytes(28 * mb) == 28 &&
                               F::megabytes((std::int64_t)F::DEBUG_MOST) == 32;
            allPassed &= check(sizes, "an upload's sizes in whole MB, rounded down, 1 at least");
        }

        // The app's own pictures of the rock panel (PanelKeep.h): one per
        // rock, one of a panel seen and not read, two rings of twenty
        {
            using SCMiner::PanelKeep;
            const cv::Size screen(5120, 1440);
            // a look: the labels where the MOLE pilot seat has them on his
            // screen (17 November 2026), read or not, the mass as read
            auto lookAt = [](char glyph, bool found, const std::string& mass) {
                SCMiner::ScanPanel p;
                p.labels = cv::Point(3056, 680);
                p.labelScale = 1.0;
                p.labelGlyph = glyph;
                p.found = found;
                p.figures[0].text = mass;
                p.figures[0].placed = !mass.empty();
                if (found) {
                    p.stats.mass = (float)std::atof(mass.c_str());
                    p.figuresRead = 3;
                }
                return p;
            };
            const SCMiner::ScanPanel nothing;
            // A sequence of looks 0.7 s apart, as a player scans rocks in a
            // cluster: on the PTU (5.0) the masses of the twenty pictures the
            // PTU build kept in two minutes on 17 November 2026 - panels still
            // scanning (000, its zeros read as eights), rocks looked at again,
            // 40024 read as 48824 - then on LIVE (4.10.3) a blank look, a
            // numeral misread, 12560 read as 18568
            const std::vector<std::pair<bool, std::string>> five = {
                {false, "000"},  {false, "088"},  {true, "8728"},  {true, "8728"},  {true, "8720"},
                {true, "25612"}, {true, "25512"}, {true, "19554"}, {true, "25612"}, {true, "40024"},
                {true, "48824"}, {false, ""},     {true, "19554"}, {false, "000"},  {true, "40024"}};
            const std::vector<std::pair<bool, std::string>> live = {
                {true, "11294"}, {true, "11294"}, {false, ""},     {true, "11284"}, {true, "5891"}, {true, "11294"},
                {true, "5891"},  {true, "12560"}, {true, "12568"}, {true, "18568"}, {true, "5891"}};
            PanelKeep keep;
            double t = 0;
            std::string rocks;
            int unreadKept = 0;
            for (const auto& [found, mass] : five) {
                const PanelKeep::Kept kept = keep.look(lookAt(SCMiner::FIVE_PANEL, found, mass), screen, t += 0.7);
                if (kept == PanelKeep::Kept::Rock) rocks += " 5:" + mass;
                if (kept == PanelKeep::Kept::Unread) unreadKept++;
            }
            for (const auto& [found, mass] : live) {
                const PanelKeep::Kept kept = keep.look(lookAt('Q', found, mass), screen, t += 0.7);
                if (kept == PanelKeep::Kept::Rock) rocks += " 4:" + mass;
                if (kept == PanelKeep::Kept::Unread) unreadKept++;
            }
            allPassed &= check(rocks == " 5:8728 5:25612 5:19554 5:40024 4:11294 4:5891 4:12560" && unreadKept == 0,
                               "the panel's pictures: one per rock on a sequence of looks at 5.0 and 4.10 panels - none "
                               "for a mass a numeral off, a zero read as an eight, a rock looked at again, a panel still "
                               "scanning (got" + rocks + ", " + std::to_string(unreadKept) + " unread)");

            // A panel whose labels are found and figures not: one picture once
            // it stays so for five seconds, no more while it stays - an hour
            // of looks - one a minute at most, none for a rock kept already
            PanelKeep seen;
            double s = 0;
            int early = 0, hour = 0, back = 0, soon = 0, golem = 0, broken = 0;
            auto unreadLook = [&](const std::string& mass, char glyph) {
                return seen.look(lookAt(glyph, false, mass), screen, s += 0.7) == PanelKeep::Kept::Unread;
            };
            for (int i = 0; i < 6; i++) early += unreadLook("", 'T');                      // 4.2 s
            for (int i = 0; i < 5143; i++) hour += unreadLook("", 'T');                    // an hour
            for (int i = 0; i < 18; i++) seen.look(nothing, screen, s += 0.7);             // away 12.6 s
            for (int i = 0; i < 10; i++) back += unreadLook("", 'T');                      // back: one
            for (int i = 0; i < 18; i++) seen.look(nothing, screen, s += 0.7);
            for (int i = 0; i < 10; i++) soon += unreadLook("", 'T');                      // inside the minute
            for (int i = 0; i < 18; i++) seen.look(nothing, screen, s += 0.7);
            seen.look(lookAt('G', true, "4097"), screen, s += 70);                          // a Golem rock read...
            for (int i = 0; i < 20; i++) golem += unreadLook("4097", 'G');                  // ...its figures red
            for (int i = 0; i < 18; i++) seen.look(nothing, screen, s += 0.7);
            for (int round = 0; round < 4; round++) {                                      // read now and then
                for (int i = 0; i < 6; i++) broken += unreadLook("", 'T');
                seen.look(lookAt('T', true, std::to_string(20000 + round * 3000)), screen, s += 0.7);
            }
            allPassed &= check(early == 0 && hour == 1 && back == 1 && soon == 0 && golem == 0 && broken == 0,
                               "a panel seen and not read: one picture once it stays unread for five seconds, none more "
                               "in an hour of looks at it, one a minute at most, none for a rock pictured already or "
                               "between readings (got " + std::to_string(early) + " " + std::to_string(hour) + " " +
                                   std::to_string(back) + " " + std::to_string(soon) + " " + std::to_string(golem) + " " +
                                   std::to_string(broken) + ")");

            // The two rings in a folder of their own: twenty-one pictures of
            // each, the 21st in the first's place; a new start goes on after
            // the newest file; the .txt says what it is
            namespace fs = std::filesystem;
            std::error_code ec;
            const TempFolder temp("bedrock-panelkeep-selftest");
            const fs::path& folder = temp.path();
            cv::Mat frame(screen, CV_8UC3, cv::Scalar(0, 0, 0));
            cv::putText(frame, "MASS: 11294", cv::Point(3056, 700), cv::FONT_HERSHEY_SIMPLEX, 0.7, cv::Scalar(0, 140, 255), 2);
            PanelKeep::About about;
            about.channel = "LIVE";
            about.ship = "ARGO MOLE";
            about.seated = true;
            about.toneMapped = true;
            PanelKeep rings;
            std::vector<std::string> names;
            bool wrote = true;
            for (int i = 0; i < 21; i++) {
                for (char glyph : {'Q', SCMiner::FIVE_PANEL}) {
                    std::string name;
                    wrote &= rings.write(folder.string(), frame, lookAt(glyph, true, "11294"),
                                         i == 20 ? PanelKeep::Kept::Unread : PanelKeep::Kept::Rock, about, &name);
                    names.push_back(name);
                }
            }
            int files = 0;
            for (fs::directory_iterator it(folder, ec), done; !ec && it != done; it.increment(ec)) files++;
            const std::string first = readFile(folder / "panel_1.txt"), second = readFile(folder / "panel_2.txt");
            const bool named = names.size() == 42 && names[0] == "panel_1" && names[1] == "panel5_1" &&
                               names[38] == "panel_20" && names[39] == "panel5_20" && names[40] == "panel_1" &&
                               names[41] == "panel5_1";
            const bool told = first.find("frame 5120x1440") == 0 && first.find("\ntone mapped 1") != std::string::npos &&
                              first.find("\nkept unread") != std::string::npos &&
                              first.find("\npanel 4.10, MOLE pilot seat") != std::string::npos &&
                              first.find("\nship ARGO MOLE, seated") != std::string::npos &&
                              first.find("\nchannel LIVE") != std::string::npos &&
                              second.find("\nkept rock 11294") != std::string::npos &&
                              readFile(folder / "panel5_2.txt").find("\npanel 5.0") != std::string::npos;
            // a new start: panel_7 the newest file, panel5_20 too
            const auto now = fs::file_time_type::clock::now();
            fs::last_write_time(folder / "panel_7.png", now + std::chrono::hours(1), ec);
            fs::last_write_time(folder / "panel5_20.png", now + std::chrono::hours(1), ec);
            PanelKeep restarted;
            const int nextPanel = restarted.nextNumber(folder.string(), "panel");
            const int nextFive = restarted.nextNumber(folder.string(), "panel5");
            const cv::Mat back1 = cv::imread((folder / "panel_1.png").string());
            const cv::Rect cut = PanelKeep::cut(lookAt('Q', true, "11294"), screen);
            allPassed &= check(wrote && named && files == 80 && told && nextPanel == 8 && nextFive == 1 &&
                                   back1.cols == cut.width && back1.rows == cut.height,
                               "the panel's pictures go round two rings of twenty, panel_<n> for 4.10 and panel5_<n> for "
                               "5.0: the 21st takes the first's place, a new start goes on after the newest file, each "
                               ".txt says what it is (got " + std::to_string(files) + " files, next " +
                                   std::to_string(nextPanel) + " and " + std::to_string(nextFive) + ")");
            if (!named || !told) {
                std::cout << "    names: " << (names.size() > 41 ? names[40] + " " + names[41] : std::string("-"))
                          << "\n    panel_1.txt: " << first << std::endl;
            }
        }

        // ...and the debug folder that goes with a bug report, as a zip
        // (DebugZip.h): a made-up folder of a made-up user, "Mining"
        {
            namespace D = SCMiner::DebugZip;
            namespace fs = std::filesystem;
            std::error_code ec;
            const TempFolder temp("bedrock-debugzip-selftest");
            const fs::path& folder = temp.path();
            fs::create_directories(folder / "uex_sent", ec);
            fs::create_directories(folder / "recording", ec);
            auto put = [&](const std::string& name, const std::string& bytes) { writeFile(folder / name, bytes); };
            const D::Masks masks{"C:\\Users\\Mining", "Mining"};
            const std::string session = "Bedrock 3.0.4  2026-11-16 20:15:00\n"
                                        "program: C:\\Bedrock\n"
                                        "data:    C:\\Users\\Mining\\AppData\\Local\\Bedrock\n"
                                        "laser: Mining laser\n";
            put("session.txt", session);
            put("region_config.txt", "x=1650\ngamelog=C:/Users/Mining/Games/StarCitizen/LIVE/Game.log\n");
            put("rock_scans.csv", "observed,ore,mass\n1794000000,Taranite,25005\n");
            put("rock_readings.csv", "time,ore,mass\n20:15:00.120,Taranite,25005\n");
            // a scan log of 3 MiB, its lines of different lengths
            const std::string logHeader = "time,slot,result,value,confidence\n";
            std::string scanLog = logHeader;
            for (int i = 0; scanLog.size() < 3 * 1024 * 1024; i++) {
                scanLog += "20:15:" + std::to_string(10 + i % 50) + ",1,ok," + std::to_string(i) + "," +
                           std::string((size_t)(i % 41), '9') + "\n";
            }
            put("scan_log.csv", scanLog);
            // what stays out
            put("scan_log.old.csv", logHeader + "20:14:59,1,ok,1,99\n");
            put("rock_readings.old.csv", "time,ore,mass\n");
            put("panel_miss_1.png", "\x89PNG the whole screen");
            put("region_3.png", "\x89PNG region");
            put("uex_sent/a.jpg", "jpg");
            put("recording/x.mp4", "mp4");
            // five snapshots: four by the time in their names - written in
            // another order, their files' times the other way round - and
            // one named otherwise, by its file's time: now, the newest. The
            // second newest without its .txt.
            const std::string note = "data:    C:\\Users\\Mining\\AppData\\Local\\Bedrock\n"
                                     "snapshot: the game picture at 0,0\n";
            for (const char* base : {"snapshot_20200103_100000", "snapshot_20200101_100000", "snapshot_20200104_100000",
                                     "snapshot_20200102_100000"}) {
                put(std::string(base) + ".png", "\x89PNG " + std::string(20000, base[16]));
                if (std::string(base) != "snapshot_20200104_100000") put(std::string(base) + ".txt", note);
            }
            const auto now = fs::file_time_type::clock::now();
            for (int day = 1; day <= 4; day++) {
                fs::last_write_time(folder / ("snapshot_2020010" + std::to_string(day) + "_100000.png"),
                                    now - std::chrono::hours(day), ec);
            }
            put("snapshot_manual.png", "\x89PNG " + std::string(30000, 'm'));
            put("snapshot_manual.txt", note);

            const std::vector<std::string> expected = {
                "session.txt",         "region_config.txt",   "rock_scans.csv",
                "rock_readings.csv",   "scan_log.csv",        "snapshot_manual.png",
                "snapshot_manual.txt", "snapshot_20200104_100000.png", "snapshot_20200103_100000.png",
                "snapshot_20200103_100000.txt"};
            auto namesOf = [](const std::vector<D::Entry>& entries) {
                std::vector<std::string> names;
                for (const D::Entry& entry : entries) names.push_back(entry.name);
                return names;
            };
            const std::vector<D::Entry> picked = D::pick(folder, masks, SCMiner::Feedback::DEBUG_MOST);
            const bool order = namesOf(picked) == expected;
            allPassed &= check(order, "a debug folder's zip takes its texts and the three newest snapshots - by the time in "
                                      "the name, else the file's - each with its .txt where there is one, and nothing else");
            if (!order) {
                std::cout << "    picked:";
                for (const std::string& name : namesOf(picked)) std::cout << " " << name;
                std::cout << std::endl;
            }
            auto pickedText = [&](const std::string& name) {
                for (const D::Entry& entry : picked) {
                    if (entry.name == name) return entry.data;
                }
                return std::string();
            };

            const std::string logTail = pickedText("scan_log.csv");
            bool tail = false;
            if (logTail.size() > logHeader.size() && logTail.compare(0, logHeader.size(), logHeader) == 0) {
                const std::string rest = logTail.substr(logHeader.size());
                const size_t at = scanLog.size() - rest.size();
                tail = rest.size() <= D::LOG_TAIL && rest.size() > D::LOG_TAIL - 100 && rest.size() < scanLog.size() &&
                       scanLog.compare(at, rest.size(), rest) == 0 && scanLog[at - 1] == '\n';
            }
            allPassed &= check(tail, "the scan log goes as its header and whole lines of its end, 2 MiB at most beside the "
                                     "header");

            // the user hidden: by Windows' rules and by Linux', whichever
            // system this is
            const std::string paths = "data:    C:\\Users\\Mining\\AppData\\Local\\Bedrock\n"
                                      "gamelog=C:/Users/Mining/Games/StarCitizen/LIVE/Game.log\n"
                                      "{\"path\": \"C:\\\\Users\\\\Mining\\\\AppData\\\\Local\"}\n"
                                      "exe: c:\\users\\MINING\\Downloads\\Bedrock\\Bedrock.exe\n"
                                      "shortcut: C:\\Users\\Mining\\OneDrive\\Desktop\\Bedrock.lnk\n"
                                      "game: D:\\Games\\mining\\StarCitizen | D:\\Mining2\\x | D:\\Mining.old\n"
                                      "Mining laser: Mining, the ship's Mining\n";
            const std::string pathsHidden = "data:    %USERPROFILE%\\AppData\\Local\\Bedrock\n"
                                            "gamelog=%USERPROFILE%/Games/StarCitizen/LIVE/Game.log\n"
                                            "{\"path\": \"%USERPROFILE%\\\\AppData\\\\Local\"}\n"
                                            "exe: %USERPROFILE%\\Downloads\\Bedrock\\Bedrock.exe\n"
                                            "shortcut: %USERPROFILE%\\OneDrive\\Desktop\\Bedrock.lnk\n"
                                            "game: D:\\Games\\<user>\\StarCitizen | D:\\Mining2\\x | D:\\Mining.old\n"
                                            "Mining laser: Mining, the ship's Mining\n";
            const std::string onWindows = D::masked(paths, masks, D::Rules::Windows);
            const std::string onLinux =
                D::masked("/home/mining/.local/share/bedrock | /home/MINING/x | /data/home/mining/y | /mnt/games/mining | "
                          "mining laser | /home/mining2/z",
                          D::Masks{"/home/mining", "mining"}, D::Rules::Linux);
            bool hidden = onWindows == pathsHidden &&
                          onLinux == "~/.local/share/bedrock | /home/MINING/x | /data/home/<user>/y | /mnt/games/<user> | "
                                     "mining laser | /home/mining2/z";
            // ...and in what pick() takes, every text masked by this system's rules
            for (const D::Entry& entry : picked) {
                if (entry.name.size() > 4 && entry.name.compare(entry.name.size() - 4, 4, ".png") == 0) continue;
                hidden = hidden && entry.data.find("\\Mining\\") == std::string::npos &&
                         entry.data.find("/Mining/") == std::string::npos;
            }
            hidden = hidden && pickedText("session.txt") == D::masked(session, masks) &&
                     pickedText("session.txt").find("laser: Mining laser") != std::string::npos &&
                     pickedText("snapshot_manual.txt") == D::masked(note, masks);
            allPassed &= check(hidden, "the user is hidden in the texts: the home folder written with \\, / or \\\\, in "
                                       "another case, with OneDrive in it, becomes %USERPROFILE% (~ on Linux), the name as "
                                       "a part of a path <user>; the same word outside a path stays");
            if (onWindows != pathsHidden) std::cout << "    masked: " << onWindows << std::endl;
            if (!onLinux.empty() && onLinux[0] != '~') std::cout << "    masked: " << onLinux << std::endl;

            // a limit too small for three snapshots: the oldest of them is
            // left out and no older one tried instead; the texts go whatever
            // the limit
            const size_t whole = D::zipSize(picked);
            const std::vector<D::Entry> fewer = D::pick(folder, masks, whole - 1);
            const bool limited =
                namesOf(fewer) == std::vector<std::string>(expected.begin(), expected.end() - 2) &&
                D::zipSize(fewer) <= whole - 1 &&
                namesOf(D::pick(folder, masks, 0)) == std::vector<std::string>(expected.begin(), expected.begin() + 5);
            allPassed &= check(limited, "a zip too small for three snapshots leaves the oldest of them out, and no older one "
                                        "in its place; the texts go whatever the limit");

            // the zip, read back
            const std::string packed = D::zip(picked);
            std::vector<D::Entry> back;
            std::string why;
            bool same = D::unzip(packed, back, why) && back.size() == picked.size() && packed.size() == whole &&
                        D::zip(picked) == packed;
            for (size_t i = 0; same && i < back.size(); i++) {
                same = back[i].name == "debug/" + picked[i].name && back[i].data == picked[i].data;
            }
            // the UTF-8 flag (bit 11) in the first local header and the first central one
            auto byteAt = [&](size_t at) { return at < packed.size() ? (size_t)(unsigned char)packed[at] : (size_t)0; };
            const size_t central = packed.size() < 22 ? 0
                                                      : byteAt(packed.size() - 6) | byteAt(packed.size() - 5) << 8 |
                                                            byteAt(packed.size() - 4) << 16 | byteAt(packed.size() - 3) << 24;
            const bool flagged = packed.compare(0, 4, "PK\x03\x04") == 0 && (byteAt(7) & 0x08) != 0 &&
                                 byteAt(central) == 'P' && byteAt(central + 2) == 1 && (byteAt(central + 9) & 0x08) != 0;
            // no entries: the end record alone; names beyond ASCII and every
            // byte value; the time to two seconds
            std::vector<D::Entry> none{D::Entry{}};
            const std::string empty = D::zip({});
            const bool emptyZip = empty.size() == 22 && empty.compare(0, 4, "PK\x05\x06") == 0 && D::zipSize({}) == 22 &&
                                  D::unzip(empty, none, why) && none.empty();
            std::string bytes;
            for (int i = 0; i < 256; i++) bytes += (char)i;
            const std::vector<D::Entry> own = {{"a.txt", "abc", 1794000000}, {"b \xC3\xA4.png", bytes, 1794000002}};
            const std::string ownZip = D::zip(own);
            std::vector<D::Entry> ownBack;
            const bool ownSame = D::unzip(ownZip, ownBack, why) && ownBack.size() == 2 && ownBack[0].name == "debug/a.txt" &&
                                 ownBack[0].data == "abc" && ownBack[0].written == 1794000000 &&
                                 ownBack[1].name == "debug/b \xC3\xA4.png" && ownBack[1].data == bytes &&
                                 ownBack[1].written == 1794000002 && D::zipSize(own) == ownZip.size();
            // a changed byte fails its CRC; zip's own CRC-32 against the
            // known one; ZIP64's count refused
            std::string broken = ownZip;
            broken[30 + 11] ^= 0x20;   // "abc" after the 30 bytes of its header and its name, debug/a.txt
            std::vector<D::Entry> brokenBack;
            std::string brokenWhy;
            const bool caught = !D::unzip(broken, brokenBack, brokenWhy) && brokenBack.empty() &&
                                brokenWhy.find("CRC") != std::string::npos;
            const bool crc = D::crc32("123456789") == 0xCBF43926u && D::crc32("") == 0;
            const bool counted = D::zipSize(std::vector<D::Entry>(65534, D::Entry{"x", "", 0})) == 65534u * (30 + 7 + 46 + 7) + 22 &&
                                 D::zip(std::vector<D::Entry>(65535, D::Entry{"x", "", 0})).empty() &&
                                 D::zipSize(std::vector<D::Entry>(65535, D::Entry{"x", "", 0})) == 0;
            allPassed &= check(same && flagged && emptyZip && ownSame && caught && crc && counted,
                               "the zip reads back entry by entry, byte for byte, under debug/ with the UTF-8 flag, the same "
                               "bytes for the same files; no entries make an empty zip of 22 bytes; a changed byte fails its "
                               "CRC; 65,535 entries are refused");
            if (!same || !ownSame) std::cout << "    unzip: " << why << std::endl;

            // a text over its limit: whole lines of its end, within the limit
            // also where the mask is longer than the name it hides
            std::string longText;
            for (int i = 0; longText.size() < D::WHOLE_MOST + D::WHOLE_MOST / 2; i++) {
                longText += "line " + std::to_string(i) + ": D:\\Al\\Games\\" + std::string((size_t)(i % 29), 'x') + "\n";
            }
            put("session.txt", longText);
            const D::Masks al{"C:\\Users\\Al", "Al"};
            const std::vector<D::Entry> texts = D::pick(folder, al, 0);
            bool cutWhole = !texts.empty() && texts[0].name == "session.txt";
            if (cutWhole) {
                const std::string& cut = texts[0].data;
                const std::string all = D::masked(longText, al);
                cutWhole = cut.size() <= D::WHOLE_MOST && cut.size() > D::WHOLE_MOST - 100 && all.size() > cut.size() &&
                           all.compare(all.size() - cut.size(), cut.size(), cut) == 0 &&
                           all[all.size() - cut.size() - 1] == '\n' && cut.find("\\Al\\") == std::string::npos &&
                           cut.find("\\<user>\\") != std::string::npos;
            }
            allPassed &= check(cutWhole, "a text over its limit goes as whole lines of its end, within the limit also where "
                                         "<user> is longer than the name it hides");
        }

        // ...with the rock panel's cuts (PanelKeep.h): the ten newest by the
        // file's time after the snapshots, each with its .txt masked; the
        // whole screen (panel_miss_<n>.png) stays out
        {
            namespace D = SCMiner::DebugZip;
            namespace fs = std::filesystem;
            std::error_code ec;
            const TempFolder temp("bedrock-debugzip-cuts-selftest");
            const fs::path& folder = temp.path();
            fs::create_directories(folder, ec);
            auto put = [&](const std::string& name, const std::string& bytes) { writeFile(folder / name, bytes); };
            // the home folder by this system's rules, as pick() masks it
            // (Linux: ~)
            const bool windowsRules = D::RULES_HERE == D::Rules::Windows;
            const std::string homePath =
                windowsRules ? "C:\\Users\\Mining\\AppData\\Local\\Bedrock" : "/home/mining/.local/share/bedrock";
            const std::string homeLeak = windowsRules ? "\\Mining\\" : "/mining/";
            const std::string homeMark = windowsRules ? "%USERPROFILE%" : "~/";
            const D::Masks masks = windowsRules ? D::Masks{"C:\\Users\\Mining", "Mining"} : D::Masks{"/home/mining", "mining"};
            put("session.txt", "data:    " + homePath + "\n");
            put("snapshot_20200101_100000.png", "\x89PNG " + std::string(20000, 's'));
            put("snapshot_20200101_100000.txt", "snapshot\n");
            put("panel_miss_1.png", "\x89PNG " + std::string(50000, 'w'));
            put("panel_01.png", "\x89PNG not a ring's");
            // fifteen cuts, their times in another order than their numbers:
            // the k-th of `order` k minutes old
            const std::vector<std::string> order = {"panel_3",  "panel5_2", "panel_12", "panel_1",  "panel5_1",
                                                    "panel_7",  "panel_2",  "panel_11", "panel_4",  "panel_9",
                                                    "panel5_3", "panel_5",  "panel_6",  "panel_8",  "panel_10"};
            const auto now = fs::file_time_type::clock::now();
            for (size_t k = 0; k < order.size(); k++) {
                put(order[k] + ".png", "\x89PNG " + std::string(30000, (char)('a' + k)));
                put(order[k] + ".txt", "frame 5120x1440\nkept rock 1129" + std::to_string(k) + "\nread " + homePath + "\n");
                fs::last_write_time(folder / (order[k] + ".png"), now - std::chrono::minutes(k + 1), ec);
            }
            std::vector<std::string> expected = {"session.txt", "snapshot_20200101_100000.png",
                                                 "snapshot_20200101_100000.txt"};
            for (size_t k = 0; k < 10; k++) {
                expected.push_back(order[k] + ".png");
                expected.push_back(order[k] + ".txt");
            }
            auto namesOf = [](const std::vector<D::Entry>& entries) {
                std::vector<std::string> names;
                for (const D::Entry& entry : entries) names.push_back(entry.name);
                return names;
            };
            const std::vector<D::Entry> picked = D::pick(folder, masks, SCMiner::Feedback::DEBUG_MOST);
            bool masked = true;
            for (const D::Entry& entry : picked) {
                if (entry.name.size() > 4 && entry.name.compare(entry.name.size() - 4, 4, ".txt") == 0) {
                    masked = masked && entry.data.find(homeLeak) == std::string::npos;
                }
            }
            const bool tenNewest = namesOf(picked) == expected && masked &&
                                   picked.size() > 4 && picked[4].data.find(homeMark) != std::string::npos;
            allPassed &= check(tenNewest, "a debug folder's zip takes the ten newest panel cuts after the snapshots, newest "
                                          "first by the file's time, each with its .txt masked; not the whole screen");
            if (namesOf(picked) != expected) {
                std::cout << "    picked:";
                for (const std::string& name : namesOf(picked)) std::cout << " " << name;
                std::cout << std::endl;
            }
            // ...within its limit: a cut that would take it over is left out,
            // and no older one in its place
            const size_t whole = D::zipSize(picked);
            const std::vector<D::Entry> fewer = D::pick(folder, masks, whole - 1);
            // (the texts, the snapshot and three cuts; none where fewer came)
            const std::vector<D::Entry> firstNine(picked.begin(), picked.begin() + (std::min)(picked.size(), (size_t)9));
            const std::vector<D::Entry> three =
                picked.size() >= 9 ? D::pick(folder, masks, D::zipSize(firstNine)) : std::vector<D::Entry>();
            const bool limited = namesOf(fewer) == std::vector<std::string>(expected.begin(), expected.end() - 2) &&
                                 D::zipSize(fewer) <= whole - 1 &&
                                 namesOf(three) == std::vector<std::string>(expected.begin(), expected.begin() + 9);
            allPassed &= check(limited, "...within the zip's limit: a cut that would take it over is left out, and no "
                                        "older one in its place");
        }

        // ...typed into fields the window paints itself (TextField.h)
        {
            using SCMiner::TextField;
            namespace T = SCMiner::Chars;
            TextField field(true, 12);
            for (char32_t c : std::u32string(U"Hello")) field.type(c);
            field.type(U'\r');   // Enter
            field.type(U'x');
            const bool broke = field.text() == U"Hello\nx" && field.caret() == 7;
            field.backspace();
            field.backspace();   // the x, then the line break
            const bool joined = field.text() == U"Hello" && field.caret() == 5;
            field.moveTo(1, false);
            field.moveTo(5, true);   // "ello" marked
            const bool marks = field.marked() && field.markedText() == U"ello";
            field.type(U'i');
            const bool over = field.text() == U"Hi" && !field.marked() && field.caret() == 2;
            const bool control = !field.type(0x01) && !field.type(0x7F) && field.text() == U"Hi";
            const bool filled = field.put(U"0123456789ABCDEF") && field.text() == U"Hi0123456789" && !field.type(U'z') &&
                                !field.put(U"more");
            TextField one(false, 40);
            const bool oneLine = one.put(U"a\r\nb\tc") && one.text() == U"a b c" && !one.type(U'\n') && !one.type(U'\r');
            allPassed &= check(broke && joined && marks && over && control && filled && oneLine,
                               "a typed field: Enter breaks the line and Backspace joins it again, a letter takes the "
                               "place of what is marked, and no more goes in than the field holds");

            TextField words(true, 100);
            words.set(U"rock panel, MOLE");
            words.left(false, true);
            const bool w1 = words.caret() == 12;
            words.left(false, true);
            const bool w2 = words.caret() == 10;
            words.left(false, true);
            const bool w3 = words.caret() == 5;
            words.right(true, true);
            const bool w4 = words.caret() == 10 && words.markedText() == U"panel";
            words.right(false);   // lets go of the mark at its end
            const bool w5 = words.caret() == 10 && !words.marked();
            words.markWord(7);
            const bool w6 = words.markedText() == U"panel";
            words.markWord(16);
            const bool w7 = words.markedText() == U"MOLE";
            words.moveTo(16, false);
            words.backspace(true);
            const bool w8 = words.text() == U"rock panel, ";
            const bool w9 = words.undo() && words.text() == U"rock panel, MOLE" && words.redo() &&
                            words.text() == U"rock panel, " && !words.redo();
            for (char32_t c : std::u32string(U"abc")) words.type(c);
            const bool w10 = words.text() == U"rock panel, abc" && words.undo() && words.text() == U"rock panel, ";
            words.markAll();
            const bool w11 = words.markedText() == U"rock panel, " && words.cut() && words.empty() && words.undo() &&
                             words.text() == U"rock panel, ";
            allPassed &= check(w1 && w2 && w3 && w4 && w5 && w6 && w7 && w8 && w9 && w10 && w11,
                               "a typed field's keys: the caret goes word by word, a double click marks a word, letters "
                               "typed in a row are one step back, and forward again");

            // ...and as the windows hand them on (FieldKeys.h), the same in the
            // Feedback page and in every search
            {
                using SCMiner::FieldKey;
                TextField search(false, 40);
                search.set(U"defiance tactical");
                char32_t half = 0;
                const bool all = SCMiner::fieldKey(search, 'A', false, true, nullptr) == FieldKey::Moved &&
                                 search.markFrom() == 0 && search.markTo() == search.text().size();
                // Ctrl+A comes as a character as well (U+0001): it types nothing
                const bool ctrlChar = !SCMiner::fieldChar(search, 0x01, half) && search.text() == U"defiance tactical";
                const bool replaced = SCMiner::fieldChar(search, L'h', half) && search.text() == U"h" && !search.marked();
                const bool letter = SCMiner::fieldKey(search, 'A', false, false, nullptr) == FieldKey::Other &&
                                    SCMiner::fieldKey(search, VK_ESCAPE, false, false, nullptr) == FieldKey::Other;
                search.set(U"gold ore");
                const bool keys = SCMiner::fieldKey(search, VK_HOME, true, false, nullptr) == FieldKey::Moved &&
                                  search.markedText() == U"gold ore" &&
                                  SCMiner::fieldKey(search, VK_DELETE, false, false, nullptr) == FieldKey::Edited &&
                                  search.empty() &&
                                  SCMiner::fieldKey(search, 'Z', false, true, nullptr) == FieldKey::Edited &&
                                  search.text() == U"gold ore";
                search.set(U"a");
                const bool halves = !SCMiner::fieldChar(search, 0xD83D, half) && SCMiner::fieldChar(search, 0xDE00, half) &&
                                    search.text() == U"a\U0001F600";
                allPassed &= check(all && ctrlChar && replaced && letter && keys && halves,
                                   "a search field's keys: Ctrl+A marks all of it and the next letter takes its place, "
                                   "Shift+Home marks back to the start, Delete takes it out, Ctrl+Z brings it back; a "
                                   "letter without Ctrl and Esc are the window's");
            }

            const std::string faceBytes = "a\xF0\x9F\x98\x80" "b";   // U+1F600 between two letters
            const std::u32string face = T::fromUtf8(faceBytes);
            const std::wstring wide = T::toWide(face);
            const bool one32 = face.size() == 3 && face[1] == 0x1F600 && T::toUtf8(face) == faceBytes &&
                               T::fromWide(wide) == face && wide.size() == (sizeof(wchar_t) == 2 ? 4u : 3u);
            const bool half = T::fromWide(std::wstring(1, (wchar_t)0xD83D)) == std::u32string(1, (char32_t)0xFFFD) &&
                              T::toUtf8(std::u32string(1, (char32_t)0xD83D)) == "\xEF\xBF\xBD";
            TextField two(true, 2);
            two.put(face);   // room for two of the three
            const bool counted = two.text() == face.substr(0, 2);
            two.backspace();
            allPassed &= check(one32 && half && counted && two.text() == U"a",
                               "a character beyond the Basic Multilingual Plane is one place in a typed field and on "
                               "its way to UTF-8 and back; half a surrogate pair is none");

            // the lines of a field ten letters wide, a letter one wide
            const SCMiner::TextWidth each = [](size_t from, size_t to) { return (float)(to - from); };
            const std::u32string text = U"alpha beta gamma\n\nabcdefghijkl";
            const std::vector<SCMiner::TextLine> lines = SCMiner::wrapLines(text, 10.0f, each);
            const auto is = [&](size_t k, size_t from, size_t to, bool hard) {
                return k < lines.size() && lines[k].from == from && lines[k].to == to && lines[k].hard == hard;
            };
            const bool laid = lines.size() == 5 && is(0, 0, 11, false) && is(1, 11, 16, true) && is(2, 17, 17, true) &&
                              is(3, 18, 28, false) && is(4, 28, 30, true);
            const bool carets = laid && SCMiner::lineOfCaret(lines, 11, false) == 1 && SCMiner::lineOfCaret(lines, 16, false) == 1 &&
                                SCMiner::lineOfCaret(lines, 17, false) == 2 && SCMiner::lineOfCaret(lines, 28, false) == 4 &&
                                SCMiner::lineOfCaret(lines, 28, true) == 3 && SCMiner::lineOfCaret(lines, 30, false) == 4;
            const bool ends = laid && SCMiner::lineEnd(text, lines[0]) == 10 && SCMiner::lineEnd(text, lines[1]) == 16 &&
                              SCMiner::lineEnd(text, lines[3]) == 28;
            const SCMiner::CaretX intoLine1 = [&](size_t at) { return each(lines[1].from, at); };
            const bool places = laid && SCMiner::placeAt(lines[1], 2.4f, intoLine1) == 13 &&
                                SCMiner::placeAt(lines[1], 2.6f, intoLine1) == 14 &&
                                SCMiner::placeAt(lines[1], 99.0f, intoLine1) == 16 &&
                                SCMiner::placeAt(lines[1], -3.0f, intoLine1) == 11;
            const std::vector<SCMiner::TextLine> spaces = SCMiner::wrapLines(U"aaaa      ", 5.0f, each);
            const std::vector<SCMiner::TextLine> none = SCMiner::wrapLines(U"", 5.0f, each);
            const std::vector<SCMiner::TextLine> last = SCMiner::wrapLines(U"a\n", 5.0f, each);
            const bool edges = spaces.size() == 1 && spaces[0].to == 10 && none.size() == 1 && none[0].to == 0 &&
                               last.size() == 2 && last[1].from == 2 && last[1].to == 2;
            allPassed &= check(laid && carets && ends && places && edges,
                               "a typed field's lines break behind the last word that fits and inside a word wider than "
                               "the field; the caret stands at a broken line's end or at the next one's start");
        }

        // The gadget: what the panel prints with it on, taken back
        const SCMiner::MiningGadget* sabir = SCMiner::gadgetById("shin_sabir");
        SCMiner::RockStats rock;
        rock.mass = 21470;
        rock.resistance = 56;
        rock.instability = 12.4f;
        rock.ore = "SAVRILIUM (ORE)";
        const SCMiner::RockStats printed = SCMiner::withGadget(rock, sabir);
        const SCMiner::RockStats back = SCMiner::withoutGadget(printed, sabir);
        SCMiner::RockStats iron = rock;
        iron.mass = 8000;
        iron.ore = "IRON (ORE)";
        SCMiner::GadgetOnRock on;
        on.gadget = sabir;
        on.oreWord = "Savrilium";
        const SCMiner::RockStats first = on.take(iron);          // another ore: not the rock it went on
        const bool leftAlone = !on.onView && on.mass == 0 && first.resistance == iron.resistance;
        const SCMiner::RockStats own1 = on.take(printed);        // the first of its ore: taken for it
        const bool takenBack = on.onView && std::abs(own1.resistance - 56.0f) < 0.01f &&
                               std::abs(own1.instability - 12.4f) < 0.01f;
        const SCMiner::RockStats next = on.take(iron);
        allPassed &= check(sabir && printed.resistance < 56.0f && std::abs(back.resistance - 56.0f) < 0.01f &&
                               leftAlone && takenBack && !on.onView && next.resistance == iron.resistance,
                           "a gadget on a rock: the figures the panel prints with it are taken back to the rock's "
                           "own, and any other rock is read as it stands");

        // ...and the log's lines for it
        SCMiner::GameState::Event placed, inHand, another;
        const bool p = SCMiner::GameState::parse(
            "<2026-09-12T09:08:24.458Z> [Notice] <[ActorState] Place> [ACTOR STATE][CSCActorControlAdditiveStatePlace::"
            "DoPlace] 'Somebody' [204700000001] placed 'Mining_Gadget_SHIN_Sabir_800000000101' [800000000101] on "
            "entity 'MineableRock_AsteroidLegendary_Savrilium_812345675858' [812345675858] [Team_ActorFeatures][Actor]",
            &placed);
        const bool h = SCMiner::GameState::parse(
            "<2026-09-12T09:08:52.480Z> [Notice] <AttachmentReceived> Player[Somebody] Attachment[Mining_Gadget_SHIN_"
            "Sabir_800000000101, Mining_Gadget_SHIN_Sabir, 800000000101] Status[persistent] Port[weapon_attach_hand_"
            "right] Elapsed[49.816944] [Team_CoreGameplayFeatures][Inventory]",
            &inHand);
        another = inHand;
        another.gadgetEntity = "804707040000";
        SCMiner::GameState state;
        const bool went = state.apply(placed) && state.gadgetOnRock() == "Mining_Gadget_SHIN_Sabir" &&
                          state.gadgetRock() == "MineableRock_AsteroidLegendary_Savrilium";
        const bool stays = !state.apply(another) && !state.apply(placed) && !state.gadgetOnRock().empty();
        const bool off = state.apply(inHand) && state.gadgetOnRock().empty() && state.gadgetChanges() == 2;
        allPassed &= check(p && h && inHand.gadgetInHand && went && stays && off,
                           "the log says when a gadget goes on a rock, and when that very one is back in the hand");
    }
}

}  // namespace selftest_detail
