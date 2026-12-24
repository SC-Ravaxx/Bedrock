// The self-test of the marker label's pure part (MarkerLabel.h): the words it
// takes from the matches, the rim's ten seconds, its place under the marker,
// when it is up, and the follow step on the repository's marker pictures moved
// by known offsets - and on one with the marker taken out.
#include "SelfTestSupport.h"
#include "MarkerLabel.h"
#include "ShownSignature.h"
#ifdef _WIN32
#include "DxgiCapture.h"
#include "MarkerLabelWindow.h"
#include "MinerGUI.h"
#else
#include "LinuxDesktop.h"
#include "MarkerLabelX11.h"
#include "PortalCapture.h"
#include "ScreenCapture.h"
#endif

#include <chrono>
#include <cstdio>
#include <cstring>
#include <opencv2/imgproc.hpp>

namespace selftest_detail {

namespace {

std::string rectText(const cv::Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.width) + "x" +
           std::to_string(r.height);
}

std::string narrow(const std::wstring& w) {
    std::string out;
    for (wchar_t c : w) out += (c < 128) ? static_cast<char>(c) : '?';
    return out;
}

SCMiner::AnalysisResult row(const char* name, int cluster, double difference, bool here) {
    SCMiner::AnalysisResult r;
    r.name = name;
    r.clusterSize = cluster;
    r.difference = difference;
    r.inSelectedSystem = here;
    return r;
}

// The picture moved by (dx, dy) whole or half pixels, its edges repeated
cv::Mat moved(const cv::Mat& picture, double dx, double dy) {
    const cv::Mat shift = (cv::Mat_<double>(2, 3) << 1, 0, dx, 0, 1, dy);
    cv::Mat out;
    cv::warpAffine(picture, out, shift, picture.size(), cv::INTER_LINEAR, cv::BORDER_REPLICATE);
    return out;
}

}  // namespace

void checkMarkerLabel(bool& allPassed) {
    namespace ML = SCMiner::MarkerLabel;

    // ---- the words: the overlay's first, green-framed row, or nothing ----
    {
        auto words = ML::wordsFor({row("Savrilium", 1, 0.0, true), row("Torite", 1, 40.0, true)}, false);
        allPassed &= check(words && words->text == L"Savrilium" && words->mineral == "Savrilium",
                           "marker label: an exact first row gives its name (got '" +
                               (words ? narrow(words->text) : std::string("nothing")) + "')");
        words = ML::wordsFor({row("Torite", 3, 0.0, true)}, false);
        allPassed &= check(words && words->text == L"Torite \u00D73",
                           "marker label: a cluster's count follows the name as on the overlay's row (got '" +
                               (words ? narrow(words->text) : std::string("nothing")) + "')");
        allPassed &= check(!ML::wordsFor({row("Torite", 1, 12.0, true)}, false),
                           "marker label: nothing for no exact match");
        allPassed &= check(!ML::wordsFor({row("Gold", 1, 0.0, false)}, false) &&
                               ML::wordsFor({row("Gold", 1, 0.0, false)}, true),
                           "marker label: nothing for a first row greyed out as not of this place - but the row "
                           "where the place explains none of the matches");
        allPassed &= check(!ML::wordsFor({}, false), "marker label: nothing without a match (a probable misread)");
        // ...and off the table, as --analyze has them: 3,200 and 11,700
        SCMiner::SignatureAnalyzer table;
        const auto savrilium = ML::wordsFor(table.analyzeSignature(3200), false);
        const auto torite = ML::wordsFor(table.analyzeSignature(11700), false);
        allPassed &= check(savrilium && savrilium->text == L"Savrilium" && torite && torite->text == L"Torite \u00D73",
                           "marker label: 3,200 says Savrilium, 11,700 Torite x3 (got '" +
                               (savrilium ? narrow(savrilium->text) : std::string("nothing")) + "', '" +
                               (torite ? narrow(torite->text) : std::string("nothing")) + "')");
    }

    // ---- the rim: on the overlay's beat, the first ten seconds only ----
    allPassed &= check(ML::rimOn(true, 0.0, true) && ML::rimOn(true, 9.9, true) && !ML::rimOn(true, 9.9, false),
                       "marker label: a wanted ore's rim is lit on the beat for the first 10 s");
    allPassed &= check(!ML::rimOn(true, 10.0, true) && !ML::rimOn(true, 60.0, true),
                       "marker label: ...and never after them");
    allPassed &= check(!ML::rimOn(false, 0.0, true), "marker label: no rim for an ore nobody wants");

    // ---- the place: centred under the marker, half its height off ----
    {
        const cv::Rect screen(0, 0, 5120, 1440);
        const cv::Size label(120, 28);
        const cv::Rect under = ML::placeFor(cv::Rect(2500, 400, 64, 25), label, screen);
        allPassed &= check(under == cv::Rect(2472, 439, 120, 28),
                           "marker label: centred under the marker, 14 px (half its height) below it (got " +
                               rectText(under) + ")");
        const cv::Rect above = ML::placeFor(cv::Rect(2500, 1400, 64, 25), label, screen);
        allPassed &= check(above == cv::Rect(2472, 1358, 120, 28),
                           "marker label: above the marker at the viewport's bottom edge (got " + rectText(above) +
                               ")");
        const cv::Rect left = ML::placeFor(cv::Rect(10, 400, 64, 25), label, screen);
        const cv::Rect right = ML::placeFor(cv::Rect(5100, 400, 64, 25), label, screen);
        allPassed &= check(left == cv::Rect(0, 439, 120, 28) && right == cv::Rect(5000, 439, 120, 28),
                           "marker label: pushed in at the sides (got " + rectText(left) + ", " + rectText(right) +
                               ")");
        // a viewport on the second screen, its own edges
        const cv::Rect second = ML::placeFor(cv::Rect(1930, 1050, 64, 25), label, cv::Rect(1920, 0, 1920, 1080));
        allPassed &= check(second == cv::Rect(1920, 1008, 120, 28),
                           "marker label: inside a viewport off the screen's corner (got " + rectText(second) + ")");
    }

    // ---- up or not: the table of conditions ----
    {
        ML::Conditions up;
        up.settingOn = up.live = up.gameInFront = up.sighted = true;
        up.rockInView = false;
        up.sinceSeen = 0.4;
        bool each = ML::shown(up);
        std::string which;
        auto without = [&](const char* name, auto change) {
            ML::Conditions c = up;
            change(c);
            if (ML::shown(c)) {
                each = false;
                which += std::string(" ") + name;
            }
        };
        without("setting", [](ML::Conditions& c) { c.settingOn = false; });
        without("live", [](ML::Conditions& c) { c.live = false; });
        without("rock", [](ML::Conditions& c) { c.rockInView = true; });
        without("front", [](ML::Conditions& c) { c.gameInFront = false; });
        without("sighted", [](ML::Conditions& c) { c.sighted = false; });
        without("lost", [](ML::Conditions& c) { c.sinceSeen = 0.6; });
        allPassed &= check(each, "marker label: up while scanning a sighted marker with the game in front; gone with "
                                 "the setting, live, the rock's panel, the game behind, the value, half a second "
                                 "unseen" + (which.empty() ? std::string() : " (stayed up without:" + which + ")"));
    }

    // ---- nothing to follow, nothing done: the follower searches only while the label is up ----
    {
        const cv::Rect screen(0, 0, 5120, 1440), plate(2500, 400, 92, 48);
        ML::Follower f;
        bool ok = !f.searchNow(0.0, screen).has_value();   // never sighted
        f.sighted(plate, 1.0);
        const auto first = f.searchNow(1.0, screen);
        ok &= first.has_value() && first->height == plate.height * 7;   // wide: three plate heights about it
        // the marker missed on every tick: wide searches for half a second, then down
        int wide = 0;
        for (int k = 0; k < 120; k++) {
            const double t = 1.0 + k / 60.0;
            if (const auto box = f.searchNow(t, screen)) {
                wide++;
                ML::Step miss;
                miss.place = f.plate();
                f.stepped(miss, t);
            }
        }
        const bool downAfter = !f.up();
        // down: no search at all on any later tick, until the next accepted reading
        int later = 0;
        for (int k = 0; k < 600; k++) {
            if (f.searchNow(3.0 + k / 60.0, screen)) later++;
        }
        f.sighted(plate, 20.0);
        const bool again = f.searchNow(20.0, screen).has_value();
        // found on every tick it stays up, the near box
        for (int k = 1; k <= 120; k++) {
            ML::Step found;
            found.found = true;
            found.place = plate;
            if (f.searchNow(20.0 + k / 60.0, screen)) f.stepped(found, 20.0 + k / 60.0);
        }
        const auto nearBox = f.searchNow(22.1, screen);
        const bool kept = f.up() && nearBox.has_value() && nearBox->height == plate.height * 3;
        // taken down from outside (the setting, the value, the game behind): nothing either
        f.takeDown();
        const bool taken = !f.searchNow(22.2, screen).has_value();
        ok &= wide == 31 && downAfter && later == 0 && again && kept && taken;
        allPassed &= check(ok, "marker label: the follower searches only while the label is up - wide for half a "
                               "second after the marker is lost, then nothing (no grab, no search) until the next "
                               "accepted reading; nothing either once taken down (got " +
                                   std::to_string(wide) + " wide searches, down " + (downAfter ? "yes" : "no") +
                                   ", " + std::to_string(later) + " later, up again " + (again ? "yes" : "no") +
                                   ", followed " + (kept ? "yes" : "no") + ", taken down " + (taken ? "yes" : "no") +
                                   ")");
    }

    // ---- where it looks next ----
    {
        const cv::Rect last(100, 100, 64, 25);
        const cv::Rect close = ML::searchBox(last, false, cv::Rect(0, 0, 1000, 1000));
        const cv::Rect wide = ML::searchBox(last, true, cv::Rect(0, 0, 1000, 1000));
        const cv::Rect cut = ML::searchBox(last, true, cv::Rect(0, 0, 150, 150));
        allPassed &= check(close == cv::Rect(75, 75, 114, 75) && wide == cv::Rect(25, 25, 214, 175) &&
                               cut == cv::Rect(25, 25, 125, 125),
                           "marker label: it looks a plate's height about the last place, three after a miss, "
                           "inside the viewport (got " + rectText(close) + ", " + rectText(wide) + ", " +
                               rectText(cut) + ")");
    }

#ifdef _WIN32
    // ---- the scan beside the follower: no wait for a frame the follower has just asked for ----
    {
        using us = std::chrono::microseconds;
        const us freshFor = us(16667) + us(10000);   // a 60 Hz tick and the margin
        const unsigned asked = SCMiner::DxgiCapture::waitFor(-1, true, us(10000), freshFor);
        const unsigned stale = SCMiner::DxgiCapture::waitFor(-1, true, us(30000), freshFor);
        const unsigned never = SCMiner::DxgiCapture::waitFor(-1, true, us(10000), us(0));
        const unsigned blank = SCMiner::DxgiCapture::waitFor(-1, false, us(1000), freshFor);
        const unsigned given = SCMiner::DxgiCapture::waitFor(5, true, us(1000), freshFor);
        allPassed &= check(asked == 0 && stale == 16 && never == 16 && blank == 16 && given == 5,
                           "marker label: the scan takes what the follower asked for less than its tick and the "
                           "margin ago without waiting for a frame, and waits as before without it (got " +
                               std::to_string(asked) + ", " + std::to_string(stale) + ", " + std::to_string(never) +
                               ", " + std::to_string(blank) + ", " + std::to_string(given) + ")");
    }

    // ---- without Desktop Duplication: the follower's boxes by GDI, as the scan's own pictures ----
    {
        using SC = SCMiner::ScreenCapture;
        const bool rule = SC::followByGdi(false, true) && !SC::followByGdi(true, true) &&
                          !SC::followByGdi(false, false) && !SC::followByGdi(true, false);
        const cv::Mat box = SC::grabBoxGdi(cv::Rect(0, 0, 40, 24));
        allPassed &= check(rule && box.cols == 40 && box.rows == 24 && box.type() == CV_8UC3,
                           "marker label: without Desktop Duplication the follower takes its box by GDI where the "
                           "scan's own pictures come by GDI too, never mixed with duplication (rule " +
                               std::string(rule ? "kept" : "BROKEN") + ", a 40x24 GDI box came back " +
                               std::to_string(box.cols) + "x" + std::to_string(box.rows) + ")");
    }

    // ---- the picture: the overlay's card, dot and words; the rim only when lit ----
    {
        ULONG_PTR token = 0;
        Gdiplus::GdiplusStartupInput input;
        const bool started = Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok;
        ML::Paint how;
        how.fontPx = 18.0f;
        how.scale = 1.0f;
        how.cardAlpha = 235;   // the overlay's 92 %
        how.dot = 0xFF00FF;    // Savrilium's magenta
        const ML::Words words{L"Savrilium", "Savrilium"};
        const ML::Picture plain = ML::paint(words, how);
        how.rim = true;
        const ML::Picture rimmed = ML::paint(words, how);
        auto at = [](const ML::Picture& p, int x, int y) { return p.pixels[static_cast<size_t>(y) * p.width + x]; };
        auto alpha = [](std::uint32_t px) { return static_cast<int>(px >> 24); };
        auto red = [](std::uint32_t px) { return static_cast<int>((px >> 16) & 0xFF); };
        auto green = [](std::uint32_t px) { return static_cast<int>((px >> 8) & 0xFF); };
        auto blue = [](std::uint32_t px) { return static_cast<int>(px & 0xFF); };
        bool look = started && plain.height == 28 && plain.width > 60 && rimmed.width == plain.width &&
                    rimmed.height == plain.height;
        std::string got = std::to_string(plain.width) + "x" + std::to_string(plain.height);
        bool rimOnly = look;
        if (look) {
            const int mid = plain.height / 2;
            const std::uint32_t corner = at(plain, 0, 0), card = at(plain, plain.width - 4, mid), dot = at(plain, 12, mid);
            bool ink = false;   // an opaque, light pixel among the words
            for (int y = 0; y < plain.height && !ink; y++) {
                for (int x = 9 + 7 + 6; x < plain.width - 9 && !ink; x++) {
                    const std::uint32_t px = at(plain, x, y);
                    ink = alpha(px) == 255 && red(px) > 200 && green(px) > 200 && blue(px) > 200;
                }
            }
            got += ", corner alpha " + std::to_string(alpha(corner)) + ", card alpha " + std::to_string(alpha(card)) +
                   ", dot " + std::to_string(alpha(dot)) + "/" + std::to_string(red(dot)) + "," +
                   std::to_string(green(dot)) + "," + std::to_string(blue(dot)) + (ink ? ", words opaque" : ", no ink");
            look = alpha(corner) == 0 && std::abs(alpha(card) - 235) <= 2 && red(card) < 40 && alpha(dot) == 255 &&
                   red(dot) > 240 && green(dot) < 20 && blue(dot) > 240 && ink;
            // the rim: red on the edge where lit, nowhere without it; inside
            // the edge's three pixels - and off the rounded corners, where the
            // edge bends inwards (radius 8) - both pictures alike
            int edgeRed = 0, plainRed = 0;
            for (int x = 0; x < 3; x++) {
                const std::uint32_t lit = at(rimmed, x, mid), unlit = at(plain, x, mid);
                if (red(lit) > 150 && green(lit) < 130 && alpha(lit) > 150) edgeRed++;
                if (red(unlit) > 100) plainRed++;
            }
            bool alike = true;
            const int w = plain.width, h = plain.height;
            for (int y = 3; y < h - 3 && alike; y++) {
                for (int x = 3; x < w - 3 && alike; x++) {
                    if ((x < 11 || x >= w - 11) && (y < 11 || y >= h - 11)) continue;
                    alike = at(plain, x, y) == at(rimmed, x, y);
                }
            }
            rimOnly = edgeRed > 0 && plainRed == 0 && alike;
            got += "; red edge pixels " + std::to_string(edgeRed) + " lit, " + std::to_string(plainRed) + " unlit" +
                   (alike ? ", inside alike" : ", inside DIFFERS");
        }
        allPassed &= check(look, "marker label: the picture is the overlay's card at its opacity with clear rounded "
                                 "corners, the ore's dot and the words opaque (" + got + ")");
        allPassed &= check(rimOnly, "marker label: a lit rim is red on the card's edge and only there - card, dot "
                                    "and words as without it");

        // the window itself, made hidden and never shown: its styles, the
        // picture in by UpdateLayeredWindow (far off the screen), the
        // affinity by the overlay's capture rule; destroyed again
        const HWND hwnd = SCMiner::MarkerLabelWindow::makeWindow();
        bool window = hwnd != nullptr && started && plain.width > 0;
        std::string seen = hwnd ? "" : "no window";
        if (hwnd) {
            bool visible = IsWindowVisible(hwnd) != FALSE;
            const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
            const LONG_PTR want = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST;
            const bool styles = (ex & want) == want && (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_POPUP) != 0;
            BITMAPINFO info{};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = plain.width;
            info.bmiHeader.biHeight = -plain.height;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            void* bits = nullptr;
            HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
            if (bitmap && bits) std::memcpy(bits, plain.pixels.data(), plain.pixels.size() * sizeof(std::uint32_t));
            const bool in = bitmap && bits &&
                            SCMiner::MarkerLabelWindow::putPicture(hwnd, bitmap, cv::Size(plain.width, plain.height),
                                                                   cv::Point(-32000, -32000));
            RECT r{};
            GetWindowRect(hwnd, &r);
            const bool sized = r.right - r.left == plain.width && r.bottom - r.top == plain.height;
            visible |= IsWindowVisible(hwnd) != FALSE;
            DWORD outAffinity = 99, inAffinity = 99;
            const bool setOut =
                SCMiner::MarkerLabelWindow::excludeFromCaptures(hwnd, SCMiner::MinerGUI::keptOutOfCaptures(true, true, false));
            GetWindowDisplayAffinity(hwnd, &outAffinity);
            const bool setIn =
                SCMiner::MarkerLabelWindow::excludeFromCaptures(hwnd, SCMiner::MinerGUI::keptOutOfCaptures(true, true, true));
            GetWindowDisplayAffinity(hwnd, &inAffinity);
            visible |= IsWindowVisible(hwnd) != FALSE;
            DestroyWindow(hwnd);
            if (bitmap) DeleteObject(bitmap);
            window = window && styles && in && sized && setOut && setIn && outAffinity == WDA_EXCLUDEFROMCAPTURE &&
                     inAffinity == WDA_NONE && !visible;
            seen = std::string(styles ? "styles kept" : "STYLES MISSING") + (in ? ", picture in" : ", NO PICTURE") +
                   (sized ? "" : ", NOT SIZED") + ", affinity out " + std::to_string(outAffinity) + " / in " +
                   std::to_string(inAffinity) + (setOut && setIn ? "" : " (SET FAILED)") +
                   (visible ? ", VISIBLE" : ", never visible");
        }
        allPassed &= check(window, "marker label: its window made hidden - layered, click-through, never activated, "
                                   "a tool window, topmost; a painted picture goes in by UpdateLayeredWindow; out of "
                                   "screen captures by the overlay's rule with \"Show in screen captures\" off, in "
                                   "them with it on; destroyed, never shown (" + seen + ")");

        // The game in front: the game itself, or a window of Bedrock's own -
        // the overlay is switched on and off by a click on Bedrock, which
        // puts Bedrock in front. Two hidden windows stand in for the game and
        // for Bedrock's overlay; the desktop window is another program's.
        {
            const HWND game = SCMiner::MarkerLabelWindow::makeWindow();
            const HWND overlay = SCMiner::MarkerLabelWindow::makeWindow();
            const HWND other = GetDesktopWindow();
            DWORD otherProcess = 0;
            GetWindowThreadProcessId(other, &otherProcess);
            const bool standIns = game && overlay && otherProcess != GetCurrentProcessId();
            using W = SCMiner::MarkerLabelWindow;
            const bool gameFront = W::gameInFront(game, game);
            const bool ownFront = W::gameInFront(overlay, game);
            const bool otherFront = W::gameInFront(other, game);
            const bool noFront = W::gameInFront(nullptr, game);
            const bool noGame = W::gameInFront(overlay, nullptr);
            if (game) DestroyWindow(game);
            if (overlay) DestroyWindow(overlay);
            allPassed &= check(standIns && gameFront && ownFront && !otherFront && !noFront && !noGame,
                               std::string("marker label: the game counts as in front while it or one of "
                                           "Bedrock's own windows (the overlay after its switch) is the foreground "
                                           "window, not while another program's is, none is, or there is no game (") +
                                   (standIns ? "" : "NO STAND-INS, ") + "game " + (gameFront ? "in" : "OUT") +
                                   ", Bedrock's " + (ownFront ? "in" : "OUT") + ", another program's " +
                                   (otherFront ? "IN" : "out") + ", none " + (noFront ? "IN" : "out") +
                                   ", no game " + (noGame ? "IN" : "out") + ")");
        }
        if (started) Gdiplus::GdiplusShutdown(token);
    }
#else
    // ---- Linux: the label's X11 window (MarkerLabelX11.h) - what its thread
    //      sends the server, checked without one ----
    {
        namespace X = SCMiner::MarkerLabelX11;
        // the picture as the shim's GDI+ paints it, as Windows' check has it
        ML::Paint how;
        how.fontPx = 18.0f;
        how.scale = 1.0f;
        how.cardAlpha = 235;   // the overlay's 92 %
        how.dot = 0xFF00FF;    // Savrilium's magenta
        const ML::Words words{L"Savrilium", "Savrilium"};
        const ML::Picture plain = ML::paint(words, how);
        how.rim = true;
        const ML::Picture rimmed = ML::paint(words, how);
        auto at = [](const ML::Picture& p, int x, int y) { return p.pixels[static_cast<size_t>(y) * p.width + x]; };
        auto alpha = [](std::uint32_t px) { return static_cast<int>(px >> 24); };
        auto red = [](std::uint32_t px) { return static_cast<int>((px >> 16) & 0xFF); };
        auto green = [](std::uint32_t px) { return static_cast<int>((px >> 8) & 0xFF); };
        auto blue = [](std::uint32_t px) { return static_cast<int>(px & 0xFF); };
        bool look = plain.height == 28 && plain.width > 60 && rimmed.width == plain.width &&
                    rimmed.height == plain.height &&
                    plain.pixels.size() == static_cast<size_t>(plain.width) * plain.height;
        std::string got = std::to_string(plain.width) + "x" + std::to_string(plain.height);
        bool rimOnly = look;
        if (look) {
            const int mid = plain.height / 2;
            const std::uint32_t corner = at(plain, 0, 0), card = at(plain, plain.width - 4, mid), dot = at(plain, 12, mid);
            bool ink = false;
            for (int y = 0; y < plain.height && !ink; y++) {
                for (int x = 9 + 7 + 6; x < plain.width - 9 && !ink; x++) {
                    const std::uint32_t px = at(plain, x, y);
                    ink = alpha(px) == 255 && red(px) > 200 && green(px) > 200 && blue(px) > 200;
                }
            }
            got += ", corner alpha " + std::to_string(alpha(corner)) + ", card alpha " + std::to_string(alpha(card)) +
                   ", dot " + std::to_string(alpha(dot)) + "/" + std::to_string(red(dot)) + "," +
                   std::to_string(green(dot)) + "," + std::to_string(blue(dot)) + (ink ? ", words opaque" : ", no ink");
            look = alpha(corner) == 0 && std::abs(alpha(card) - 235) <= 2 && red(card) < 40 && alpha(dot) == 255 &&
                   red(dot) > 240 && green(dot) < 20 && blue(dot) > 240 && ink;
            int edgeRed = 0, plainRed = 0;
            for (int x = 0; x < 3; x++) {
                const std::uint32_t lit = at(rimmed, x, mid), unlit = at(plain, x, mid);
                if (red(lit) > 150 && green(lit) < 130 && alpha(lit) > 150) edgeRed++;
                if (red(unlit) > 100) plainRed++;
            }
            bool alike = true;
            const int w = plain.width, h = plain.height;
            for (int y = 3; y < h - 3 && alike; y++) {
                for (int x = 3; x < w - 3 && alike; x++) {
                    if ((x < 11 || x >= w - 11) && (y < 11 || y >= h - 11)) continue;
                    alike = at(plain, x, y) == at(rimmed, x, y);
                }
            }
            rimOnly = edgeRed > 0 && plainRed == 0 && alike;
            got += "; red edge pixels " + std::to_string(edgeRed) + " lit, " + std::to_string(plainRed) + " unlit" +
                   (alike ? ", inside alike" : ", inside DIFFERS");
        }
        allPassed &= check(look, "marker label (Linux): the picture painted through the shim's GDI+ is the overlay's "
                                 "card at its opacity with clear rounded corners, the ore's dot and the words opaque (" +
                                     got + ")");
        allPassed &= check(rimOnly, "marker label (Linux): a lit rim is red on the card's edge and only there");

        // the ARGB window's bytes (a compositor runs): premultiplied - no
        // colour over its alpha, the corners clear - and the opaque card's
        // the same colours taken out of it
        bool premultiplied = look, opaqueSame = look;
        std::string seen;
        if (look) {
            const std::vector<std::uint8_t> argb = X::argbBytes(plain), opaque = X::opaqueBytes(plain);
            int over = 0, worst = 0;
            for (size_t i = 0; i + 3 < argb.size(); i += 4) {
                for (int k = 0; k < 3; k++) {
                    if (argb[i + k] > argb[i + 3]) over++;
                    if (argb[i + 3] > 0) {
                        const int straight = (argb[i + k] * 255 + argb[i + 3] / 2) / argb[i + 3];
                        worst = (std::max)(worst, std::abs((std::min)(255, straight) - opaque[i + k]));
                    }
                }
            }
            const std::uint32_t card = at(plain, plain.width - 4, plain.height / 2);
            const size_t c = (static_cast<size_t>(plain.height / 2) * plain.width + plain.width - 4) * 4;
            premultiplied = argb.size() == plain.pixels.size() * 4 && over == 0 && argb[0] == 0 && argb[1] == 0 &&
                            argb[2] == 0 && argb[3] == 0 && argb[c] == blue(card) && argb[c + 1] == green(card) &&
                            argb[c + 2] == red(card) && argb[c + 3] == alpha(card);
            opaqueSame = opaque.size() == argb.size() && worst == 0 && opaque[c + 3] == 255 &&
                         std::abs(opaque[c + 2] * alpha(card) / 255 - red(card)) <= 1;
            seen = std::to_string(over) + " channels over their alpha, corner " + std::to_string(argb[3]) +
                   ", the card's opaque red " + std::to_string(opaque[c + 2]) + " for " + std::to_string(red(card)) +
                   " at alpha " + std::to_string(alpha(card));
        }
        allPassed &= check(premultiplied && opaqueSame,
                           "marker label (Linux): the ARGB window gets the picture premultiplied (B, G, R, A; no "
                           "colour over its alpha, the corners clear), the opaque card its colours out of the "
                           "premultiplication (" + seen + ")");

        // ...and without a compositor the card's rounded shape: SHAPE's
        // rectangles cover exactly the pixels of alpha 128 and over
        bool shaped = look;
        std::string shapeSeen;
        if (look) {
            const std::vector<cv::Rect> rects = X::shapeOf(plain);
            cv::Mat covered(plain.height, plain.width, CV_8U, cv::Scalar(0));
            bool inside = true;
            for (const cv::Rect& r : rects) {
                inside &= (r & cv::Rect(0, 0, plain.width, plain.height)) == r;
                covered(r & cv::Rect(0, 0, plain.width, plain.height)) += 1;
            }
            int wrong = 0, twice = 0;
            for (int y = 0; y < plain.height; y++) {
                for (int x = 0; x < plain.width; x++) {
                    const bool want = alpha(at(plain, x, y)) >= X::SHAPE_ALPHA;
                    const int n = covered.at<unsigned char>(y, x);
                    if (n > 1) twice++;
                    if ((n > 0) != want) wrong++;
                }
            }
            shaped = inside && wrong == 0 && twice == 0 && !rects.empty() && rects.size() < 60 &&
                     covered.at<unsigned char>(0, 0) == 0 && covered.at<unsigned char>(plain.height / 2, 2) == 1;
            shapeSeen = std::to_string(rects.size()) + " rectangles, " + std::to_string(wrong) + " pixels wrong, " +
                        std::to_string(twice) + " twice";
        }
        allPassed &= check(shaped, "marker label (Linux): without a compositor the opaque card is cut to its rounded "
                                   "shape - SHAPE's rectangles cover the pixels of alpha 128 and over, nothing else (" +
                                       shapeSeen + ")");

        // the input region: no rectangle at all - every click goes through
        const std::vector<cv::Rect> input = X::inputRegion();
        const std::vector<std::uint8_t> request = X::shapeRectangles(0x2600001, X::SHAPE_INPUT, input);
        std::uint16_t length = 0;
        std::uint32_t target = 0;
        if (request.size() >= 12) {
            std::memcpy(&length, &request[2], 2);
            std::memcpy(&target, &request[8], 4);
        }
        const std::vector<std::uint8_t> bounding =
            X::shapeRectangles(0x2600001, X::SHAPE_BOUNDING, {cv::Rect(2, 0, 116, 1), cv::Rect(0, 1, 120, 26)});
        allPassed &= check(input.empty() && request.size() == 16 && request[1] == 1 && length == 4 && request[4] == 0 &&
                               request[5] == 2 && target == 0x2600001 && bounding.size() == 32 && bounding[5] == 0,
                           "marker label (Linux): its input region is empty - SHAPE's Rectangles request (1) sets the "
                           "input region (2) to no rectangle, 16 bytes; the card's shape is the bounding region (0) (" +
                               std::to_string(input.size()) + " rectangles, " + std::to_string(request.size()) +
                               " bytes, kind " + std::to_string(request.size() > 5 ? request[5] : -1) + ")");

        // the stacking request: each move goes up over every other window too
        const X::Configure move = X::moveAbove(cv::Point(-5, 700));
        const X::Configure place = X::placeAbove(cv::Rect(2572, 489, 120, 28));
        // ConfigureWindow's bits: x 1, y 2, width 4, height 8, stack mode 64; Above 0
        const bool stacked = move.mask == (1 | 2 | 64) && move.values.size() == 3 &&
                             move.values[0] == static_cast<std::uint32_t>(-5) && move.values[1] == 700 &&
                             move.values[2] == 0 && place.mask == (1 | 2 | 4 | 8 | 64) && place.values.size() == 5 &&
                             place.values[0] == 2572 && place.values[1] == 489 && place.values[2] == 120 &&
                             place.values[3] == 28 && place.values[4] == 0;
        allPassed &= check(stacked, "marker label (Linux): a move is a ConfigureWindow of x, y and stack mode Above - "
                                    "over the game again with every move; shown, its size too (mask " +
                                        std::to_string(move.mask) + " / " + std::to_string(place.mask) + ")");

        // the place on the root: placeFor's place in the game window's own
        // pixels, moved by where the window stands on the root
        const cv::Rect window(0, 0, 5120, 1440);
        const cv::Rect inWindow = ML::placeFor(cv::Rect(2500, 400, 64, 25), cv::Size(120, 28), window);
        const cv::Rect onRoot = X::onRoot(inWindow, cv::Point(100, 50));
        const cv::Rect leftScreen = X::onRoot(inWindow, cv::Point(-2560, 0));
        const cv::Rect edge = X::onRoot(ML::placeFor(cv::Rect(5100, 1400, 64, 25), cv::Size(120, 28), window),
                                        cv::Point(1920, 135));
        allPassed &= check(inWindow == cv::Rect(2472, 439, 120, 28) && onRoot == cv::Rect(2572, 489, 120, 28) &&
                               leftScreen == cv::Rect(-88, 439, 120, 28) && edge == cv::Rect(6920, 1493, 120, 28),
                           "marker label (Linux): its place on the root is placeFor's in the game window's own pixels "
                           "moved by where the window stands - also left of the root's origin, and kept inside the "
                           "window, not the root (got " + rectText(onRoot) + ", " + rectText(leftScreen) + ", " +
                               rectText(edge) + ")");

        // in front: the game or one of Bedrock's own as the active window;
        // not another program's, none, the game unmapped or none found
        const std::uint32_t game = 0x2600001, own = 4242, other = 77;
        const bool gameIn = X::gameInFront(game, game, true, 0, own);
        const bool ownIn = X::gameInFront(0x3200005u, game, true, own, own);
        const bool otherOut = !X::gameInFront(0x1a00003u, game, true, other, own);
        const bool noneOut = !X::gameInFront(0u, game, true, 0, own);
        const bool noManager = X::gameInFront(std::nullopt, game, true, 0, own);
        const bool hiddenOut = !X::gameInFront(game, game, false, 0, own) && !X::gameInFront(std::nullopt, game, false, 0, own);
        const bool noGameOut = !X::gameInFront(0x3200005u, 0, true, own, own);
        allPassed &= check(gameIn && ownIn && otherOut && noneOut && noManager && hiddenOut && noGameOut,
                           std::string("marker label (Linux): the game counts as in front while _NET_ACTIVE_WINDOW is "
                                       "the game or a window of Bedrock's own process; not another program's, none, the "
                                       "game unmapped (minimised) or no game; without a window manager naming one, "
                                       "while the game is viewable (") +
                               (gameIn ? "game in" : "game OUT") + (ownIn ? ", own in" : ", own OUT") +
                               (otherOut ? ", other out" : ", other IN") + (noneOut ? ", none out" : ", none IN") +
                               (noManager ? ", no manager in" : ", no manager OUT") +
                               (hiddenOut ? ", hidden out" : ", hidden IN") + (noGameOut ? ", no game out" : ", no game IN") +
                               ")");

        // a new frame: X11 counts none - a grab the same as the last one
        // where they overlap is the same frame, and takes no step
        cv::Mat scene(200, 300, CV_8UC3);
        cv::randu(scene, cv::Scalar::all(0), cv::Scalar::all(255));
        const cv::Rect boxA(50, 40, 120, 80), boxB(60, 44, 120, 80), apart(200, 150, 60, 40);
        cv::Mat later = scene.clone();
        later.at<cv::Vec3b>(70, 120)[1] ^= 1;   // one pixel of the overlap one step brighter or darker
        const bool sameHeld = !X::newFrame(scene(boxA), boxA, scene(boxA).clone(), boxA);
        const bool sameMoved = !X::newFrame(scene(boxA), boxA, scene(boxB).clone(), boxB);
        const bool onePixel = X::newFrame(scene(boxA), boxA, later(boxB).clone(), boxB);
        const bool noOverlap = X::newFrame(scene(boxA), boxA, scene(apart).clone(), apart);
        const bool first = X::newFrame(cv::Mat(), cv::Rect(), scene(boxA).clone(), boxA);
        allPassed &= check(sameHeld && sameMoved && onePixel && noOverlap && first,
                           std::string("marker label (Linux): a grab is a new frame where one pixel differs from the "
                                       "last grab where both cover the game - the same frame grabbed again, in the "
                                       "same box or a moved one, takes no step (") +
                               (sameHeld ? "same held: no" : "same held: NEW") +
                               (sameMoved ? ", same moved: no" : ", same moved: NEW") +
                               (onePixel ? ", one pixel: new" : ", one pixel: NOT NEW") +
                               (noOverlap ? ", apart: new" : ", apart: NOT NEW") + (first ? ", first: new" : ", first: NOT NEW") +
                               ")");

        // a game on the Wayland desktop itself: in front while X11 names none
        // of its windows active, or one of Bedrock's
        const bool wlNone = X::waylandGameInFront(0u, 0, own) && X::waylandGameInFront(std::nullopt, 0, own);
        const bool wlOwn = X::waylandGameInFront(0x3200005u, own, own);
        const bool wlOther = !X::waylandGameInFront(0x1a00003u, other, own) && !X::waylandGameInFront(0x1a00003u, 0, own);
        allPassed &= check(wlNone && wlOwn && wlOther,
                           "marker label (Linux): a game on the Wayland desktop itself counts as in front while "
                           "X11 names no window active, or one of Bedrock's own; not while an X11 program's is");
        // KWin 6.6 with a program on Wayland itself in front, 24 Dec 2026: _NET_ACTIVE_WINDOW 0x200000, a window of
        // KWin's own with no process, override-redirect
        const bool standIn = X::waylandGameInFront(X::programActive(0x200000u, true, false), 0, own);
        const bool managed = X::programActive(0x1a00003u, false, false) == 0x1a00003u;
        const bool ownKept = X::programActive(0x3200005u, true, true) == 0x3200005u;
        allPassed &= check(standIn && managed && ownKept,
                           "marker label (Linux): ...and while X11 names the window manager's own stand-in active (KWin "
                           "from 6.5); a program's window and Bedrock's own stay what they are");
        const cv::Size inFrame = X::sizeInFrame(cv::Size(120, 28), cv::Rect(1920, 0, 2560, 1440), cv::Size(3840, 2160));
        const cv::Size same = X::sizeInFrame(cv::Size(120, 28), cv::Rect(0, 0, 1920, 1080), cv::Size(1920, 1080));
        allPassed &= check(inFrame == cv::Size(180, 42) && same == cv::Size(120, 28),
                           "marker label (Linux): its picture is placed in the portal's frame as large as it shows "
                           "on the root");
        // the trail: where it stands, and every place it left within the time kept
        X::Trail trail;
        trail.at(cv::Rect(10, 10, 120, 28), 100.0);
        trail.at(cv::Rect(14, 12, 120, 28), 100.1);
        trail.at(cv::Rect(14, 12, 120, 28), 100.2);   // still: nothing new on the trail
        trail.at(cv::Rect(20, 15, 120, 28), 100.3);
        const auto moving = trail.recent(100.35, 0.4);
        const auto afterwards = trail.recent(100.65, 0.4);
        trail.hidden(101.0);
        const auto gone = trail.recent(101.1, 0.4);
        const auto longGone = trail.recent(101.5, 0.4);
        allPassed &= check(moving.size() == 3 && moving[0] == cv::Rect(20, 15, 120, 28) && afterwards.size() == 2 &&
                               gone.size() == 1 && gone[0] == cv::Rect(20, 15, 120, 28) && longGone.empty(),
                           "marker label (Linux): where it stood lately stays on its trail for the portal's late "
                           "frames, and goes once the time kept has passed (" + std::to_string(moving.size()) + ", " +
                               std::to_string(afterwards.size()) + ", " + std::to_string(gone.size()) + ", " +
                               std::to_string(longGone.size()) + ")");
    }
#endif

    // ---- the dev build's diary: a line when the state changes, none while
    // it stays, and no more than DIARY_LINES a session ----
    {
        ML::Diary diary;
        const auto first = diary.note("up 2000", "label 1,2 120x28");
        const bool same = !diary.note("up 2000", "label 3,4 120x28");
        const auto other = diary.note("down: the marker lost", "");
        const auto back = diary.note("up 2000", "");
        int lines = 3;
        std::string lastLine;
        for (int i = 0; i < 3 * ML::DIARY_LINES; i++) {
            if (const auto line = diary.note(i % 2 ? "up 3200" : "down: live is off", "")) {
                lines++;
                lastLine = *line;
            }
        }
        const bool kept = first && *first == "up 2000 - label 1,2 120x28" && same && other &&
                          *other == "down: the marker lost" && back && lines == ML::DIARY_LINES &&
                          lastLine.find("no more") != std::string::npos;
        allPassed &= check(kept, "marker label: the dev build's diary writes a line when the label's state changes, "
                                 "none while it stays, and stops at " + std::to_string(ML::DIARY_LINES) +
                                     " lines saying so (" + std::to_string(lines) + " lines, the last '" + lastLine +
                                     "')");
    }

    // ---- the figures changed: told from the steps of one sighting (MarkerLabel::Figures) ----
    {
        // the matches of a sighting's steps (figuresMatch); a negative one
        // stands for a step that did not find the plate. The first step that
        // says "changed" (its index), or -1
        auto firstChange = [](std::initializer_list<double> steps, bool doubted = false) {
            ML::Figures figures;
            figures.begin(doubted);
            int i = 0;
            for (const double m : steps) {
                if (m < 0.0 ? figures.missed() : figures.found(m)) return i;
                i++;
            }
            return -1;
        };
        auto at = [](int step, int want) {
            return "step " + std::to_string(step) + (step == want ? "" : " (not " + std::to_string(want) + ")");
        };
        // steady figures: ice behind the plate or the aim's cross over it
        // pull single steps low (one after a miss too); a marker seen through
        // clutter all along matches lower, never falling; the plate lost
        // twice after good steps and found again well
        const int dips = firstChange({0.9, 0.85, 0.45, 0.88, 0.9, 0.3, 0.86, 0.2, 0.9, -1.0, 0.4, 0.9});
        const int cluttered = firstChange({0.62, 0.6, 0.65, 0.58, 0.63, 0.6, 0.61, 0.57, 0.64, 0.6, 0.62, 0.59});
        const int lostSteady = firstChange({0.9, 0.87, 0.8, -1.0, -1.0, 0.85});
        allPassed &= check(dips == -1 && cluttered == -1 && lostSteady == -1,
                           "marker label: the figures stay the sighting's through single low steps, a marker seen "
                           "through clutter all along and the plate lost twice after good steps (first change at " +
                               std::to_string(dips) + ", " + std::to_string(cluttered) + ", " +
                               std::to_string(lostSteady) + "; -1: none)");
        const int gone = firstChange({0.9, 0.88, 0.4, 0.45, 0.3});
        allPassed &= check(gone == 3, "marker label: other figures - two found steps under 0.50 tell at the second (" +
                                          at(gone, 3) + ")");
        // one glyph of five (3,200 to 7,200: 0.6-0.67) falling from the row's own level...
        const int glyph = firstChange({0.85, 0.84, 0.88, 0.82, 0.86, 0.85, 0.63, 0.64, 0.62});
        allPassed &= check(glyph == 7, "marker label: one glyph changed - two steps under 0.68, 0.15 under the row's "
                                       "own level, tell at the second (" + at(glyph, 7) + ")");
        // ...less than 0.15 under it: three steps that match the same
        const int glyphLevel = firstChange({0.81, 0.8, 0.79, 0.82, 0.8, 0.81, 0.66, 0.665, 0.67});
        allPassed &= check(glyphLevel == 8, "marker label: one glyph changed, 0.14 under the row's own level - three "
                                            "steps under 0.68 tell at the third (" + at(glyphLevel, 8) + ")");
        const int lost = firstChange({0.9, 0.87, 0.52, -1.0});
        allPassed &= check(lost == 3, "marker label: a step under 0.56 and the plate gone at the next tell (" +
                                          at(lost, 3) + ")");
        const int lostTwice = firstChange({0.9, 0.88, -1.0, -1.0, 0.45});
        allPassed &= check(lostTwice == 4, "marker label: the plate missed twice and found again under 0.50 tells at "
                                           "once (" + at(lostTwice, 4) + ")");
        // a reading of the value just taken down for its figures (made before
        // the change, arriving after it): its first step tells it alone - and
        // only its first
        const int doubted = firstChange({0.3, 0.9}, true);
        const int doubtedLater = firstChange({0.85, 0.3, 0.9}, true);
        allPassed &= check(doubted == 0 && doubtedLater == -1,
                           "marker label: a reading of the value just taken down for its figures - its first step "
                           "under 0.50 tells (" + at(doubted, 0) + "), a later single one not (" +
                               std::to_string(doubtedLater) + ")");
    }

    // ---- following, on the markers of tests/ ----
    static const struct Marker {
        const char* file;
        const wchar_t* resource;
        cv::Rect plate;   // pin and figures, as the pictures show them
        cv::Rect digits;  // the figures' row as the reader reads it (SignatureChecks' FIVE_ROWS)
        // The plate as the reader hands it back - beginning inside the pin:
        // 6000 measured by --labelreplay on the picture, 22000 cut alike
        cv::Rect readerPlate;
    } MARKERS[] = {
        {"five_marker_6000.png", L"SELFTEST_FIVE_MARKER_6000", cv::Rect(38, 22, 90, 24), cv::Rect(75, 24, 46, 15),
         cv::Rect(53, 17, 91, 30)},
        {"five_marker_22000.png", L"SELFTEST_FIVE_MARKER_22000", cv::Rect(115, 31, 87, 24), cv::Rect(153, 37, 43, 13),
         cv::Rect(130, 26, 76, 30)},
        {"canopy_marker_60000.png", L"SELFTEST_MARKER_CANOPY", cv::Rect(68, 26, 87, 21), cv::Rect(), cv::Rect()},
    };
    for (const Marker& marker : MARKERS) {
        const cv::Mat picture = testPicture(marker.file, marker.resource);
        if (picture.empty()) {
            allPassed &= check(false, std::string("marker label: tests/") + marker.file + " is beside the build or "
                                                                                       "inside the exe");
            continue;
        }
        // room to move: the picture with 60 px of its own edges about it
        const int pad = 60;
        cv::Mat screen;
        cv::copyMakeBorder(picture, screen, pad, pad, pad, pad, cv::BORDER_REPLICATE);
        const cv::Rect last(marker.plate.x + pad, marker.plate.y + pad, marker.plate.width, marker.plate.height);
        const cv::Mat plate = screen(last).clone();
        const cv::Rect all(0, 0, screen.cols, screen.rows);
        auto stepOn = [&](const cv::Mat& frame, bool widened) {
            const cv::Rect box = ML::searchBox(last, widened, all);
            return ML::followStep(frame(box), box.tl(), plate, last);
        };
        std::string got;
        bool exact = true;
        for (const cv::Point offset : {cv::Point(0, 0), cv::Point(3, -2), cv::Point(-7, 5), cv::Point(12, -9),
                                       cv::Point(1, 0), cv::Point(0, -1)}) {
            const ML::Step step = stepOn(moved(screen, offset.x, offset.y), false);
            const cv::Rect want(last.x + offset.x, last.y + offset.y, last.width, last.height);
            if (!step.found || step.place != want) {
                exact = false;
                got += " " + std::to_string(offset.x) + "," + std::to_string(offset.y) + "->" +
                       (step.found ? rectText(step.place) : std::string("lost"));
            }
        }
        allPassed &= check(exact, std::string("marker label: tests/") + marker.file +
                                      " moved by 0..12 px is followed to the pixel" + got);
        // too far for the near box, found once it widens
        const cv::Mat away = moved(screen, 40, 12);
        const ML::Step nearStep = stepOn(away, false);
        const ML::Step wideStep = stepOn(away, true);
        allPassed &= check(!nearStep.found && wideStep.found &&
                               wideStep.place == cv::Rect(last.x + 40, last.y + 12, last.width, last.height),
                           std::string("marker label: tests/") + marker.file +
                               " moved 40 px is lost to the near box and found by the wide one (near " +
                               std::to_string(nearStep.score).substr(0, 4) + ", wide " +
                               (wideStep.found ? rectText(wideStep.place) : std::string("lost")) + ")");
        // half a pixel: the two places score alike, the last one stays
        const ML::Step half = stepOn(moved(screen, 0.5, 0.0), false);
        allPassed &= check(half.found && half.place == last,
                           std::string("marker label: tests/") + marker.file +
                               " half a pixel off keeps the last place (got " +
                               (half.found ? rectText(half.place) : std::string("lost")) + ")");
        // the marker taken out: the ground under it from just below it
        cv::Mat gone = screen.clone();
        const cv::Rect hide(last.x - 4, last.y - 4, last.width + 8, last.height + 8);
        screen(hide + cv::Point(0, hide.height + 2)).copyTo(gone(hide));
        const ML::Step lost = stepOn(gone, false);
        allPassed &= check(!lost.found && lost.place == last,
                           std::string("marker label: tests/") + marker.file +
                               " without its marker is lost (best " + std::to_string(lost.score).substr(0, 4) + ")");
        // the label under the marker the player sees: a plate the way the
        // reader cuts it (10 px above the marker, 13 below, 5 at the sides)
        // has the pin and the figures found in it, and the label stands a
        // half its height (14 px at 28) under their ink, centred on them
        {
            const cv::Rect cut = cv::Rect(last.x - 5, last.y - 10, last.width + 10, last.height + 23) & all;
            const cv::Rect ink = ML::inkBox(screen(cut)) + cut.tl();
            const cv::Rect card = ML::placeFor(ink, cv::Size(120, 28), all);
            const int inkBottom = ink.y + ink.height, markerBottom = last.y + last.height;
            const bool under = std::abs(inkBottom - markerBottom) <= 1 && card.y == inkBottom + 14 &&
                               std::abs((card.x + card.width / 2) - (ink.x + ink.width / 2)) <= 1;
            allPassed &= check(under, std::string("marker label: tests/") + marker.file +
                                          " - the label stands half its height under the marker's ink, "
                                          "not under the reader's plate (ink " + rectText(ink - last.tl()) +
                                          " of the marker's " + std::to_string(last.height) + " px, card " +
                                          std::to_string(card.y - inkBottom) + " px under it, the plate's bottom " +
                                          std::to_string(cut.y + cut.height - inkBottom) + " px lower)");
        }
        // the ink about the plate the reader found - it begins inside the pin
        // here, as on five_marker_6000 (measured by --labelreplay) - on the
        // row the figures were read from: the pin and the figures, not the
        // figures alone (the pin dropped as touching the plate picture's
        // edge), not a speck or a bright stone of the ground beside them
        if (marker.digits.area() > 0) {
            const cv::Rect tightCut = cv::Rect(last.x - 5, last.y - 10, last.width + 10, last.height + 23) & all;
            const cv::Rect tight = ML::inkBox(screen(tightCut)) + tightCut.tl();
            const cv::Rect readerPlate = marker.readerPlate + cv::Point(pad, pad);
            const cv::Rect digits = marker.digits + cv::Point(pad, pad);
            cv::Mat stony = screen.clone();
            stony(cv::Rect(last.x + last.width + 4, last.y + last.height / 2 - 3, 5, 6))
                .setTo(cv::Scalar(170, 195, 215));   // sunlit pale stone, BGR
            const cv::Rect asRead = ML::inkAbout(screen, readerPlate, digits) + readerPlate.tl();
            const cv::Rect withStone = ML::inkAbout(stony, readerPlate, digits) + readerPlate.tl();
            const cv::Rect plateAlone = ML::inkBox(screen(readerPlate)) + readerPlate.tl();
            allPassed &= check(asRead == tight && withStone == tight,
                               std::string("marker label: tests/") + marker.file +
                                   " - the ink about the reader's plate, on the figures' row, is the pin and the "
                                   "figures, a bright stone beside them or not (" + rectText(asRead - last.tl()) +
                                   " and " + rectText(withStone - last.tl()) + ", the pin and figures " +
                                   rectText(tight - last.tl()) + "; in the plate's picture alone " +
                                   rectText(plateAlone - last.tl()) + ")");
            // the HUD's own figures across the marker (a recording of 17 Nov:
            // the big "88" over "17,080"): a bright bar from above into the
            // last figure takes the figures it touches out of the ink - the
            // row the reader read them from keeps the label on the middle
            cv::Mat crossed = screen.clone();
            const int barTop = readerPlate.y - 25;
            crossed(cv::Rect(digits.x + digits.width - 6, barTop, 3, digits.y + digits.height / 2 - barTop))
                .setTo(cv::Scalar(0, 220, 255));   // the HUD's yellow, BGR
            const cv::Rect acrossIt = ML::inkAbout(crossed, readerPlate, digits) + readerPlate.tl();
            // the middles' distance in half pixels
            const int offTwice = (acrossIt.x * 2 + acrossIt.width) - (tight.x * 2 + tight.width);
            const std::string offText = (offTwice < 0 ? "-" : "") + std::to_string(std::abs(offTwice) / 2) +
                                        (std::abs(offTwice) % 2 ? ".5" : "");
            allPassed &= check(std::abs(offTwice) <= 2,
                               std::string("marker label: tests/") + marker.file +
                                   " with a bright bar of the HUD across its figures - the ink's middle is the pin "
                                   "and figures' (" + rectText(acrossIt - last.tl()) + ", " + offText + " px off)");
        }
        // read again and again - a rock looked at for a minute is read a
        // couple of hundred times, each time at its own fraction of a pixel:
        // the picture renewed each time is still cut where the marker is, to
        // the pixel, after all of them (measured against the last renewed
        // picture, the roundings added up and the label walked off)
        {
            ML::Pictures pictures;
            pictures.begin(plate);
            cv::RNG rng(1208);
            int worst = 0, renewed = 0;
            for (int i = 0; i < 200; i++) {
                const double dx = rng.uniform(-15.0, 15.0), dy = rng.uniform(-10.0, 10.0);
                if (const auto at = pictures.renew(moved(screen, dx, dy))) {
                    renewed++;
                    worst = (std::max)(worst, (std::max)(std::abs(at->x - (last.x + static_cast<int>(std::lround(dx)))),
                                                         std::abs(at->y - (last.y + static_cast<int>(std::lround(dy))))));
                }
            }
            allPassed &= check(renewed == 200 && worst <= 1,
                               std::string("marker label: tests/") + marker.file +
                                   " read again 200 times at fractions of a pixel - each renewed picture is cut "
                                   "where the marker is (worst " + std::to_string(worst) + " px off, " +
                                   std::to_string(renewed) + " renewed)");
        }
        // the figures under the label (figuresMatch): the sighting's row found
        // again where the plate is - moved, under a ground 45 brighter, with a
        // bar of the HUD's yellow across them - and another marker's figures
        // in its place, under the same pin and plate, taken for other figures
        if (marker.digits.area() > 0) {
            const Marker& other = MARKERS[&marker == &MARKERS[0] ? 1 : 0];
            const cv::Mat otherPicture = testPicture(other.file, other.resource);
            const cv::Rect digits = marker.digits + cv::Point(pad, pad);
            const cv::Rect row = digits - last.tl();   // in the plate's picture
            const cv::Rect box = ML::searchBox(last, false, all);
            auto matchAt = [&](const cv::Mat& frame, const cv::Point& offset) {
                return ML::figuresMatch(frame(box), last.tl() + offset - box.tl(), plate, row);
            };
            auto two = [](double x) {
                char text[16];
                std::snprintf(text, sizeof(text), "%.2f", x);
                return std::string(text);
            };
            const double still = matchAt(moved(screen, 3, -2), cv::Point(3, -2));
            cv::Mat lit;
            screen.convertTo(lit, -1, 1.0, 45.0);
            const double brighter = matchAt(lit, cv::Point(0, 0));
            // (the HUD's yellow added to the scene, as its big "88" lay
            // across 17,080 in round 3's rs frames)
            cv::Mat crossed = screen.clone();
            const int barTop = digits.y - 25;
            cv::Mat bar =
                crossed(cv::Rect(digits.x + digits.width - 6, barTop, 3, digits.y + digits.height / 2 - barTop));
            cv::add(bar, cv::Scalar(0, 220, 255), bar);   // the HUD's yellow, BGR (as the ink's bright bar)
            const double barred = matchAt(crossed, cv::Point(0, 0));
            double changed = 1.0;
            if (!otherPicture.empty()) {
                cv::Mat swapped = screen.clone();
                cv::Mat figures;
                cv::resize(otherPicture(other.digits), figures, digits.size(), 0, 0, cv::INTER_AREA);
                figures.copyTo(swapped(digits));
                changed = matchAt(swapped, cv::Point(0, 0));
            }
            allPassed &= check(still >= ML::FIGURES_DROP && brighter >= ML::FIGURES_DROP && barred >= ML::FIGURES_DROP,
                               std::string("marker label: tests/") + marker.file +
                                   " - its own figures match its own: moved 3,-2 " + two(still) +
                                   ", under a ground 45 brighter " + two(brighter) +
                                   ", a bar of the HUD's yellow light across them " + two(barred) + " (" +
                                   two(ML::FIGURES_DROP) + " and over: never a fall)");
            allPassed &= check(changed < ML::FIGURES_GONE,
                               std::string("marker label: tests/") + marker.file + " with " + other.file +
                                   "'s figures in its row under the same pin and plate - other figures (" +
                                   two(changed) + ", under " + two(ML::FIGURES_GONE) + ")");
        }
        // read again: the sighting's picture is found in the new reading's
        // crop and renewed there at its own size; not in a crop without it
        const auto renewed = ML::renewIn(moved(screen, 5, -3), plate);
        const auto none = ML::renewIn(gone, plate);
        allPassed &= check(renewed && *renewed == cv::Rect(last.x + 5, last.y - 3, last.width, last.height) && !none,
                           std::string("marker label: tests/") + marker.file +
                               " read again is found 5,-3 off in the new crop at the sighting's size, and not in "
                               "one without it (got " + (renewed ? rectText(*renewed) : std::string("nothing")) +
                               (none ? ", found in the empty one" : "") + ")");
    }
    // A far 1,920 over a mountain's face (21:36:37.5 on the recording of 11 Dec), the next picture 0.7 s later with
    // the ridge and the sky behind its see-through plate: found 2 px left and 7 px up, where it stands; 0.66 s
    // later the game had taken it away - not found
    {
        const cv::Mat reading = testPicture("label_far_1920_reading.png", L"SELFTEST_LABEL_FAR_READING");
        const cv::Mat ridge = testPicture("label_far_1920_ridge.png", L"SELFTEST_LABEL_FAR_RIDGE");
        const cv::Mat gone = testPicture("label_far_1920_gone.png", L"SELFTEST_LABEL_FAR_GONE");
        if (reading.empty() || ridge.empty() || gone.empty()) {
            allPassed &= check(false, "marker label: tests/label_far_1920_*.png are beside the build or inside the exe");
        } else {
            const cv::Rect last(36, 36, reading.cols, reading.rows);
            const cv::Rect box = ML::searchBox(last, false, cv::Rect(0, 0, ridge.cols, ridge.rows));
            const ML::Step there = ML::followStep(ridge(box), box.tl(), reading, last);
            const ML::Step away = ML::followStep(gone(box), box.tl(), reading, last);
            allPassed &= check(there.found && std::abs(there.place.x - 34) <= 2 && std::abs(there.place.y - 29) <= 2,
                               "marker label: a far marker with the ridge and the sky behind its plate now is followed "
                               "by its strokes (" + (there.found ? rectText(there.place) : std::string("lost")) +
                                   ", score " + std::to_string(there.score).substr(0, 4) + ")");
            allPassed &= check(!away.found, "marker label: the same place with the marker gone is not taken for it "
                                            "(score " + std::to_string(away.score).substr(0, 4) + ")");
        }
    }
    // The same 1,920 1.3 s after its reading (21:36:35.9 and 37.2), a brighter slope behind its see-through plate:
    // followed from its place in the picture before, its own figures there matched 0.45 in whiteness - under
    // FIGURES_LOST, the label went down as "the figures changed" while they stood there; their strokes 0.62
    {
        const cv::Mat reading =
            testPicture("label_far_1920_figures_reading.png", L"SELFTEST_LABEL_FAR_FIGURES_READING");
        const cv::Mat slope = testPicture("label_far_1920_figures_slope.png", L"SELFTEST_LABEL_FAR_FIGURES_SLOPE");
        if (reading.empty() || slope.empty()) {
            allPassed &= check(false, "marker label: tests/label_far_1920_figures_*.png are beside the build or "
                                      "inside the exe");
        } else {
            const cv::Rect last(35, 40, reading.cols, reading.rows);   // the plate in the picture before
            const cv::Rect box = ML::searchBox(last, false, cv::Rect(0, 0, slope.cols, slope.rows));
            const ML::Step step = ML::followStep(slope(box), box.tl(), reading, last);
            const cv::Rect row(54, 15, 40, 13);   // the figures in the reading's plate
            const double match =
                step.found ? ML::figuresMatch(slope(box), step.place.tl() - box.tl(), reading, row) : 0.0;
            char text[48];
            std::snprintf(text, sizeof(text), "figures %.2f, %.2f and over", match, ML::FIGURES_LOST);
            allPassed &= check(step.found && std::abs(step.place.x - 36) <= 1 && std::abs(step.place.y - 36) <= 1 &&
                                   match >= ML::FIGURES_LOST,
                               "marker label: a far marker with a brighter slope behind its figures keeps them (" +
                                   (step.found ? rectText(step.place) : std::string("lost")) + ", " + text + ")");
        }
    }
}

// The signature on show goes with its marker (ShownSignature.h), on made-up
// times: read - shown; the marker label's follower loses its marker - gone at
// that moment; read again - shown again; with no follower on it (the label off
// in Settings) NO_FOLLOWER_HOLD_S after the scan loop's last read, not between
// two reads; live off and a typed value stay
void checkShownSignature(bool& allPassed) {
    namespace SS = SCMiner::ShownSignature;
    const double lost = SCMiner::MarkerLabel::LOST_AFTER_S;
    auto word = [](bool b) { return std::string(b ? "shown" : "gone"); };
    {
        // the label on: read at 0 s, its marker followed, the scan loop silent
        // for 3 s, a read at 3.2 s, the marker lost at 3.5 s, read anew at 4 s
        SS::Evidence e;
        e.live = e.read = true;
        const bool read = SS::stays(e);
        e.followed = true;
        e.sinceRead = 3.0;
        const bool followed = SS::stays(e);
        e.followed = false;
        e.lostSinceRead = true;
        e.sinceRead = 0.3;
        const bool lostNow = SS::stays(e);
        e.lostSinceRead = false;
        e.sinceRead = 0.0;
        const bool again = SS::stays(e);
        allPassed &= check(read && followed && !lostNow && again,
                           "signature on show: read - shown; its marker followed by the marker label - shown; the "
                           "follower loses the marker - gone at that moment, 0.3 s after a read; read again - shown (" +
                               word(read) + ", " + word(followed) + ", " + word(lostNow) + ", " + word(again) + ")");
    }
    {
        // the label off in Settings: no follower, the scan loop's reads alone;
        // 1.5 s between two reads of a marker in view is common - no blank then
        const double hold = SS::NO_FOLLOWER_HOLD_S;
        SS::Evidence e;
        e.live = e.read = true;
        e.sinceRead = 0.3;
        const bool soon = SS::stays(e);
        e.sinceRead = 1.5;
        const bool between = SS::stays(e);
        e.sinceRead = hold;
        const bool atLimit = SS::stays(e);
        e.sinceRead = hold + 0.01;
        const bool past = SS::stays(e);
        e.sinceRead = 0.0;
        const bool again = SS::stays(e);
        char limit[16];
        std::snprintf(limit, sizeof(limit), "%.2f", hold);
        allPassed &= check(soon && between && hold > lost && atLimit && !past && again,
                           "signature on show with no follower on its marker (the label off in Settings): shown "
                           "1.5 s after a read (between two reads), until the scan loop has not read it for " +
                               std::string(limit) + " s, then gone; read again - shown (" + word(soon) + ", " +
                               word(between) + ", " + word(atLimit) + ", " + word(past) + ", " + word(again) + ")");
    }
    {
        SS::Evidence off, typed;
        off.read = true;
        off.sinceRead = 600.0;
        typed.live = true;
        typed.sinceRead = 600.0;
        allPassed &= check(SS::stays(off) && SS::stays(typed),
                           "signature on show: with live off (single scans) and when typed in it stays - nothing "
                           "looks at a marker for it (" + word(SS::stays(off)) + ", " + word(SS::stays(typed)) + ")");
    }
}

// ---- a game on the Wayland desktop itself shared through the portal as a
//      WINDOW (KDE's dialog; the player CUP: two 2560x1440 screens, the game
//      full screen on the right one, the primary): the label takes the screen of
//      the window's size, the primary among several; Bedrock's windows are
//      blacked out of a monitor's picture only ----
void checkMarkerLabelWindowShare(bool& allPassed) {
#ifndef _WIN32
    using SCMiner::PortalCapture;
    using Stream = PortalCapture::Stream;
    using Place = SCMiner::ScreenCapture::PortalPlace;
    auto shared = [](std::uint32_t kind, cv::Size size) {
        Stream s;
        s.kind = kind;
        s.size = size;
        return s;
    };
    const cv::Size qhd(2560, 1440), windowedSize(1920, 1017);
    const cv::Rect left(0, 0, 2560, 1440), right(2560, 0, 2560, 1440);
    const std::vector<cv::Rect> cup = {left, right};
    const Stream window = shared(Stream::WINDOW, qhd);
    Stream monitor = shared(Stream::MONITOR, qhd);
    monitor.position = cv::Point(2560, 0);

    // one screen of its size (the primary another); two, the right one the
    // primary; two, none primary; the primary not of its size; the game in a
    // window smaller than its screen; KDE at 150 % with XWayland "applying
    // scaling themselves" - the root in pixels, the window's size said in the
    // desktop's own coordinates; a virtual stream
    const auto one = PortalCapture::onRoot(window, qhd, {cv::Rect(0, 0, 1920, 1080), right}, 0);
    const auto onPrimary = PortalCapture::onRoot(window, qhd, cup, 1);
    const auto twins = PortalCapture::onRoot(window, qhd, cup, -1);
    const auto primaryElse = PortalCapture::onRoot(window, qhd, {left, right, cv::Rect(5120, 0, 1920, 1080)}, 2);
    const auto windowed = PortalCapture::onRoot(shared(Stream::WINDOW, windowedSize), windowedSize, cup, 1);
    const auto scaled =
        PortalCapture::onRoot(window, {3840, 2160}, {cv::Rect(0, 0, 3840, 2160), cv::Rect(3840, 0, 3840, 2160)}, 1);
    const auto virtualOne = PortalCapture::onRoot(shared(Stream::VIRTUAL, qhd), qhd, cup, 1);
    allPassed &= check(one == right && onPrimary == right && !twins && !primaryElse && !windowed &&
                           scaled == cv::Rect(3840, 0, 3840, 2160) && !virtualOne,
                       "marker label (portal, a window shared): the game's window stands on the screen of its "
                       "size, the primary among several - on none where no screen, or no primary of them, has it; "
                       "at the scale the root has; a virtual stream nowhere");

    // the session file's words: which screen and how, or why none
    const std::string words = PortalCapture::placeWords(window, qhd, cup, 1);
    const std::string twinWords = PortalCapture::placeWords(window, qhd, cup, -1);
    const std::string windowedWords =
        PortalCapture::placeWords(shared(Stream::WINDOW, windowedSize), windowedSize, cup, 1);
    const std::string monitorWords = PortalCapture::placeWords(monitor, qhd, cup, -1);
    allPassed &= check(words == "on the screen 2560x1440 at 2560,0, the primary of 2 of the shared window's size" &&
                           twinWords ==
                               "none - 2 screens of the shared window's size 2560x1440, none of them the primary" &&
                           windowedWords == "none - no screen of the shared window's size 1920x1017 (2560x1440 at "
                                            "0,0, 2560x1440 at 2560,0 primary)" &&
                           monitorWords.rfind("on the shared monitor, 2560x1440 at 2560,0", 0) == 0,
                       "marker label (portal): the session file says which screen the shared picture stands on "
                       "and how it was found, or why on none (" + words + "; " + twinWords + ")");

    // Bedrock's windows and the label: in a monitor's picture, not in a window's
    const bool which = PortalCapture::carriesOwnWindows(monitor) && PortalCapture::carriesOwnWindows(Stream{}) &&
                       !PortalCapture::carriesOwnWindows(window);
    const std::vector<cv::Rect> overlay = {cv::Rect(2560 + 10, 10, 40, 40)};
    cv::Mat ofMonitor(100, 100, CV_8UC3, cv::Scalar::all(255));
    cv::Mat ofWindow = ofMonitor.clone();
    SCMiner::ScreenCapture::maskOwn(ofMonitor, cv::Rect(0, 0, 100, 100), Place{right, qhd, true}, overlay);
    SCMiner::ScreenCapture::maskOwn(ofWindow, cv::Rect(0, 0, 100, 100), Place{right, qhd, false}, overlay);
    allPassed &= check(which && cv::countNonZero(ofMonitor.reshape(1)) == (100 * 100 - 40 * 40) * 3 &&
                           cv::countNonZero(ofWindow.reshape(1)) == 100 * 100 * 3,
                       "marker label (portal): Bedrock's windows and the label are blacked out of a monitor's "
                       "picture, not out of a shared window's - it has none of them");

    // RandR 1.5's GetMonitors reply: two monitors, the second one the primary
    namespace D = SCMiner::LinuxDesktop;
    std::vector<std::uint8_t> reply(32 + 24 + 24, 0);
    reply[0] = 1;
    const std::uint32_t replyWords = 48 / 4, count = 2;
    std::memcpy(&reply[4], &replyWords, 4);
    std::memcpy(&reply[12], &count, 4);
    auto monitorAt = [&](std::size_t at, std::int16_t x, bool isPrimary) {
        const std::uint16_t w = 2560, h = 1440;
        reply[at + 4] = isPrimary ? 1 : 0;
        std::memcpy(&reply[at + 8], &x, 2);
        std::memcpy(&reply[at + 12], &w, 2);
        std::memcpy(&reply[at + 14], &h, 2);
    };
    monitorAt(32, 0, false);
    monitorAt(56, 2560, true);
    int primary = -2, unnamed = -2, cutShort = -2;
    const auto monitors = D::monitorsOf(reply.data(), reply.size(), &primary);
    reply[56 + 4] = 0;
    const auto again = D::monitorsOf(reply.data(), reply.size(), &unnamed);
    reply[56 + 4] = 1;
    const bool cut = D::monitorsOf(reply.data(), reply.size() - 4, &cutShort).empty();
    allPassed &= check(monitors == cup && primary == 1 && again == cup && unnamed == -1 && cut && cutShort == -1,
                       "marker label (portal): RandR's monitors keep which one is the primary; none named, or a "
                       "reply cut short, gives none (" + std::to_string(primary) + ", " + std::to_string(unnamed) +
                           ", " + std::to_string(cutShort) + ")");
#else
    (void)allPassed;
#endif
}

}  // namespace selftest_detail
