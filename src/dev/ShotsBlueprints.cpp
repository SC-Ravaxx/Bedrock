// Shots of the Blueprints window - its list, filters, a recipe, the quality
// and the contracts - and of the Grind Planner it opens, on a made-up library
// and ranks.
#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "DevSwitch.h"
#include "AppPaths.h"
#include "MinerGUI.h"
#include "SignatureAnalyzer.h"
#include "MiningHardware.h"
#include "RefineryData.h"
#include "CraftingData.h"
#include "UexPrices.h"
#include "UexMarket.h"
#include "WhereToBuy.h"
#include "Datarunner.h"
#include "TextLineReader.h"
#include "PluginHost.h"
#include "GameFiles.h"
#include "resource.h"
#include <ctime>
#include <memory>

#include <Windows.h>
#include <opencv2/opencv.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <dwmapi.h>
#include "ShotRun.h"

namespace SCMiner::dev_detail {

void ShotRun::shootBlueprints() {
    // A library for the picture: every third blueprint owned
    {
        std::vector<std::string> stamps(SCMiner::CRAFT_BLUEPRINT_COUNT);
        for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b += 3) stamps[b] = "2026-03-11 15:54";
        gui.setOwnedBlueprints(stamps, "from the game's log");
    }
    // ...and ranks for the planner: one proven by a contract taken, one
    // counted since the wipe, one set by hand; every other outfit at the
    // bottom of its ladder. Made up, like the library.
    {
        std::vector<SCMiner::Standing> ranks;
        const int standing = SCMiner::Reputation::ladderByGuid("d31bd373-35ab-4ea4-b0a7-0ccc867ef082");
        auto add = [&](const char* outfit, int rank, long long reputation, int anchor, const char* when,
                       long long gained, int done, bool set) {
            for (int f = 0; f < SCMiner::REP_FACTION_COUNT; f++) {
                if (std::string(SCMiner::REP_FACTIONS[f].name) != outfit || standing < 0) continue;
                SCMiner::Standing s;
                s.faction = f;
                s.ladder = standing;
                s.rank = rank;
                s.reputation = reputation;
                s.anchorRank = anchor;
                s.anchorStamp = anchor >= 0 ? when : "";
                s.gained = gained;
                s.completions = done;
                s.set = set;
                s.setStamp = set ? when : "";
                s.proven = anchor;
                ranks.push_back(s);
            }
        };
        // on 5.0's Standing ladder (Jr. 350, Contractor 750, Sr. 1,650, Veteran
        // 4,800): each inside its rank, reputation = the rank it was seen at
        // plus what was gained since
        add("Citizens For Prosperity", 2, 1350, 2, "2026-03-27T16:52:00.000", 600, 12, false);
        add("Foxwell Enforcement", 3, 3750, 2, "2026-06-02T20:11:00.000", 3000, 75, false);
        add("Headhunters", 3, 2950, 3, "2026-07-01T18:40:00.000", 1300, 64, false);
        add("Shubin Interstellar", 3, 2025, -1, "2026-10-04T11:05:00.000", 375, 3, true);
        add("Bit Zeros", 1, 500, -1, "", 500, 11, false);
        gui.setRanks(ranks, true, SCMiner::Reputation::LIVE_WIPE);
    }
    gui.toggleCrafting();
    pump();
    shoot(gui.craftingHandle(), "blueprints.png", true);
    // ...in a window as short as a 1080 px screen leaves it at 125 %: the
    // lists fit themselves to it
    gui.toolHeightForShot(gui.craftingHandle(), SHORT_TOOL_H, false);
    pump();
    shoot(gui.craftingHandle(), "blueprints_short.png", true);
    gui.toolHeightForShot(gui.craftingHandle(), 0, false);
    // ...with the boxes for the game's texts ticked, and what a write said
    gui.setGameTexts(true, "in the game from its next start (written 20:31)");
    gui.setGameNames(true);
    pump();
    shoot(gui.craftingHandle(), "blueprints_game_texts.png", true);
    gui.setGameTexts(false, "");
    gui.setGameNames(false);
    // ...and one recipe opened up, which is where the sliders live
    gui.cartForShot();
    pump();
    shoot(gui.craftingHandle(), "blueprints_list.png", true);
    // ...with the station picker over the list dropped down. Two pumps: the
    // list hangs from where the box was painted, which the first paint sets.
    gui.openCartPickForShot(30);
    pump();
    pump();
    shoot(gui.craftingHandle(), "blueprints_pick.png", true);
    gui.openCartPickForShot(0);
    pump();
    gui.widestFilterForShot();
    pump();
    shoot(gui.craftingHandle(), "blueprints_filters.png", true);
    // ...and the same bar put to work: one system, one outfit, and what is
    // left of the 1,606
    gui.narrowByContractForShot();
    pump();
    shoot(gui.craftingHandle(), "blueprints_contract_filter.png", true);
    gui.openBlueprintForShot();
    pump();
    shoot(gui.craftingHandle(), "blueprint_detail.png", true);
    // ...in the short window: the recipe scrolls, at its top and at its end
    gui.toolHeightForShot(gui.craftingHandle(), SHORT_TOOL_H, false);
    pump();
    shoot(gui.craftingHandle(), "blueprint_detail_short.png", true);
    gui.toolHeightForShot(gui.craftingHandle(), SHORT_TOOL_H, true);
    pump();
    shoot(gui.craftingHandle(), "blueprint_detail_short_end.png", true);
    gui.toolHeightForShot(gui.craftingHandle(), 0, false);
    // ...and the list once more, switched to the component filter
    gui.showComponentsForShot();
    pump();
    shoot(gui.craftingHandle(), "blueprints_components.png", true);
    gui.openRecoilBlueprintForShot();
    pump();
    shoot(gui.craftingHandle(), "blueprint_recoil.png", true);
    // Avg. Q: the case a player sent (his tool says 958), then one that
    // mixes pieces and SCU - two Aphorite lenses that barely move the gun
    gui.openQualityForShot("Parallax Energy Assault Rifle", {{"Carinite", 959}, {"Gold", 916}, {"Tungsten", 964}});
    pump();
    shoot(gui.craftingHandle(), "blueprint_quality.png", true);
    // ...its calculation unfolded: Gold and Carinite share the damage
    gui.showQualityInfoForShot(true);
    pump();
    shoot(gui.craftingHandle(), "blueprint_quality_info_shared.png", true);
    gui.showQualityInfoForShot(false);
    gui.openQualityForShot("Lumin V SMG", {{"Riccite", 965}, {"Copper", 958}, {"Aphorite", 523}});
    pump();
    shoot(gui.craftingHandle(), "blueprint_quality_mixed.png", true);
    gui.showQualityInfoForShot(true);
    pump();
    shoot(gui.craftingHandle(), "blueprint_quality_info.png", true);
    gui.showQualityInfoForShot(false);
    gui.openQualityForShot("Parallax \"Shock Trooper\" Energy Assault Rifle",
                           {{"Carinite", 959}, {"Gold", 916}, {"Tungsten", 964}});
    pump();
    shoot(gui.craftingHandle(), "blueprint_quality_long.png", true);
    // ...and a quantum drive, its speed and fuel high and its Integrity low
    gui.openQualityForShot("Agni", {{"Agricium", 588}, {"Tungsten", 964}, {"Beryl", 955}});
    pump();
    shoot(gui.craftingHandle(), "blueprint_quality_qdrive.png", true);
    // ...and a power plant, whose Power Pips go by whole points: +2 and -1
    gui.openQualityForShot("Bolide", {{"Lindinium", 853}, {"Beryl", 963}, {"Ouratite", 310}});
    pump();
    shoot(gui.craftingHandle(), "blueprint_quality_pips.png", true);
    // ...the contracts that drop a recipe: the list of them, then one opened
    gui.openContractForShot(false);
    pump();
    shoot(gui.craftingHandle(), "blueprint_contracts.png", true);
    gui.openContractForShot(true);
    pump();
    shoot(gui.craftingHandle(), "blueprint_contract.png", true);
    // ...a contract that pays out of two pools: Foxwell's Orange escort run
    // in Nyx, opened from a repeater it hands out - the coolers of its
    // other pool on the card beside them
    if (gui.openCardForShot("CF-117 Bulldog Repeater", "Orange Lvl. Contract: Protect", "Nyx")) {
        pump();
        shoot(gui.craftingHandle(), "blueprint_contract_pools.png", true);
        gui.openContractForShot(true);
        pump();
    } else {
        std::cout << "[FAIL] no Orange escort contract under CF-117 Bulldog Repeater for the picture" << std::endl;
    }
    // ...and the Blueprints search finds an outfit however it is typed
    {
        const int spaced = gui.craftSearchCountForShot(L"Bit Zeros");
        const int joined = gui.craftSearchCountForShot(L"BitZeros");
        const int fox = gui.craftSearchCountForShot(L"fox");
        std::cout << (spaced > 0 && spaced == joined && fox > 0 ? "[PASS]" : "[FAIL]")
                  << " the Blueprints search finds outfits: 'Bit Zeros' " << spaced << ", 'BitZeros' " << joined
                  << ", 'fox' " << fox << std::endl;
    }
    // ...and a click on the card where another contract's row lies under it:
    // it closes the card, it does not open that contract
    {
        const int left = gui.clickUnderCardForShot();
        std::cout << (left == -1 ? "[PASS]" : "[FAIL]")
                  << " a click on the contract card closes it, the row under it stays shut ("
                  << left << ")" << std::endl;
        gui.openContractForShot(true);
        pump();
    }
    shootBlueprintHovers();
}

// What the pointer brings up: every place a material is mined at, the comb's
// hint, and what the materials' dashes mean
void ShotRun::shootBlueprintHovers() {
    const auto pointed = [&](int kind, const char* picture) {
        pump();   // the parts are where the last paint put them
        gui.hoverCraftForShot(kind);
        pump();
        shoot(gui.craftingHandle(), picture, true);
        gui.hoverCraftForShot(0);
    };
    gui.openBlueprintForShot();
    pointed(38, "blueprint_places.png");
    pointed(15, "blueprint_hint.png");
    gui.cartForShot();
    pointed(38, "blueprints_list_info.png");
}

// ...and the note behind REPEATS' info mark, under the pointer
void ShotRun::shootRepeatsNote() {
    gui.grindNoteForShot(true);
    pump();
    shoot(gui.grindHandle(), "grind_note.png", true);
    gui.grindNoteForShot(false);
    pump();
}

void ShotRun::shootGrindPlanner() {
    // ...and the planner the Blueprints window opens: what is worth grinding
    // where the player is, and how many runs it takes
    gui.openGrindForShot();
    // The notice stands in front of the planner on a fresh data folder, which
    // a shot run always is - put away first, so the list itself is in the
    // picture, and brought back for one of its own below
    gui.grindWarningForShot(false);
    pump();
    shoot(gui.grindHandle(), "grind_planner.png", true);
    shootRepeatsNote();
    // ...the finder at work: a word of a blueprint's name, the list
    // narrowed to the sets that hand it out, the first one unfolded
    gui.grindSearchForShot(L"woodland");
    pump();
    shoot(gui.grindHandle(), "grind_search.png", true);
    // ...and the planner opened from a contract card: the one set that
    // contract pays out of, its ladder unfolded
    for (int i = 0; i < SCMiner::CRAFT_SOURCE_COUNT; i++) {
        if (std::string(SCMiner::CRAFT_SOURCES[i].title) == "Reduce Outlaw's Operational Readiness") {
            gui.openGrindForSet(i);
            pump();
            shoot(gui.grindHandle(), "grind_set.png", true);
            // ...with one of its missions taken in the game, and another
            // finished two minutes ago
            {
                std::vector<SCMiner::MinerGUI::ContractNow> now;
                bool taken = false, done = false;
                for (int c = 0; c < SCMiner::REP_CONTRACT_COUNT; c++) {
                    const SCMiner::RepContract& rc = SCMiner::REP_CONTRACTS[c];
                    if (std::string(rc.key).rfind("CitizensForProsperity_", 0) != 0) continue;
                    SCMiner::MinerGUI::ContractNow one;
                    one.contract = &rc;
                    if (!taken && std::string(rc.title) == "Take Outlaws at [LOCATION] Offline") {
                        one.running = true;
                        taken = true;
                    } else if (!done && std::string(rc.title) == "Eliminate Fuel Stores") {
                        one.finishedAt = (long long)std::time(nullptr) - 130;
                        done = true;
                    } else {
                        continue;
                    }
                    now.push_back(one);
                }
                gui.setContractsNow(now);
                pump();
                shoot(gui.grindHandle(), "grind_live.png", true);
                gui.setContractsNow({});
                pump();
            }
            // ...and a set whose missions also pay out of another: the
            // Orange escort run's repeaters, with its coolers
            gui.grindSearchForShot(L"Orange Lvl. Contract: Protect");
            pump();
            shoot(gui.grindHandle(), "grind_also.png", true);
            break;
        }
    }
    gui.grindSearchForShot(L"");
    pump();
    // ...the list held to what the player is offered at their ranks
    gui.grindOpenOnlyForShot(true);
    pump();
    shoot(gui.grindHandle(), "grind_open_only.png", true);
    gui.grindOpenOnlyForShot(false);
    pump();
    // ...FROM's outfits, none picked yet
    gui.grindFromForShot({}, true);
    pump();
    shoot(gui.grindHandle(), "grind_from.png", true);
    // ...and one picked, the chips shut: its sets alone
    gui.grindFromForShot({"Headhunters"}, false);
    pump();
    shoot(gui.grindHandle(), "grind_from_picked.png", true);
    gui.grindFromForShot({}, false);
    pump();
    // The R97's pool is fed by six outfits: picked by one of them, the set
    // stays, and its rows name that outfit's missions alone
    for (const char* outfit : {"Eckhart Security", "Vaughn", "Headhunters"}) {
        const std::string wrong = gui.grindFromCheckForShot(outfit);
        std::cout << (wrong.empty() ? "[PASS]" : "[FAIL]") << " FROM " << outfit
                  << " keeps the sets it feeds, with its own missions" << (wrong.empty() ? "" : ": " + wrong)
                  << std::endl;
    }
    // ...a set of an outfit whose rank was set by hand
    for (int i = 0; i < SCMiner::CRAFT_SOURCE_COUNT; i++) {
        const SCMiner::CraftSource& src = SCMiner::CRAFT_SOURCES[i];
        if (std::string(src.faction) == "Shubin Interstellar" && src.repLadder >= 0 && src.repRank >= 3) {
            gui.openGrindForSet(i);
            pump();
            shoot(gui.grindHandle(), "grind_rank_set.png", true);
            // ...and its ranks open under its pill in the rank line, with
            // the way back to the logs
            gui.grindRankMenuForShot(i);
            pump();
            shoot(gui.grindHandle(), "grind_rank_menu.png", true);
            gui.grindRankMenuForShot(-1);
            pump();
            break;
        }
    }
    gui.grindSearchForShot(L"");
    pump();
    // ...the ranks while the logs are still being read: nothing marked
    gui.setRanks({}, false, SCMiner::Reputation::LIVE_WIPE);
    pump();
    shoot(gui.grindHandle(), "grind_reading.png", true);
    // ...and the notice that stands in front of it the first time, because
    // every number in that window rests on the library being honest
    gui.grindWarningForShot(true);
    pump();
    shoot(gui.grindHandle(), "grind_warning.png", true);
    gui.grindWarningForShot(false);
    pump();
    // ...and the window's other tab, the Database: every mission of the game
    // files, with or without blueprints - the list, and one looked up
    gui.missionsDbForShot(L"", "");
    pump();
    shoot(gui.grindHandle(), "missions_database.png", true);
    gui.missionsDbForShot(L"eradicate", "Eradicate UEE Threat");
    pump();
    shoot(gui.grindHandle(), "missions_database_open.png", true);
    gui.missionsDbForShot(L"", "");
    pump();
    gui.toggleGrind();
    pump();
    gui.toggleCrafting();
    pump();
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
