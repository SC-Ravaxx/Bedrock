// Shots of the Settings window: the colours, the sets made for colour
// blindness and the main window in one, a colour of one's own, the overlay's
// opacity, and the phone switched on - with what a phone or tablet is sent.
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

namespace SCMiner::dev_detail {

void ShotRun::shootSettings() {
    // The settings, behind the gear: Bedrock's own colours; how someone with
    // each kind of colour blindness sees them, and the set made for them;
    // the main window painted with one of the sets; and a colour of one's own
    {
        using namespace SCMiner;
        // the boxes that share rock scans and refinery workloads, as a
        // release shows them: this build carries no service's address; the
        // RSI Launcher's box, as on Windows; the game's texts as in the
        // Blueprints window
        gui.setRockShare(true, true);
        gui.setRefineryShare(true, true);
        gui.setLauncherStart(false, true, std::string());
        gui.setGameTexts(true, std::string());
        gui.setGameNames(false);
        // Game Telemetry: on in the PTU's settings, LIVE's game without it
        GameTelemetry::Channel live, ptu;
        live.name = "LIVE";
        ptu.name = "PTU";
        ptu.hasOption = true;
        ptu.on = true;
        gui.setGameTelemetry({live, ptu}, true, -1, false, std::string());
        // the page the Settings open at, General
        gui.openSettingsForShot();
        pump();
        shoot(gui.settingsHandle(), "settings.png", true);
        shoot(gui.windowHandle(), "main_settings_open.png");
        shootSettingsHint("settings_info.png", 0);
        // ...WINDOW SIZE's slider held at 150 %, as while it is dragged (the
        // windows take the size when it is let go)
        gui.windowSizeDragForShot(150);
        pump();
        shoot(gui.settingsHandle(), "settings_window_size.png", true);
        gui.windowSizeDragForShot(0);
        gui.setLauncherStart(true, true, std::string());
        pump();
        shoot(gui.settingsHandle(), "settings_launcher_on.png", true);
        gui.setLauncherStart(false, true, "Windows did not let Bedrock change its startup list");
        pump();
        shoot(gui.settingsHandle(), "settings_launcher_refused.png", true);
        gui.setLauncherStart(false, true, std::string());
        // ...the Star Citizen page: as it is; turned off while the game runs,
        // waiting for it to close; a change that did not take; nothing known yet
        gui.settingsPageForShot(MinerGUI::PAGE_GAME);
        pump();
        shoot(gui.settingsHandle(), "settings_game.png", true);
        shootSettingsHint("settings_game_info.png", 0);
        // ...on, and the running game's server not started: its port blocked
        gui.setGameTelemetryRefused("PTU", 2942);
        pump();
        shoot(gui.settingsHandle(), "settings_game_blocked.png", true);
        gui.setGameTelemetryRefused(std::string(), 0);
        gui.setGameTelemetry({live, ptu}, true, 0, true, std::string());
        pump();
        shoot(gui.settingsHandle(), "settings_game_waiting.png", true);
        gui.setGameTelemetry({live, ptu}, true, -1, false, "PTU: no settings file");
        pump();
        shoot(gui.settingsHandle(), "settings_game_refused.png", true);
        gui.setGameTelemetry({}, false, -1, false, std::string());
        pump();
        shoot(gui.settingsHandle(), "settings_game_looking.png", true);
        // ...LIVE's game still without the option, beside the PTU and the
        // TECH-PREVIEW: the states after the widest channel's name
        {
            GameTelemetry::Channel tech;
            tech.name = "TECH-PREVIEW";
            tech.hasOption = true;
            gui.setGameTelemetry({live, ptu, tech}, true, -1, false, std::string());
            pump();
            shoot(gui.settingsHandle(), "settings_game_three.png", true);
        }
        gui.setGameTelemetry({live, ptu}, true, -1, false, std::string());
        // ...a passphrase of the player's own: the field clicked and typed
        // into, and then - Enter - kept, the game turning the call down
        {
            pump();
            const Gdiplus::RectF field = gui.passphraseFieldForShot();
            const LPARAM middle = MAKELPARAM((int)(field.X + field.Width / 2), (int)(field.Y + field.Height / 2));
            SendMessageW(gui.settingsHandle(), WM_LBUTTONDOWN, 0, middle);
            SendMessageW(gui.settingsHandle(), WM_LBUTTONUP, 0, middle);
            for (const wchar_t c : std::wstring(L"otter-lamp-quartz")) {
                SendMessageW(gui.settingsHandle(), WM_CHAR, (WPARAM)c, 0);
            }
            pump();
            shoot(gui.settingsHandle(), "settings_game_passphrase.png", true);
            SendMessageW(gui.settingsHandle(), WM_KEYDOWN, VK_RETURN, 0);
            gui.setGameTelemetryTurnedDown("PTU");
            pump();
            shoot(gui.settingsHandle(), "settings_game_turned_down.png", true);
            gui.setGameTelemetryTurnedDown(std::string());
            gui.setTelemetryPassphrase(std::string());
        }
        // ...the colours
        gui.settingsPageForShot(MinerGUI::PAGE_COLOURS);
        pump();
        shoot(gui.settingsHandle(), "settings_colours.png", true);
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
        gui.settingsPageForShot(MinerGUI::PAGE_GENERAL);
        gui.setRockShare(false, true);
        pump();
        shoot(gui.settingsHandle(), "settings_rocks_off.png", true);
        gui.setRockShare(true, true);
        // ...and the box for a sound on a target ore ticked: set, never played
        gui.setTargetPing(true);
        pump();
        shoot(gui.settingsHandle(), "settings_ping_on.png", true);
        // ...with a sound of one's own in the ping's place, and a file refused
        // for each of the two reasons (made-up name; nothing is read or played)
        gui.setTargetSound("sonar_ping.wav");
        pump();
        shoot(gui.settingsHandle(), "settings_sound_own.png", true);
        gui.setTargetSound(std::string());
        gui.setTargetSoundRefused(1);
        pump();
        shoot(gui.settingsHandle(), "settings_sound_refused.png", true);
        gui.setTargetSoundRefused(2);
        pump();
        shoot(gui.settingsHandle(), "settings_sound_too_long.png", true);
        gui.setTargetSoundRefused(0);
        gui.setTargetPing(false);
        // ...and the overlay let see more of the game, in the preview at its
        // real size; put back after
        gui.settingsForShot((int)Colours::Set::Bedrock, Colours::Legendary, 0);
        gui.settingsPageForShot(MinerGUI::PAGE_OVERLAY);
        gui.setOverlayOpacityForShot(65);
        pump();
        shoot(gui.settingsHandle(), "settings_overlay_65.png", true);
        gui.setOverlayOpacityForShot(92);
        // ...and the phone switched on: its code and its address, with a
        // device watching. It listens on this machine alone here, and says
        // it is at a home network's address, the same in every picture.
        // Then what the device is sent of the window, at a phone's width.
        gui.settingsPageForShot(MinerGUI::PAGE_PHONE);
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
            gui.settingsPageForShot(MinerGUI::PAGE_PHONE);
            pump();
            shoot(gui.settingsHandle(), "settings_phone_off.png", true);
        } else {
            std::cout << "settings_phone.png: the phone did not start" << std::endl;
        }
        // ...the languages there are files for (made up: the run has none),
        // and one chosen for the next start; then none again
        gui.settingsPageForShot(MinerGUI::PAGE_GENERAL);
        gui.setLanguages({"de", "fr", "ja", "pt-BR", "zh-CN"}, std::string(), {L"", L"", L"", L"", L"Stiyl-Magnus"});
        pump();
        shoot(gui.settingsHandle(), "settings_languages.png", true);
        gui.settingsLanguageForShot("de");
        pump();
        shoot(gui.settingsHandle(), "settings_language_next.png", true);
        shootLanguageList();
        gui.setLanguages({}, std::string());
        gui.hideSettingsForShot();
        pump();
    }
}

// The page as it is with the pointer on its nth info mark, and the pointer off again
void ShotRun::shootSettingsHint(const std::string& name, int nth) {
    if (!gui.pointSettingsInfoForShot(nth)) {
        std::cout << name << ": no info mark to point at" << std::endl;
        return;
    }
    pump();
    shoot(gui.settingsHandle(), name, true);
    gui.pointSettingsInfoForShot(-1);
    pump();
}

// Settings > General with languages a server offers that there is no file of here: offered, one
// loading, then refused or taken - from the test index SCMINER_LANG_INDEX names, signed with the key
// SCMINER_LANG_KEYS names
void ShotRun::shootLanguageList() {
    const char* index = DEV_ENV("SCMINER_LANG_INDEX");
    if (index == nullptr) return;
    namespace Lang = SCMiner::Lang;
    namespace LangFeed = SCMiner::LangFeed;
    const auto keys = LangFeed::trustedKeys();
    const std::filesystem::path program = SCMiner::AppPaths::program();
    const std::vector<std::string> here = Lang::available();
    std::vector<std::wstring> by;
    for (const std::string& code : here) by.push_back(Lang::translatorOf(code));
    gui.setLanguages(here, std::string(), by);
    const LangFeed::Outcome list =
        LangFeed::look(index, std::string(), data, program, keys, LangFeed::overWeb());
    std::vector<std::string> listed;
    for (const LangFeed::Entry& entry : list.listed) listed.push_back(entry.code);
    gui.setServerLanguages(listed);
    pump();
    shoot(gui.settingsHandle(), "settings_language_offered.png", true);
    for (size_t i = 0; i < gui.languagesOffered().size(); i++) {
        const std::string code = gui.languagesOffered()[i];
        if (!gui.languageOnServer(code)) continue;
        gui.languageClicked(static_cast<int>(i));
        pump();
        shoot(gui.settingsHandle(), "settings_language_loading_" + code + ".png", true);
        const LangFeed::Outcome out =
            LangFeed::takePicked(index, list.listed, code, data, program, keys, LangFeed::overWeb());
        for (const std::string& line : out.lines) std::cout << line << std::endl;
        const bool taken = !out.taken.empty();
        if (taken) gui.languageArrived(code, out.translator, true);
        else gui.languageFailed(code, out.result);
        pump();
        shoot(gui.settingsHandle(),
              std::string("settings_language_") + (taken ? "taken_" : "failed_") + code + ".png", true);
    }
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
