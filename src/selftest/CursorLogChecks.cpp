// The self-test of the pointer's log (CursorLog.h, dev builds on Windows): what of the overlay a point is on, when a
// look gets a line, the line itself, and the logger writing through its hooks. Empty in other builds.
#include "SelfTestSupport.h"

#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
#include "CursorLog.h"

#include <algorithm>
#include <mutex>
#endif

namespace selftest_detail {

void checkCursorLog(bool& allPassed) {
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    namespace C = SCMiner::CursorLog;

    // What of the overlay a point is on: the window 100..500 x 50..350, its strip 40 wide on the right, the left,
    // or none
    [&] {
        const auto on = [](int x, int y, bool stripLeft, int stripPx) {
            return C::overOf(x, y, 100, 50, 500, 350, stripLeft, stripPx);
        };
        const bool right = on(99, 60, false, 40) == 0 && on(100, 50, false, 40) == 1 && on(459, 349, false, 40) == 1 &&
                           on(460, 349, false, 40) == 2 && on(499, 200, false, 40) == 2 &&
                           on(500, 200, false, 40) == 0 && on(300, 350, false, 40) == 0;
        const bool left = on(100, 200, true, 40) == 2 && on(139, 200, true, 40) == 2 && on(140, 200, true, 40) == 1 &&
                          on(499, 200, true, 40) == 1;
        const bool none = on(499, 200, false, 0) == 1 && on(100, 200, true, 0) == 1;
        allPassed &= check(right && left && none,
                           "Pointer log: a point on the overlay, on its strip on the right or the left, or off it (the "
                           "right and bottom edge outside)");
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
#else
    (void)allPassed;
#endif
}

}  // namespace selftest_detail
