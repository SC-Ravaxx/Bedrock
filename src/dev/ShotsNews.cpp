// Shots of the news window: its pages, the thank-you page and every page of
// the tour.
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
#include "FabricatorWatch.h"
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

namespace {

// The foot after a visit to the kiosk: these blueprints read one after the
// other, the last `fresh` of them new to the library
FabricatorFoot footAfter(const std::vector<std::string>& names, size_t fresh) {
    FabricatorWatch watch;
    const auto now = FabricatorWatch::Clock::now();
    for (size_t i = 0; i < names.size(); i++) {
        KioskReading reading;
        reading.list.found = reading.tooltip.found = true;
        reading.list.owned = KioskFilter::On;
        reading.tooltip.certainty = KioskCertainty::Sure;
        for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
            if (names[i] == CRAFT_BLUEPRINTS[b].name) reading.tooltip.blueprint = b;
        }
        watch.marked(watch.take(reading, now), i + fresh >= names.size());
    }
    return watch.foot(now);
}

}  // namespace

void ShotRun::shootNews() {
    // What two of the tour's pictures are cut from (resources/tour_*.png):
    // the main window's foot at a fabricator kiosk, six new blueprints
    // marked; Settings > General with the two languages Bedrock has, one
    // chosen for the next start. And the foot when more were read than it lists
    const std::vector<std::string> ammo = {
        "Arclight Pistol Battery (30 cap)", "Arrowhead Sniper Rifle Battery (16 cap)", "Atzkav Sniper Rifle Battery (8 cap)",
        "Demeco LMG Battery (100 cap)",     "Gallant Rifle Battery (45 cap)",          "Lumin V SMG Battery (45 cap)"};
    std::vector<std::string> many = {"P4-AR Rifle", "S-38 Pistol", "Arclight Pistol", "Parallax Energy Assault Rifle",
                                     "Lumin V SMG", "P4-AR Magazine (40 cap)"};
    many.insert(many.end(), ammo.begin(), ammo.end());
    for (const auto& [foot, name] : {std::pair(footAfter(many, 2), "main_kiosk_many.png"),
                                     std::pair(footAfter(ammo, ammo.size()), "tour_src_fabricator.png")}) {
        gui.setFabricatorFoot(foot);
        pump();
        shoot(gui.windowHandle(), name);
    }
    gui.setFabricatorFoot({});
    gui.openSettingsForShot();
    gui.settingsPageForShot(MinerGUI::PAGE_GENERAL);
    gui.setLanguages({"de", "zh-CN"}, std::string(), {L"", L"Stiyl-Magnus"});
    gui.settingsLanguageForShot("de");
    pump();
    if (gui.settingsHandle()) shoot(gui.settingsHandle(), "tour_src_languages.png", true);
    gui.setLanguages({}, std::string());
    gui.hideSettingsForShot();
    pump();
    // The news window, painted straight into the bitmap like the other
    // windows of its own: its 2.5 page, then the 2.0 page behind the tab
    gui.showNewsForShot();
    pump();
    if (gui.newsHandle()) shoot(gui.newsHandle(), "news.png", true);
    gui.newsPageForShot(1);
    pump();
    if (gui.newsHandle()) shoot(gui.newsHandle(), "news_2_0.png", true);
    gui.hideNewsForShot();
    pump();
    // ...and 2.6.7's thank-you: the same window, one page of its own
    gui.showThanksForShot();
    pump();
    if (gui.newsHandle()) shoot(gui.newsHandle(), "news_thanks.png", true);
    gui.hideNewsForShot();
    pump();
    // ...and 3.1's tour: the same window, every page of it - its switches
    // as a player meets them: Game Telemetry off in LIVE's settings and on in
    // the PTU's, the RSI Launcher's box off, as on Windows
    GameTelemetry::Channel live, ptu;
    live.name = "LIVE";
    live.hasOption = true;
    ptu.name = "PTU";
    ptu.hasOption = true;
    ptu.on = true;
    gui.setGameTelemetry({live, ptu}, true, -1, false, std::string());
    gui.setLauncherStart(false, true, std::string());
    gui.showTourForShot();
    for (int page = 0; page < SCMiner::MinerGUI::TOUR_PAGES; page++) {
        gui.tourPageForShot(page);
        pump();
        if (gui.newsHandle()) shoot(gui.newsHandle(), "tour_" + std::to_string(page + 1) + ".png", true);
        if (page == 0) std::cout << "tour page 1: Discord links " << gui.tourHitsForShot(7) << std::endl;
    }
    // ...the first two pages once their buttons are pressed: Game Telemetry
    // waiting for the game to close, the launcher's start on
    gui.setGameTelemetry({live, ptu}, true, 1, true, std::string());
    gui.setLauncherStart(true, true, std::string());
    for (int page = 0; page < 2; page++) {
        gui.tourPageForShot(page);
        pump();
        if (gui.newsHandle()) shoot(gui.newsHandle(), "tour_" + std::to_string(page + 1) + "_pressed.png", true);
    }
    // ...the first page with LIVE's game still without the option, beside
    // the PTU and the TECH-PREVIEW: the states after the widest name
    {
        GameTelemetry::Channel older, tech;
        older.name = "LIVE";
        tech.name = "TECH-PREVIEW";
        tech.hasOption = true;
        gui.setGameTelemetry({older, ptu, tech}, true, -1, false, std::string());
        gui.tourPageForShot(0);
        pump();
        if (gui.newsHandle()) shoot(gui.newsHandle(), "tour_1_three.png", true);
    }
    gui.hideNewsForShot();
    pump();
    // ...and Bedrock explained: the same window, every page of it
    gui.showExplainedForShot();
    for (int page = 0; page < SCMiner::MinerGUI::EXPLAINED_PAGES; page++) {
        gui.tourPageForShot(page);
        pump();
        if (gui.newsHandle()) shoot(gui.newsHandle(), "explained_" + std::to_string(page + 1) + ".png", true);
    }
    // ...its page on the language file once Bedrock's is in use: both boxes ticked, the last write's note
    gui.setGameTexts(true, "Active in game from next start (written 20:31)");
    gui.setGameNames(true);
    pump();
    if (gui.newsHandle()) shoot(gui.newsHandle(), "explained_5_on.png", true);
    gui.setGameTexts(false, std::string());
    gui.setGameNames(false);
    gui.hideNewsForShot();
    pump();
    // ...and open again from Settings > General's card, as a click there opens it - after it was open once
    gui.openSettingsForShot();
    gui.settingsPageForShot(MinerGUI::PAGE_GENERAL);
    pump();
    if (gui.settingsHandle()) shoot(gui.settingsHandle(), "explained_settings.png", true);
    const bool clicked = gui.clickExplainedOpenForShot();
    pump();
    std::cout << "Settings > General, Open: clicked " << clicked << ", Bedrock explained up "
              << gui.explainedUpForShot() << std::endl;
    gui.hideNewsForShot();
    gui.hideSettingsForShot();
    pump();
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
