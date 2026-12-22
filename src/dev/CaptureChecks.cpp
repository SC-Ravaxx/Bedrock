// Checks of how Bedrock reads the screen on this machine: how the screen is
// read (--capture, in every build), what one grab costs, whether a window kept
// out of captures stays out, and how well the view's motion reads off the live
// picture. The signature scan's own stages are in SignatureTools.cpp.

#include <iostream>
#include "DevSwitch.h"
#include <iomanip>
#include <sstream>
#include <algorithm>
#include <chrono>
#include <thread>
#include <fstream>
#include <string>
#include <vector>
#include <filesystem>
#include <map>
#include <array>
#include <functional>
#include <cstring>
#include <Windows.h>
#include <opencv2/opencv.hpp>
#include "Application.h"
#include "GameState.h"
#include "GamePlaces.h"
#include "ScanPanel.h"
#include "PanelShapes.h"
#include "TextLineReader.h"
#include "LoadoutReader.h"
#include "RockContents.h"
#include "MiningHardware.h"
#include "DevTools.h"
#include "DevShots.h"
#include "SelfTest.h"
#include "OCREngine.h"
#include "MiningLocations.h"
#include "AppPaths.h"
#include "Updater.h"
#include "resource.h"
#include "RefineryData.h"
#include "RefiningData.h"
#include "CraftingData.h"
#include "BlueprintLibrary.h"
#include "GameTexts.h"
#include "NoteBook.h"
#include "DataBackup.h"
#include "GameFiles.h"
#include "DevCommands.h"

#ifdef BEDROCK_DEV_TOOLS

#ifdef _WIN32
// --hidecheck: whether a window kept out of screen captures
// (WDA_EXCLUDEFROMCAPTURE, as the overlay is) is left out of the picture
// Bedrock takes of the screen - Desktop Duplication, or GDI where that is
// not to be had. A red square at the foot of the main screen for a moment:
// as it is, kept out, and kept out while translucent like the overlay; and
// as it is with Bedrock's own windows blacked out - on its own, under a
// green stand-in for the game's window (class CryENGINE), and over it.
int runHideCheck() {
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hbrBackground = CreateSolidBrush(RGB(255, 0, 0));
    wc.lpszClassName = L"BedrockCaptureCheck";
    RegisterClassW(&wc);
    const int size = 200;
    const int x = GetSystemMetrics(SM_CXSCREEN) - size - 100, y = GetSystemMetrics(SM_CYSCREEN) - size - 100;
    HWND w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, wc.lpszClassName, L"",
                             WS_POPUP | WS_VISIBLE, x, y, size, size, nullptr, nullptr, wc.hInstance, nullptr);
    if (!w) return 1;
    auto settle = [](int ms) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        MSG msg;
        while (std::chrono::steady_clock::now() < until) {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
            Sleep(10);
        }
    };
    SCMiner::ScreenCapture capture;
    SCMiner::CaptureRegion region;
    region.x = x + 20;
    region.y = y + 20;
    region.width = size - 40;
    region.height = size - 40;
    region.autoDetect = false;
    auto look = [&](const char* what) {
        settle(400);
        const cv::Mat shot = capture.captureRegion(region);
        const cv::Scalar mean = shot.empty() ? cv::Scalar() : cv::mean(shot);
        const bool red = mean[2] > 200 && mean[1] < 60 && mean[0] < 60;
        const bool green = mean[1] > 200 && mean[2] < 60 && mean[0] < 60;
        const bool black = mean[0] < 5 && mean[1] < 5 && mean[2] < 5;
        std::cout << what << ": "
                  << (red ? "the red square" : green ? "the game (green)" : black ? "black" : "what is under it") << "  (B "
                  << (int)mean[0] << " G " << (int)mean[1] << " R " << (int)mean[2] << ", via "
                  << (capture.lastSource() == SCMiner::ScreenCapture::Source::Gdi ? "GDI" : "Desktop Duplication")
                  << ")" << std::endl;
    };
    SCMiner::ScreenCapture::maskOwnWindows = false;
    look("as it is              ");
    const BOOL set = SetWindowDisplayAffinity(w, WDA_EXCLUDEFROMCAPTURE);
    look(set ? "kept out of captures   " : "kept out (call FAILED) ");
    SetWindowLongPtrW(w, GWL_EXSTYLE, GetWindowLongPtrW(w, GWL_EXSTYLE) | WS_EX_LAYERED);
    SetLayeredWindowAttributes(w, 0, 235, LWA_ALPHA);
    look("...and translucent     ");
    SetWindowDisplayAffinity(w, WDA_NONE);
    SCMiner::ScreenCapture::maskOwnWindows = true;
    look("as it is, own windows blacked out");
    // A stand-in for the game's window, round the square: what is under the
    // game is not in the picture, and must not black the game out
    WNDCLASSW gc{};
    gc.lpfnWndProc = DefWindowProcW;
    gc.hInstance = wc.hInstance;
    gc.hbrBackground = CreateSolidBrush(RGB(0, 255, 0));
    gc.lpszClassName = L"CryENGINE";
    RegisterClassW(&gc);
    HWND g = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, gc.lpszClassName, L"",
                             WS_POPUP | WS_VISIBLE, x - 40, y - 40, size + 80, size + 80, nullptr, nullptr,
                             wc.hInstance, nullptr);
    if (g) {
        SetWindowPos(w, g, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        look("under the game's window  ");
        SetWindowPos(w, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        look("over the game's window   ");
        DestroyWindow(g);
    }
    DestroyWindow(w);
    return 0;
}
#endif

namespace {
// The capture path as --grabtiming names it
const char* grabPathName(SCMiner::ScreenCapture::Source source) {
    switch (source) {
        case SCMiner::ScreenCapture::Source::DxgiHdr: return "Desktop Duplication, HDR (float, tone mapped here)";
        case SCMiner::ScreenCapture::Source::Dxgi: return "Desktop Duplication, SDR";
        case SCMiner::ScreenCapture::Source::Gdi: return "GDI BitBlt (duplication unavailable)";
        default: return "nothing captured";
    }
}
}  // namespace

// --grabtiming <w> <h> <times>: what one capture of a w x h piece of the
// game's viewport (the screen's middle without the game) costs - the glance
// captures its own small piece on every scan. A line for the first grab's
// capture path and one at each change of it or of its note, with the grab and
// its second: with SCMINER_DUPLICATION_REFUSE=<n> the first grabs come by GDI
// and the duplication comes back after DuplicationRetry's waits
int runGrabTiming(int w, int h, int times) {
    SCMiner::ScreenCapture capture;
    cv::Rect area(GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                  GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN));
    if (auto viewport = SCMiner::ScreenCapture::gameViewport()) area = *viewport;
    SCMiner::CaptureRegion region;
    region.x = area.x + (area.width - w) / 2;
    region.y = area.y + (area.height - h) / 2;
    region.width = w;
    region.height = h;
    region.autoDetect = false;
    const auto start = std::chrono::steady_clock::now();
    auto path = SCMiner::ScreenCapture::Source::None;
    std::string pathNote;
    auto notePath = [&](int grab) {
        if (capture.lastSource() == path && capture.captureNote() == pathNote) return;
        path = capture.lastSource();
        pathNote = capture.captureNote();
        const std::streamsize keep = std::cout.precision();
        std::cout << "grab " << grab << " at " << std::fixed << std::setprecision(2)
                  << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s: "
                  << grabPathName(path)
                  << (capture.captureNote().empty() ? std::string() : " - " + capture.captureNote()) << std::endl;
        std::cout.unsetf(std::ios::floatfield);
        std::cout.precision(keep);
    };
    cv::Mat frame = capture.captureRegion(region);   // the first builds the duplication
    notePath(0);
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < times; i++) {
        frame = capture.captureRegion(region);
        notePath(i + 1);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / times;
    std::cout << w << "x" << h << ": " << ms << " ms a grab, " << (frame.empty() ? "nothing came back" : "ok")
              << std::endl;
    return 0;
}

#endif  // BEDROCK_DEV_TOOLS

// Reports how the screen is actually being read, and what it costs.
//
// This is the first thing to check when nothing is recognised on a machine
// that used to work. An HDR display read through GDI hands the reader a white
// slab where the HUD text should be - measured on one scene, 22.7 % of the
// screen centre was pure white against 0.4 % with HDR switched off - and
// nothing downstream can recover pixels that are all exactly 255.
int runCaptureCheck() {
    SCMiner::ScreenCapture capture;

    cv::Rect area(GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                  GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN));
    if (auto viewport = SCMiner::ScreenCapture::gameViewport()) {
        area = *viewport;
        std::cout << "Game viewport : " << area.width << "x" << area.height
                  << " at " << area.x << "," << area.y << std::endl;
        std::cout << "HUD scale     : "
                  << static_cast<double>(area.height) / SCMiner::GlyphReader::REFERENCE_VIEWPORT_HEIGHT
                  << " (reference " << SCMiner::GlyphReader::REFERENCE_VIEWPORT_HEIGHT << " px tall)" << std::endl;
    } else {
        std::cout << "Game viewport : not found - measuring the whole desktop" << std::endl;
    }

    SCMiner::CaptureRegion region;
    region.x = area.x;
    region.y = area.y;
    region.width = area.width;
    region.height = area.height;

    cv::Mat frame = capture.captureRegion(region);
    if (frame.empty()) {
        std::cout << "Capture       : FAILED - nothing came back" << std::endl;
        return 1;
    }

    const char* how = "?";
    switch (capture.lastSource()) {
        case SCMiner::ScreenCapture::Source::DxgiHdr: how = "Desktop Duplication, HDR (float, tone mapped here)"; break;
        case SCMiner::ScreenCapture::Source::Dxgi:    how = "Desktop Duplication, SDR"; break;
        case SCMiner::ScreenCapture::Source::Gdi:     how = "GDI BitBlt (duplication unavailable)"; break;
        default: break;
    }
    std::cout << "Capture path  : " << how << std::endl;
    if (!capture.captureNote().empty()) {
        std::cout << "  duplication : " << capture.captureNote() << std::endl;
    }
    std::cout << "Frame         : " << frame.cols << "x" << frame.rows << std::endl;
    if (!capture.rawStats().empty()) {
        std::cout << "Light         : " << capture.rawStats() << std::endl;
    }

    // The middle band is where the HUD and the markers live; the edges are
    // cockpit and sky and would only dilute the number.
    cv::Rect band(frame.cols / 4, frame.rows / 4, frame.cols / 2, frame.rows / 2);
    cv::Mat centre = frame(band);
    cv::Mat gray, low, high;
    cv::cvtColor(centre, gray, cv::COLOR_BGR2GRAY);
    const double clipped = 100.0 * cv::countNonZero(gray >= 250) / gray.total();
    const double dark = 100.0 * cv::countNonZero(gray <= 5) / gray.total();
    std::cout << std::fixed << std::setprecision(1)
              << "Pure white    : " << clipped << " %  (a healthy capture is under ~3 %)" << std::endl
              << "Pure black    : " << dark << " %" << std::endl
              << "Mean brightness: " << cv::mean(gray)[0] << std::endl;
    if (clipped > 8.0) {
        std::cout << "\n  WARNING: the highlights are being cut off. If this display runs in\n"
                     "  HDR and the path above says GDI, that is the cause - the reader is\n"
                     "  being handed a white slab. Either let duplication work or turn HDR off."
                  << std::endl;
    }

    // into the data folder's debug\, beside the app's own pictures: the exe's
    // folder may be one the player cannot write
    const std::filesystem::path debug = SCMiner::AppPaths::data() / "debug";
    std::error_code ec;
    std::filesystem::create_directories(debug, ec);
    const std::string saved = (debug / "capture_check.png").string();
    cv::imwrite(saved, frame);
    std::cout << "\nSaved " << saved << std::endl;
    return 0;
}

#ifdef BEDROCK_DEV_TOOLS

// Watches the live picture and reports how well the view movement can be read
// out of it, band by band.
//
// Phase correlation over the whole search area has to cope with parts that do
// NOT move: the canopy frame, the ship's own instruments. They pull the answer
// towards zero and drag the confidence down. A horizontal band that contains
// only world - the compass ribbon, the horizon, terrain - moves cleanly, so
// splitting the area into bands and asking each one separately says where the
// usable signal actually is.
int runMotionCheck(int seconds) {
    SCMiner::ScreenCapture capture;

    SCMiner::CaptureRegion region;
    int margin = 400;
    {
        // the aim box as the app keeps it, in the data folder
        std::ifstream file(SCMiner::AppPaths::data() / "region_config.txt");
        std::string line;
        while (std::getline(file, line)) {
            const size_t pos = line.find('=');
            if (pos == std::string::npos) continue;
            const std::string key = line.substr(0, pos);
            int value = 0;
            try { value = std::stoi(line.substr(pos + 1)); } catch (...) { continue; }
            if (key == "x") region.x = value;
            else if (key == "y") region.y = value;
            else if (key == "width") region.width = value;
            else if (key == "height") region.height = value;
            else if (key == "trackmargin") margin = value;
        }
    }
    const cv::Rect marked(region.x, region.y, region.width, region.height);
    region.x -= margin;
    region.y -= margin;
    region.width += 2 * margin;
    region.height += 2 * margin;
    std::cout << "Marked region : " << marked.x << "," << marked.y << "  "
              << marked.width << "x" << marked.height << std::endl;
    std::cout << "Search area   : " << region.width << "x" << region.height
              << " (margin " << margin << ")" << std::endl;
    std::cout << "\nMove the view while this runs.\n" << std::endl;

    constexpr int BANDS = 6;
    cv::Mat previous;
    std::vector<std::vector<double>> responses(BANDS + 1);
    std::vector<std::vector<double>> shifts(BANDS + 1);

    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    int frames = 0;
    while (std::chrono::steady_clock::now() < until) {
        cv::Mat shot = capture.captureRegion(region);
        if (shot.empty()) break;
        cv::Mat grey;
        cv::cvtColor(shot, grey, cv::COLOR_BGR2GRAY);
        grey.convertTo(grey, CV_32F, 1.0 / 255.0);

        if (previous.size() == grey.size()) {
            frames++;
            double r = 0.0;
            cv::Point2d d = cv::phaseCorrelate(previous, grey, cv::noArray(), &r);
            responses[BANDS].push_back(r);
            shifts[BANDS].push_back(d.x);

            const int bandHeight = grey.rows / BANDS;
            for (int b = 0; b < BANDS; b++) {
                const cv::Rect strip(0, b * bandHeight, grey.cols, bandHeight);
                double br = 0.0;
                cv::Point2d bd = cv::phaseCorrelate(previous(strip), grey(strip), cv::noArray(), &br);
                responses[b].push_back(br);
                shifts[b].push_back(bd.x);
            }
        }
        previous = grey;
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
    }

    if (frames < 2) {
        std::cout << "Not enough frames captured." << std::endl;
        return 1;
    }

    auto median = [](std::vector<double> v) {
        std::sort(v.begin(), v.end());
        return v.empty() ? 0.0 : v[v.size() / 2];
    };
    auto usable = [](const std::vector<double>& v) {
        int n = 0;
        for (double x : v) if (x >= 0.15) n++;
        return n;
    };

    std::cout << frames << " frame pairs\n" << std::endl;
    std::cout << "band   rows              median r   usable(>=0.15)   median dx" << std::endl;
    const int bandHeight = previous.rows / BANDS;
    for (int b = 0; b < BANDS; b++) {
        std::cout << "  " << b << "    " << std::setw(4) << b * bandHeight << "-"
                  << std::setw(4) << (b + 1) * bandHeight << "          "
                  << std::fixed << std::setprecision(3) << std::setw(6) << median(responses[b])
                  << "        " << std::setw(3) << usable(responses[b]) << "/" << frames
                  << "          " << std::setprecision(1) << std::setw(6) << median(shifts[b])
                  << std::endl;
    }
    std::cout << "  all  whole area          "
              << std::fixed << std::setprecision(3) << std::setw(6) << median(responses[BANDS])
              << "        " << std::setw(3) << usable(responses[BANDS]) << "/" << frames
              << "          " << std::setprecision(1) << std::setw(6) << median(shifts[BANDS])
              << std::endl;
    return 0;
}

#endif  // BEDROCK_DEV_TOOLS
