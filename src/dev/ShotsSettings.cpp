// Shots of the Settings window: the colours, the sets made for colour
// blindness and the main window in one, a colour of one's own, the overlay's
// opacity, and the phone switched on - with what a phone or tablet is sent.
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

void ShotRun::shootSettings() {
    // The settings, behind the gear: Bedrock's own colours; how someone with
    // each kind of colour blindness sees them, and the set made for them;
    // the main window painted with one of the sets; and a colour of one's own
    {
        using namespace SCMiner;
        // the box that shares rock scans, as a release shows it: this build
        // carries no service's address
        gui.setRockShare(true, true);
        gui.openSettingsForShot();
        pump();
        shoot(gui.settingsHandle(), "settings.png", true);
        shoot(gui.windowHandle(), "main_settings_open.png");
        gui.settingsForShot(-1, Colours::Rare, (int)Colours::Vision::Deuteranopia);
        pump();
        shoot(gui.settingsHandle(), "settings_bedrock_deuteranopia.png", true);
        const char* const kinds[3] = {"protanopia", "deuteranopia", "tritanopia"};
        for (int k = 1; k <= 3; k++) {
            gui.settingsForShot(k, Colours::Good, k);
            pump();
            shoot(gui.settingsHandle(), std::string("settings_") + kinds[k - 1] + ".png", true);
        }
        gui.settingsForShot((int)Colours::Set::Deuteranopia, Colours::LookedFor, 0);
        pump();
        shoot(gui.windowHandle(), "main_deuteranopia.png");
        gui.settingsForShot((int)Colours::Set::Bedrock, Colours::Legendary, 0);
        gui.settingsColourForShot(Colours::Epic, 0xD25AB4);
        pump();
        shoot(gui.settingsHandle(), "settings_own.png", true);
        gui.setRockShare(false, true);
        pump();
        shoot(gui.settingsHandle(), "settings_rocks_off.png", true);
        gui.setRockShare(true, true);
        // ...and the overlay let see more of the game, in the preview at its
        // real size; put back after
        gui.settingsForShot((int)Colours::Set::Bedrock, Colours::Legendary, 0);
        gui.setOverlayOpacityForShot(65);
        pump();
        shoot(gui.settingsHandle(), "settings_overlay_65.png", true);
        gui.setOverlayOpacityForShot(92);
        // ...and the phone switched on: its code and its address, with a
        // device watching. It listens on this machine alone here, and says
        // it is at a home network's address, the same in every picture.
        // Then what the device is sent of the window, at a phone's width.
        if (gui.phoneForShot("192.168.178.20")) {
            PhoneServer::fetchLocal(gui.phonePort(), "/" + gui.phoneToken() + "/state?view=window&w=1170");
            pump();
            shoot(gui.settingsHandle(), "settings_phone.png", true);
            shootPhone(PhoneServer::View::Window, 1170, "phone_window.png");
            shootPhone(PhoneServer::View::Window, 1640, "phone_window_tablet.png");
            // ...and used from there: a tap on the ores field opens their
            // list on the phone's picture, a tap off it shuts it again
            int tx = 0, ty = 0;
            shootPhone(PhoneServer::View::Window, 1170, "phone_window_before_tap.png");
            if (gui.phoneSpotForShot(PhoneServer::View::Window, "looking", tx, ty)) {
                std::cout << "phone tap on the ores field at " << tx << "," << ty << std::endl;
                gui.phoneTapForShot(PhoneServer::View::Window, tx, ty);
                pump();
                shootPhone(PhoneServer::View::Window, 1170, "phone_window_tapped.png");
                gui.phoneTapForShot(PhoneServer::View::Window, 6, 6);
                pump();
                shootPhone(PhoneServer::View::Window, 1170, "phone_window_tapped_off.png");
            } else {
                std::cout << "phone_window_tapped.png: no ores field to tap" << std::endl;
            }
            // ...and what works at the PC alone is not in it: the ? card's
            // links are words there, the ship's crafted bonus a figure, and
            // a card the PC answers - the Datarunner's - leaves the page
            // under it
            gui.openAboutForShot();
            pump();
            shootPhone(PhoneServer::View::Window, 1170, "phone_window_about.png");
            gui.openAboutForShot();   // (shut again)
            gui.showLoadoutForShot(true);
            pump();
            shootPhone(PhoneServer::View::Window, 1170, "phone_window_loadout.png");
            gui.showLoadoutForShot(false);
            gui.railPickForShot(SCMiner::MinerGUI::RailItem::Datarunner);
            pump();
            shootPhone(PhoneServer::View::Window, 1170, "phone_window_pc_card.png");
            gui.railPickForShot(SCMiner::MinerGUI::RailItem::Scan);
            pump();
            // BEDROCK_SHOT_PHONE_HOLD=30 keeps it up that many seconds more,
            // drawing for a device as it does, for a browser on this machine
            // to be pointed at the address it prints
            if (const char* hold = DEV_ENV("BEDROCK_SHOT_PHONE_HOLD")) {
                const int seconds = std::atoi(hold);
                std::cout << "phone: http://127.0.0.1:" << gui.phonePort() << "/" << gui.phoneToken() << "/ for "
                          << seconds << " s" << std::endl;
                const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
                while (std::chrono::steady_clock::now() < until) pump();
            }
            gui.phoneOffForShot();
        } else {
            std::cout << "settings_phone.png: the phone did not start" << std::endl;
        }
        gui.hideSettingsForShot();
        pump();
    }
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
