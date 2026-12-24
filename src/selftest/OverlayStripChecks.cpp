// The self-test of the overlay's strip of Bedrock's windows (OverlayStrip.h): its side by the nearer screen edge, a
// flip kept on the screen, the side kept where it was docked by hand and the way back by a double click on its grip,
// the icons' hit test, the open windows' look, and the switch for clicks through the overlay; and the keys held in the
// game when Bedrock gets them (HeldKeys.h).
#include "SelfTestSupport.h"
#include "OverlayStrip.h"
#include "HeldKeys.h"
#include "LinuxWindows.h"
#ifdef _WIN32
#include <windows.h>
#else
#include "Win32Shim.h"   // GetDoubleClickTime, SM_CXDOUBLECLK
#endif

namespace selftest_detail {

namespace {

namespace S = SCMiner::OverlayStrip;

// A pixel count at a Window size as MinerGUI::scale makes it (96 DPI), and at the overlay's zoom as overlayZoomed
int scaled(int pixels, int percent) {
    return (int)std::lround(pixels * percent / 100.0);
}
int zoomed(int pixels, float zoom) {
    return (int)std::lround(pixels * zoom);
}

}  // namespace

void checkOverlayStrip(bool& allPassed) {
    const int percents[] = {100, 150, 200};
    const float zooms[] = {0.6f, 1.0f, 2.0f};
    const int widths[] = {1920, 2560, 3840};
    const int lefts[] = {0, 1920, -2560};   // the first screen, a second one right of it, one left of it
    const S::Side sides[] = {S::Side::Left, S::Side::Right};

    // The side, for the overlay flush at either edge of its screen and at 39 places between, its strip on either
    // side as it stands; places whose rest has its middle exactly on the screen's are the next check's
    bool halves = true, middle = true, again = true, onScreen = true, stays = true;
    int tried = 0;
    for (int percent : percents) {
        for (float zoom : zooms) {
            const int rest = zoomed(scaled(400, percent), zoom), strip = zoomed(scaled((int)S::WIDTH, percent), zoom);
            for (int width : widths) {
                for (int left : lefts) {
                    const S::Box screen{left, 0, left + width, 1440};
                    const int total = rest + strip;
                    if (total > width) continue;
                    for (int i = 0; i <= 40; i++) {
                        const int x = screen.left + (width - total) * i / 40;
                        for (S::Side now : sides) {
                            const S::Box window{x, 100, x + total, 400};
                            const S::Box before = S::restOf(window, now, strip);
                            const long long rest2 = (long long)before.left + before.right;
                            const long long screen2 = (long long)screen.left + screen.right;
                            if (rest2 == screen2) continue;
                            tried++;
                            const S::Settled got = S::settle(window, now, strip, screen);
                            halves &= got.side == (rest2 > screen2 ? S::Side::Right : S::Side::Left);
                            onScreen &= got.window.left >= screen.left && got.window.right <= screen.right &&
                                        got.window.width() == total && got.window.top == window.top &&
                                        got.window.bottom == window.bottom;
                            // the rest where it was dropped - unless the window round it there runs off the screen:
                            // then flush at that edge, the rest moved in by no more than the strip
                            const S::Box after = S::restOf(got.window, got.side, strip);
                            const S::Box round = S::windowOf(before, got.side, strip);
                            const bool fits = round.left >= screen.left && round.right <= screen.right;
                            const bool flush = got.window.left == screen.left || got.window.right == screen.right;
                            stays &= fits ? after == before
                                          : flush && std::abs(after.left - before.left) <= strip &&
                                                after.width() == before.width();
                            const S::Settled next = S::settle(got.window, got.side, strip, screen);
                            again &= next.side == got.side && next.window == got.window;
                        }
                    }
                    // ...and the rest's middle exactly on the screen's: the side it has, either way
                    for (S::Side now : sides) {
                        const int even = rest - rest % 2;
                        const int at = (screen.left + screen.right - even) / 2;
                        const S::Box centred{at, 100, at + even, 400};
                        const S::Box window = S::windowOf(centred, now, strip);
                        const S::Settled got = S::settle(window, now, strip, screen);
                        middle &= S::sideFor(centred, screen, now) == now && got.side == now && got.window == window;
                    }
                }
            }
        }
    }
    allPassed &= check(halves && tried > 3000,
                       "Overlay strip: on the side of the nearer screen edge - right half right, left half left - at "
                       "100/150/200 %, zoom 0.6/1/2, screens 1920/2560/3840 wide at x 0, 1920 and -2560, flush at "
                       "either edge and between (" + std::to_string(tried) + " places)");
    allPassed &= check(middle,
                       "Overlay strip: the overlay's rest exactly in the screen's middle keeps the side it has");
    allPassed &= check(again, "Overlay strip: after a flip the rule gives the same side again, the window where it is");
    allPassed &= check(onScreen && stays,
                       "Overlay strip: after a flip the window stays on its screen; the rest stays where it was "
                       "dropped unless flush at the edge, then in by at most the strip's width");

    // Each icon's box its window, in the rail's order; between the boxes, beside them and on the scan part nothing
    bool hits = S::ITEMS == std::array<S::Item, 6>{S::Item::Refinery, S::Item::Finder, S::Item::Blueprints,
                                                   S::Item::Missions, S::Item::Wallet, S::Item::Notes};
    for (int percent : percents) {
        for (float zoom : zooms) {
            for (S::Side side : sides) {
                // as MinerGUI::stripLayout lays out the overlay as it sizes it
                const int strip = zoomed(scaled((int)S::WIDTH, percent), zoom);
                S::Layout l;
                l.side = side;
                l.unit = percent / 100.0f;
                l.stripW = strip / zoom;
                l.scanW = (zoomed(scaled(400, percent), zoom) + strip) / zoom - l.stripW;
                const float u = l.unit;
                const S::Area ground = S::ground(l, 212 * u);
                for (int k = 0; k < (int)S::ITEMS.size(); k++) {
                    const S::Area b = S::boxOf(l, k);
                    const float mx = b.x + b.w / 2, my = b.y + b.h / 2;
                    hits &= S::itemAt(l, mx, my) == k && S::itemAt(l, b.x + 1, b.y + 1) == k &&
                            S::itemAt(l, b.x + b.w - 1, b.y + b.h - 1) == k;
                    hits &= S::itemAt(l, mx, b.y + b.h + 2 * u) == -1 && S::itemAt(l, mx, b.y - 2 * u) == -1;
                    hits &= S::itemAt(l, b.x - 2 * u, my) == -1 && S::itemAt(l, b.x + b.w + 2 * u, my) == -1;
                    hits &= b.x > ground.x && b.x + b.w < ground.x + ground.w && b.y + b.h < ground.y + ground.h;
                }
                hits &= S::itemAt(l, S::scanLeft(l) + l.scanW / 2, 20 * u) == -1;
                hits &= side == S::Side::Left ? ground.x + ground.w <= S::scanLeft(l) + 1
                                              : ground.x >= l.scanW - 1 && S::scanLeft(l) == 0;
            }
        }
    }
    allPassed &= check(hits, "Overlay strip: each icon's box gives its window, Refinery to Notes in the rail's order; "
                             "between the boxes and beside them nothing - on either side, 100/150/200 %, zoom 0.6/1/2");

    // The open windows on the selected look; the pointer lights a shut one, not an open one
    using L = S::Look;
    const std::array<bool, 6> open = {true, false, true, false, false, false};   // the Refinery and Blueprints
    const bool looks =
        S::looksOf(open, 1) == std::array<L, 6>{L::Open, L::Hot, L::Open, L::Plain, L::Plain, L::Plain} &&
        S::looksOf(open, 0) == std::array<L, 6>{L::Open, L::Plain, L::Open, L::Plain, L::Plain, L::Plain} &&
        S::looksOf({}, -1) == std::array<L, 6>{L::Plain, L::Plain, L::Plain, L::Plain, L::Plain, L::Plain};
    allPassed &= check(looks, "Overlay strip: the open windows' boxes on the selected look, a shut one under the "
                              "pointer lit, the others plain");

    // The clicks: through to the game only while the overlay is up and the game is in front - not over Bedrock or
    // another program, never switched off, nor while the game's pointer takes the strip; between two windows as before
    // on Windows, on Linux, where that can last, never
    using F = S::Front;
    const bool through =
        S::clickThrough(true, F::Game, true, false, false) && !S::clickThrough(true, F::Bedrock, true, false, true) &&
        !S::clickThrough(true, F::Other, true, false, true) && !S::clickThrough(false, F::Game, true, false, true) &&
        !S::clickThrough(true, F::Game, false, false, true) && !S::clickThrough(true, F::Game, true, true, true) &&
        S::clickThrough(true, F::None, true, false, true) == S::STAYS_BETWEEN_WINDOWS &&
        !S::clickThrough(true, F::None, true, false, false);
    allPassed &= check(through, "Overlay: clicks go through it to the game only while the game is in front - not over "
                                "Bedrock or another program, never switched off, nor where the game's pointer takes "
                                "the strip - and between two windows as before on Windows, never on Linux");

    // The game's pointer takes the strip where it shows on it with the game in front; hidden, beside it or with
    // another window in front it takes nothing
    const bool takes = S::pointerTakesStrip(F::Game, true, true) && !S::pointerTakesStrip(F::Game, false, true) &&
                       !S::pointerTakesStrip(F::Game, true, false) && !S::pointerTakesStrip(F::Bedrock, true, true) &&
                       !S::pointerTakesStrip(F::Other, true, true) && !S::pointerTakesStrip(F::None, true, true);
    allPassed &= check(takes, "Overlay strip: the game's pointer takes it where it shows on it with the game in "
                              "front - hidden, beside it or with another window in front it takes nothing");

    // The strip's columns of the window on either side, next to the rest
    const S::Box window{100, 50, 600, 300};
    const S::Box onLeft = S::stripOf(window, S::Side::Left, 40), onRight = S::stripOf(window, S::Side::Right, 40);
    const bool columns = onLeft == S::Box{100, 50, 140, 300} && onRight == S::Box{560, 50, 600, 300} &&
                         onLeft.right == S::restOf(window, S::Side::Left, 40).left &&
                         onRight.left == S::restOf(window, S::Side::Right, 40).right && onLeft.contains(100, 50) &&
                         onLeft.contains(139, 299) && !onLeft.contains(140, 120) && onRight.contains(560, 120) &&
                         !onRight.contains(559, 120) && !onRight.contains(600, 120);
    allPassed &= check(columns, "Overlay strip: its columns of the window on the left and on the right, next to the "
                                "rest, the rest's first column outside it");

    // Over the game nothing on the overlay drags it: Windows would bring Bedrock in front as the drag starts. With
    // anything else in front it drags as before.
    allPassed &= check(!S::dragsOverlay(F::Game) && S::dragsOverlay(F::Bedrock) && S::dragsOverlay(F::Other) &&
                           S::dragsOverlay(F::None),
                       "Overlay: nothing on it drags it while the game is in front - with Bedrock, another program "
                       "or no window in front it drags as before");

    // A key held down in the game - its F, held for the game's pointer - is not Bedrock's when Bedrock gets the keys:
    // its repeats go nowhere, its release goes through. One pressed in Bedrock is, repeats and all, till the keys go
    // elsewhere.
    constexpr LPARAM FIRST = 0, AGAIN = (LPARAM)1 << 30;
    SCMiner::HeldKeys keys;
    const bool fromGame = !keys.ours(WM_KEYDOWN, 'F', AGAIN) && keys.ours(WM_KEYUP, 'F', AGAIN);
    const bool pressedHere =
        keys.ours(WM_KEYDOWN, 'F', FIRST) && keys.ours(WM_KEYDOWN, 'F', AGAIN) && keys.ours(WM_CHAR, 'f', AGAIN);
    keys.forget();
    const bool forgotten = !keys.ours(WM_KEYDOWN, 'F', AGAIN) && !keys.ours(WM_SYSKEYDOWN, VK_MENU, AGAIN) &&
                           keys.ours(WM_SYSKEYDOWN, VK_MENU, FIRST);
    allPassed &= check(fromGame && pressedHere && forgotten,
                       "Keys: one held down in the game is not Bedrock's when it gets the keys - its repeats go "
                       "nowhere - while one pressed in Bedrock is, repeats and all, till the keys go elsewhere");

    // The accent frame: on the overlay while Bedrock is in front, nowhere else
    allPassed &= check(S::framed(true, true) && !S::framed(true, false) && !S::framed(false, true),
                       "Overlay: the accent frame shows while Bedrock is in front, never with the game in front nor "
                       "on the full window");

    // A click on an icon: a shut window opens, an open one closes, a minimised one comes back
    using P = S::Press;
    allPassed &= check(S::pressOf(false, false) == P::Open && S::pressOf(true, false) == P::Close &&
                           S::pressOf(true, true) == P::Restore,
                       "Overlay strip: a click on an icon opens its window, a second click closes it, and a "
                       "minimised one comes back");

    // The windows key: the desktop's only while the game is in front - over Bedrock its fields keep it, another
    // program has its own; between two windows as it is
    const bool key = S::holdsWindowsKey(F::Game, false) && !S::holdsWindowsKey(F::Bedrock, true) &&
                     !S::holdsWindowsKey(F::Other, true) && S::holdsWindowsKey(F::None, true) &&
                     !S::holdsWindowsKey(F::None, false);
    allPassed &= check(key, "Overlay: Bedrock holds Delete for the desktop only while the game is in front - not "
                            "over Bedrock, whose fields keep it, nor another program - and between two windows it "
                            "stays as it is");
}

void checkLinuxOverlay(bool& allPassed) {
    // --- the overlay on Linux as on Windows (LinuxWindows.h): what is in front from Qt and X11, a press that gives
    //     a window that bypasses the window manager the keyboard, a double click on its caption ---
#ifndef _WIN32
    namespace W = SCMiner::LinuxWindows;
    using F = S::Front;
    const std::uint32_t own = 4242, other = 77, game = 0x600003, ours = 0x400010, theirs = 0x800002;
    allPassed &= check(W::frontOf(true, game, 0, own, game) == F::Bedrock &&
                           W::frontOf(true, std::nullopt, 0, own, 0) == F::Bedrock,
                       "on Linux Bedrock is in front while one of its windows has the keyboard, whatever X11 names");
    allPassed &= check(W::frontOf(false, game, 0, own, game) == F::Game &&
                           W::frontOf(false, theirs, other, own, game) == F::Other &&
                           W::frontOf(false, theirs, 0, own, game) == F::Other &&
                           W::frontOf(false, theirs, other, own, 0) == F::Other,
                       "...the game while X11 names the game's window active, another program while it names another");
    allPassed &= check(W::frontOf(false, std::nullopt, 0, own, game) == F::None &&
                           W::frontOf(false, 0u, 0, own, game) == F::None &&
                           W::frontOf(false, ours, own, own, game) == F::None &&
                           W::frontOf(false, 0u, 0, own, 0) == F::None,
                       "...none where X11 names no window, or one of Bedrock's while Qt says none has the keys");
    allPassed &= check(W::frontOf(false, ours, own, own, ours) == F::None,
                       "...and a window of Bedrock's the scan took for the game (the one big window with a title) is "
                       "not the game");
    // The overlay let clicks through before (the last argument); X11 names no window: a game on Wayland itself, or
    // the desktop or a browser there after a game under XWayland
    bool reach = true;
    for (const std::uint32_t seen : {0u, game}) {
        for (const F front : {W::frontOf(false, 0u, 0, own, seen), W::frontOf(false, std::nullopt, 0, own, seen),
                              W::frontOf(false, ours, own, own, seen)}) {
            reach = reach && !S::clickThrough(true, front, true, false, true) && S::dragsOverlay(front);
        }
    }
    allPassed &= check(reach && S::clickThrough(true, W::frontOf(false, game, 0, own, game), true, false, false),
                       "...and there the overlay takes the clicks and can be dragged, also right after the game was in "
                       "front: it lets them through only while X11 names the game's window");
    allPassed &= check(W::activatesOnPress(false, MA_ACTIVATE) && W::activatesOnPress(false, MA_ACTIVATEANDEAT) &&
                           !W::activatesOnPress(false, MA_NOACTIVATE) && !W::activatesOnPress(true, MA_ACTIVATE),
                       "a press gives the overlay the keyboard where it answers MA_ACTIVATE - not with the game in "
                       "front (MA_NOACTIVATE), nor a WS_EX_NOACTIVATE window");
    allPassed &= check(W::doubleClicksCaption(HTCAPTION) && !W::doubleClicksCaption(HTCLIENT),
                       "a double click on the overlay's caption is WM_NCLBUTTONDBLCLK (back to the full window), in "
                       "its client area a press");
    const std::uint32_t hidden[] = {0x00000000u}, clear[] = {0x00FFFFFFu, 0u}, arrow[] = {0u, 0xFF000000u, 0x80FFFFFFu};
    allPassed &= check(!W::cursorShown(hidden, 1) && !W::cursorShown(clear, 2) && W::cursorShown(arrow, 3) &&
                           !W::cursorShown(arrow, 0),
                       "the game shows its pointer where the X cursor's picture has a pixel that is not clear - Wine's "
                       "hidden pointer is an empty cursor");
#else
    (void)allPassed;
#endif
}

// A window that bypasses the window manager dragged on Linux: moved off the GUI thread only while the GUI is behind
void checkLinuxDragFollow(bool& allPassed) {
#ifndef _WIN32
    namespace W = SCMiner::LinuxWindows;
    const long behind = W::FOLLOW_AFTER_MS, keeping = W::FOLLOW_AFTER_MS - 1;
    allPassed &= check(W::followsDrag(behind, true, true) && W::followsDrag(150, true, true) &&
                           !W::followsDrag(keeping, true, true) && !W::followsDrag(0, true, true),
                       "a dragged overlay window is moved off the GUI thread once the GUI is 20 ms behind the pointer "
                       "(a 150 ms scan stage lost the strip under sway), not while the GUI keeps up");
    allPassed &= check(!W::followsDrag(150, false, true) && !W::followsDrag(150, true, false),
                       "...never with the button up (the drag is over) nor while the pointer has not moved since the "
                       "GUI's last move");
#else
    (void)allPassed;
#endif
}

// The strip in a window of its own: its size, its grip and its place
void checkOverlayStripWindow(bool& allPassed) {
    const int percents[] = {100, 110, 125, 150, 200};
    const float zooms[] = {0.6f, 1.0f, 2.0f};
    const size_t n = S::ITEMS.size();

    // Its height from its icons - a sixth makes it taller by itself; the boxes in the window's middle, clear of the
    // accent frame; the grip under the last box with the icons' gap between, as wide as a box, no icon's, and the
    // margin under it - at 100-200 % and zoom 0.6-2, as MinerGUI sizes the window
    bool tall = S::windowHeight(5) == 200.0f && S::windowHeight(6) == 234.0f &&
                S::windowHeight(n) == S::TOP + S::PITCH * (float)n + S::GRIP + S::TOP;
    bool grip = true;
    for (int percent : percents) {
        for (float zoom : zooms) {
            const float u = percent / 100.0f;
            const float w = zoomed(scaled((int)S::WIDTH, percent), zoom) / zoom;
            const float h = zoomed(scaled((int)std::lround(S::windowHeight(n)), percent), zoom) / zoom;
            const S::Layout l = S::alone(w, u);
            for (size_t k = 0; k < n; k++) {
                const S::Area b = S::boxOf(l, (int)k);
                tall &= std::abs(b.x + b.w / 2 - w / 2) < 0.01f && b.x >= S::FRAME * u &&
                        b.x + b.w <= w - S::FRAME * u;
            }
            const S::Area last = S::boxOf(l, (int)n - 1), g = S::gripOf(l, n);
            const float mx = g.x + g.w / 2, my = g.y + g.h / 2;
            grip &= std::abs(g.y - (last.y + last.h + (S::PITCH - S::BOX) * u)) < 0.01f && g.x == last.x &&
                    g.w == last.w && g.contains(mx, my) && !g.contains(mx, last.y + last.h / 2) &&
                    S::itemAt(l, mx, my) == -1 && g.y + g.h + S::TOP * u <= h + 1.0f &&
                    g.y + g.h + S::TOP * u >= h - 1.0f;
        }
    }
    allPassed &= check(tall, "Overlay strip window: as tall as its icons and the grip - " + std::to_string(n) +
                                 " icons " + std::to_string((int)S::windowHeight(n)) + " px at 100 %, a sixth 34 "
                                 "more - its boxes in its middle, clear of the accent frame, at 100-200 %, zoom 0.6-2");
    allPassed &= check(grip, "Overlay strip window: the grip's box under the last icon's, the icons' gap between, as "
                             "wide as a box, no icon's, the margin under it");

    // Beside the card: flush on its side and level with its top, whole on its screen - moved up where the card stands
    // at the screen's foot - for cards all over screens at x 0, 1920 and -2560, room for it beside them (the card and
    // its column are kept on the screen as one: stripSideAt, settle)
    const int lefts[] = {0, 1920, -2560};
    const S::Side sides[] = {S::Side::Left, S::Side::Right};
    bool beside = S::beside({1000, 100, 1400, 312}, S::Side::Right, 36, 200, {0, 0, 2560, 1440}) ==
                      S::Box{1400, 100, 1436, 300} &&
                  S::beside({1000, 100, 1400, 312}, S::Side::Left, 36, 200, {0, 0, 2560, 1440}) ==
                      S::Box{964, 100, 1000, 300} &&
                  S::beside({1000, 1262, 1400, 1440}, S::Side::Right, 36, 200, {0, 0, 2560, 1440}) ==
                      S::Box{1400, 1240, 1436, 1440};
    for (int left : lefts) {
        const S::Box screen{left, 0, left + 1920, 1080};
        for (int x = screen.left + 45; x + 400 + 45 <= screen.right; x += 97) {
            for (int y = 0; y + 178 <= 1080; y += 61) {
                const S::Box card{x, y, x + 400, y + 178};
                for (S::Side side : sides) {
                    const S::Box got = S::beside(card, side, 45, 250, screen);
                    const bool flush = side == S::Side::Right ? got.left == card.right : got.right == card.left;
                    beside &= flush && got.width() == 45 && got.height() == 250 && got.top >= 0 &&
                              got.bottom <= 1080 && (got.top == card.top || got.bottom == 1080);
                }
            }
        }
    }
    allPassed &= check(beside, "Overlay strip window: beside the card on its side, flush and level with its top, "
                               "moved up at the screen's foot, whole on its screen");

    // A drag: as far as the pointer went where that stays on the pointer's screen, else whole on it at its edge
    bool drag = true;
    const S::Box from{1000, 300, 1036, 500};
    for (int left : lefts) {
        const S::Box screen{left, 0, left + 2560, 1440};
        for (int dx = -6000; dx <= 6000; dx += 250) {
            for (int dy = -2000; dy <= 2000; dy += 250) {
                const S::Box got = S::dragged(from, dx, dy, screen);
                const S::Box moved{from.left + dx, from.top + dy, from.right + dx, from.bottom + dy};
                const bool fits = moved.left >= screen.left && moved.right <= screen.right && moved.top >= 0 &&
                                  moved.bottom <= 1440;
                drag &= got.width() == 36 && got.height() == 200 && got.left >= screen.left &&
                        got.right <= screen.right && got.top >= 0 && got.bottom <= 1440 && (!fits || got == moved);
            }
        }
    }
    allPassed &= check(drag, "Overlay strip window: a drag moves it as far as the pointer went, kept whole on the "
                             "pointer's screen - on screens at x 0, 1920 and -2560");

    // With a place of its own it stays there whatever the card does - dragged, flipped, grown -; without one it goes
    // with the card
    const S::Box screen{0, 0, 2560, 1440};
    const S::Box own{200, 900, 236, 1100};
    const S::Box cardA{1000, 100, 1400, 312}, cardB{2000, 700, 2400, 946};
    const bool stays =
        S::placeOf(own, screen, cardA, S::Side::Right, 36, 200, screen) == own &&
        S::placeOf(own, screen, cardB, S::Side::Left, 36, 200, screen) == own &&
        S::placeOf(std::nullopt, {}, cardA, S::Side::Right, 36, 200, screen) ==
            S::beside(cardA, S::Side::Right, 36, 200, screen) &&
        S::placeOf(std::nullopt, {}, cardB, S::Side::Left, 36, 200, screen) ==
            S::beside(cardB, S::Side::Left, 36, 200, screen) &&
        S::placeOf(S::Box{2550, 1400, 2586, 1600}, screen, cardA, S::Side::Right, 36, 200, screen) ==
            S::Box{2524, 1240, 2560, 1440};
    allPassed &= check(stays, "Overlay strip window: with a place of its own it stays there - whole on its screen - "
                              "whatever the card does; without one it goes beside the card");

    // Its place kept in window.txt, at the next start: back on the screen that holds its middle, whole on it; a screen
    // gone, none - beside the card again
    const S::Box first{0, 0, 2560, 1440}, second{2560, 0, 4480, 1080}, smaller{2560, 0, 3840, 720};
    const S::Box kept{3000, 500, 3036, 700};
    const auto back = S::keptPlace(kept, {first, second});
    const auto gone = S::keptPlace(kept, {first});
    const auto shrunk = S::keptPlace({3700, 600, 3736, 800}, {first, smaller});
    const bool restored = back && *back == kept && !gone && shrunk && *shrunk == S::Box{3700, 520, 3736, 720} &&
                          !S::keptPlace({-500, 100, -464, 300}, {first, second});
    allPassed &= check(restored, "Overlay strip window: its place kept from the last run comes back on the screen that "
                                 "holds its middle, whole on it - with that screen gone, beside the card again");
}

void checkOverlayStripWallet(bool& allPassed) {
    const auto at = [](S::Item item) {
        for (size_t k = 0; k < S::ITEMS.size(); k++) {
            if (S::ITEMS[k] == item) return (int)k;
        }
        return -1;
    };
    const int wallet = at(S::Item::Wallet);
    allPassed &= check(S::ITEMS.size() == 6 && wallet == at(S::Item::Missions) + 1 &&
                           at(S::Item::Notes) == wallet + 1 && S::ITEMS.back() == S::Item::Notes,
                       "Overlay strip: six icons, the Wallet between Missions and Notes as on the rail");

    // Every icon whole in the strip's own window, which takes its height from its icons and the grip under them
    // (OverlayStrip::windowHeight: 234 at 100 %) - whatever the card's height: the card holds no strip, and the 178 it
    // opens at with no ship to name and the ores on one line needs nothing from it. At five icons' height the sixth
    // would run into the grip's place. At a Window size and the grip's zoom as MinerGUI sizes the window.
    const int percents[] = {100, 110, 125, 150, 200};
    const float zooms[] = {0.6f, 1.0f, 2.0f};
    const size_t n = S::ITEMS.size();
    bool whole = S::windowHeight(n) == 234.0f, cut = true;
    for (int percent : percents) {
        for (float zoom : zooms) {
            const float u = percent / 100.0f;
            const auto heightOf = [&](size_t items) {
                return zoomed(scaled((int)std::lround(S::windowHeight(items)), percent), zoom) / zoom;
            };
            const S::Layout l = S::alone(zoomed(scaled((int)S::WIDTH, percent), zoom) / zoom, u);
            const S::Area ground = S::ground(l, heightOf(n));
            for (int k = 0; k < (int)n; k++) {
                const S::Area b = S::boxOf(l, k);
                whole &= b.y > ground.y && b.y + b.h <= ground.y + ground.h &&
                         S::itemAt(l, b.x + b.w / 2, b.y + b.h / 2) == k;
            }
            const S::Area last = S::boxOf(l, (int)n - 1), grip = S::gripOf(l, n);
            whole &= grip.y >= last.y + last.h && grip.y + grip.h <= ground.y + ground.h;
            cut &= last.y + last.h > heightOf(n - 1) - (S::GRIP + S::TOP) * u;
        }
    }
    allPassed &= check(whole && cut, "Overlay strip: six icons whole in the strip's own window - 234 at 100 % with "
                                     "the grip, whatever the card's height - at 100-200 %, zoom 0.6/1/2; at five "
                                     "icons' height the sixth runs into the grip");

    // The Wallet's icon: a press opens its window, which shows open on the icon's box, and the next shuts it
    using L = S::Look;
    std::array<bool, S::ITEMS.size()> open{};
    open[(size_t)wallet] = true;
    allPassed &= check(S::pressOf(false, false) == S::Press::Open && S::looksOf(open, wallet)[(size_t)wallet] ==
                           L::Open && S::looksOf({}, wallet)[(size_t)wallet] == L::Hot &&
                           S::pressOf(true, false) == S::Press::Close,
                       "Overlay strip: a press on the Wallet's icon opens its window, its box on the open look "
                       "while it is open, and the next press shuts it");
}

// A moved strip let go at the card's side docks there again (his word 21 Dec 2026): its edge within two thirds of
// its width of the card's left or right edge, outside or over it, the two side by side top to bottom - at 100-200 %
// and zoom 0.6-2; a pixel farther, above, below or over the card's middle it keeps the place it was let go at
void checkOverlayStripDock(bool& allPassed) {
    const int percents[] = {100, 125, 150, 200};
    const float zooms[] = {0.6f, 1.0f, 2.0f};
    bool docks = true, keeps = true;
    for (int percent : percents) {
        for (float zoom : zooms) {
            const int w = zoomed(scaled((int)S::WIDTH, percent), zoom);
            const int h = zoomed(scaled((int)std::lround(S::windowHeight(S::ITEMS.size())), percent), zoom);
            const int reach = (int)std::floor(S::DOCK_NEAR / S::WIDTH * (float)w);   // the farthest that docks
            const S::Box card{1000, 300, 1000 + zoomed(scaled(400, percent), zoom),
                              300 + zoomed(scaled(212, percent), zoom)};
            const auto at = [&](int left, int top) { return S::Box{left, top, left + w, top + h}; };
            for (int d = -reach; d <= reach; d += (std::max)(1, reach / 4)) {
                // level with the card's top, half under its foot, its foot a pixel under the card's top line
                for (int top : {card.top, card.bottom - h / 2, card.top - h + 1}) {
                    docks &= S::dockSide(at(card.right + d, top), card) == S::Side::Right &&
                             S::dockSide(at(card.left - w + d, top), card) == S::Side::Left;
                }
            }
            keeps &= !S::dockSide(at(card.right + reach + 1, card.top), card) &&
                     !S::dockSide(at(card.left - w - reach - 1, card.top), card) &&
                     !S::dockSide(at(card.right, card.top - h), card) &&
                     !S::dockSide(at(card.right, card.bottom), card) &&
                     !S::dockSide(at((card.left + card.right - w) / 2, card.top), card);
        }
    }
    allPassed &= check(docks && keeps, "Overlay strip window: let go with its edge within two thirds of its width of "
                                       "the card's left or right edge, outside or over it, beside the card top to "
                                       "bottom, it docks on that side; a pixel farther, above, below or over the "
                                       "card's middle it keeps its place - at 100-200 %, zoom 0.6-2");
}

// The side he docked the strip on by a drop is kept (his word 21 Dec 2026: across a restart, at every arrangement)
// while the strip's column fits beside the card there on the card's screen; at that edge the other, till it fits again
void checkOverlayStripKeptSide(bool& allPassed) {
    const int lefts[] = {0, 1920, -2560};
    const int strips[] = {36, 45, 72};   // the strip's width at 100 %, 125 %, 200 %
    const S::Side sides[] = {S::Side::Left, S::Side::Right};
    const auto other = [](S::Side side) { return side == S::Side::Left ? S::Side::Right : S::Side::Left; };
    const auto restAt = [](int left) { return S::Box{left, 300, left + 400, 512}; };
    bool fits = true, notFits = true, none = true, back = true;
    for (int left : lefts) {
        const S::Box screen{left, 0, left + 1920, 1080};
        for (int strip : strips) {
            // from flush with the screen's left edge plus the strip's width to the same at its right edge, either
            // half - where the screen's half alone (sideFor) gives the other side too
            for (int x = screen.left + strip; x + 400 + strip <= screen.right; x += 13) {
                for (S::Side now : sides) {
                    for (S::Side kept : sides) fits &= S::sideKept(restAt(x), screen, kept, now, strip) == kept;
                }
            }
            // ...and with the strip's column flush with that edge
            fits &= S::sideKept(restAt(screen.left + strip), screen, S::Side::Left, S::Side::Right, strip) ==
                        S::Side::Left &&
                    S::sideKept(restAt(screen.right - 400 - strip), screen, S::Side::Right, S::Side::Left, strip) ==
                        S::Side::Right;
            // nearer the kept side's screen edge than the strip's width - a pixel already -, flush or over it
            for (int in = -20; in < strip; in++) {
                for (S::Side now : sides) {
                    notFits &= S::sideKept(restAt(screen.left + in), screen, S::Side::Left, now, strip) ==
                                   S::Side::Right &&
                               S::sideKept(restAt(screen.right - 400 - in), screen, S::Side::Right, now, strip) ==
                                   S::Side::Left;
                }
            }
            // none kept: the screen's half, everywhere on the screen and a little off it
            for (int x = screen.left - 60; x + 400 <= screen.right + 60; x += 7) {
                for (S::Side now : sides) {
                    none &= S::sideKept(restAt(x), screen, std::nullopt, now, strip) ==
                                S::sideFor(restAt(x), screen, now) &&
                            S::settle(S::windowOf(restAt(x), now, strip), now, strip, screen).side ==
                                S::sideFor(restAt(x), screen, now);
                }
            }
            // a drag that ends with the card at the kept side's edge flips the strip, the card where it was let go;
            // dragged back - into the screen's other half, where its half alone gives the other side -, the kept
            // side again; and a start at either place gives the same
            for (S::Side kept : sides) {
                const S::Box atEdge = restAt(kept == S::Side::Left ? screen.left + strip / 2
                                                                   : screen.right - 400 - strip / 2);
                const S::Box movedBack = restAt(kept == S::Side::Left ? screen.right - 700 : screen.left + 300);
                const S::Settled there = S::settle(S::windowOf(atEdge, kept, strip), kept, strip, screen, kept);
                const S::Settled again =
                    S::settle(S::windowOf(movedBack, there.side, strip), there.side, strip, screen, kept);
                back &= there.side == other(kept) && S::restOf(there.window, there.side, strip) == atEdge &&
                        again.side == kept && S::restOf(again.window, kept, strip) == movedBack &&
                        S::sideKept(atEdge, screen, kept, kept, strip) == other(kept) &&
                        S::sideKept(movedBack, screen, kept, other(kept), strip) == kept;
            }
        }
    }
    allPassed &= check(fits, "Overlay strip: the side he docked it on is kept wherever the strip fits beside the card "
                             "there - in the screen's other half too - on screens at x 0, 1920 and -2560, strips "
                             "36-72 px");
    allPassed &= check(notFits, "Overlay strip: a kept side the strip does not fit on beside the card (the card "
                                "nearer that screen edge than the strip's width, a pixel already, or over it) gives "
                                "the other side");
    allPassed &= check(none, "Overlay strip: with no side kept the screen's half decides as before (sideFor) - at its "
                             "opening and where a drag ends");
    allPassed &= check(back, "Overlay strip: the card dragged to the kept side's screen edge puts the strip on its "
                             "other side, the card staying where it was let go; dragged back, the kept side again");
    allPassed &= check(S::sideNamed(S::sideWord(S::Side::Left)) == S::Side::Left &&
                           S::sideNamed(S::sideWord(S::Side::Right)) == S::Side::Right &&
                           std::string(S::sideWord(S::Side::Left)) == "left" &&
                           std::string(S::sideWord(S::Side::Right)) == "right" && !S::sideNamed("") &&
                           !S::sideNamed("Left") && !S::sideNamed("1"),
                       "Overlay strip: the kept side through window.txt (strip_side=left or right) and back; another "
                       "word keeps none");
}

// The way back (his word 21 Dec 2026): a double click on the grip, two presses as the system counts a double click,
// puts the strip beside the card as if it had never been docked or moved by hand
void checkOverlayStripBack(bool& allPassed) {
    using P = S::PointerPress;
    const unsigned windows[] = {200, 500, 900};   // GetDoubleClickTime: Windows' default 500, its slider 200-900
    const int boxes[][2] = {{4, 4}, {10, 10}, {7, 5}};   // SM_CXDOUBLECLK x SM_CYDOUBLECLK: Windows 4, Qt 2 x 5
    bool twice = true, notTwice = true;
    for (const unsigned window : windows) {
        for (const auto& box : boxes) {
            const int w = box[0], h = box[1];
            const P first{1900, 300, 70000};
            // in time and near: up to the window's last millisecond, anywhere in the rectangle round the first press
            for (unsigned dt = 0; dt <= window; dt += window / 10) {
                for (int dx = -w / 2; dx <= w / 2; dx++) {
                    for (int dy = -h / 2; dy <= h / 2; dy++) {
                        twice &= S::doubleClicks(first, P{first.x + dx, first.y + dy, first.ms + dt}, window, w, h);
                    }
                }
            }
            twice &= S::doubleClicks(first, P{first.x, first.y, first.ms + window}, window, w, h);
            // a millisecond too slow, a pixel out of the rectangle either way, no press before
            notTwice &= !S::doubleClicks(first, P{first.x, first.y, first.ms + window + 1}, window, w, h) &&
                        !S::doubleClicks(first, P{first.x + w / 2 + 1, first.y, first.ms + 1}, window, w, h) &&
                        !S::doubleClicks(first, P{first.x - w / 2 - 1, first.y, first.ms + 1}, window, w, h) &&
                        !S::doubleClicks(first, P{first.x, first.y + h / 2 + 1, first.ms + 1}, window, w, h) &&
                        !S::doubleClicks(first, P{first.x, first.y - h / 2 - 1, first.ms + 1}, window, w, h) &&
                        !S::doubleClicks(std::nullopt, first, window, w, h);
        }
    }
    // the clock's wrap after 49.7 days between the two presses
    twice &= S::doubleClicks(P{10, 10, 0xFFFFFF00u}, P{10, 10, 0x40u}, 500, 4, 4);
    notTwice &= !S::doubleClicks(P{10, 10, 0xFFFFFF00u}, P{10, 10, 0x200u}, 500, 4, 4);
    allPassed &= check(twice, "Overlay strip: two presses on its grip within the system's double-click time, the "
                              "second inside its rectangle round the first, make a double click - at 200-900 ms, "
                              "4x4 to 10x10 px, across the clock's wrap");
    allPassed &= check(notTwice, "Overlay strip: a second press a millisecond too slow or a pixel out of the "
                                 "rectangle either way, or a press with none before it, makes no double click");

    // ...and puts the strip back: the side of the card's screen half, no side kept, no place of its own - and the
    // arrangements after it keep that side as before (sideKept with none kept is sideFor)
    const int lefts[] = {0, 1920, -2560};
    const S::Side sides[] = {S::Side::Left, S::Side::Right};
    bool back = true;
    for (int left : lefts) {
        const S::Box screen{left, 0, left + 1920, 1080};
        for (int x = screen.left - 60; x + 400 <= screen.right + 60; x += 11) {
            const S::Box card{x, 300, x + 400, 512};
            for (S::Side now : sides) {
                const S::Standing put = S::backBeside(card, screen, now);
                back &= put.side == S::sideFor(card, screen, now) && !put.kept && !put.placed &&
                        S::sideKept(card, screen, put.kept, put.side, 36) == put.side;
            }
        }
    }
    allPassed &= check(back, "Overlay strip: a double click on its grip puts it beside the card on the side of the "
                             "card's screen half, no side kept, no place of its own - and later arrangements keep "
                             "that side");
    // the system's figures the grip counts with are there (on Linux the shim's, from Qt's style hints)
    allPassed &= check(GetDoubleClickTime() > 0 && GetSystemMetrics(SM_CXDOUBLECLK) > 0 &&
                           GetSystemMetrics(SM_CYDOUBLECLK) > 0,
                       "Overlay strip: the system's double-click time and rectangle are there for its grip (" +
                           std::to_string(GetDoubleClickTime()) + " ms, " +
                           std::to_string(GetSystemMetrics(SM_CXDOUBLECLK)) + "x" +
                           std::to_string(GetSystemMetrics(SM_CYDOUBLECLK)) + " px)");
}

}  // namespace selftest_detail
