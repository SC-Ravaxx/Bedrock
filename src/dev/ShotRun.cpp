// The screenshot run's shared helpers: a reading put on the window, the
// message pump, a window as a picture (grabbed, saved, shot), a phone's picture
// of a view, and UEX's market for an ore as the rock view and the Ore Finder
// show it. The windows' shots are in the Shots*.cpp files.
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

// The UEX marketplace for the pictures: listings from a snapshot of the
// marketplace for Ouratite - prices, qualities, places and ages - under
// made-up names, and when each was put up and last renewed. Counted back
// from now.
std::shared_ptr<const std::vector<SCMiner::UexListing>> shotListings(const std::string& ore, long long now) {
    struct Row {
        bool buying; double price; const char* unit; int quality; const char* title; const char* place; const char* user;
        double days; double renewed;   // days since it went up; since its player last renewed it (0: never)
    };
    static const Row ouratite[] = {
        {true, 81000000, "unit", -1, "WTB 1000Q Ouratite", "", "Kestrel_Forge", 0.5, 0},
        {true, 80000000, "scu", 1000, "WTB Ouratite q1000", "", "Arclight_Mats", 1, 0},
        {true, 30000000, "scu", 960, "WTB Ouratite Q960", "", "Halcyon_Trade", 82, 8},
        {true, 25000000, "unit", 960, "Ouratite", "", "Moss_Crafting", 0.2, 0},
        {true, 10000000, "scu", 960, "Ouratite Q960", "New Babbage", "Old_Ledger", 40, 0},
        {false, 35000000, "scu", 960, "960q Ouratite - 35M/SCU - 1.7 SCU in stock", "Ruin Station", "Ruin_Runner", 3, 0},
        {false, 34000000, "scu", 960, "Ouratite 960Q", "CRU-L1", "Vela_Mining", 6, 0},
        {false, 30000000, "unit", 960, "Ouratite", "Levski", "Delamar_Rocks", 9, 0},
        {false, 12000000, "scu", 896, "Ouratite 896", "Area 18", "Dust_Collector", 63, 21},
        {false, 2500000, "scu", 700, "Ouratite Q700, bulk", "Orison", "Cloudview_Ore", 2, 0},
    };
    static const Row hephaestanite[] = {
        {true, 1500000, "scu", 950, "WTB Hephaestanite 950+", "", "Forge_Seeker", 2, 0},
        {true, 900000, "scu", 900, "Buying Hephaestanite Q900", "", "Old_Ledger", 20, 0},
        {false, 1800000, "scu", 960, "Hephaestanite 960", "Levski", "Delamar_Rocks", 4, 0},
    };
    static const Row hadanite[] = {
        {true, 900000, "cscu", 800, "WTB Hadanite 800+", "", "Gem_Cutter", 1, 0},
        {false, 650000, "unit", -1, "Hadanite, cleaned", "GrimHEX", "Yela_Digger", 5, 0},
    };
    // (an ore with a long name: the market's heading runs into its count)
    static const Row quantainium[] = {
        {true, 2200000, "scu", 900, "WTB Quantainium Q900+", "", "Forge_Seeker", 1, 0},
        {true, 1600000, "scu", 700, "Buying Quantainium, any quality", "", "Old_Ledger", 12, 0},
        {false, 2400000, "scu", 985, "Quantainium Q985 - refined, waiting at CRU-L1", "CRU-L1", "Vela_Mining", 2, 0},
        {false, 1900000, "scu", 920, "Quantainium 920", "Levski", "Delamar_Rocks", 7, 0},
        {false, 1750000, "scu", 870, "Quantainium Q870, bulk", "Orison", "Cloudview_Ore", 15, 4},
    };
    const Row* rows = nullptr;
    size_t count = 0;
    if (ore == "Ouratite") { rows = ouratite; count = sizeof(ouratite) / sizeof(ouratite[0]); }
    if (ore == "Hephaestanite") { rows = hephaestanite; count = sizeof(hephaestanite) / sizeof(hephaestanite[0]); }
    if (ore == "Hadanite") { rows = hadanite; count = sizeof(hadanite) / sizeof(hadanite[0]); }
    if (ore == "Quantainium") { rows = quantainium; count = sizeof(quantainium) / sizeof(quantainium[0]); }
    auto out = std::make_shared<std::vector<SCMiner::UexListing>>();
    for (size_t i = 0; i < count; i++) {
        SCMiner::UexListing listing;
        listing.id = (long long)i + 1;
        listing.slug = "shot-listing-" + std::to_string(i + 1);
        listing.title = rows[i].title;
        listing.buying = rows[i].buying;
        listing.price = rows[i].price;
        listing.unit = rows[i].unit;
        listing.currency = "UEC";
        listing.quality = rows[i].quality;
        listing.location = rows[i].place;
        listing.user = rows[i].user;
        listing.added = now - (long long)(rows[i].days * 86400);
        listing.renewed = rows[i].renewed > 0 ? now - (long long)(rows[i].renewed * 86400) : listing.added;
        out->push_back(listing);
    }
    std::sort(out->begin(), out->end(), [](const SCMiner::UexListing& a, const SCMiner::UexListing& b) { return a.price > b.price; });
    return out;
}

void ShotRun::scanned(int value, double read) {
    // ...in two steps: outOfPlace() answers for the LAST analysis, and
    // the order arguments are evaluated in is the compiler's to choose
    const auto results = analyzer.analyzeSignature(value);
    gui.updateResults(value, results, read, analyzer.outOfPlace());
}

void ShotRun::pump() {
    for (int i = 0; i < 12; i++) {
        gui.processMessages();
        Sleep(20);
    }
}

// One window as a picture. A window read through PrintWindow is painted
// now first: PrintWindow hands back what the window last painted, and at
// BEDROCK_SHOT_SCALE=150 the glass takes longer than the pumping, so the
// picture would show the step before.
cv::Mat ShotRun::grab(HWND target, bool direct, bool& ok) {
    ok = true;
    RECT rc{};
    GetClientRect(target, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return cv::Mat();
    if (!direct) {
        // Painted now, and then DWM given the frame: PRINTWINDOW with
        // PW_RENDERFULLCONTENT reads what DWM last took, and a paint
        // that is done is not yet taken
        RedrawWindow(target, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
#ifdef _WIN32
        DwmFlush();
        DwmFlush();
#endif
    }
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, rc.right, rc.bottom);
    HGDIOBJ old = SelectObject(mem, bmp);
    // The planner is painted straight into the bitmap: DWM never composes
    // a window parked at -32000 and PrintWindow then hands back white
    if (direct && target == gui.notesHandle()) gui.paintNotesTo(mem);
    else if (direct && target == gui.craftingHandle()) gui.paintCraftingTo(mem);
    else if (direct && target == gui.refineryHandle()) gui.paintRefineryTo(mem);
    else if (direct && target == gui.grindHandle()) gui.paintGrindTo(mem);
    else if (direct && target == gui.walletWindowHandle()) gui.paintWalletWindowTo(mem);
    else if (direct && target == gui.shotHandle()) gui.paintShotTo(mem);
    else if (direct && target == gui.newsHandle()) gui.paintNewsTo(mem);
    else if (direct && target == gui.settingsHandle()) gui.paintSettingsTo(mem);
    else if (direct && target == gui.pluginsWindow()) gui.paintPluginsTo(mem);
    else if (direct) gui.paintPlannerTo(mem);
    else {
#ifdef _WIN32
        // The overlay is kept out of every capture (toggleOverlayMode),
        // PrintWindow's too, which leaves overlay_*.png black. Let in for
        // the picture, and kept out again.
        DWORD affinity = WDA_NONE;
        GetWindowDisplayAffinity(target, &affinity);
        if (affinity != WDA_NONE) {
            SetWindowDisplayAffinity(target, WDA_NONE);
            DwmFlush();
        }
#endif
        // Read twice: at BEDROCK_SHOT_SCALE=150 the first read of a
        // window that had just changed came back one step behind
        PrintWindow(target, mem, PW_CLIENTONLY | 0x2 /*PW_RENDERFULLCONTENT*/);
#ifdef _WIN32
        DwmFlush();
#endif
        ok = PrintWindow(target, mem, PW_CLIENTONLY | 0x2 /*PW_RENDERFULLCONTENT*/) != FALSE;
#ifdef _WIN32
        if (affinity != WDA_NONE) SetWindowDisplayAffinity(target, affinity);
#endif
    }
    BITMAPINFOHEADER bi{};
    bi.biSize = sizeof(bi);
    bi.biWidth = rc.right;
    bi.biHeight = -rc.bottom;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;
    cv::Mat img(rc.bottom, rc.right, CV_8UC4);
    // GetDIBits wants a bitmap that no DC has selected
    SelectObject(mem, old);
    GetDIBits(mem, bmp, 0, rc.bottom, img.data, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    cv::Mat bgr;
    cv::cvtColor(img, bgr, cv::COLOR_BGRA2BGR);
    return bgr;
}

void ShotRun::save(const cv::Mat& bgr, const std::string& name, bool ok) {
    cv::imwrite(dir + "/" + name, bgr);
    std::cout << name << ": " << bgr.cols << "x" << bgr.rows << (ok ? "" : " (PrintWindow failed)")
              << ", mean " << cv::mean(bgr)[0] << std::endl;
}

void ShotRun::shoot(HWND target, const std::string& name, bool direct) {
    if (!target) return;   // a window that is not open: no picture and no line
    bool ok = true;
    const cv::Mat bgr = grab(target, direct, ok);
    if (bgr.empty()) {
        std::cout << name << ": window has no size" << std::endl;
        return;
    }
    save(bgr, name, ok);
}

// What a phone or tablet is sent of a view (MinerGUI::phonePicture), as
// wide as it stands on its screen
void ShotRun::shootPhone(SCMiner::PhoneServer::View view, int devicePixels, const std::string& name) {
    const auto from = std::chrono::steady_clock::now();
    const SCMiner::PhoneServer::Picture picture = gui.phonePictureForShot(view, devicePixels);
    const auto drawn = std::chrono::steady_clock::now();
    if (picture.width <= 0 || picture.height <= 0) {
        std::cout << name << ": nothing drawn" << std::endl;
        return;
    }
    const std::vector<uint8_t> png = SCMiner::PhoneServer::png(picture);
    const auto packed = std::chrono::steady_clock::now();
    const cv::Mat bgra(picture.height, picture.width, CV_8UC4, const_cast<uint8_t*>(picture.bgra.data()));
    cv::Mat bgr;
    cv::cvtColor(bgra, bgr, cv::COLOR_BGRA2BGR);
    save(bgr, name, true);
    // ...and what it costs: the drawing, on the window's thread, and the
    // PNG the device is sent
    const auto ms = [](auto a, auto b) {
        return (long long)std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count();
    };
    std::cout << "    drawn in " << ms(from, drawn) << " ms, PNG " << png.size() / 1024 << " KB in " << ms(drawn, packed)
              << " ms" << std::endl;
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
