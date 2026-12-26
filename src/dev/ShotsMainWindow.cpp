// Shots of the main window: its first run and its matches, the compact overlay,
// the matches at other places, the About, Backup and What's New cards and the
// list of ores looked for. The rock view and the other windows have files of
// their own.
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

void ShotRun::shootMainWindow() {
    pump();
    {
        wchar_t title[128] = {};
        GetWindowTextW(gui.windowHandle(), title, 127);
        std::wstring wide(title);
        // each character cut to its low byte, as the string's iterator
        // constructor did: the title is ASCII
        std::string narrow;
        for (const wchar_t c : wide) narrow += static_cast<char>(c);
        std::cout << "window title: " << narrow << " (" << wide.size() << " chars)" << std::endl;
    }
    // The first minute, before anything has been read: the borderless notice
    // is up and everything below it has to clear it.
    gui.firstRunForShot();
    pump();
    shoot(gui.windowHandle(), "first_run.png");
    scanned(31185, 94);
    pump();

    shoot(gui.windowHandle(), "main.png");
    // ...and a route plotted through the Aaron Halo: the band to leave
    // quantum travel in, between the place and the signature, until the
    // next scan
    gui.setPlace("Stanton - ARC-L1", "", true);
    gui.setRoute("ARC-L1", "CRU-L4");
    pump();
    shoot(gui.windowHandle(), "main_halo.png");
    gui.setRoute("", "");
    gui.setPlace("Pyro - Monox", analyzer.placeFilter());
    pump();
    // ...and the three matches the place rules out, opened from the line
    // they fold into
    gui.matchesOpenForShot(true);
    pump();
    shoot(gui.windowHandle(), "main_matches_open.png");
    gui.matchesOpenForShot(false);
    pump();
    // 22,180 holds Hephaestanite, which the demo list is looking for: the
    // row blinks, and the blink is held on for the picture - in the compact
    // overlay too
    scanned(22180, 91);
    gui.setPulseForShot(true);
    pump();
    shoot(gui.windowHandle(), "main_blink.png");
    // ...and a gathering order taken in the game: its ores blink as well,
    // and the field names what it wants
    for (int c = 0; c < SCMiner::REP_CONTRACT_COUNT; c++) {
        const SCMiner::RepContract& rc = SCMiner::REP_CONTRACTS[c];
        if (rc.oreCount != 2 || std::string(SCMiner::ORDER_ORES[rc.oreFirst].name) != "Hephaestanite") continue;
        SCMiner::MinerGUI::ContractNow order;
        order.contract = &rc;
        order.running = true;
        gui.setContractsNow({order});
        pump();
        shoot(gui.windowHandle(), "main_order.png");
        gui.setContractsNow({});
        pump();
        break;
    }
}

void ShotRun::shootOverlay() {
    gui.toggleOverlayMode();
    pump();
    shoot(gui.windowHandle(), "overlay.png");
    gui.setOverlayTextForShot(1.5f);
    pump();
    shoot(gui.windowHandle(), "overlay_text_150_matches.png");
    gui.setOverlayTextForShot(1.0f);
    pump();
    // ...and the same window with an update waiting. The chip in the corner
    // is the only thing in this mode a click can reach, and the only place
    // a player who never leaves the overlay is told there is one at all.
    gui.setUpdateStatus(3, "1.2.9", "a newer one", 0);
    pump();
    shoot(gui.windowHandle(), "overlay_update.png");
    // A chip nobody can press is a picture. Two things stand in the way of
    // one in this mode - the client area answers every hit test as a drag
    // handle, and the click handler turns around at the overlay guard - so
    // the harness presses it and says which of the two let it through.
    {
        const Gdiplus::RectF chip = gui.updateChipForShot();
        bool arrived = false;
        gui.setUpdateActionCallback([&arrived] { arrived = true; });
        POINT centre = {(LONG)(chip.X + chip.Width / 2), (LONG)(chip.Y + chip.Height / 2)};
        POINT onScreen = centre;
        ClientToScreen(gui.windowHandle(), &onScreen);
        const LRESULT where = SendMessageW(gui.windowHandle(), WM_NCHITTEST, 0,
                                           MAKELPARAM(onScreen.x, onScreen.y));
        SendMessageW(gui.windowHandle(), WM_LBUTTONDOWN, 0, MAKELPARAM(centre.x, centre.y));
        gui.setUpdateActionCallback(nullptr);
        std::cout << "overlay update chip: " << (chip.Width > 0 ? "drawn" : "MISSING")
                  << ", hit test " << (where == HTCLIENT ? "HTCLIENT" : "not client")
                  << ", click " << (arrived ? "arrived" : "LOST") << std::endl;
    }
    gui.setUpdateStatus(-1, "", "", 0);
    pump();
    gui.toggleOverlayMode();
    pump();
    gui.setPulseForShot(false);
}

void ShotRun::shootOtherPlaces() {
    // 119,000: read right, and not to be had from the four ores the tables
    // list for Monox. The window says so rather than greying six guesses
    // from elsewhere out of the way.
    scanned(119000, 95);
    pump();
    shoot(gui.windowHandle(), "main_unlisted.png");
    // 28,000 out in open space at Nyx - the log naming the system itself
    // as the start of a route. Salvage x14 can be out there, a ROC field
    // of seven cannot; that row says "not in open space" rather than "not
    // in NYX", and the ship's own line says where it is
    analyzer.setSystemFilter("NYX");
    analyzer.setPlaceFilter("");
    analyzer.setGround(SCMiner::SignatureAnalyzer::Ground::Space);
    gui.setCurrentSystem("NYX");
    gui.setPlace("Nyx - Open space", "", true);
    scanned(28000, 96);
    pump();
    shoot(gui.windowHandle(), "main_space.png");
    // 12,855 is Aluminium x3 and nothing else. In Stanton its list has
    // Lagrange C, five points long, and from Pyro the belt with a sentence
    // for a note: rows that take a second line. Then back to open space at
    // Nyx for what follows.
    analyzer.setSystemFilter("STANTON");
    gui.setCurrentSystem("Stanton");
    gui.setPlace("Stanton - Open space", "", true);
    scanned(12855, 97);
    pump();
    shoot(gui.windowHandle(), "main_long_places.png");
    analyzer.setSystemFilter("NYX");
    gui.setCurrentSystem("NYX");
    gui.setPlace("Nyx - Open space", "", true);
    scanned(28000, 96);
    pump();
}

void ShotRun::shootMainCards() {
    // ...and back to Monox for the rest of the pictures
    analyzer.setSystemFilter("PYRO");
    analyzer.setPlaceFilter("Pyro II (Monox)");
    analyzer.setGround(SCMiner::SignatureAnalyzer::Ground::Surface);
    gui.setCurrentSystem("Pyro");
    gui.setPlace("Pyro - Monox", analyzer.placeFilter());
    scanned(31185, 94);
    gui.openAboutForShot();
    pump();
    shoot(gui.windowHandle(), "about.png");
    gui.openAboutForShot();   // ...and shut again
    pump();
    gui.openBackupForShot();
    pump();
    shoot(gui.windowHandle(), "backup.png");
    gui.backupResultForShot(false);
    pump();
    shoot(gui.windowHandle(), "backup_restored.png");
    gui.backupResultForShot(true);
    pump();
    shoot(gui.windowHandle(), "backup_refused.png");
    // ...and shut again through the window's own click handler, so the
    // action row comes back the way it does for a player
    SendMessageW(gui.windowHandle(), WM_LBUTTONDOWN, 0, MAKELPARAM(4, 4));
    pump();
    // The card that puts itself up once after an update. Here on purpose:
    // it is the one thing in the app nobody asks to see, so a picture of it
    // is the only way to find out it has grown a line too long.
    gui.showWhatsNew();
    pump();
    shoot(gui.windowHandle(), "whats_new.png");
    // ...and part way down it, which is the only way to see that the middle
    // scrolls while the name and the foot stay put
    gui.scrollWhatsNewForShot(420.0f);
    pump();
    shoot(gui.windowHandle(), "whats_new_scrolled.png");
    // ...and further down, to the end of the newest version's entry
    gui.scrollWhatsNewForShot(420.0f);
    pump();
    shoot(gui.windowHandle(), "whats_new_further.png");
    SendMessageW(gui.windowHandle(), WM_LBUTTONDOWN, 0, MAKELPARAM(4, 4));
    pump();
}

void ShotRun::shootLookingFor() {
    gui.openLookingForShot();
    pump();
    shoot(gui.windowHandle(), "looking_for.png");
    // ...and three letters typed into it. POSTED, not sent: they have to go
    // the way a real key goes - through the pump, past the shortcuts and
    // IsDialogMessage, through TranslateMessage into WM_CHAR. The picture
    // shows that typing gets through.
    for (wchar_t key : {L'H', L'E', L'P'}) {
        PostMessageW(gui.windowHandle(), WM_KEYDOWN, (WPARAM)key, 0);
        PostMessageW(gui.windowHandle(), WM_KEYUP, (WPARAM)key, 0xC0000000);
    }
    pump();
    shoot(gui.windowHandle(), "looking_for_typed.png");
    gui.setLookingOpenForShot(false);
    pump();
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
