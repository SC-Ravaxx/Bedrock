// Shots of the Refinery window: the table empty and with a hold, the
// workloads, the method list, an amount typed and the work orders read off a
// terminal.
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

void ShotRun::shootRefinery() {
    // ...the refinery table, empty and then with a hold in it
    gui.toggleRefinery();
    pump();
    shoot(gui.refineryHandle(), "refinery.png", true);
    gui.pickForShot();
    pump();
    shoot(gui.refineryHandle(), "refinery_hold.png", true);
    // ...with the refineries' workloads beside them, as the player and the
    // service saw them, and the box that shares them ticked
    {
        const long long now = (long long)std::time(nullptr);
        std::map<std::string, SCMiner::MinerGUI::RefineryWorkload> seen;
        seen["Checkmate"] = {103, 1, now - 40, 1, true};
        seen["Levski"] = {42804, 3, now - 26 * 60, 3, false};
        seen["Pyro Gateway (Nyx)"] = {96, 0, now - 3 * 3600, 2, false};
        seen["Orbituary"] = {148, 2, now - 7 * 60, 2, false};
        seen["HUR-L1 Green Glade Station"] = {-1, 1, now - 12 * 60, 1, false};
        // ...and readings hours and a day old, which keep their colour
        seen["ARC-L1 Wide Forest Station"] = {299, 2, now - 6 * 3600, 1, false};
        seen["Ruin Station"] = {90, 0, now - 22 * 3600, 1, false};
        gui.setRefineryWorkloads(seen);
        gui.setRefineryShare(true, true);
        pump();
        shoot(gui.refineryHandle(), "refinery_workloads.png", true);
        // ...sorted by price instead: the lowest surcharge first, then the
        // fewest aUEC per SCU refined - a capacity read alone counts by its
        // step - and the same with nothing ticked
        seen["MIC-L5 Modern Icarus Station"] = {62, 0, now - 50 * 60, 1, false};
        seen["Stanton Gateway (Nyx)"] = {30, -1, now - 5 * 60, 1, false};
        seen["CRU-L1 Ambitious Dream Station"] = {304, -1, now - 2 * 3600, 1, false};
        gui.setRefineryWorkloads(seen);
        gui.setRefineryCheapestForShot(true);
        pump();
        shoot(gui.refineryHandle(), "refinery_cheapest.png", true);
        gui.pickForShot(false);
        pump();
        shoot(gui.refineryHandle(), "refinery_cheapest_empty.png", true);
        gui.pickForShot();
        gui.setRefineryCheapestForShot(false);
        gui.setRefineryWorkloads({});
        gui.setRefineryShare(false, false);
    }
    // ...and the method dropped down, all nine with their factors
    gui.openMethodForShot();
    pump();
    shoot(gui.refineryHandle(), "refinery_method.png", true);
    SendMessageW(gui.refineryHandle(), WM_KEYDOWN, VK_ESCAPE, 0);
    pump();
    // ...and an amount being typed. A hold is hardly ever a round number
    // of SCU, so the figure takes digits; these two shots go through the
    // window's own click and key handlers, so a picture showing "1.47_"
    // and then "1.47 SCU" is the feature working, not a mock of it.
    {
        int quantainium = -1;
        for (int i = 0; i < SCMiner::REFINERY_MATERIAL_COUNT; i++) {
            if (std::strcmp(SCMiner::REFINERY_MATERIALS[i], "Quantainium (Raw)") == 0) {
                quantainium = i;
                break;
            }
        }
        if (quantainium >= 0 && gui.typeAmountForShot(quantainium, L"1.47")) {
            pump();
            shoot(gui.refineryHandle(), "refinery_typing.png", true);
            SendMessageW(gui.refineryHandle(), WM_KEYDOWN, VK_RETURN, 0);
            pump();
            shoot(gui.refineryHandle(), "refinery_typed.png", true);
        } else {
            std::cout << "refinery_typing: no amount field to type into" << std::endl;
        }
    }
    // ...and the work orders read off a refinery's terminal: none yet, then
    // three - one done, one running, one whose quote was not seen
    if (gui.refineryHandle()) {
        gui.showRefineryOrdersForShot(true);
        pump();
        shoot(gui.refineryHandle(), "refinery_orders_none.png", true);
        const long long now = (long long)std::time(nullptr);
        std::vector<SCMiner::RefineryOrder> orders(3);
        orders[0].station = "Levski";
        orders[0].number = 2;
        orders[0].parts = {{"Iron (Ore)", 325, 114}};
        orders[0].method = "Pyrometric Chromalysis";
        orders[0].cost = 94;
        orders[0].seconds = 211;
        orders[0].placed = now - 300;
        orders[0].due = now - 89;
        orders[0].seen = now - 290;
        orders[1].station = "Levski";
        orders[1].number = 1;
        orders[1].parts = {{"Iron (Ore)", 874, 235}};
        orders[1].method = "Pyrometric Chromalysis";
        orders[1].cost = 194;
        orders[1].seconds = 442;
        orders[1].placed = now - 80;
        orders[1].due = now + 362;
        orders[1].seen = now - 70;
        orders[2].station = "Checkmate";
        orders[2].number = 1;
        orders[2].parts = {{"Quantainium (Raw)", 612, 312}, {"Gold (Ore)", 553, 41}};
        orders[2].due = now + 2 * 3600 + 14 * 60;
        orders[2].seen = now - 1800;
        // ...and one first read COMPLETED: done before anyone looked
        SCMiner::RefineryOrder found;
        found.station = "Pyro Gateway";
        found.number = 1;
        found.parts = {{"Torite (Ore)", 262, 134}};
        found.due = now - 600;
        found.seen = now - 600;
        found.completed = now - 600;
        orders.push_back(found);
        gui.setRefineryOrders(orders);
        pump();
        shoot(gui.refineryHandle(), "refinery_orders.png", true);
        // ...the cards the pointer opens: what the info mark holds and what a ready order keeps behind its panel,
        // at places of the 760 px page
        {
            RECT rc{};
            GetClientRect(gui.refineryHandle(), &rc);
            const float s = rc.right / 760.0f;
            const struct { const char* picture; float x, y; } rests[] = {{"refinery_orders_info.png", 736, 109},
                                                                        {"refinery_orders_hover.png", 420, 175}};
            for (const auto& rest : rests) {
                SendMessageW(gui.refineryHandle(), WM_MOUSEMOVE, 0, MAKELPARAM((int)(rest.x * s), (int)(rest.y * s)));
                pump();
                shoot(gui.refineryHandle(), rest.picture, true);
            }
            SendMessageW(gui.refineryHandle(), WM_MOUSELEAVE, 0, 0);
            pump();
        }
        // ...the calendar code of a running one unfolded for the phone, by
        // clicks on the buttons: the one at Levski, then the one at Checkmate,
        // which folds the first - one at a time - and once more, which folds it.
        // A panel pushed off the page is wheeled to first.
        auto openWheeled = [&](int index) {
            for (int notch = 0; notch < 4; notch++) {
                if (gui.openRefineryCalendarForShot(index)) return true;
                SendMessageW(gui.refineryHandle(), WM_MOUSEWHEEL, MAKEWPARAM(0, (WORD)(-WHEEL_DELTA)), 0);
                pump();
            }
            return false;
        };
        {
            const bool first = gui.openRefineryCalendarForShot(1);
            pump();
            const bool second = openWheeled(2);
            pump();
            if (second) shoot(gui.refineryHandle(), "refinery_orders_qr.png", true);
            const bool folded = !gui.openRefineryCalendarForShot(2);
            pump();
            std::cout << "refinery calendar code: " << (first ? "unfolded" : "NOT UNFOLDED") << ", "
                      << (second ? "the other unfolded instead" : "NOT UNFOLDED") << ", "
                      << (folded ? "folded" : "NOT FOLDED") << std::endl;
        }
        // ...where the box in the header still takes a click: along its row
        // from the right edge in, until it answers
        {
            bool answered = false, nowOn = true;
            gui.setRefineryShare(true, true);
            gui.setRefineryShareCallback([&](bool on) { answered = true; nowOn = on; });
            pump();
            RECT rc{};
            GetClientRect(gui.refineryHandle(), &rc);
            for (int x = rc.right - 4; x > rc.right / 2 && !answered; x -= 6) {
                SendMessageW(gui.refineryHandle(), WM_LBUTTONDOWN, 0, MAKELPARAM(x, 28));
            }
            pump();
            std::cout << "refinery share box over the work orders: "
                      << (answered ? (nowOn ? "clicked, on" : "clicked, off") : "NO ANSWER") << std::endl;
            gui.setRefineryShareCallback(nullptr);
            gui.setRefineryShare(false, false);
            pump();
        }
        // ...and the main window's Refinery button with the finished ones
        // counted on it: three of the four done
        orders[1].due = now - 30;
        gui.setRefineryOrders(orders);
        pump();
        shoot(gui.windowHandle(), "main_refinery_done.png");
        // ...two running at one station read under the same number, as at
        // Checkmate on 8 November 2026: the first one's Calendar unfolds the
        // code under the first, not the other
        {
            std::vector<SCMiner::RefineryOrder> two(2);
            two[0].station = "Checkmate";
            two[0].number = 2;
            two[0].parts = {{"Stileron (Ore)", 747, 253}};
            two[0].method = "Pyrometric Chromalysis";
            two[0].cost = 10474;
            two[0].seconds = 1854;
            two[0].placed = now - 31 * 60;
            two[0].due = now + 30 * 60;
            two[0].seen = now - 30 * 60;
            two[1].station = "Checkmate";
            two[1].number = 2;
            two[1].parts = {{"Stileron (Ore)", 330, 2662}, {"Stileron (Ore)", 517, 279}, {"Stileron (Ore)", 681, 275}};
            two[1].method = "Pyrometric Chromalysis";
            two[1].cost = 133210;
            two[1].seconds = 15240;
            two[1].placed = now - 31 * 60 - 26;
            two[1].due = now + 4 * 3600 + 12 * 60;
            two[1].seen = now - 30 * 60;
            gui.setRefineryOrders(two);
            pump();
            const bool first = gui.openRefineryCalendarForShot(0);
            pump();
            shoot(gui.refineryHandle(), "refinery_orders_qr_same_number.png", true);
            const bool other = gui.openRefineryCalendarForShot(1);
            pump();
            std::cout << "refinery calendar code, two under one number: "
                      << (first ? "the first's under the first" : "NOT UNDER THE FIRST") << ", "
                      << (other ? "then the other's under the other" : "NOT UNDER THE OTHER") << std::endl;
            gui.openRefineryCalendarForShot(1);
            pump();
        }
        // ...orders of up to six parts, as quotes shared on 9 November 2026
        // had them: a row for each part, the best quality first, and the
        // calendar code under the last one's rows
        {
            std::vector<SCMiner::RefineryOrder> many(4);
            many[0].station = "MIC-L5 Modern Icarus Station";
            many[0].number = 1;
            many[0].parts = {{"Riccite (Ore)", 325, 94}, {"Riccite (Ore)", 671, 14}, {"Aluminum (Ore)", 783, 18},
                             {"Aslarite (Raw)", 287, 89}, {"Aslarite (Raw)", 602, 7}, {"Agricium (Ore)", 588, 7}};
            many[0].method = "Ferron Exchange";
            many[0].cost = 1165;
            many[0].seconds = 3312;
            many[0].placed = now - 3312 - 25 * 60;
            many[0].due = many[0].placed + 3312;
            many[0].seen = many[0].placed + 5;
            many[1].station = "MIC-L5 Modern Icarus Station";
            many[1].number = 2;
            many[1].parts = {{"Titanium (Ore)", 295, 210}, {"Titanium (Ore)", 784, 348}};
            many[1].method = "Pyrometric Chromalysis";
            many[1].cost = 1335;
            many[1].seconds = 3524;
            many[1].placed = now - 15 * 60;
            many[1].due = many[1].placed + 3524;
            many[1].seen = many[1].placed + 5;
            many[2].station = "Levski";
            many[2].number = 1;
            many[2].parts = {{"Lindinium (Ore)", 305, 568}, {"Lindinium (Ore)", 618, 122}, {"Tungsten (Ore)", 662, 80},
                             {"Savrilium (Ore)", 322, 446}, {"Savrilium (Ore)", 580, 100}};
            many[2].method = "Dinyx Solventation";
            many[2].cost = 9664;
            many[2].seconds = 48060;
            many[2].placed = now - 3600;
            many[2].due = many[2].placed + 48060;
            many[2].seen = many[2].placed + 5;
            many[3].station = "ARC-L1 Wide Forest Station";
            many[3].number = 1;
            many[3].parts = {{"Iron (Ore)", 325, 375}, {"Iron (Ore)", 874, 268},
                             {"Quantainium (Raw)", 344, 887}, {"Quantainium (Raw)", 514, 131},
                             {"Laranite (Raw)", 298, 724}, {"Laranite (Raw)", 858, 166}};
            many[3].method = "Dinyx Solventation";
            many[3].cost = 12938;
            many[3].seconds = 49920;
            many[3].placed = now - 600;
            many[3].due = many[3].placed + 49920;
            many[3].seen = many[3].placed + 5;
            gui.setRefineryOrders(many);
            pump();
            shoot(gui.refineryHandle(), "refinery_orders_parts.png", true);
            const bool unfolded = openWheeled(3);
            pump();
            if (unfolded) shoot(gui.refineryHandle(), "refinery_orders_parts_qr.png", true);
            gui.openRefineryCalendarForShot(3);
            pump();
        }
        gui.setRefineryOrders({});
        gui.showRefineryOrdersForShot(false);
        pump();
    }
    // ...and one ore alone, each station's percent under its yield, green at
    // the best to red at the worst: a player's Corundum (3 December 2026),
    // +8 % at Levski down to -9 % at ARC-L4
    gui.pickOreForShot("Corundum (Raw)", 1.0f);
    pump();
    shoot(gui.refineryHandle(), "refinery_percent.png", true);
    gui.pickForShot();
    gui.toggleRefinery();
    pump();
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
