#pragma once
// The screenshot run as it goes from window to window: what runScreenshots
// (DevShots.cpp) sets up and every stretch of the run shares - the folders,
// the window and the analyzer, the helpers of ShotRun.cpp - and one member per
// stretch, each defined in the Shots*.cpp of its window or card.
#include "MinerGUI.h"
#include "SignatureAnalyzer.h"
#include "UexMarket.h"

#include <Windows.h>
#include <opencv2/core.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

namespace SCMiner::dev_detail {

struct ShotRun {
    const std::string& dir;                // where the pictures go
    std::error_code& ec;
    std::filesystem::path& data;           // the run's own data folder
    SCMiner::MinerGUI& gui;
    SCMiner::SignatureAnalyzer& analyzer;

    // ShotRun.cpp
    void scanned(int value, double read);
    void pump();
    cv::Mat grab(HWND target, bool direct, bool& ok);
    void save(const cv::Mat& bgr, const std::string& name, bool ok);
    void shoot(HWND target, const std::string& name, bool direct = false);
    void shootPhone(SCMiner::PhoneServer::View view, int devicePixels, const std::string& name);
    // ShotsStripWindow.cpp: the overlay's card and its strip's window on a desk, the strip beside the card
    void shootStripDesk(const std::string& name);
    // ...and the side a drop docked it on, kept at a start and at that screen's edge (OverlayStrip::sideKept)
    void shootStripSide(const cv::Mat& card, const cv::Mat& strip, SCMiner::OverlayStrip::Side docked, bool ok);

    // The run, in the order runScreenshots calls it
    int shootPluginsAlone(const char* from);   // ShotsPlugins.cpp - a run of its own
    void shootMainWindow();                    // ShotsMainWindow.cpp
    void shootSettings();                      // ShotsSettings.cpp
    void shootLanguageList();
    void shootSettingsHint(const std::string& name, int nth);                  // ShotsSettings.cpp - in shootSettings
    void shootWallet();                        // ShotsWallet.cpp
    void shootWalletPeriods();                 // ShotsWallet.cpp
    void shootWalletActivity();                // ShotsWallet.cpp
    void shootOverlay();                       // ShotsMainWindow.cpp
    void shootOverlayStrip();                  // ShotsOverlayStrip.cpp
    void shootStripWindow();                   // ShotsStripWindow.cpp
    void shootStripWallet();                   // ShotsStripWallet.cpp
    void shootWalletWindow();                  // ShotsStripWallet.cpp - in shootWallet, on its standard day
    void shootOtherPlaces();                   // ShotsMainWindow.cpp
    void shootRockView();                      // ShotsRockView.cpp
    void shootSmallRock();                     // ShotsRockView.cpp - in shootRockView, on its Prospector
    void shootMainCards();                     // ShotsMainWindow.cpp
    void shootUexOffer();                      // ShotsUex.cpp
    void shootShops();                         // ShotsShops.cpp
    void shootCockpit();                       // ShotsCockpit.cpp
    void shootDatarunner();                    // ShotsUex.cpp
    void shootNews();                          // ShotsNews.cpp
    void shootLookingFor();                    // ShotsMainWindow.cpp
    void shootOreFinder();                     // ShotsOreFinder.cpp
    void shootRefinery();                      // ShotsRefinery.cpp
    void shootBlueprints();                    // ShotsBlueprints.cpp
    void shootBlueprintHovers();               // ShotsBlueprints.cpp
    void shootGrindPlanner();                  // ShotsBlueprints.cpp
    void shootRepeatsNote();                   // ShotsBlueprints.cpp - in shootGrindPlanner
    void shootNotes();                         // ShotsNotes.cpp
    void shootNotesStates();                   // ShotsNotes.cpp
};

// A tool window's client on a 1080 px screen at 125 %: 1001 px under its
// title, 800 unscaled - the pictures of a window shorter than its page
constexpr int SHORT_TOOL_H = 800;

// UEX's marketplace for an ore, as the rock view and the Ore Finder are shown
// it (ShotRun.cpp)
std::shared_ptr<const std::vector<SCMiner::UexListing>> shotListings(const std::string& ore, long long now);

}  // namespace SCMiner::dev_detail
