// The screenshot run: every window of the app photographed into a folder,
// on both platforms.
//
// Shared so the Linux build takes the same pictures through the same code:
// the Windows pictures are the golden set, and a Linux picture that matches
// one is the proof that the shim carries the window (docs/linux-port.md).
#include "DevShots.h"

#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "DevSwitch.h"
#include "AppPaths.h"
#include "Lang.h"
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

// Photographs the windows into <dir>: main.png, overlay.png, planner.png.
// The windows are created outside every monitor and never activated, so
// nothing shows on the desktop; the picture comes from the window's own
// composition surface (PrintWindow with PW_RENDERFULLCONTENT).
int runScreenshots(const std::string& dir) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);

    // The run has a data folder of its own - never the player's: the hooks
    // that set a window up for a picture tick, trash and save exactly like
    // a click does. BEDROCK_SHOT_DATA names the folder; otherwise it is
    // data\ under the pictures. What is not in it yet is written: a few notes with
    // links in them, a list of ores to look for, and a bundle with a bad link,
    // for the picture of an import refused.
    std::filesystem::path data = dir + "/data";
    if (const char* d = DEV_ENV("BEDROCK_SHOT_DATA")) {
        if (*d) data = d;
    }
    SCMiner::AppPaths::useDataFolder(data);
    auto put = [&](const char* relative, const std::string& text) {
        const std::filesystem::path p = data / relative;
        if (std::filesystem::exists(p, ec)) return;
        std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream out(p, std::ios::binary);
        std::string crlf;
        for (char ch : text) {
            if (ch == '\n') crlf += "\r\n";
            else crlf += ch;
        }
        out.write(crlf.data(), (std::streamsize)crlf.size());
    };
    put("looking_for.txt",
        "# Bedrock: the ores you are looking for.\n"
        "Hephaestanite\n"
        "Quantainium\n");
    put("notes/Routes/Monox run.txt",
        "Monox, day side, in the MOLE.\n"
        "\n"
        "Worth stopping for:\n"
        "- 31,185 is [[Stileron]] beside a ROC field, north of the outpost\n"
        "- 22,180 is [[Hephaestanite]] with harvestables around it\n"
        "- 37,350 reads as [[Iron]] x5 in a salvage field\n"
        "\n"
        "Hold full at 96 SCU. Refine at Checkmate, then back to\n"
        "[[Pyro II (Monox)]] tomorrow for the rest.\n");
    // Every ore named here is one the tables put at the Aaron Halo.
    put("notes/Routes/Aaron Halo lap.txt",
        "Aaron Halo, working outwards from the mining base.\n"
        "\n"
        "[[Quantainium]] shows as 2 % all through it, so take what the scanner\n"
        "gives and do not go hunting. [[Titanium]] and [[Aslarite]] are what\n"
        "pay for the trip.\n"
        "\n"
        "Pyrometric Chromalysis on the way back - nothing is lost and it is\n"
        "not the twelve-hour wait.\n");
    // The three slots the recipe really has, and where those three are
    // really mined.
    put("notes/Crafting/What the Palatino Arms needs.txt",
        "[[Palatino Arms]] - the recipe is on the shopping list.\n"
        "\n"
        "Three slots: [[Laranite]], [[Aslarite]], [[Savrilium]].\n"
        "\n"
        "Laranite off [[Pyro IV]], Aslarite out of the [[Aaron Halo]], and the\n"
        "Savrilium only in Nyx - [[Glaciem Ring]] or the [[Keeger Belt]]. Three\n"
        "systems for one pair of arms.\n"
        "\n"
        "The fabricator is bought at any refinery, so the building happens\n"
        "wherever the hold is.\n");
    put("import_bad.txt",
        "BEDROCK NOTES 1\n"
        "NOTE\tRoutes\tShared by a friend\t3\n"
        "Try the far side of Monox first.\n"
        "The [[Quantanium]] there is 2 % like everywhere else, skip it.\n"
        "Bring water.\n");
    std::cout << "data folder: " << data.string() << std::endl;
    // BEDROCK_LANG=<code>: the pictures in a language (lang/<code>.tsv beside the program), or "pseudo"
    SCMiner::Lang::fromEnvironment();

    SCMiner::MinerGUI gui;
    gui.setHeadless(true);
    if (!gui.initialize(GetModuleHandle(nullptr))) return 1;
    gui.show();
    // The shot run does not read region_config.txt, so the zoom can be asked
    // for here: BEDROCK_SHOT_SCALE=250 is how the window sizes at the far end
    // of the range get looked at without starting the app.
    if (const char* z = DEV_ENV("BEDROCK_SHOT_SCALE")) {
        if (*z) gui.setUiScale(std::atoi(z));
    }
    // ...and the update button, whose whole point is that it is usually not
    // there: BEDROCK_SHOT_UPDATE=3 shows it waiting, 5 ready to install
    if (const char* u = DEV_ENV("BEDROCK_SHOT_UPDATE")) {
        if (*u) gui.setUpdateStatus(std::atoi(u), "4.9.2", "something worth having", 42);
    }
    // The rail's Feedback entry, which only a build with the service's address
    // has: here as there, with a game version read and an installation number
    gui.setFeedback(true, 41003, true);
    // ...and the Community page's, which a community address gives
    gui.setCommunity(true);

    // Where the pictures are taken: on Monox in Pyro, in a MOLE.
    SCMiner::SignatureAnalyzer analyzer;
    analyzer.setSystemFilter("PYRO");
    analyzer.setPlaceFilter("Pyro II (Monox)");
    analyzer.setGround(SCMiner::SignatureAnalyzer::Ground::Surface);
    gui.setCurrentSystem("Pyro");
    gui.setPlace("Pyro - Monox", analyzer.placeFilter());
    gui.setShip("MOLE", true);
    gui.setLiveModeActive(true);
    gui.setRegionValues(2384, 420, 352, 132);
    gui.setRegionAuto(true);
    gui.setTrackingStatus(true, true, 2462, 446);
    SCMiner::dev_detail::ShotRun run{dir, ec, data, gui, analyzer};
    // 31,185: the Stileron beside a ROC field that the place filter was
    // built for - five of its six readings need an ore Monox has not got
    run.scanned(31185, 94);

    // The Plugins window, alone: BEDROCK_SHOT_PLUGINS names a folder of
    // plugins (the repository's plugins\), copied into the run's data folder
    // and run there with a state of the run's own - Wikelo with things in
    // stock, a trade or two done, one accepted. Nothing else is shot.
    if (const char* from = DEV_ENV("BEDROCK_SHOT_PLUGINS")) {
        return run.shootPluginsAlone(from);
    }
    // BEDROCK_SHOT_ONLY=datarunner: the Datarunner's pictures alone, a
    // minute instead of the whole run; =settings the Settings' alone,
    // =wallet the Wallet page's
    if (const char* only = DEV_ENV("BEDROCK_SHOT_ONLY")) {
        if (std::string(only) == "datarunner") {
            run.shootDatarunner();
            return 0;
        }
        if (std::string(only) == "settings") {
            run.shootSettings();
            return 0;
        }
        if (std::string(only) == "wallet") {
            run.shootWallet();
            run.shootWalletPeriods();
            run.shootWalletActivity();
            return 0;
        }
        // =shops the Shops page's
        if (std::string(only) == "shops") {
            run.shootShops();
            return 0;
        }
        // =cockpit the Cockpit kit's
        if (std::string(only) == "cockpit") {
            run.shootCockpit();
            return 0;
        }
        // =news the news window's: 2.5, 2.0, the thank-you and the tour
        if (std::string(only) == "news") {
            run.shootNews();
            return 0;
        }
        // =refinery the Refinery window's
        if (std::string(only) == "refinery") {
            run.shootRefinery();
            return 0;
        }
        // =orefinder the Ore Finder's
        if (std::string(only) == "orefinder") {
            run.shootOreFinder();
            return 0;
        }
        // =strip the overlay's, with and without its strip of Bedrock's windows
        if (std::string(only) == "strip") {
            run.shootOverlay();
            run.shootOverlayStrip();
            run.shootStripWindow();
            run.shootStripWallet();
            return 0;
        }
    }
    run.shootMainWindow();
    run.shootSettings();
    run.shootWallet();
    run.shootWalletPeriods();
    run.shootWalletActivity();
    run.shootOverlay();
    run.shootOverlayStrip();
    run.shootStripWindow();
    run.shootStripWallet();
    run.shootOtherPlaces();
    run.shootRockView();
    run.shootMainCards();
    run.shootUexOffer();
    run.shootDatarunner();
    run.shootNews();
    run.shootLookingFor();
    run.shootOreFinder();
    run.shootRefinery();
    run.shootBlueprints();
    run.shootGrindPlanner();
    run.shootShops();   // (before the Notes window, which the rail would show open)
    run.shootNotes();
    run.shootCockpit();
    return 0;
}

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
