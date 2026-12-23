// The self-test of the pointer's log (CursorLog.h, dev builds on Windows): what of the overlay a point is on, when a
// look gets a line, the line itself, and the logger writing through its hooks. Then the developer tools' own rules.
// Empty in other builds.
#include "SelfTestSupport.h"

#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
#include "CursorLog.h"
#include "DevTools.h"
#include "../dev/DevCommands.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>
#endif

namespace selftest_detail {

void checkCursorLog(bool& allPassed) {
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    namespace C = SCMiner::CursorLog;

    // What of the overlay a point is on: its card 100..500 x 50..350, the strip's window beside it on the right or
    // the left, over the card where it was dragged there, or not up
    [&] {
        const C::Area card{100, 50, 500, 350};
        const auto on = [&](int x, int y, const C::Area& strip) { return C::overOf(x, y, card, strip); };
        const C::Area right{500, 50, 540, 250}, left{60, 50, 100, 250}, over{300, 100, 340, 300}, none{};
        const bool beside = on(99, 60, right) == 0 && on(100, 50, right) == 1 && on(499, 349, right) == 1 &&
                            on(500, 50, right) == 2 && on(539, 249, right) == 2 && on(540, 200, right) == 0 &&
                            on(520, 250, right) == 0 && on(300, 350, right) == 0;
        const bool onLeft = on(60, 50, left) == 2 && on(99, 249, left) == 2 && on(100, 200, left) == 1 &&
                            on(59, 200, left) == 0;
        const bool above = on(300, 100, over) == 2 && on(339, 299, over) == 2 && on(299, 100, over) == 1 &&
                           on(340, 200, over) == 1;
        const bool down = on(300, 200, none) == 1 && on(600, 200, none) == 0;
        allPassed &= check(beside && onLeft && above && down,
                           "Pointer log: a point on the overlay's card, on the strip's window beside it on the right "
                           "or the left or over the card, or off both (the right and bottom edge outside)");
    }();

    // When a look gets a line: a change at once, a move of a pointer that shows or lies on the overlay every 200 ms,
    // of a hidden one every second, a move under 3 px none, and nothing new every 10 s
    [&] {
        C::Look hidden;
        hidden.x = 2560;
        hidden.y = 720;
        C::Look moved = hidden, nudged = hidden, shown = hidden, onOverlay = hidden, held = hidden;
        moved.x += 10;
        nudged.x += C::MOVE_PX - 1;
        shown.flags = 1;
        shown.shape = 1;
        onOverlay.over = 1;
        held.clip = "0 0 5120 1440";
        C::Look shownMoved = shown, onOverlayMoved = onOverlay, clicked = onOverlay;
        shownMoved.y += 10;
        onOverlayMoved.x += 10;
        clicked.buttons = 1;
        const bool same = C::whyALine(hidden, hidden, C::BEAT_MS - 1) == C::Why::None &&
                          C::whyALine(hidden, hidden, C::BEAT_MS) == C::Why::Beat;
        const bool hiddenMoves = C::whyALine(hidden, moved, C::HIDDEN_MS - 1) == C::Why::None &&
                                 C::whyALine(hidden, moved, C::HIDDEN_MS) == C::Why::Moved &&
                                 C::whyALine(hidden, nudged, C::HIDDEN_MS) == C::Why::None;
        const bool shownMoves = C::whyALine(shown, shownMoved, C::MOVE_MS - 1) == C::Why::None &&
                                C::whyALine(shown, shownMoved, C::MOVE_MS) == C::Why::Moved &&
                                C::whyALine(onOverlay, onOverlayMoved, C::MOVE_MS) == C::Why::Moved;
        const bool changes = C::whyALine(hidden, shown, 0) == C::Why::Changed &&
                             C::whyALine(hidden, onOverlay, 0) == C::Why::Changed &&
                             C::whyALine(onOverlay, clicked, 0) == C::Why::Changed &&
                             C::whyALine(hidden, held, 0) == C::Why::Changed;
        allPassed &= check(same && hiddenMoves && shownMoves && changes,
                           "Pointer log: a line for a change at once, for a move of a pointer that shows or lies on "
                           "the overlay every 200 ms, of a hidden one every second, else every 10 s");
    }();

    // A look's line: the header's 13 fields, in its order
    [&] {
        C::Look look;
        look.flags = 1;
        look.shape = 5;
        look.x = -12;
        look.y = 700;
        look.front = 1;
        look.clip = "0 0 5120 1440";
        look.overlay = true;
        look.over = 2;
        look.through = true;
        look.buttons = 3;
        look.seat = 2;
        const std::string line = C::lineOf("2026-12-20 10:00:00.250", look, "changed");
        const std::string want = "2026-12-20 10:00:00.250,1,5,-12,700,1,0 0 5120 1440,1,2,1,3,2,changed";
        const std::string header = C::HEADER;
        const auto fields = [](const std::string& text) { return std::count(text.begin(), text.end(), ',') + 1; };
        allPassed &= check(line == want && fields(header) == 13 && fields(line) == fields(header),
                           "Pointer log: a look's line has the header's 13 fields in its order (got " + line + ")");
    }();

    // The logger: started with the game up it has a line at once, all of it goes out through the hook as it stops,
    // a second stop is none
    [&] {
        std::mutex mutex;
        std::string written;
        int writes = 0;
        C::Hooks hooks;
        hooks.gameRunning = [] { return true; };
        hooks.now = [] { return std::string("T"); };
        hooks.write = [&](const std::string& lines) {
            std::lock_guard<std::mutex> lock(mutex);
            written += lines;
            writes++;
            return true;
        };
        C::Logger logger;
        logger.start(nullptr, hooks);
        const bool on = logger.running();
        logger.stop();
        logger.stop();
        const bool off = !logger.running();
        std::lock_guard<std::mutex> lock(mutex);
        const bool first = written.rfind("T,", 0) == 0 && written.find(",game up\n") != std::string::npos;
        allPassed &= check(on && off && first && writes == 1,
                           "Pointer log: started with the game up it has a line at once, written as it stops (got " +
                               std::to_string(writes) + " writes: " + written.substr(0, 80) + ")");
    }();

    // The command line's tool options (src/dev/DevCommands.h): one is found wherever it stands, the program's name and
    // the app's own options are none, and each is listed once with its arguments
    [&] {
        const auto toolIn = [](std::vector<const char*> line) {
            const ToolOption* tool = toolOptionIn((int)line.size(), line.data());
            return std::string(tool ? tool->option : "-");
        };
        const bool found = toolIn({"Bedrock.exe", "--ocr"}) == "--ocr" &&
                           toolIn({"Bedrock.exe", "--debug", "--panelbench", "frames"}) == "--panelbench" &&
                           toolIn({"Bedrock.exe", "--harvestpin", "60000"}) == "--harvestpin";
        const bool none = toolIn({"Bedrock.exe"}) == "-" &&
                          toolIn({"Bedrock.exe", "--console", "-c", "--debug", "--selftest"}) == "-" &&
                          toolIn({"--ocr"}) == "-";
        bool once = true, listed = true;
        for (const ToolOption& t : TOOL_OPTIONS) {
            once &= std::count_if(std::begin(TOOL_OPTIONS), std::end(TOOL_OPTIONS), [&](const ToolOption& u) {
                        return std::strcmp(t.option, u.option) == 0;
                    }) == 1;
            listed &= std::strncmp(t.option, "--", 2) == 0 && t.arguments[0] != '\0';
        }
        allPassed &= check(found && none && once && listed,
                           "Command line: a tool option that takes arguments is found wherever it stands, the "
                           "program's name and the app's own options are not, and each is listed once with them");
    }();

    // The tools' pictures of a folder (DevTools.h): its .jpg and .png files sorted by path, a prefix, .JPG only where
    // any case is asked for, .png left out where asked, a folder named like a picture never, and none from a folder
    // that is not there, where --refineryreplay ended in std::terminate
    [&] {
        const TempFolder folder("bedrock_selftest_pictures");
        for (const char* name : {"b.png", "a.jpg", "C.JPG", "d.txt", "pre_e.jpg", "pre_f.png"}) {
            writeFile(folder.path() / name, "x");
        }
        std::error_code ec;
        std::filesystem::create_directories(folder.path() / "g.png", ec);
        const std::string dir = folder.path().string();
        const auto names = [](const std::vector<std::string>& files) {
            std::string out;
            for (const std::string& file : files) out += std::filesystem::path(file).filename().string() + " ";
            return out;
        };
        bool threw = false;
        std::vector<std::string> fromNowhere;
        try {
            fromNowhere = picturesIn((folder.path() / "nowhere").string());
        } catch (...) {
            threw = true;
        }
        const std::string all = names(picturesIn(dir)), anyCase = names(picturesIn(dir, "", true)),
                          prefixed = names(picturesIn(dir, "pre_", false, false));
        allPassed &= check(all == "a.jpg b.png pre_e.jpg pre_f.png " &&
                               anyCase == "C.JPG a.jpg b.png pre_e.jpg pre_f.png " && prefixed == "pre_e.jpg " &&
                               !threw && fromNowhere.empty(),
                           "Dev tools: a folder's pictures are its .jpg and .png files by path, .JPG where any case "
                           "is asked for, by prefix, without .png, a folder never, and none from a folder that is "
                           "not there (got " + all + "| " + anyCase + "| " + prefixed + ")");
    }();

    // A saved picture's search area (DevTools.h): the sidecar's area where more than 10 x 6 of it lies inside the
    // picture, about its aim box's middle, else the whole picture about its middle; then the locator's candidates
    // nearest the aim first, as found where two are as near
    [&] {
        const TempFolder folder("bedrock_selftest_search_area");
        writeFile(folder.path() / "shot.txt", "game viewport: 5120x1440 at 100,50\n"
                                              "aim box: 2484,435 352x180 (auto), search margin 400\n"
                                              "search area: 2084,50 1152x965\n");
        writeFile(folder.path() / "edge.txt", "aim box: 2484,435 352x180\nsearch area: 5110,50 1152x965\n");
        const auto at = [&](const char* name) {
            return searchAreaOf((folder.path() / name).string(), cv::Size(5120, 1440));
        };
        const SearchArea shot = at("shot.png"), edge = at("edge.png"), bare = at("bare.png");
        const cv::Rect whole(0, 0, 5120, 1440);
        const bool sidecar = shot.fromSidecar && shot.area == cv::Rect(1984, 0, 1152, 965) &&
                             shot.aimInArea == cv::Point(576, 475);
        const bool wholeElse = !edge.fromSidecar && edge.area == whole && edge.aimInArea == cv::Point(2560, 720) &&
                               !bare.fromSidecar && bare.area == whole && bare.aimInArea == cv::Point(2560, 720);
        // centres 40, 14, 30 and 40 from the aim at 50,50
        std::vector<cv::Rect> labels{{80, 40, 20, 20}, {30, 30, 20, 20}, {10, 40, 20, 20}, {40, 0, 20, 20}};
        nearestAimFirst(labels, cv::Point(50, 50));
        const bool nearest = labels == std::vector<cv::Rect>{{30, 30, 20, 20}, {10, 40, 20, 20}, {80, 40, 20, 20},
                                                             {40, 0, 20, 20}};
        allPassed &= check(sidecar && wholeElse && nearest,
                           "Dev tools: a saved picture is searched on its sidecar's area where more than 10 x 6 of it "
                           "lies inside, about the aim box's middle, else whole about its middle, the candidates "
                           "nearest the aim first and as found on a tie (got " + std::to_string(shot.aimInArea.x) +
                               "," + std::to_string(shot.aimInArea.y) + " in " + std::to_string(shot.area.width) +
                               "x" + std::to_string(shot.area.height) + ")");
    }();

    // The kiosk picture both fabricator tools read (DevTools.h): scaled onto a black screen at least as large as
    // before, the pointer rounded with it; at a scale of 1, or of 4 and more, picture and pointer stay
    [&] {
        const auto scaled = [](double scale, cv::Mat& frame) {
            frame = cv::Mat(40, 60, CV_8UC3, cv::Scalar::all(200));
            return fabricatorPicture(frame, cv::Point(31, 11), scale);
        };
        cv::Mat half, twice, kept, tooLarge;
        const cv::Point halfPointer = scaled(0.5, half), twicePointer = scaled(2.0, twice),
                        keptPointer = scaled(1.0, kept), tooLargePointer = scaled(4.0, tooLarge);
        const bool shrunk = half.size() == cv::Size(60, 40) && halfPointer == cv::Point(16, 6) &&
                            half.at<cv::Vec3b>(5, 5) != cv::Vec3b(0, 0, 0) &&
                            half.at<cv::Vec3b>(30, 50) == cv::Vec3b(0, 0, 0);
        const bool grown = twice.size() == cv::Size(120, 80) && twicePointer == cv::Point(62, 22);
        const bool stays = kept.size() == cv::Size(60, 40) && keptPointer == cv::Point(31, 11) &&
                           tooLarge.size() == cv::Size(60, 40) && tooLargePointer == cv::Point(31, 11);
        allPassed &= check(shrunk && grown && stays,
                           "Dev tools: the fabricator tools' kiosk picture is scaled onto a black screen at least as "
                           "large as before, the pointer rounded with it, and stays at a scale of 1 or of 4 and more "
                           "(got " + std::to_string(halfPointer.x) + "," + std::to_string(halfPointer.y) + " at half)");
    }();
#else
    (void)allPassed;
#endif
}

}  // namespace selftest_detail
