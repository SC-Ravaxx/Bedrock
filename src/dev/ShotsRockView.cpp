// Shots of the rock view and the cards around it: rocks held and not, the
// turret, the composition, the compact overlay's rock, the loadout card, the
// Gear page with UEX's shops (made up from a snapshot) and the ship list.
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

// UEX's shops of the mining gear for the Gear page's pictures: items_prices
// of categories 28 (gadgets), 29 (laser heads) and 30 (modules) as UEX
// answered on 8 November 2026, cut down to the items Bedrock knows - the
// terminals once, then each item with its shops as "terminal:price" pairs -
// and read back through UexShops::read, the way the app reads the answer
struct ShotTerminal {
    const char* terminal;
    const char* system;
    const char* planet;
    const char* orbit;
    const char* moon;
    const char* station;
    const char* city;
    const char* outpost;
};
struct ShotGear {
    int category;
    const char* item;
    const char* shops;
};
static const ShotTerminal SHOT_TERMINALS[] = {
    {"Dumper's Depot - Area 18", "Stanton", "ArcCorp", "ArcCorp", nullptr, nullptr, "Area 18", nullptr},
    {"Shubin Interstellar - Commons - New Babbage", "Stanton", "MicroTech", "MicroTech", nullptr, nullptr, "New Babbage", nullptr},
    {"Tammany and Sons - Metro Center - Lorville", "Stanton", "Hurston", "Hurston", nullptr, nullptr, "Lorville", nullptr},
    {"Refinery Shop - ARC-L1", "Stanton", "ArcCorp", "ArcCorp Lagrange Point 1", nullptr, "ARC-L1 Wide Forest Station", nullptr, nullptr},
    {"Refinery Shop - ARC-L2", "Stanton", "ArcCorp", "ArcCorp Lagrange Point 2", nullptr, "ARC-L2 Lively Pathway Station", nullptr, nullptr},
    {"Refinery Shop - ARC-L4", "Stanton", "ArcCorp", "ArcCorp Lagrange Point 4", nullptr, "ARC-L4 Faint Glen Station", nullptr, nullptr},
    {"Refinery Shop - MIC-L2", "Stanton", "MicroTech", "microTech Lagrange Point 2", nullptr, "MIC-L2 Long Forest Station", nullptr, nullptr},
    {"Refinery Shop - MIC-L1", "Stanton", "MicroTech", "microTech Lagrange Point 1", nullptr, "MIC-L1 Shallow Frontier Station", nullptr, nullptr},
    {"Refinery Shop - MIC-L5", "Stanton", "MicroTech", "microTech Lagrange Point 5", nullptr, "MIC-L5 Modern Icarus Station", nullptr, nullptr},
    {"Refinery Shop - Terra Gateway (Stanton)", "Stanton", nullptr, "Terra Gateway (Stanton system)", nullptr, "Terra Gateway (Stanton)", nullptr, nullptr},
    {"Refinery Shop - HUR-L1", "Stanton", "Hurston", "Hurston Lagrange Point 1", nullptr, "HUR-L1 Green Glade Station", nullptr, nullptr},
    {"Refinery Shop - CRU-L1", "Stanton", "Crusader", "Crusader Lagrange Point 1", nullptr, "CRU-L1 Ambitious Dream Station", nullptr, nullptr},
    {"Refinery Shop - HUR-L2", "Stanton", "Hurston", "Hurston Lagrange Point 2", nullptr, "HUR-L2 Faithful Dream Station", nullptr, nullptr},
    {"Refinery Shop - Pyro Gateway (Stanton)", "Stanton", nullptr, "Pyro Gateway (Stanton system)", nullptr, "Pyro Gateway (Stanton)", nullptr, nullptr},
    {"Dumper's Depot - GrimHEX", "Stanton", "Crusader", "Crusader", "Yela", "Green Imperial Housing Exchange", nullptr, nullptr},
    {"Refinery Shop - Nyx Gateway (Stanton)", "Stanton", nullptr, "Nyx Gateway (Stanton system)", nullptr, "Nyx Gateway (Stanton)", nullptr, nullptr},
    {"Refinery Shop - Ruin Station", "Pyro", "Terminus", "Terminus", nullptr, "Ruin Station", nullptr, nullptr},
    {"Refinery Shop - Checkmate", "Pyro", "Monox", "Monox Lagrange Point 4", nullptr, "Checkmate Station", nullptr, nullptr},
    {"Refinery Shop - Orbituary", "Pyro", "Bloom", "Bloom", nullptr, "Orbituary", nullptr, nullptr},
    {"Shop Terminal - Yang's Place", "Pyro", "Monox", "Monox", nullptr, nullptr, nullptr, "Yang's Place"},
    {"Shop Terminal - Ostler's Claim", "Pyro", "Monox", "Monox", nullptr, nullptr, nullptr, "Ostler's Claim"},
    {"Shop Terminal - Bueno Ravine", "Pyro", "Bloom", "Bloom", nullptr, nullptr, nullptr, "Bueno Ravine"},
    {"Refinery Shop - Stanton Gateway (Pyro)", "Pyro", nullptr, "Stanton Gateway (Pyro system)", nullptr, "Stanton Gateway (Pyro)", nullptr, nullptr},
    {"Shop Terminal - Carver's Ridge", "Pyro", "Bloom", "Bloom", nullptr, nullptr, nullptr, "Carver's Ridge"},
    {"Shop Terminal - Stag's Rut", "Pyro", "Pyro I", "Pyro I", nullptr, nullptr, nullptr, "Stag's Rut"},
    {"Tools & Supplies - Levski", "Nyx", nullptr, "Delamar", nullptr, nullptr, "Levski", nullptr},
    {"Refinery Shop - Levski", "Nyx", nullptr, "Delamar", nullptr, nullptr, "Levski", nullptr},
    {"Refinery Shop - Stanton Gateway (Nyx)", "Nyx", nullptr, "Stanton Gateway (Nyx system)", nullptr, "Stanton Gateway (Nyx)", nullptr, nullptr},
    {"Refinery Shop - Pyro Gateway (Nyx)", "Nyx", nullptr, "Pyro Gateway (Nyx system)", nullptr, "Pyro Gateway (Nyx)", nullptr, nullptr},
    {"Refinery Shop - Nyx Gateway (Pyro)", "Pyro", nullptr, "Nyx Gateway (Pyro system)", nullptr, "Nyx Gateway (Pyro)", nullptr, nullptr},
    {"Tools & Supplies - People's Service Station Alpha", "Nyx", nullptr, "People's Service Station Alpha", nullptr, "People's Service Station Alpha", nullptr, nullptr},
    {"Tools & Supplies - People's Service Station Theta", "Nyx", nullptr, "People's Service Station Theta", nullptr, "People's Service Station Theta", nullptr, nullptr},
    {"Tools & Supplies - People's Service Station Lambda", "Nyx", nullptr, "People's Service Station Lambda", nullptr, "People's Service Station Lambda", nullptr, nullptr},
    {"Tools & Supplies - People's Service Station Delta", "Nyx", nullptr, "People's Service Station Delta", nullptr, "People's Service Station Delta", nullptr, nullptr},
};
static const ShotGear SHOT_GEAR[] = {
    {28, "BoreMax", "25:12750 26:12750 30:12750 31:12750 32:12750 33:12750"},
    {28, "Okunis",
     "1:23250 3:23250 4:23250 6:23250 7:23250 9:23250 10:23250 13:22088 15:23250 18:23250 22:23250 "
     "26:23250 27:23250 28:23250 29:23250"},
    {28, "OptiMax",
     "1:27625 4:27625 5:27625 9:27265 11:27625 12:27625 13:26244 15:27625 16:27625 17:27625 25:27625 "
     "28:27625 30:27625 31:27625 32:27625 33:27625"},
    {28, "Sabir",
     "0:13815 1:13815 2:13125 3:13815 4:13815 5:13815 6:13815 7:13815 8:13815 9:13815 10:13815 11:13815 "
     "12:13815 13:13125 14:13815 15:13815 16:13815 18:13815 19:13815 20:13815 21:13815 22:13815 23:13815 "
     "24:13815 25:13815 26:13815 27:13815 28:13815 29:13815 30:13815 31:13815 32:13815 33:13815"},
    {28, "Stalwart", "26:20190"},
    {28, "Waveshift",
     "0:19125 2:18169 6:19125 8:19125 11:19125 12:19125 14:19125 16:19125 17:19125 19:19125 20:19125 "
     "21:19125 23:19125 24:19125"},
    {29, "Arbor MH1 Mining Laser", "0:11363 1:11363 2:10795 7:11363 11:11363 14:11363"},
    {29, "Arbor MH2 Mining Laser", "1:21450 2:20378 5:21450 8:21450 14:21450"},
    {29, "Helix I Mining Laser",
     "0:58000 1:58000 2:55100 4:58000 6:58000 7:58000 9:58000 11:58000 12:58000 13:55100 14:58000 15:58000 "
     "16:58000 28:58000"},
    {29, "Helix II Mining Laser",
     "0:108000 1:108000 2:102600 6:108000 7:108000 8:108000 10:108000 11:108000 18:108000 22:108000 "
     "26:108000 27:108000 29:108000"},
    {29, "Hofstede-S1 Mining Laser", "0:12750 1:12750 2:12113 8:12750 10:12750 11:12750 17:12750 26:12750 27:12750"},
    {29, "Hofstede-S2 Mining Laser",
     "1:22750 2:21613 3:22750 4:22750 5:22750 6:22750 7:22750 9:22750 12:22750 13:21613 14:22750 15:22750 "
     "16:22750 28:22750"},
    {29, "Impact I Mining Laser", "0:57750 1:57750 2:54863 3:57750 8:57750 14:57750 16:57750"},
    {29, "Impact II Mining Laser",
     "0:57750 1:57750 2:54863 4:57750 5:57750 9:57750 10:57750 11:57750 12:57750 13:54863 15:57750 "
     "17:57750 26:57750 27:57750 28:57750"},
    {29, "Klein-S1 Mining Laser", "1:10150 26:10150"},
    {29, "Klein-S2 Mining Laser", "1:20150 26:20150"},
    {29, "Lancet MH1 Mining Laser",
     "1:23500 2:22325 3:23500 4:23500 5:23500 6:23500 7:23500 9:23500 11:23500 12:23500 13:22325 15:23500 "
     "16:23500 18:23500 22:23500 28:23500 29:23500"},
    {29, "Lancet MH2 Mining Laser",
     "0:94000 1:94000 2:89300 7:94000 8:94000 10:94000 14:94000 18:94000 22:94000 26:94000 27:94000 "
     "29:94000"},
    {30, "Brandt Module", "1:2250 2:2138 3:2250 11:2250 16:2250 17:2250 18:2250 22:2250 29:2250"},
    {30, "FLTR Module",
     "3:6000 4:6000 5:6000 6:6000 7:6000 8:6000 9:6000 11:6000 13:5700 15:6000 16:6000 17:6000 28:6000"},
    {30, "FLTR-L Module",
     "1:18000 4:18000 8:18000 9:18000 11:18000 12:18000 13:17100 15:18000 18:18000 22:18000 28:18000 "
     "29:18000"},
    {30, "FLTR-XL Module",
     "1:60000 3:60000 4:60000 5:60000 6:60000 7:60000 9:60000 10:60000 13:57000 15:60000 16:60000 26:60000 "
     "27:60000 28:60000"},
    {30, "Focus II Module",
     "1:12000 3:12000 4:12000 5:12000 6:12000 9:12000 10:12000 11:12000 12:12000 13:11400 15:12000 "
     "26:12000 27:12000 28:12000"},
    {30, "Focus III Module", "1:40000 5:40000 6:40000 7:40000 8:40000 10:40000 11:40000 12:40000 26:40000 27:40000"},
    {30, "Focus Module",
     "0:4000 3:4000 4:4000 5:4000 7:4000 8:4000 9:4000 10:4000 11:4000 12:4000 13:3800 14:4000 15:4000 "
     "18:4000 22:4000 26:4000 27:4000 28:4000 29:4000"},
    {30, "Forel Module",
     "1:1950 3:1950 4:1950 5:1950 6:1950 7:1950 8:1950 9:1950 10:1950 11:1950 12:1950 13:1853 15:1950 "
     "26:1950 27:1950 28:1950"},
    {30, "Lifeline Module",
     "1:800 2:760 3:800 4:800 5:800 6:800 7:800 8:800 9:800 10:800 11:800 12:800 13:760 15:800 18:800 "
     "22:800 26:800 27:800 28:800 29:800"},
    {30, "Optimum Module", "1:3000 3:3000 5:3000 7:3000 8:3000 12:3000 16:3000 17:3000"},
    {30, "Rieger Module", "26:5700"},
    {30, "Rieger-C2 Module", "26:17100"},
    {30, "Rieger-C3 Module", "26:57000"},
    {30, "Rime Module",
     "1:1100 3:1100 4:1100 5:1100 6:1100 7:1100 8:1100 9:1100 10:1100 11:1100 12:1100 13:1045 15:1100 "
     "16:1100 18:1100 22:1100 26:1100 27:1100 28:1100 29:1100"},
    {30, "Stampede Module",
     "1:1400 3:1400 4:1400 5:1400 6:1400 7:1400 8:1400 9:1400 10:1400 11:1400 12:1400 13:1330 15:1400 "
     "16:1400 26:1400 27:1400 28:1400"},
    {30, "Surge Module", "26:1400"},
    {30, "Torpid Module",
     "1:1950 3:1950 4:1950 5:1950 6:1950 7:1950 8:1950 9:1950 10:1950 11:1950 12:1950 13:1853 15:1950 "
     "18:1950 22:1950 26:1950 27:1950 28:1950 29:1950"},
    {30, "Torrent II Module",
     "1:12000 3:12000 4:12000 6:12000 7:12000 8:12000 9:12000 10:12000 11:12000 13:11400 15:12000 26:15000 "
     "27:12000 28:12000"},
    {30, "Torrent III Module",
     "1:40000 3:40000 4:40000 5:40000 7:40000 8:40000 9:40000 11:40000 12:40000 13:38000 15:40000 17:40000 "
     "28:40000"},
    {30, "Torrent Module", "0:4000 3:4000 5:4000 6:4000 7:4000 10:4000 12:4000 17:4000 26:4000 27:4000"},
    {30, "Vaux Module",
     "0:2000 1:2000 3:2000 4:2000 5:2000 6:2000 7:2000 9:2000 11:2000 12:2000 13:1900 14:2000 15:2000 "
     "16:2000 18:2000 22:2000 28:2000 29:2000"},
    {30, "Vaux-C2 Module",
     "0:6000 3:6000 4:6000 5:6000 7:6000 8:6000 9:6000 10:6000 11:6000 13:5700 14:6000 15:6000 17:6000 "
     "26:6000 27:6000 28:6000"},
    {30, "Vaux-C3 Module", "0:20000 3:20000 6:20000 7:20000 8:20000 10:20000 12:20000 26:20000 27:20000"},
    {30, "XTR Module",
     "0:2000 1:2000 4:2000 7:2000 8:2000 9:2000 10:2000 11:2000 12:2000 13:1900 14:2000 15:2000 26:2000 "
     "27:2000 28:2000"},
    {30, "XTR-L Module",
     "0:6000 3:6000 4:6000 5:6000 8:6000 9:6000 10:6000 11:6000 12:6000 13:5700 14:6000 15:6000 16:6000 "
     "26:6000 27:6000 28:6000"},
    {30, "XTR-XL Module",
     "0:20000 3:20000 5:20000 7:20000 8:20000 10:20000 11:20000 12:20000 14:20000 16:20000 26:20000 "
     "27:20000"},
};

static std::shared_ptr<const SCMiner::UexShops> shotGearShops() {
    auto out = std::make_shared<SCMiner::UexShops>();
    for (const int category : {28, 29, 30}) {
        std::string list = "{\"status\":\"ok\",\"data\":[";
        bool first = true;
        for (const ShotGear& item : SHOT_GEAR) {
            if (item.category != category) continue;
            std::istringstream pairs(item.shops);
            std::string pair;
            while (pairs >> pair) {
                const size_t colon = pair.find(':');
                const ShotTerminal& t = SHOT_TERMINALS[std::stoi(pair.substr(0, colon))];
                list += first ? "{" : ",{";
                first = false;
                list += "\"item_name\":\"" + std::string(item.item) + "\",\"price_buy\":" + pair.substr(colon + 1) +
                        ",\"date_modified\":1794096000";
                const std::pair<const char*, const char*> fields[] = {
                    {"terminal_name", t.terminal}, {"star_system_name", t.system}, {"planet_name", t.planet},
                    {"orbit_name", t.orbit},       {"moon_name", t.moon},          {"space_station_name", t.station},
                    {"city_name", t.city},         {"outpost_name", t.outpost}};
                for (const auto& field : fields) {
                    if (field.second) list += ",\"" + std::string(field.first) + "\":\"" + field.second + "\"";
                }
                list += "}";
            }
        }
        list += "]}";
        std::string why;
        if (!out->read(list, why)) std::cerr << "shot gear shops: " << why << std::endl;
    }
    return out;
}

namespace SCMiner::dev_detail {

// A rock of 51 kg on Nyx I, 13 m off (23 December 2026): it takes 74 W, 1.6 % of the Prospector's Helix I with Focus
// III and Rieger-C3 - far under the head's minimum. In the full window, and in the overlay as it opens, on one line and
// at a text size at which its figures take two rows
void ShotRun::shootSmallRock() {
    SCMiner::RockStats quartz;
    quartz.ore = "Quartz";
    quartz.mass = 51;
    quartz.instability = 1.67f;
    quartz.scu = 1.88f;
    quartz.distance = 13.0f;
    quartz.v5 = true;
    SCMiner::RockContents holds;
    holds.parts = {{"Silicon", false, 2.61f, 510}, {"Hephaestanite", false, 4.46f, 572}, {"Quartz", false, 10.12f, 522},
                   {"Quartz", false, 47.41f, 330}, {"", true, 35.37f, 0}};
    holds.whole = true;
    gui.updateRock(quartz);
    gui.setRockContents(holds);
    pump();
    shoot(gui.windowHandle(), "rock_small.png");
    gui.toggleOverlayMode();
    pump();
    shoot(gui.windowHandle(), "overlay_rock_small.png");
    gui.setOverlayOreRows(false);
    pump();
    shoot(gui.windowHandle(), "overlay_rock_small_line.png");
    gui.setOverlayOreRows(true);
    gui.setOverlayTextForShot(1.5f);
    pump();
    shoot(gui.windowHandle(), "overlay_rock_small_text_150.png");
    gui.setOverlayTextForShot(1.0f);
    gui.toggleOverlayMode();
    gui.setRockContents(SCMiner::RockContents());
    pump();
}

void ShotRun::shootRockView() {
    // The rock view: what the window shows while the game's scan panel is up.
    // The figures are the ones off the screenshot in tests/scanpanel - a Tin
    // rock of 22,593, read at 28.4 m by a Helix I with Focus III and
    // Rieger-C3. Here the MOLE's Helix II carries the same two; it reaches
    // twice as far, so the rock stands at 57 m, where it is at 55 % as the
    // Helix I was at 28.4. The advice is to close in rather than to fit
    // anything, which is the case worth having a picture of.
    {
                // A ship picked, so the header shows the ship row rather than the
        // notice - and the loadout card has something to be about.
        gui.pickShipForShot("mole");
        // A MOLE fitted the way one actually gets fitted: a forgiving wide
        // head, a hard one, and a Helix II with Focus III and Rieger-C3 -
        // S2 heads all, as its turrets take no other size.
        SCMiner::MiningLoadout fit;
        fit.laser = SCMiner::laserById("thcn_helix_s2");
        fit.modules = {SCMiner::moduleById("passive_focus_mk3"),
                       SCMiner::moduleById("passive_rieger_mk3")};
        gui.setHeadForShot(0, fit);
        SCMiner::MiningLoadout wide;
        wide.laser = SCMiner::laserById("shin_hofstede_s2");
        gui.setHeadForShot(1, wide);
        SCMiner::MiningLoadout hard;
        hard.laser = SCMiner::laserById("thcn_helix_s2");
        hard.modules = {SCMiner::moduleById("active_surge")};
        gui.setHeadForShot(2, hard);
        // ...and the same ship with a crafted head, the way the game prints
        // it on the item: "Laser Power: +0.00 % -> +28.84 %"
        SCMiner::MiningLoadout crafted = fit;
        crafted.craftedPower = 28.84f;
        // ...and the screenshot's Helix I, for the Prospector further down
        SCMiner::MiningLoadout helixOne = fit;
        helixOne.laser = SCMiner::laserById("thcn_helix_s1");

        SCMiner::RockStats rock;
        rock.ore = "TIN (ORE)";
        rock.mass = 22593;
        rock.resistance = 0;
        rock.instability = 3.52f;
        rock.scu = 30.21f;
        rock.distance = 57.0f;
        gui.updateRock(rock);
        pump();
        shoot(gui.windowHandle(), "rock_far.png");

        // ...and the same rock once the ship has closed in
        rock.distance = 12.0f;
        gui.updateRock(rock);
        pump();
        shoot(gui.windowHandle(), "rock_near.png");

        // ...and the panel's first picture of a rock the game has not
        // finished scanning - its volume for its mass, no resistance, no
        // instability - which the view took for some seconds until
        // RockScans held it back, beside the rock once scanned (a
        // Lindinium, 30 October 2026)
        {
            SCMiner::RockStats first;
            first.ore = "Lindinium";
            first.mass = 7822;
            first.resistance = 0;
            first.instability = 0;
            first.scu = 54.75f;
            first.distance = 27.0f;
            gui.updateRock(first);
            pump();
            shoot(gui.windowHandle(), "rock_unscanned.png");
            SCMiner::RockStats scanned = first;
            scanned.mass = 44059;
            scanned.resistance = 53;
            scanned.instability = 581.9f;
            gui.updateRock(scanned);
            pump();
            shoot(gui.windowHandle(), "rock_unscanned_scanned.png");
            gui.updateRock(rock);
            pump();
        }

        // ...and in a MOLE's turret, the player's own head known by its HUD
        // (setTurretLaser) and not: the MOLE fitted as it was flown - two
        // crafted Helix II with three Rieger-C3 each, a crafted Hofstede-S2
        // with FLTR-XL and Rieger-C3 - and two Stilerons it was at, one at
        // 48 m from the Hofstede's turret, one at 27 m from a Helix II's
        {
            const SCMiner::MiningModule* rieger = SCMiner::moduleById("passive_rieger_mk3");
            SCMiner::MiningLoadout helixTwo;
            helixTwo.laser = SCMiner::laserById("thcn_helix_s2");
            helixTwo.craftedPower = 28.84f;
            helixTwo.modules = {rieger, rieger, rieger};
            SCMiner::MiningLoadout hofstede;
            hofstede.laser = SCMiner::laserById("shin_hofstede_s2");
            hofstede.craftedPower = 21.72f;
            hofstede.modules = {SCMiner::moduleById("passive_fltr_mk3"), rieger};
            gui.setHeadForShot(0, helixTwo);
            gui.setHeadForShot(1, hofstede);
            gui.setHeadForShot(2, helixTwo);
            SCMiner::RockStats stileron;
            stileron.ore = "STILERON (ORE)";
            stileron.mass = 4290;
            stileron.resistance = 44;
            stileron.resistanceAdjusted = true;
            stileron.instability = 168.75f;
            stileron.scu = 6.32f;
            stileron.distance = 48.0f;
            gui.updateRock(stileron);
            pump();
            shoot(gui.windowHandle(), "rock_turret_48_unknown.png");
            gui.setTurretLaser(hofstede.laser);
            pump();
            shoot(gui.windowHandle(), "rock_turret_48_hofstede.png");
            gui.setTurretLaser(nullptr);
            stileron.mass = 5337;
            stileron.instability = 209.92f;
            stileron.scu = 7.86f;
            stileron.distance = 27.0f;
            gui.updateRock(stileron);
            pump();
            shoot(gui.windowHandle(), "rock_turret_27_unknown.png");
            gui.setTurretLaser(helixTwo.laser);
            pump();
            shoot(gui.windowHandle(), "rock_turret_27_helix.png");
            gui.setTurretLaser(nullptr);
            gui.setHeadForShot(0, fit);
            gui.setHeadForShot(1, wide);
            gui.setHeadForShot(2, hard);
            gui.updateRock(rock);
            pump();
        }

        // ...and what it holds, once the panel's composition list was read:
        // the Tin rock of tests/scanpanel part by part - the ore's own two
        // parts first, each with its quality and its share - in the window
        // and in the overlay
        {
            SCMiner::RockContents holds;
            holds.parts = {{"Tin", false, 10.99f, 537}, {"Tin", false, 63.84f, 340}, {"Copper", false, 8.36f, 652},
                           {"", true, 16.79f, 0}};
            holds.whole = true;
            gui.setRockContents(holds);
            pump();
            shoot(gui.windowHandle(), "rock_contents.png");
            gui.toggleOverlayMode();
            pump();
            shoot(gui.windowHandle(), "overlay_rock_contents.png");
            // ...the same on a phone, the overlay and the window both, while
            // the overlay is what is on screen
            shootPhone(SCMiner::PhoneServer::View::Overlay, 1170, "phone_overlay_rock.png");
            shootPhone(SCMiner::PhoneServer::View::Window, 1170, "phone_window_rock.png");
            // ...and for the web page, on a phone and on a tablet standing
            // upright (1640 is one at twice its size), at no distance: Bedrock
            // does not read the distance in the game yet, so the page's
            // pictures show none
            {
                SCMiner::RockStats site = rock;
                site.distance = 0;
                gui.updateRock(site);
                gui.setRockContents(holds);
                pump();
                shootPhone(SCMiner::PhoneServer::View::Overlay, 1170, "site_phone_overlay.png");
                shootPhone(SCMiner::PhoneServer::View::Window, 1170, "site_phone_window.png");
                shootPhone(SCMiner::PhoneServer::View::Overlay, 1640, "site_tablet_overlay.png");
                shootPhone(SCMiner::PhoneServer::View::Window, 1640, "site_tablet_window.png");
                gui.updateRock(rock);
                gui.setRockContents(holds);
                pump();
            }
            // ...and LIVE pressed on the phone's overlay, and pressed again
            {
                int lx = 0, ly = 0;
                if (gui.phoneForShot("192.168.178.20") &&
                    gui.phoneSpotForShot(SCMiner::PhoneServer::View::Overlay, "live", lx, ly)) {
                    gui.phoneTapForShot(SCMiner::PhoneServer::View::Overlay, lx, ly);
                    pump();
                    shootPhone(SCMiner::PhoneServer::View::Overlay, 1170, "phone_overlay_live_tapped.png");
                    gui.phoneTapForShot(SCMiner::PhoneServer::View::Overlay, lx, ly);
                    pump();
                } else {
                    std::cout << "phone_overlay_live_tapped.png: no LIVE to tap" << std::endl;
                }
                gui.phoneOffForShot();
            }
            gui.toggleOverlayMode();
            pump();
            // An iron rock while an ore pod is on the shopping list, whose
            // recipe takes Iron of 800 and better: the part that has it is
            // green, the part that has not says what is asked.
            SCMiner::RockStats iron = rock;
            iron.ore = "IRON (ORE)";
            iron.mass = 31949;
            iron.scu = 42.1f;
            gui.updateRock(iron);
            SCMiner::RockContents ironHolds;
            ironHolds.parts = {{"Iron", false, 9.99f, 874}, {"Iron", false, 53.23f, 325}, {"", true, 36.77f, 0}};
            ironHolds.whole = true;
            gui.cartOnlyForShot("MISC Enhanced Ore Pod");
            gui.setRockContents(ironHolds);
            pump();
            shoot(gui.windowHandle(), "rock_contents_list.png");
            gui.toggleOverlayMode();
            pump();
            shoot(gui.windowHandle(), "overlay_rock_contents_list.png");
            gui.toggleOverlayMode();
            pump();
            // ...and a rock of four ores, the most a panel lists
            SCMiner::RockStats bexalite = rock;
            bexalite.ore = "BEXALITE (RAW)";
            bexalite.mass = 4627;
            bexalite.resistance = 56;
            bexalite.instability = 64.16f;
            bexalite.scu = 5.54f;
            gui.updateRock(bexalite);
            gui.cartOnlyForShot(nullptr);
            SCMiner::RockContents four;
            four.parts = {{"Bexalite", false, 7.42f, 597}, {"Bexalite", false, 57.0f, 302}, {"Gold", false, 4.85f, 553},
                          {"Borase", false, 4.36f, 676}, {"", true, 26.34f, 0}};
            four.whole = true;
            gui.setRockContents(four);
            pump();
            shoot(gui.windowHandle(), "rock_contents_four.png");
            gui.toggleOverlayMode();
            pump();
            shoot(gui.windowHandle(), "overlay_rock_contents_four.png");
            // ...grown and shrunk by its grip
            gui.setOverlayZoomForShot(0.75f);
            pump();
            shoot(gui.windowHandle(), "overlay_zoom_75.png");
            gui.setOverlayZoomForShot(1.5f);
            pump();
            shoot(gui.windowHandle(), "overlay_zoom_150.png");
            gui.setOverlayZoomForShot(1.0f);
            pump();
            // ...and only its text bigger (Ctrl+plus in the overlay): as wide
            // as before, taller only by the bigger lines
            gui.setOverlayTextForShot(1.25f);
            pump();
            shoot(gui.windowHandle(), "overlay_text_125.png");
            gui.setOverlayTextForShot(1.5f);
            pump();
            shoot(gui.windowHandle(), "overlay_text_150.png");
            gui.setOverlayTextForShot(0.8f);
            pump();
            shoot(gui.windowHandle(), "overlay_text_80.png");
            gui.setOverlayTextForShot(1.0f);
            pump();
            gui.toggleOverlayMode();
            pump();
            // ...and the same rock while Gold is ticked in "I'm looking for":
            // its name in amber and its figures on the red beat, in the
            // window and in the overlay - the beat held on, then off, where
            // the frame alone is left
            gui.lookForShot("Gold", true);
            gui.setPulseForShot(true);
            pump();
            shoot(gui.windowHandle(), "rock_contents_wanted.png");
            gui.toggleOverlayMode();
            pump();
            shoot(gui.windowHandle(), "overlay_rock_contents_wanted.png");
            gui.setPulseForShot(false);
            pump();
            shoot(gui.windowHandle(), "overlay_rock_contents_wanted_off.png");
            gui.toggleOverlayMode();
            gui.lookForShot("Gold", false);
            pump();
            // ...and a rock with a quality of every tier the overlay colours:
            // a 1000, an 800s, a 600s and a low one
            SCMiner::RockContents tiers;
            tiers.parts = {{"Bexalite", false, 6.12f, 1000}, {"Bexalite", false, 55.30f, 318},
                           {"Gold", false, 5.07f, 861},      {"Borase", false, 4.36f, 676},
                           {"", true, 29.15f, 0}};
            tiers.whole = true;
            gui.setRockContents(tiers);
            pump();
            shoot(gui.windowHandle(), "rock_contents_tiers.png");
            gui.toggleOverlayMode();
            pump();
            shoot(gui.windowHandle(), "overlay_rock_contents_tiers.png");
            gui.toggleOverlayMode();
            pump();
            // ...and a Hephaestanite rock as a Golem recording read it: two
            // parts of its own, Silicon and Quartz beside them
            SCMiner::RockStats heph = rock;
            heph.ore = "HEPHAESTANITE (RAW)";
            heph.mass = 11284;
            heph.resistance = 21;
            heph.instability = 37.62f;
            heph.scu = 13.76f;
            gui.updateRock(heph);
            SCMiner::RockContents hephHolds;
            hephHolds.parts = {{"Silicon", false, 4.34f, 510}, {"Hephaestanite", false, 6.58f, 572},
                               {"Hephaestanite", false, 58.89f, 330}, {"Quartz", false, 4.47f, 522},
                               {"", true, 25.70f, 0}};
            hephHolds.whole = true;
            gui.setRockContents(hephHolds);
            pump();
            shoot(gui.windowHandle(), "rock_contents_heph.png");
            gui.toggleOverlayMode();
            pump();
            shoot(gui.windowHandle(), "overlay_rock_contents_heph.png");
            gui.toggleOverlayMode();
            pump();
            // ...and a Hephaestanite rock of every colour: its own part of the
            // full roll in Epic, its bulk (rolled times 0.49) Common, Quartz and
            // Silicon (times 0.789) Rare and Uncommon - qualities its bands have
            SCMiner::RockContents hephTiers;
            hephTiers.parts = {{"Silicon", false, 3.12f, 672}, {"Hephaestanite", false, 5.47f, 896},
                               {"Hephaestanite", false, 61.02f, 330}, {"Quartz", false, 4.08f, 710},
                               {"", true, 26.31f, 0}};
            hephTiers.whole = true;
            gui.setRockContents(hephTiers);
            pump();
            shoot(gui.windowHandle(), "rock_contents_heph_tiers.png");
            gui.toggleOverlayMode();
            pump();
            shoot(gui.windowHandle(), "overlay_rock_contents_heph_tiers.png");
            gui.toggleOverlayMode();
            pump();
            // ...and a legendary one: 975 on its own part, the other two low
            SCMiner::RockContents hephTop;
            hephTop.parts = {{"Silicon", false, 4.66f, 510}, {"Hephaestanite", false, 3.91f, 975},
                             {"Hephaestanite", false, 47.35f, 330}, {"Quartz", false, 2.70f, 641},
                             {"", true, 41.38f, 0}};
            hephTop.whole = true;
            gui.setRockContents(hephTop);
            gui.toggleOverlayMode();
            pump();
            shoot(gui.windowHandle(), "overlay_rock_contents_heph_top.png");
            gui.toggleOverlayMode();
            // ...and in the rock view what a player on UEX pays for that 975,
            // under the list in the full window and in the overlay, its ores
            // one to a row and on one line
            {
                const long long now = (long long)std::time(nullptr);
                gui.setUexPrices(true, nullptr, 0, "");
                gui.setUexMarket("Hephaestanite", shotListings("Hephaestanite", now), now - 60, "");
                pump();
                shoot(gui.windowHandle(), "rock_contents_market.png");
                gui.toggleOverlayMode();
                pump();
                shoot(gui.windowHandle(), "overlay_rock_contents_market.png");
                gui.setOverlayOreRows(false);
                pump();
                shoot(gui.windowHandle(), "overlay_rock_contents_market_line.png");
                gui.setOverlayOreRows(true);
                gui.toggleOverlayMode();
                pump();
                gui.setUexMarket("Hephaestanite", std::make_shared<std::vector<SCMiner::UexListing>>(), now, "");
            }
            gui.setRockContents(hephTiers);
            pump();
            // ...and both rocks with the ores on one line
            gui.setOverlayOreRows(false);
            gui.toggleOverlayMode();
            pump();
            shoot(gui.windowHandle(), "overlay_rock_contents_heph_line.png");
            gui.toggleOverlayMode();
            gui.updateRock(bexalite);
            gui.setRockContents(tiers);
            gui.toggleOverlayMode();
            pump();
            shoot(gui.windowHandle(), "overlay_rock_contents_tiers_line.png");
            gui.toggleOverlayMode();
            gui.setOverlayOreRows(true);
            pump();
            gui.setRockContents(SCMiner::RockContents());
            gui.updateRock(rock);
            pump();
        }

        // a rock that will not crack: the advice turns to resistance
        rock.ore = "QUANTAINIUM (ORE)";
        rock.mass = 41000;
        rock.resistance = 68;
        rock.instability = 21.4f;
        gui.updateRock(rock);
        pump();
        shoot(gui.windowHandle(), "rock_hard.png");
        // ...and for the web page at no distance: Bedrock does not read the
        // distance in the game yet, so the page's pictures show none
        {
            SCMiner::RockStats site = rock;
            site.distance = 0;
            gui.updateRock(site);
            pump();
            shoot(gui.windowHandle(), "site_rock_hard.png");
            gui.updateRock(rock);
            pump();
        }

        // the same hard rock, but with a crafted laser: the figure moves and
        // the window says where it came from
        gui.setLoadout(crafted);
        gui.updateRock(rock);
        pump();
        shoot(gui.windowHandle(), "rock_crafted.png");
        gui.setLoadout(fit);

        // ...and with a gadget on it: the figures it changes, changed, and no
        // second gadget offered - the game takes one per rock.
        rock.ore = "SAVRILIUM (ORE)";
        rock.mass = 48929;
        rock.resistance = 0;
        rock.instability = 489.48f;
        rock.distance = 0;
        gui.updateRock(rock);
        gui.setFittedGadget(SCMiner::gadgetById("thcn_boremax"));
        pump();
        shoot(gui.windowHandle(), "rock_gadget.png");
        gui.setFittedGadget(nullptr);
        // ...and one the game's log saw go on: the panel prints the rock's
        // figures with it from then on, and the view says what they were and
        // what they are now, without a click
        {
            SCMiner::RockStats bare = rock;
            bare.mass = 21470;
            bare.resistance = 56;
            bare.instability = 12.4f;
            gui.updateRock(bare);
            const SCMiner::MiningGadget* sabir = SCMiner::gadgetById("shin_sabir");
            gui.setGadgetPlaced(sabir, "MineableRock_AsteroidLegendary_Savrilium", 0);
            gui.updateRock(SCMiner::withGadget(bare, sabir));
            pump();
            shoot(gui.windowHandle(), "rock_gadget_placed.png");
            gui.setGadgetPlaced(nullptr, "", 0);
        }

        // The tallest the rock view gets. The borderless notice of a first
        // launch is still up - a rock can be scanned before any signature
        // has been read - and nothing on board holds the rock, so "what
        // would break it" stands between the heads and the gadgets. The
        // right arm has no head yet, so the answer carries its note as
        // well, and a Sabir on the rock that is not enough gives the gadget
        // card all three of its lines. The last row of gadgets still has
        // to clear the footer.
        gui.firstRunForShot();
        gui.setHeadForShot(2, SCMiner::MiningLoadout{});
        rock.ore = "QUANTAINIUM (ORE)";
        rock.mass = 62000;
        rock.resistance = 68;
        rock.instability = 21.4f;
        rock.scu = 40.0f;
        rock.distance = 12.0f;
        gui.updateRock(rock);
        gui.setFittedGadget(SCMiner::gadgetById("shin_sabir"));
        pump();
        shoot(gui.windowHandle(), "rock_wont_hold.png");
        gui.setFittedGadget(nullptr);
        gui.setHeadForShot(2, hard);
        // the same reading as before retires the notice again, and puts the
        // window's own buttons back where the notice had pushed them
        scanned(28000, 96);
        pump();
        // ...and for the web page: the whole MOLE on that rock, no gadget on
        // it and no distance (see site_rock_hard.png)
        {
            SCMiner::RockStats site = rock;
            site.distance = 0;
            gui.updateRock(site);
            pump();
            shoot(gui.windowHandle(), "site_rock_wont_hold.png");
        }
        // ...and two rocks no head holds alone, the MOLE's own three not
        // either: the 68,946 kg savrilium at 60 % of 30 October, held by
        // three Helix II on passive modules between them, and a made-up one
        // of 90 t at 75 %, held only while Surge runs
        {
            SCMiner::RockStats sav = rock;
            sav.ore = "SAVRILIUM (ORE)";
            sav.mass = 68946;
            sav.resistance = 60;
            sav.instability = 633.47f;
            sav.scu = 57.69f;
            sav.distance = 0;
            gui.updateRock(sav);
            pump();
            shoot(gui.windowHandle(), "rock_together_passive.png");
            sav.mass = 90000;
            sav.resistance = 75;
            sav.instability = 702.0f;
            sav.scu = 75.3f;
            gui.updateRock(sav);
            pump();
            shoot(gui.windowHandle(), "rock_together_surge.png");
            gui.updateRock(rock);
            pump();
        }

        // The rock in the compact overlay, which is the window that is up
        // from the seat: the MOLE on the tin rock, close in; then a
        // Prospector on a quantainium rock - 13,147 kg at 47 % in green,
        // held at 95 % on a Helix I with Focus III and Rieger-C3, a Sabir
        // a help rather than a need - and on a rock nothing on the ship
        // holds, where the overlay names the head that would.
        rock.ore = "TIN (ORE)";
        rock.mass = 22593;
        rock.resistance = 0;
        rock.instability = 3.52f;
        rock.scu = 30.21f;
        rock.distance = 12.0f;
        gui.updateRock(rock);
        gui.toggleOverlayMode();
        pump();
        shoot(gui.windowHandle(), "overlay_rock.png");
        gui.toggleOverlayMode();
        pump();
        gui.pickShipForShot("prospector");
        gui.setHeadForShot(0, helixOne);
        rock.ore = "QUANTAINIUM (RAW)";
        rock.mass = 13147;
        rock.resistance = 47;
        rock.resistanceAdjusted = true;
        rock.instability = 125.11f;
        rock.scu = 9.44f;
        rock.distance = 0;
        gui.updateRock(rock);
        gui.toggleOverlayMode();
        pump();
        shoot(gui.windowHandle(), "overlay_rock_hard.png");
        rock.mass = 41000;
        rock.resistance = 68;
        rock.resistanceAdjusted = false;
        rock.instability = 21.4f;
        rock.scu = 40.0f;
        gui.updateRock(rock);
        pump();
        shoot(gui.windowHandle(), "overlay_rock_short.png");
        // ...and the Prospector's Helix I crafted (+28.84 %), on a made-up
        // quantainium of 21,000 kg at 67 % that its Focus III and Rieger-C3
        // do not hold: the answer is the same head with two Deluge, not a
        // new one with two Surge
        {
            SCMiner::MiningLoadout craftedOne = helixOne;
            craftedOne.craftedPower = 28.84f;
            gui.setHeadForShot(0, craftedOne);
            SCMiner::RockStats q = rock;
            q.mass = 21000;
            q.resistance = 67;
            q.instability = 18.6f;
            q.scu = 20.4f;
            gui.updateRock(q);
            pump();
            shoot(gui.windowHandle(), "overlay_rock_crafted.png");
            gui.toggleOverlayMode();
            pump();
            shoot(gui.windowHandle(), "rock_suggest_crafted.png");
            gui.toggleOverlayMode();
            gui.setHeadForShot(0, helixOne);
            gui.updateRock(rock);
            pump();
        }
        gui.toggleOverlayMode();
        pump();
        shootSmallRock();
        gui.updateRock(rock);
        // A MOLE on three Arbor MH2s at a gold rock of high resistance: all
        // three heads together do not hold it, and the overlay names the head
        // that would; then a lighter one, where the Arbors' 5 % minimum sits
        // at the very start of the scale
        {
            gui.pickShipForShot("mole");
            SCMiner::MiningLoadout arbor;
            arbor.laser = SCMiner::laserById("grin_arbor_s2");
            for (int h = 0; h < 3; h++) gui.setHeadForShot(h, arbor);
            SCMiner::RockStats gold = rock;
            gold.ore = "GOLD (ORE)";
            gold.mass = 22000;
            gold.resistance = 50;
            gold.resistanceAdjusted = false;
            gold.instability = 40.0f;
            gold.scu = 20.0f;
            gold.distance = 0;
            gui.updateRock(gold);
            gui.toggleOverlayMode();
            pump();
            shoot(gui.windowHandle(), "overlay_rock_mole_suggest.png");
            // ...and the savrilium no head holds alone: the overlay names the
            // three that hold it together
            {
                SCMiner::RockStats sav = gold;
                sav.ore = "SAVRILIUM (ORE)";
                sav.mass = 68946;
                sav.resistance = 60;
                sav.instability = 633.47f;
                sav.scu = 57.69f;
                gui.updateRock(sav);
                pump();
                shoot(gui.windowHandle(), "overlay_rock_together.png");
            }
            gold.mass = 12000;
            gold.resistance = 60;
            gui.updateRock(gold);
            pump();
            shoot(gui.windowHandle(), "overlay_rock_mole_floor.png");
            gui.toggleOverlayMode();
            pump();
        }
        // ...and the MOLE back the way the loadout pictures below expect it
        gui.pickShipForShot("mole");
        gui.setHeadForShot(0, fit);
        gui.setHeadForShot(1, wide);
        gui.setHeadForShot(2, hard);
        pump();

        // The rock view for the website: rocks the game really showed, as
        // the panel bench read them off the recordings, and as the app has
        // them live - no distance (the panel does not print it), the ore by
        // the name the app gives it - on the MOLE above, at a place the
        // tables have the ore
        {
            gui.setCurrentSystem("Stanton");
            gui.setPlace("Stanton - Yela", "Yela");
            gui.setFittedGadget(nullptr);
            struct Web {
                const char* name;
                const char* ore;
                float mass, resistance, instability, scu;
            };
            // A taranite rock read the same in 28 frames of a MOLE recording,
            // picked because its answer shows the most: one head does it, which
            // one, where to hold it, a gadget that is optional.
            const Web webRocks[] = {
                {"rock_web.png", "Taranite", 25005, 36, 302.71f, 32.38f},
            };
            for (const Web& w : webRocks) {
                SCMiner::RockStats web;
                web.ore = w.ore;
                web.mass = w.mass;
                web.resistance = w.resistance;
                web.instability = w.instability;
                web.scu = w.scu;
                web.distance = 0;
                gui.updateRock(web);
                pump();
                shoot(gui.windowHandle(), w.name);
                gui.toggleOverlayMode();
                pump();
                shoot(gui.windowHandle(), std::string("overlay_") + w.name);
                gui.toggleOverlayMode();
                pump();
            }
            gui.setCurrentSystem("NYX");
            gui.setPlace("Nyx - Open space", "", true);
        }

        gui.clearRock();
        pump();
    
        // the loadout card itself
        gui.showLoadoutForShot(true);
        pump();
        shoot(gui.windowHandle(), "loadout.png");
        for (int mark = 1; mark <= 2; mark++) {
            gui.pointAtInfoForShot(mark);
            pump();
            shoot(gui.windowHandle(), mark == 1 ? "loadout_info_crafted.png" : "loadout_info_modules.png");
        }
        SendMessageW(gui.windowHandle(), WM_MOUSELEAVE, 0, 0);
        pump();
        gui.pointAtInfoForShot(3);
        pump();
        shoot(gui.windowHandle(), "loadout_module_list.png");
        gui.showLoadoutForShot(false);
        gui.showLoadoutForShot(true);
        SendMessageW(gui.windowHandle(), WM_MOUSELEAVE, 0, 0);
        pump();

        // ...and a crafted figure typed into it, keystroke by keystroke
        // through the real message loop: a painted field can take the click,
        // draw its cursor and swallow every key, because IsDialogMessage
        // answers "handled" for a bare key on a plain window and
        // TranslateMessage then never runs.
        gui.typeCraftedForShot(L"28.84");
        pump();
        shoot(gui.windowHandle(), "loadout_typed.png");
        std::cout << "  crafted bonus after typing 28.84: " << gui.craftedForShot()
                  << (std::abs(gui.craftedForShot() - 28.84f) < 0.01f ? "  OK" : "  WRONG")
                  << std::endl;

        // ...and the same head with two of the same module, which a head
        // with the slots for them takes: the multipliers stack, so 1.25 x
        // 1.25 is a real fit.
        {
            SCMiner::MiningLoadout stacked;
            stacked.laser = SCMiner::laserById("thcn_helix_s2");
            stacked.modules = {SCMiner::moduleById("passive_rieger_mk3"),
                               SCMiner::moduleById("passive_rieger_mk3")};
            gui.setHeadForShot(0, stacked);
            pump();
            shoot(gui.windowHandle(), "loadout_stacked.png");
            // ...and Brandt beside Stampede, which cut each other off: the
            // card says so under the list, and which of the two counts
            SCMiner::MiningLoadout cutOff;
            cutOff.laser = SCMiner::laserById("thcn_helix_s2");
            cutOff.modules = {SCMiner::moduleById("active_brandt"), SCMiner::moduleById("active_stampede")};
            gui.setHeadForShot(0, cutOff);
            pump();
            shoot(gui.windowHandle(), "loadout_cut_off.png");
            const SCMiner::LaserOutput both = SCMiner::outputOf(stacked, 0);
            std::cout << "  two Rieger-C3 on a Helix II: " << both.fracture
                      << " fracture power" << std::endl;
            gui.setHeadForShot(0, fit);
            pump();
        }

        gui.showLoadoutForShot(false);
        pump();

        // The Gear page, as the rail opens it: the MOLE as its player fits it
        // - a Helix II with three Rieger-C3 on the left, a Hofstede-S2 in
        // the middle, a Helix II on the right - at Checkmate in Pyro, the
        // shops UEX listed on 8 November 2026 (shotGearShops)
        {
            using Rail = SCMiner::MinerGUI::RailItem;
            const SCMiner::MiningModule* rieger = SCMiner::moduleById("passive_rieger_mk3");
            SCMiner::MiningLoadout portHead;
            portHead.laser = SCMiner::laserById("thcn_helix_s2");
            portHead.modules = {rieger, rieger, rieger};
            SCMiner::MiningLoadout middleHead;
            middleHead.laser = SCMiner::laserById("shin_hofstede_s2");
            SCMiner::MiningLoadout starboardHead;
            starboardHead.laser = SCMiner::laserById("thcn_helix_s2");
            gui.setHeadForShot(0, portHead);
            gui.setHeadForShot(1, middleHead);
            gui.setHeadForShot(2, starboardHead);
            gui.setWhereAt("Checkmate", "Pyro");
            const int helixTwo = (int)(SCMiner::laserById("thcn_helix_s2") - SCMiner::MINING_LASERS);
            const SCMiner::MiningModule* focusThree = SCMiner::moduleById("passive_focus_mk3");
            const int fltrXl = (int)(SCMiner::moduleById("passive_fltr_mk3") - SCMiner::MINING_MODULES);
            const int boreMax = (int)(SCMiner::gadgetById("thcn_boremax") - SCMiner::MINING_GADGETS);
            // the lists not there yet
            gui.railPickForShot(Rail::Gear);
            pump();
            shoot(gui.windowHandle(), "gear_loading.png");
            // ...not to be had, and none kept
            gui.setGearShops(nullptr, "Server responded 503");
            pump();
            shoot(gui.windowHandle(), "gear_unreachable.png");
            // ...and with them: the heads the MOLE takes, the two it carries
            // framed green - nothing to fit here, that is Edit ship's
            gui.setGearShops(shotGearShops(), "");
            gui.gearStateForShot(0, "");
            pump();
            shoot(gui.windowHandle(), "gear_heads.png");
            // ...the pointer on the Helix II's i: its figures, what it helps
            // with and what it costs, the game's words - then on the last
            // head's, the card above it
            const int arborTwo = (int)(SCMiner::laserById("grin_arbor_s2") - SCMiner::MINING_LASERS);
            const bool helixInfo = gui.pointGearForShot(10, helixTwo);
            pump();
            shoot(gui.windowHandle(), "gear_heads_info.png");
            const bool arborInfo = gui.pointGearForShot(10, arborTwo);
            pump();
            shoot(gui.windowHandle(), "gear_heads_info_last.png");
            gui.pointGearForShot(-1, 0);
            pump();
            std::cout << "  a head's i under the pointer: " << (helixInfo && arborInfo ? "yes" : "NO I") << std::endl;
            int fitPieces = 0;
            for (int kind : {1, 2, 3, 4, 8}) {
                for (int value = 0; value < 64; value++) {
                    fitPieces += gui.clickGearForShot(kind, value) ? 1 : 0;
                }
            }
            std::cout << "  something to fit on the Gear page: " << (fitPieces ? "YES" : "no") << std::endl;
            // ...the fitted head's shops unfolded by a click on its line: the
            // green frame round its row alone, the shops in a panel under it
            const bool unfolded = gui.clickGearForShot(5, helixTwo);
            pump();
            shoot(gui.windowHandle(), "gear_heads_open.png");
            // ...folded again by a click on its row, and by one on Less
            const bool rowClick = gui.clickGearForShot(9, helixTwo);
            pump();
            const bool foldedByRow = rowClick && !gui.clickGearForShot(6, helixTwo);
            const bool unfoldedAgain = gui.clickGearForShot(5, helixTwo);
            pump();
            const bool lessClick = unfoldedAgain && gui.clickGearForShot(6, helixTwo);
            pump();
            const bool foldedByLess = lessClick && !gui.clickGearForShot(9, helixTwo);
            std::cout << "  the Helix II's shops unfolded by a click on its line: " << (unfolded ? "yes" : "NO")
                      << ", folded by a click on its row: " << (foldedByRow ? "yes" : "NO")
                      << ", by one on Less: " << (foldedByLess ? "yes" : "NO") << std::endl;
            // ...Edit ship over the page
            gui.showLoadoutForShot(true);
            pump();
            shoot(gui.windowHandle(), "gear_edit_ship.png");
            gui.showLoadoutForShot(false);
            // the modules: the two the left head carries framed green, the
            // Rieger-C3 with its count
            portHead.modules = {rieger, rieger, focusThree};
            gui.setHeadForShot(0, portHead);
            gui.gearStateForShot(1, "");
            pump();
            std::cout << "  the modules: " << gui.gearHeadForShot() << std::endl;
            shoot(gui.windowHandle(), "gear_modules.png");
            // ...the pointer on an active module's i (Brandt: its uses and
            // how long each runs over its effects), a passive one's (Deluge,
            // made, not bought) and one far down the list (Overrun: the card
            // above it)
            const auto moduleAt = [](const char* id) {
                return (int)(SCMiner::moduleById(id) - SCMiner::MINING_MODULES);
            };
            const bool brandtInfo = gui.pointGearForShot(10, moduleAt("active_brandt"));
            pump();
            shoot(gui.windowHandle(), "gear_modules_info.png");
            const bool delugeInfo = gui.pointGearForShot(10, moduleAt("passive_deluge"));
            pump();
            shoot(gui.windowHandle(), "gear_modules_info_passive.png");
            const bool overrunInfo = gui.pointGearForShot(10, moduleAt("passive_overrun"));
            pump();
            shoot(gui.windowHandle(), "gear_modules_info_last.png");
            gui.pointGearForShot(-1, 0);
            pump();
            std::cout << "  a module's i under the pointer: "
                      << (brandtInfo && delugeInfo && overrunInfo ? "yes" : "NO I") << std::endl;
            // ...three notches of the wheel further down
            SendMessageW(gui.windowHandle(), WM_MOUSEWHEEL, MAKEWPARAM(0, (WORD)(short)(-3 * WHEEL_DELTA)), 0);
            pump();
            shoot(gui.windowHandle(), "gear_modules_scrolled.png");
            // ...a module's shops unfolded
            gui.gearStateForShot(1, "");
            pump();
            const bool moduleUnfolded = gui.clickGearForShot(5, fltrXl);
            pump();
            std::cout << "  the FLTR-XL's shops unfolded: " << (moduleUnfolded ? "yes" : "NO") << std::endl;
            shoot(gui.windowHandle(), "gear_modules_open.png");
            gui.clickGearForShot(9, fltrXl);
            pump();
            // the gadgets: prices and shops alone, no button - and BoreMax
            // on the rock in the rock view leaves them as they are
            gui.setFittedGadget(SCMiner::gadgetById("thcn_boremax"));
            gui.gearStateForShot(2, "");
            pump();
            const bool button = gui.clickGearForShot(7, boreMax);
            std::cout << "  gadgets: " << (button ? "A BUTTON" : "no button") << std::endl;
            shoot(gui.windowHandle(), "gear_gadgets.png");
            // ...the pointer on BoreMax's i: what it does over the list -
            // then on Waveshift's, the last
            const int waveshift = (int)(SCMiner::gadgetById("grin_waveshift") - SCMiner::MINING_GADGETS);
            const bool boreInfo = gui.pointGearForShot(10, boreMax);
            pump();
            shoot(gui.windowHandle(), "gear_gadgets_info.png");
            const bool waveInfo = gui.pointGearForShot(10, waveshift);
            pump();
            shoot(gui.windowHandle(), "gear_gadgets_info_last.png");
            gui.pointGearForShot(-1, 0);
            pump();
            std::cout << "  a gadget's i under the pointer: " << (boreInfo && waveInfo ? "yes" : "NO I") << std::endl;
            gui.setFittedGadget(nullptr);
            // a ship of one head: no heads to pick between
            gui.pickShipForShot("prospector");
            gui.gearStateForShot(0, "");
            pump();
            shoot(gui.windowHandle(), "gear_prospector.png");
            // ...and back the way the pictures after these expect it
            gui.railPickForShot(Rail::Scan);
            gui.setGearShops(nullptr, "");
            gui.setWhereAt("", "");
            gui.pickShipForShot("mole");
            gui.setHeadForShot(0, fit);
            gui.setHeadForShot(1, wide);
            gui.setHeadForShot(2, hard);
            pump();
        }
        // the two lists that drop out of the window: the ship, and the place
        // when the log has it wrong. Both have to clear the action row, which
        // is four real child windows and draws over anything painted under it.
        //
        // The list holds the player's own ships: a second Prospector - one
        // for heavy rocks, one for fiddly ones - under a name of its own,
        // what each flies under its name, and a new one of each kind at the
        // foot.
        gui.addFitForShot("prospector", "Prospector Hofstede");
        {
            // a crafted Hofstede with a Deluge: a precision fit
            SCMiner::MiningLoadout precise;
            precise.laser = SCMiner::laserById("shin_hofstede_s1");
            precise.modules = {SCMiner::moduleById("passive_deluge")};
            precise.craftedPower = 12.4f;
            gui.setHeadForShot(0, precise);
        }
        pump();
        gui.showShipPickerForShot(true);
        pump();
        shoot(gui.windowHandle(), "ships.png");
        gui.showShipPickerForShot(false);
        pump();
        // ...and the overlay's rock view names it the way the player did
        gui.updateRock(rock);
        gui.toggleOverlayMode();
        pump();
        shoot(gui.windowHandle(), "overlay_rock_named.png");
        // A module swapped on the ship: its HUD shows the Hofstede with a
        // Brandt where the fit has a Deluge. No ship on the list carries
        // that, so this one does from now on - the crafted bonus with it,
        // the laser being the same - and the overlay's last line says what
        // the figures are worked out with.
        {
            const SCMiner::MiningShip* prospector = SCMiner::shipById("prospector");
            const SCMiner::MiningLaser* hofstede = SCMiner::laserById("shin_hofstede_s1");
            bool changed = false;
            const std::string taken =
                gui.setSeenLoadout(*prospector, *hofstede, {SCMiner::moduleById("active_brandt")}, true, &changed);
            std::cout << "the HUD's loadout: ship '" << taken << "', changed " << (changed ? 1 : 0) << ", crafted "
                      << gui.craftedForShot() << std::endl;
            pump();
            shoot(gui.windowHandle(), "overlay_rock_hud.png");
            // ...and as it was, for the pictures after this one
            gui.setSeenLoadout(*prospector, *hofstede, {SCMiner::moduleById("passive_deluge")}, true, &changed);
            std::cout << "the HUD's loadout back: changed " << (changed ? 1 : 0) << ", crafted " << gui.craftedForShot()
                      << std::endl;
        }
        // ...and with the panel down the ship stands under the matches too -
        // also under three of them with "no exact match" over them
        gui.clearRock();
        pump();
        shoot(gui.windowHandle(), "overlay_named.png");
        scanned(10110, 77);
        pump();
        shoot(gui.windowHandle(), "overlay_named_three.png");
        gui.toggleOverlayMode();
        pump();
        // ...its card, the name for its title, and the title typed over as a
        // new ship opens it
        gui.showLoadoutForShot(true);
        pump();
        shoot(gui.windowHandle(), "loadout_named.png");
        gui.renameFitForShot(L"Prospector Hofst");
        pump();
        shoot(gui.windowHandle(), "loadout_rename.png");
        gui.stopRenameForShot();
        // ...and as a new ship's card or a click on the title opens it: the
        // name marked, and a letter typed over it whole
        gui.startRenameForShot();
        pump();
        shoot(gui.windowHandle(), "loadout_name_marked.png");
        for (const wchar_t c : std::wstring(L"Big")) SendMessageW(gui.windowHandle(), WM_CHAR, (WPARAM)c, 0);
        pump();
        std::cout << "  the marked name typed over with Big: "
                  << (gui.nameEntryForShot() == L"Big" ? "Big" : "NOT REPLACED") << std::endl;
        gui.stopRenameForShot();
        gui.showLoadoutForShot(false);
        gui.pickShipForShot("mole");
        pump();
        gui.showPlacePickerForShot(true);
        pump();
        shoot(gui.windowHandle(), "places.png");
        gui.pointAtInfoForShot(0);
        pump();
        shoot(gui.windowHandle(), "places_info.png");
        SendMessageW(gui.windowHandle(), WM_MOUSELEAVE, 0, 0);
        gui.showPlacePickerForShot(false);
        pump();
}
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
