// Shots of the Ore Finder: UEX's prices (made up from a snapshot) and market,
// the ground's gems, places and the Aaron Halo's bands, the suits a place asks
// for, By place, and the player's own deals.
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

// UEX's prices for the Ore Finder's pictures: terminals and prices from a
// snapshot of UEX, each report's age counted back from now - so the
// pictures say the same whenever they are taken
static std::shared_ptr<const SCMiner::UexPrices> shotPrices(long long now) {
    struct Terminal { int id; const char* system; const char* planet; const char* moon; const char* orbit; const char* station; };
    struct Price { int terminal; const char* name; const char* commodity; int sell; int buy; int sellStock; int buyStock; double days; };
    static const Terminal terminals[] = {
        {1, "Stanton", "ArcCorp", nullptr, "ArcCorp Lagrange Point 1", "ARC-L1 Wide Forest Station"},
        {10, "Stanton", "Crusader", "Daymar", "Crusader", nullptr},
        {12, "Stanton", "ArcCorp", nullptr, "ArcCorp", nullptr},
        {18, "Stanton", "Hurston", nullptr, "Hurston", nullptr},
        {23, "Stanton", "Crusader", "Yela", "Crusader", nullptr},
        {25, "Stanton", "Hurston", nullptr, "Hurston", "Everus Harbor"},
        {28, "Stanton", "Hurston", "Aberdeen", "Hurston", nullptr},
        {34, "Stanton", "Hurston", "Aberdeen", "Hurston", nullptr},
        {35, "Stanton", "Hurston", nullptr, "Hurston", nullptr},
        {39, "Stanton", "Hurston", nullptr, "Hurston", nullptr},
        {41, "Stanton", "Hurston", "Ita", "Hurston", nullptr},
        {66, "Stanton", "MicroTech", nullptr, "MicroTech", "Port Tressler"},
        {72, "Stanton", "MicroTech", "Calliope", "MicroTech", nullptr},
        {82, "Stanton", "MicroTech", nullptr, "MicroTech", nullptr},
        {89, "Stanton", "MicroTech", nullptr, "MicroTech", nullptr},
        {90, "Stanton", "Crusader", nullptr, "Crusader", nullptr},
        {486, "Pyro", "Pyro V", nullptr, "Pyro V Lagrange Point 4", "Rod's Fuel 'N Supplies"},
        {507, "Pyro", "Pyro V", "Ignis", "Pyro V", nullptr},
        {523, "Pyro", "Pyro V", nullptr, "Pyro V Lagrange Point 5", "Rat's Nest"},
        {549, "Pyro", "Terminus", nullptr, "Pyro VI Lagrange Point 4", "Dudley & Daughters"},
        {591, "Pyro", "Terminus", nullptr, "Terminus", nullptr},
        {605, "Pyro", "Pyro IV", nullptr, "Pyro V", nullptr},
        {665, "Pyro", "Bloom", nullptr, "Bloom", nullptr},
        {778, "Nyx", nullptr, nullptr, "Delamar", nullptr},
        {802, "Nyx", nullptr, nullptr, "Stanton Gateway (Nyx system)", "Stanton Gateway (Nyx)"},
    };
    // terminal, its name, commodity, pays, asks, stock (sell), stock (buy), days since reported
    static const Price prices[] = {
        {90, "TDD Orison", "Quantainium", 170000, 0, 1, 0, 3.7},
        {10, "ArcCorp 141", "Quantainium", 170000, 0, 1, 0, 4.3},
        {591, "Canard View", "Quantainium", 170000, 0, 1, 0, 8.2},
        {605, "Fallow Field", "Quantainium", 170000, 0, 1, 0, 11.5},
        {507, "Ashland", "Quantainium", 160000, 0, 1, 0, 4.5},
        {665, "The Golden Riviera", "Quantainium", 160000, 0, 1, 0, 8.2},
        {486, "Rod's Fuel", "Laranite", 9700, 0, 1, 0, 0.4},
        {802, "Stanton Gateway (Nyx)", "Laranite", 9200, 0, 1, 0, 4.8},
        {12, "TDD Area 18", "Laranite", 9100, 0, 1, 0, 2.6},
        {549, "Dudley & Daughters", "Laranite", 9100, 0, 4, 0, 5.8},
        {89, "TDD New Babbage", "Laranite", 9000, 0, 1, 0, 3.6},
        {18, "CBD Lorville", "Laranite", 8800, 0, 1, 0, 4.4},
        {66, "Port Tressler", "Aluminum", 4500, 0, 1, 0, 2.1},
        {25, "Everus Harbor", "Aluminum", 4000, 0, 1, 0, 3.7},
        {12, "TDD Area 18", "Aluminum", 3800, 0, 1, 0, 2.6},
        {89, "TDD New Babbage", "Aluminum", 3800, 0, 1, 0, 3.6},
        {90, "TDD Orison", "Aluminum", 3800, 0, 1, 0, 3.7},
        {18, "CBD Lorville", "Aluminum", 3800, 0, 1, 0, 4.4},
        {18, "CBD Lorville", "Gold", 31000, 0, 1, 0, 6.5},
        {1, "ARC-L1", "Gold", 30000, 0, 5, 0, 2.4},
        {89, "TDD New Babbage", "Gold", 30000, 0, 5, 0, 3.6},
        {90, "TDD Orison", "Gold", 30000, 0, 4, 0, 3.7},
        {507, "Ashland", "Gold", 29000, 0, 1, 0, 4.5},
        {523, "Rat's Nest", "Gold", 29000, 0, 6, 0, 8.3},
        {23, "Deakins Research", "Stileron", 150000, 0, 1, 0, 2.0},
        {72, "Rayari Kaltag", "Stileron", 140000, 0, 1, 0, 0.5},
        {665, "The Golden Riviera", "Savrilium", 150000, 0, 1, 0, 8.2},
        {90, "TDD Orison", "Savrilium", 130000, 0, 1, 0, 3.7},
        {802, "Stanton Gateway (Nyx)", "Quantainium", 150000, 0, 1, 0, 4.8},
        {778, "Levski", "Quantainium", 140000, 0, 1, 0, 4.5},
        {41, "HDMS-Woodruff", "Aphorite", 110000, 0, 1, 0, 0.7},
        {41, "HDMS-Woodruff", "Beradom", 170000, 0, 1, 0, 0.7},
        {82, "Shubin SM0-18", "Dolivine", 160000, 0, 1, 0, 2.7},
        {41, "HDMS-Woodruff", "Feynmaline", 390000, 0, 1, 0, 0.7},
        {35, "HDMS-Oparei", "Glacosite", 120000, 0, 1, 0, 1.0},
        {41, "HDMS-Woodruff", "Hadanite", 600000, 0, 1, 0, 0.8},
        {39, "HDMS-Stanhope", "Janalite", 1800000, 0, 1, 0, 0.8},
        {12, "TDD Area 18", "Sadaryx", 500000, 0, 1, 0, 2.6},
        {28, "HDMS-Anderson", "Gold", 0, 24360, 0, 3, 2.2},
        {34, "HDMS-Norgaard", "Gold", 0, 24360, 0, 4, 2.8},
    };
    auto text = [](const char* s) { return s ? "\"" + std::string(s) + "\"" : std::string("null"); };
    std::string places = "{\"status\":\"ok\",\"data\":[";
    for (const Terminal& t : terminals) {
        if (places.back() != '[') places += ",";
        places += "{\"id\":" + std::to_string(t.id) + ",\"star_system_name\":" + text(t.system) +
                  ",\"planet_name\":" + text(t.planet) + ",\"moon_name\":" + text(t.moon) +
                  ",\"orbit_name\":" + text(t.orbit) + ",\"space_station_name\":" + text(t.station) + "}";
    }
    places += "]}";
    std::string list = "{\"status\":\"ok\",\"data\":[";
    for (const Price& p : prices) {
        if (list.back() != '[') list += ",";
        list += "{\"id_terminal\":" + std::to_string(p.terminal) + ",\"terminal_name\":" + text(p.name) +
                ",\"commodity_name\":" + text(p.commodity) + ",\"price_sell\":" + std::to_string(p.sell) +
                ",\"price_buy\":" + std::to_string(p.buy) + ",\"status_sell\":" + std::to_string(p.sellStock) +
                ",\"status_buy\":" + std::to_string(p.buyStock) +
                ",\"date_modified\":" + std::to_string(now - (long long)(p.days * 86400)) + "}";
    }
    list += "]}";
    auto out = std::make_shared<SCMiner::UexPrices>();
    std::string why;
    if (!out->read(list, places, now, why)) std::cerr << "shot prices: " << why << std::endl;
    return out;
}

namespace SCMiner::dev_detail {

void ShotRun::shootOreFinder() {
    // The Ore Finder with UEX's prices in it: where the ore sells best
    const long long shotNow = (long long)std::time(nullptr);
    gui.setUexPrices(true, shotPrices(shotNow), shotNow - 12 * 60, "");
    gui.togglePlanner();
    gui.openOreForShot();
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner.png", true);
    // ...in a window as short as a 1080 px screen leaves it at 125 %,
    // scrolled to the page's end
    gui.toolHeightForShot(gui.plannerHandle(), SHORT_TOOL_H, true);
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_short_end.png", true);
    gui.toolHeightForShot(gui.plannerHandle(), 0, false);
    // ...the ore that fetches most picked itself
    gui.openOreForShot("Quantainium");
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_prices.png", true);
    // ...from Nyx, where none of the five is: the best buyer there under them
    gui.setCurrentSystem("NYX");
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_prices_home.png", true);
    gui.setCurrentSystem("Pyro");
    // ...and the ground's two families: all their gems, each place by its
    // likeliest, a gem a line by its best buyer
    gui.openOreForShot("Hadanite");
    gui.pointInPlannerForShot(2, "Hand minables", true);
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_gems.png", true);
    gui.openOreForShot("Beradom");
    gui.pointInPlannerForShot(2, "ROC deposits", true);
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_gems_roc.png", true);
    // ...a place of theirs: what is mined there, its gems under the ship's ores
    gui.pointInPlannerForShot(10, "Pyro IV", true);
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_place_from_roc.png", true);
    // ...a family's arrow: the list of its gems over the ores, the pointer
    // on one; then that one picked, its places
    {
        gui.pointInPlannerForShot(2, "Hand minables", true);
        const bool arrow = gui.pointInPlannerForShot(13, "Hand minables", true);
        const bool listed = gui.pointInPlannerForShot(14, "Hadanite", false);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_gems_menu.png", true);
        gui.pointInPlannerForShot(14, "Hadanite", true);
        const bool shut = !gui.pointInPlannerForShot(14, "Hadanite", false);
        gui.pointInPlannerForShot(-1, "", false);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_gems_pick.png", true);
        // ...and Stanton's ROC deposits, the list under its row if it fits
        gui.pointInPlannerForShot(1, "STANTON", true);
        gui.pointInPlannerForShot(13, "ROC deposits", true);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_gems_menu_stanton.png", true);
        gui.pointInPlannerForShot(1, "ALL", true);
        pump();
        std::cout << "ore finder gems: " << (arrow ? "arrow" : "NO ARROW") << ", "
                  << (listed ? "Hadanite listed" : "HADANITE NOT LISTED") << ", "
                  << (shut ? "list shut on the pick" : "LIST STILL OPEN") << std::endl;
    }
    // ...an ore of Nyx I's own rocks in Nyx: the planet with the ground it
    // spawns on, and under the places the outposts on that ground; one of
    // granite, all in one region; then the planet's card, each ore's ground;
    // then a hand gem of its caves, under the places the outposts nearest a
    // cave
    {
        gui.pointInPlannerForShot(1, "NYX", true);
        gui.openOreForShot("Laranite");
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_nyx_ground.png", true);
        gui.openOreForShot("Hephaestanite");
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_nyx_granite.png", true);
        const bool card = gui.pointInPlannerForShot(10, "Nyx I", true);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_nyx_place.png", true);
        gui.openOreForShot("Hadanite");
        gui.pointInPlannerForShot(2, "Hand minables", true);
        gui.pointInPlannerForShot(13, "Hand minables", true);
        const bool cavesGem = gui.pointInPlannerForShot(14, "Hadanite", true);
        gui.pointInPlannerForShot(-1, "", false);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_nyx_caves.png", true);
        gui.pointInPlannerForShot(1, "ALL", true);
        gui.openOreForShot();
        pump();
        std::cout << "ore finder nyx i: " << (card ? "card opened" : "NO NYX I ROW") << ", "
                  << (cavesGem ? "Hadanite picked" : "HADANITE NOT PICKED") << std::endl;
    }
    // ...a Beryl rock in Stanton and in Nyx: its parts' quality at the values of the system's rocks - Beryl's own
    // on the old rocks, Aslarite's on those 5.0 brought (MinerGUI::rockPartQuality). The ore first: opening one
    // sets the finder to All systems
    gui.openOreForShot("Beryl");
    gui.pointInPlannerForShot(1, "STANTON", true);
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_beryl_stanton.png", true);
    gui.pointInPlannerForShot(1, "NYX", true);
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_beryl_nyx.png", true);
    gui.pointInPlannerForShot(1, "ALL", true);
    gui.openOreForShot();
    pump();
    // ...and the UEX tab: what players buy and sell Ouratite for; then a
    // ground family's gem
    gui.setUexMarket("Ouratite", shotListings("Ouratite", shotNow), shotNow - 60, "");
    {
        // ...one of them a listing the player is talking about
        auto threads = std::make_shared<SCMiner::UexThreads>();
        threads->hashByListing[3] = "shotthread";
        gui.setUexThreads(threads);
    }
    gui.openUexTabForShot("Ouratite");
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_market.png", true);
    gui.setUexMarket("Hadanite", shotListings("Hadanite", shotNow), shotNow - 60, "");
    gui.openUexTabForShot("Hand minables", "Hadanite");
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_market_gems.png", true);
    // ...and an ore with a long name, whose heading and count take two lines,
    // gone again after (the rock view would quote its buyers), and the
    // planner back on the gem it was on
    gui.setUexMarket("Quantainium", shotListings("Quantainium", shotNow), shotNow - 60, "");
    gui.openUexTabForShot("Quantainium");
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_market_long.png", true);
    gui.setUexMarket("Quantainium", std::make_shared<std::vector<SCMiner::UexListing>>(), shotNow, "");
    gui.openUexTabForShot("Hand minables", "Hadanite");
    gui.openUexTabForShot(nullptr);
    gui.setUexThreads(nullptr);
    // ...and the UEX account: what it gives and the key, then whether to send
    // refinery jobs, then on - a made-up name for UEX's answer, never the
    // player's
    {
        SCMiner::MinerGUI::UexAccount account;
        account.hasToken = true;
        gui.setUexAccount(account);
        gui.openUexCardForShot(1);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_uex_report.png", true);
        account.keyEnd = "7f3a";
        account.note = "Key saved";
        account.noteAt = shotNow - 30;
        gui.setUexAccount(account);
        gui.openUexCardForShot(3);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_uex_ask.png", true);
        account.on = true;
        account.since = shotNow - 3 * 86400;
        account.user = "DataRunner";
        account.note = "Refinery job at Levski: accepted by UEX";
        account.noteAt = shotNow - 120;
        gui.setUexAccount(account);
        gui.openUexCardForShot(1);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_uex_on.png", true);
        gui.openUexCardForShot(0);
        gui.setUexAccount(SCMiner::MinerGUI::UexAccount());
    }
    // ...and before UEX has answered, and after it could not be asked
    gui.setUexPrices(true, nullptr, 0, "");
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_prices_asking.png", true);
    gui.setUexPrices(true, nullptr, 0, "could not reach it");
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_prices_failed.png", true);
    gui.setUexPrices(true, shotPrices(shotNow), shotNow - 12 * 60, "");
    gui.openOreForShot();
    pump();
    // ...and the same window asked the other way round, from a note link
    gui.openPlaceForShot();
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_place.png", true);
    // ...and the Aaron Halo's: under its ores the way in, band by band, for
    // the route plotted from ARC-L1 to CRU-L4; the list of places to go to
    // open over it (those a route from ARC-L1 runs through the belt to); and
    // a route plotted that does not (ARC-L1 to ArcCorp), for which the
    // nearest place through band 5 stands: HUR-L5, nine bands - the route
    // passes over band 1
    gui.setRoute("ARC-L1", "CRU-L4");
    gui.openHaloForShot("", "", 0);
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_halo.png", true);
    gui.openHaloForShot("", "", 2);
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_halo_to.png", true);
    gui.setRoute("ARC-L1", "ArcCorp");
    gui.openHaloForShot("", "", 0);
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_halo_suggest.png", true);
    gui.openHaloForShot("", "", 0);
    gui.setRoute("", "");
    pump();
    // ...and a place in an ore's list under the pointer, then clicked: what
    // else is mined there, the ground's gems under the ship's ores, in the
    // system on the tabs. Then back by the ore on the left.
    {
        const std::string terminus = "Pyro VI (Terminus)";
        gui.openOreForShot("Stileron");
        gui.pointInPlannerForShot(1, "PYRO", true);
        pump();
        const bool listed = gui.pointInPlannerForShot(10, terminus, false);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_hover.png", true);
        gui.pointInPlannerForShot(10, terminus, true);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_place_gems.png", true);
        const bool opened = !gui.pointInPlannerForShot(10, terminus, false);
        gui.pointInPlannerForShot(0, "Stileron", true);
        const bool back = gui.pointInPlannerForShot(10, terminus, false);
        gui.pointInPlannerForShot(-1, "", false);
        pump();
        std::cout << "ore finder place: " << (listed ? "listed" : "NOT LISTED") << ", "
                  << (opened ? "its card opened" : "CARD NOT OPENED") << ", "
                  << (back ? "back by the ore" : "NOT BACK") << std::endl;
        // ...and a gem of the place clicked: the places of that gem, in the
        // system on the tabs (before kind 11, the family's list)
        gui.pointInPlannerForShot(10, terminus, true);
        pump();
        if (!gui.pointInPlannerForShot(11, "Feynmaline", true)) gui.pointInPlannerForShot(2, "ROC deposits", true);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_place_gem_pick.png", true);
        // ...and a place whose name leaves no room beside it for how many
        gui.openOreForShot("Savrilium");
        gui.pointInPlannerForShot(10, "Breaker Stations Large Geode", true);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_place_long.png", true);
    }
    // ...and an ore with the longest rows there are: Lagrange C names five
    // points, the Pyro belt a sentence. Their small words take a second
    // line rather than running under the figure.
    gui.openOreForShot("Aluminium");
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_long.png", true);
    // ...and the places whose surface asks for a suit: Feynmaline's, three
    // hot and Terminus cold; then Aberdeen's card
    gui.openOreForShot("Feynmaline");
    pump();
    if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_suits.png", true);
    {
        const bool listed = gui.pointInPlannerForShot(10, "Aberdeen", true);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_place_suit.png", true);
        std::cout << "ore finder suits: " << (listed ? "Aberdeen's card" : "ABERDEEN NOT LISTED") << std::endl;
    }
    // ...and the left column turned round, By place: on the player's own
    // system with the place they are at picked (Stanton, Daymar); over all
    // systems, longer than the column - the pick in view, then the wheel at
    // the list's end; Nyx's few; and opened again after the player has
    // moved on to Pyro IV, on there. Then back on the list of ores, and the
    // player back at Monox.
    {
        gui.setCurrentSystem("Stanton");
        gui.setPlace("Stanton - Daymar", "Daymar");
        const bool tab = gui.pointInPlannerForShot(18, "place", true);
        gui.pointInPlannerForShot(-1, "", false);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_by_place.png", true);
        const bool stanton = gui.plannerSystemForShot() == "STANTON" && gui.plannerPlaceForShot() == "Daymar" &&
                             !gui.pointInPlannerForShot(17, "Pyro IV", false);
        gui.pointInPlannerForShot(1, "ALL", true);
        const bool allTop = gui.pointInPlannerForShot(17, "Daymar", false) &&
                            !gui.pointInPlannerForShot(17, "Keeger Belt", false);
        gui.pointInPlannerForShot(-1, "", false);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_by_place_all.png", true);
        gui.wheelPlannerForShot(true, -20);
        const bool allEnd = gui.plannerPlaceScrollForShot() > 0 &&
                            gui.pointInPlannerForShot(17, "Keeger Belt", false) &&
                            !gui.pointInPlannerForShot(17, "Hurston", false);
        gui.pointInPlannerForShot(-1, "", false);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_by_place_all_end.png", true);
        // ...the wheel over the card leaves the list where it is
        const int before = gui.plannerPlaceScrollForShot();
        gui.wheelPlannerForShot(false, 3);
        const bool cardWheel = gui.plannerPlaceScrollForShot() == before;
        gui.pointInPlannerForShot(17, "Keeger Belt", true);
        gui.pointInPlannerForShot(1, "NYX", true);
        gui.pointInPlannerForShot(-1, "", false);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_by_place_nyx.png", true);
        const bool nyx = gui.plannerPlaceForShot() == "Keeger Belt";
        // shut and opened again where nothing has changed: Nyx stays
        gui.togglePlanner();
        gui.togglePlanner();
        const bool kept = gui.plannerSystemForShot() == "NYX" && gui.plannerPlaceForShot() == "Keeger Belt";
        // ...and after the player has moved on
        gui.togglePlanner();
        gui.setCurrentSystem("Pyro");
        gui.setPlace("Pyro - Pyro IV", "Pyro IV");
        gui.togglePlanner();
        gui.pointInPlannerForShot(-1, "", false);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_by_place_moved.png", true);
        const bool moved = gui.plannerSystemForShot() == "PYRO" && gui.plannerPlaceForShot() == "Pyro IV";
        // ...an ore of the place's card: its places, the list of places
        // staying beside them; its tab back on the place
        gui.pointInPlannerForShot(0, "Stileron", true);
        const bool oreCard = gui.plannerPlaceForShot().empty() && gui.pointInPlannerForShot(17, "Pyro IV", false);
        gui.pointInPlannerForShot(18, "place", true);
        const bool backOnPlace = gui.plannerPlaceForShot() == "Pyro IV";
        gui.pointInPlannerForShot(18, "ore", true);
        const bool ores = gui.pointInPlannerForShot(0, "Laranite", false) &&
                          !gui.pointInPlannerForShot(17, "Pyro IV", false);
        gui.pointInPlannerForShot(1, "ALL", true);
        gui.pointInPlannerForShot(-1, "", false);
        gui.setPlace("Pyro - Monox", analyzer.placeFilter());
        pump();
        std::cout << "ore finder by place: " << (tab ? "tab" : "NO TAB") << ", "
                  << (stanton ? "Stanton and Daymar picked" : "NOT ON STANTON/DAYMAR") << ", "
                  << (allTop ? "all with Daymar in view" : "ALL NOT ON DAYMAR") << ", "
                  << (allEnd ? "wheel to the end" : "WHEEL DID NOT SCROLL") << ", "
                  << (cardWheel ? "card's wheel apart" : "CARD'S WHEEL MOVED THE LIST") << ", "
                  << (nyx ? "Nyx keeps the pick" : "NYX LOST THE PICK") << ", "
                  << (kept ? "kept when reopened" : "NOT KEPT ON REOPENING") << ", "
                  << (moved ? "moved on to Pyro IV" : "NOT ON PYRO IV AFTER MOVING") << ", "
                  << (oreCard ? "ore card unmarked" : "ORE CARD MARKED A PLACE") << ", "
                  << (backOnPlace ? "tab back on the place" : "TAB NOT BACK ON THE PLACE") << ", "
                  << (ores ? "back to ores" : "NOT BACK TO ORES") << std::endl;
    }
    // ...and an ore the player has traded: their own deals under what a rock
    // of it holds - bought refined for a recipe, sold as it came out of the
    // rock; a request the shop refused is not among them
    {
        std::vector<SCMiner::Trade> trades;
        auto deal = [&](const char* stamp, bool sold, const char* resource, double scu, double total, const char* shop,
                        const char* place, bool refused = false) {
            SCMiner::Trade t;
            t.stamp = stamp;
            t.sold = sold;
            t.resource = resource;
            t.scu = scu;
            t.total = total;
            t.shop = shop;
            t.place = place;
            t.refused = refused;
            trades.push_back(t);
        };
        const char* gold = "21825507-7923-4683-9bf3-9cfe316940e3";
        deal("2026-06-28T17:21:48.000", false, gold, 5, 144638, "SCShop_Admin_lt_base_g", "HUR-L1 Green Glade Station");
        deal("2026-06-28T17:49:24.000", false, gold, 50, 1377500, "SCShop_ht_delta_shubin_m_store", "Shubin Mining Facility SMO-18");
        deal("2026-09-30T19:02:11.000", true, gold, 12.4, 301320, "SCShop_Admin_lt_base_g", "", true);
        deal("2026-09-30T19:02:40.000", true, gold, 12.4, 301320, "SCShop_Admin_lt_base_g", "");
        gui.setTrades(trades);
        gui.openOreForShot("Gold");
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_deals.png", true);
        // ...and the page's end, where the deals stand on a page longer than the window
        gui.toolHeightForShot(gui.plannerHandle(), 0, true);
        pump();
        if (gui.plannerHandle()) shoot(gui.plannerHandle(), "planner_deals_end.png", true);
        gui.toolHeightForShot(gui.plannerHandle(), 0, false);
        gui.setTrades({});
    }
    gui.togglePlanner();
    pump();
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
