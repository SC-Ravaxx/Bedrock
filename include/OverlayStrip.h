// The overlay's strip of Bedrock's windows (the owner's choice E, 19 Dec 2026, a player's wish): the rail's icons in
// a thin column along the side of the overlay nearer its screen's edge; a click opens a window and a second click
// closes it. The rule, the layout and the looks, free of Win32; the painting and the clicks are MinerGUI's
// (src/gui/OverlayStripPaint.cpp).
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace SCMiner {
namespace OverlayStrip {

// The windows, in the rail's order
enum class Item { Refinery, Finder, Blueprints, Missions, Wallet, Notes };
constexpr std::array<Item, 6> ITEMS = {Item::Refinery, Item::Finder, Item::Blueprints,
                                       Item::Missions, Item::Wallet, Item::Notes};

enum class Side { Left, Right };

// A rectangle in screen pixels, its right and bottom ends outside it (as Win32's RECT)
struct Box {
    int left = 0, top = 0, right = 0, bottom = 0;
    int width() const { return right - left; }
    int height() const { return bottom - top; }
    bool contains(int x, int y) const { return x >= left && y >= top && x < right && y < bottom; }
    bool operator==(const Box& o) const {
        return left == o.left && top == o.top && right == o.right && bottom == o.bottom;
    }
};

// The side for the overlay without its strip (`rest`) on `screen`: in the screen's right half the right, in its left
// half the left - the edge it is nearer. The exact middle keeps `now`; the rest's middle does not move when the strip
// changes sides, so the side cannot flip back and forth.
Side sideFor(const Box& rest, const Box& screen, Side now);

// ...and for a strip he docked by letting it go at the card's side (`kept`, his word 21 Dec 2026: kept across a
// restart): that side while the strip's column, `strip` px wide, lies on `screen` beside the rest there, the other
// while it does not (the card at that screen edge) - the kept side comes back with the card. None kept: sideFor's.
Side sideKept(const Box& rest, const Box& screen, std::optional<Side> kept, Side now, int strip);

// The kept side as window.txt holds it (strip_side=left or right), and back; any other word keeps none
const char* sideWord(Side side);
std::optional<Side> sideNamed(const std::string& word);

// The way back (his word 21 Dec 2026): a double click on the strip's grip puts it back as if it had never been docked
// or moved by hand. A press of the pointer, where on the screen and when (GetTickCount's clock); whether `now` makes a
// double click with the press before it as the system counts one - within `windowMs` (GetDoubleClickTime) and inside
// the `width` x `height` rectangle round the first press (SM_CXDOUBLECLK, SM_CYDOUBLECLK). None before: not.
struct PointerPress {
    int x = 0, y = 0;
    unsigned ms = 0;
};
bool doubleClicks(const std::optional<PointerPress>& before, const PointerPress& now, unsigned windowMs, int width,
                  int height);

// ...and where it puts the strip: beside the card on the side of the card's screen half (sideFor), no side kept, no
// place of its own
struct Standing {
    Side side;
    std::optional<Side> kept;
    bool placed;
};
Standing backBeside(const Box& card, const Box& screen, Side now);

// The overlay without its strip, `strip` px wide on `side`; the strip alone; and the window round such a rest
Box restOf(const Box& window, Side side, int strip);
Box stripOf(const Box& window, Side side, int strip);
Box windowOf(const Box& rest, Side side, int strip);

// Where the overlay stands once a drag ends: the side for its rest (sideKept: a `kept` side where it fits), and on a
// flip the window round the rest where it was dropped, the strip on the other side - moved across onto `screen` as
// overlayOnMonitor does it (flush at an edge, so the rest moves in by the strip's width)
struct Settled {
    Side side;
    Box window;
};
Settled settle(const Box& window, Side now, int strip, const Box& screen, std::optional<Side> kept = std::nullopt);

// ...decided once more where the flip's SetWindowPos brought another screen's DPI: that DPI's rect (the new size at
// the old corner, kept on its screen - OverlayScreens::atNewDpi) can carry the rest across its screen's middle (the
// desk model in GuiChecks.cpp: 1023 of 92,160 drops across a border ended on the far side, 19 Dec 2026)
bool settleAgain(bool flipped, int dpiBefore, int dpiAfter);

// The strip at 100 % (column E of the mockup): 36 wide, a box 28 square every 34, the first 6 under the top, round by 7
constexpr float WIDTH = 36, PITCH = 34, TOP = 6, BOX = 28, RADIUS = 7;
// ...and the Refinery's count over the flask's upper right: its right edge 15 right of the box's middle, its top 12
// above it (the mockup's badge_box.py)
constexpr float BADGE_RIGHT = 15, BADGE_ABOVE = 12;
// The accent frame round the whole overlay while Bedrock is in front (framed): 2 wide at 100 %, as in the draft
// chosen on 20 Dec 2026 - inside the 4 the strip's boxes keep from its edges
constexpr float FRAME = 2;

// A rectangle in the overlay's own pixels (drawn at its zoom)
struct Area {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

// The overlay in its own pixels: the scan part `scanW` wide, as it is without the strip, and the strip `stripW` on
// `side`; `unit` is a pixel at the overlay's scale (DPI x Window size)
struct Layout {
    Side side = Side::Right;
    float scanW = 0, stripW = 0, unit = 1;
};
// ...where the scan part starts: right of the strip on the left
float scanLeft(const Layout& l);
// ...the strip's ground, `height` tall: from the frame on its side to the scan part, whose edge line it covers - no
// line between the two, the frame round both
Area ground(const Layout& l, float height);
// ...the box of the `k`th item, and the item at a point: -1 between the boxes and off the strip
Area boxOf(const Layout& l, int k);
int itemAt(const Layout& l, float x, float y);

// How an item is drawn: an open window on the box the rail gives the page shown, its icon in the text's ink; under
// the pointer the rail's hover box and ink; else the rail's ink alone
enum class Look { Plain, Hot, Open };
std::array<Look, ITEMS.size()> looksOf(const std::array<bool, ITEMS.size()>& open, int hot);

// What is in front: no window (between two), the game, Bedrock, another program
enum class Front { None, Game, Bedrock, Other };

// Whether the game's pointer takes the strip: the game is in front and shows the Windows pointer on it - its own, in
// the mobiGlas or at an interaction (the pointer's log, 20 Dec 2026: shown 15 % of 2 h 15 min with the game in front)
// - so a click there is meant for the strip. A hidden one lies on the overlay now and then while the player looks
// round (19 s on the strip in that time) and takes nothing.
bool pointerTakesStrip(Front front, bool shows, bool onStrip);

// Whether the overlay lets clicks through to the game: while it is up and the game is in front - over another program
// it takes them as any window does - unless the player switched that off in Settings > Overlay ("Clicks go through to
// the game") or the game's pointer takes the strip. Between two windows it stays as it is (`now`) - on Windows, where
// that is a moment. X11 names no window for as long as one on Wayland itself has the keyboard, and the overlay is in
// no taskbar there and out of Alt-Tab's reach: it takes the clicks, or nothing could move or close it.
bool clickThrough(bool overlay, Front front, bool switchOn, bool stripTaken, bool now);
#ifdef _WIN32
inline constexpr bool STAYS_BETWEEN_WINDOWS = true;
#else
inline constexpr bool STAYS_BETWEEN_WINDOWS = false;
#endif

// Whether a press on the overlay where there is nothing to press drags it (Windows' own drag, by the caption): not
// with the game in front. Windows brings a window in front as such a press starts the drag, whatever
// WM_MOUSEACTIVATE says, and the game's keys go with it (20 Dec 2026: his F, held for the game's pointer, then reached
// Bedrock and opened its Ore Finder).
bool dragsOverlay(Front front);

// Whether the overlay wears the accent frame: while it is up and Bedrock is in front - its clicks and keys are
// Bedrock's then, whichever way it came there (the windows key, Alt-Tab, a click); with the game in front it looks as
// it always did
bool framed(bool overlay, bool bedrockInFront);

// What a click on an item's icon does: a shut window opens, an open one closes, a minimised one comes back
enum class Press { Open, Close, Restore };
Press pressOf(bool open, bool minimised);

// Whether Bedrock holds the windows key (Delete) for the whole desktop: only while the game is in front. In Bedrock
// it is a key of the main window's, so a field that has the caret keeps its Delete; for another program it is that
// program's; between two windows it stays as it is
bool holdsWindowsKey(Front front, bool held);

// ---- The strip in a window of its own (his word 20 Dec 2026: "mach die overlay leiste auch verschiebbar"; the
// draft's B): beside the overlay's card till its grip drags it to a place of its own, the card staying put ----

// The grip under the icons, the draft's six dots (overlay_wallet_leiste_entwurf.png, panel B): a box GRIP tall under
// the last icon's, its dots GRIP_DOT across in two columns of three, GRIP_PITCH apart
constexpr float GRIP = 18, GRIP_DOT = 2.5f, GRIP_PITCH = 6;

// The strip's window at 100 % with `items` icons: as wide as the strip, and the margin, the icons, the grip and the
// margin again tall - a sixth icon makes it taller by itself
float windowHeight(size_t items);

// The strip's window in its own pixels, `width` wide: its ground inside the window's rim, its boxes in the middle -
// laid out as a strip on the left of no scan part, two columns narrower than the window
Layout alone(float width, float unit);
// ...the grip's box under the last of `items` icons, as wide as their boxes: a press there drags the window
Area gripOf(const Layout& l, size_t items);

// The strip's window beside the overlay's `card`, its place till it is dragged to one of its own: on `side`, flush
// with the card's edge and level with its top, whole on `screen`
Box beside(const Box& card, Side side, int width, int height, const Box& screen);

// Where the window stands: at `own`, a place of its own, where it has one - the card's drags, fits and side flips
// leave it there -, whole on `ownScreen`; else beside the card, on `cardScreen`
Box placeOf(const std::optional<Box>& own, const Box& ownScreen, const Box& card, Side side, int width, int height,
            const Box& cardScreen);

// A drag: the window `from` where the drag began, moved as far as the pointer went, whole on `screen` - the
// pointer's - so it reaches every screen and leaves none
Box dragged(const Box& from, int dx, int dy, const Box& screen);

// Its own place as window.txt kept it, back on the screen that holds its middle now and whole on it; on none of
// `screens` (one gone since) none - it stands beside the card again
std::optional<Box> keptPlace(const Box& kept, const std::vector<Box>& screens);

// A drag let go with the strip's edge within DOCK_NEAR of the card's left or right edge, outside or over it, the two
// side by side top to bottom, docks it on that side again (his word 21 Dec 2026); elsewhere none - it keeps its place
std::optional<Side> dockSide(const Box& strip, const Box& card);
// ...DOCK_NEAR at 100 %: two thirds of the strip's width (his "about 24 px"), scaled with the strip's own width
constexpr float DOCK_NEAR = 24;

}  // namespace OverlayStrip
}  // namespace SCMiner
