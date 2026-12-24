// The overlay's strip of Bedrock's windows: its side, its layout and its looks (OverlayStrip.h)
#include "OverlayStrip.h"
#include "OverlayScreens.h"

#include <cstddef>
#include <cstdlib>

namespace SCMiner {
namespace OverlayStrip {

Side sideFor(const Box& rest, const Box& screen, Side now) {
    // (twice the middles, so an odd width has no half pixel to round)
    const long long rest2 = (long long)rest.left + rest.right, screen2 = (long long)screen.left + screen.right;
    if (rest2 > screen2) return Side::Right;
    if (rest2 < screen2) return Side::Left;
    return now;
}

Side sideKept(const Box& rest, const Box& screen, std::optional<Side> kept, Side now, int strip) {
    if (!kept) return sideFor(rest, screen, now);
    const bool fits = *kept == Side::Left ? rest.left - strip >= screen.left : rest.right + strip <= screen.right;
    if (fits) return *kept;
    return *kept == Side::Left ? Side::Right : Side::Left;
}

const char* sideWord(Side side) {
    return side == Side::Left ? "left" : "right";
}

std::optional<Side> sideNamed(const std::string& word) {
    if (word == sideWord(Side::Left)) return Side::Left;
    if (word == sideWord(Side::Right)) return Side::Right;
    return std::nullopt;
}

bool doubleClicks(const std::optional<PointerPress>& before, const PointerPress& now, unsigned windowMs, int width,
                  int height) {
    if (!before) return false;
    // (unsigned: the clock's wrap after 49.7 days still gives the time between; twice the distance, so an odd
    // rectangle has no half pixel to round)
    const unsigned between = now.ms - before->ms;
    return between <= windowMs && 2 * std::abs(now.x - before->x) <= width && 2 * std::abs(now.y - before->y) <= height;
}

Standing backBeside(const Box& card, const Box& screen, Side now) {
    return {sideFor(card, screen, now), std::nullopt, false};
}

Box restOf(const Box& window, Side side, int strip) {
    Box rest = window;
    if (side == Side::Left) rest.left += strip;
    else rest.right -= strip;
    return rest;
}

Box stripOf(const Box& window, Side side, int strip) {
    Box alone = window;
    if (side == Side::Left) alone.right = window.left + strip;
    else alone.left = window.right - strip;
    return alone;
}

Box windowOf(const Box& rest, Side side, int strip) {
    Box window = rest;
    if (side == Side::Left) window.left -= strip;
    else window.right += strip;
    return window;
}

Settled settle(const Box& window, Side now, int strip, const Box& screen, std::optional<Side> kept) {
    const Box rest = restOf(window, now, strip);
    const Side side = sideKept(rest, screen, kept, now, strip);
    if (side == now) return {now, window};
    Box moved = windowOf(rest, side, strip);
    const int w = moved.width();
    if (moved.right > screen.right) {
        moved.left = screen.right - w;
        moved.right = screen.right;
    }
    if (moved.left < screen.left) {
        moved.left = screen.left;
        moved.right = screen.left + w;
    }
    return {side, moved};
}

bool settleAgain(bool flipped, int dpiBefore, int dpiAfter) {
    return flipped && dpiAfter != dpiBefore;
}

float scanLeft(const Layout& l) {
    return l.side == Side::Left ? l.stripW : 0.0f;
}

Area ground(const Layout& l, float height) {
    // the frame is a pixel of the overlay's own; on the right the ground starts on the scan part's last column, its
    // edge line, as on the left it ends on the first
    const float x = l.side == Side::Left ? 1.0f : l.scanW - 1.0f;
    return {x, 1.0f, l.stripW, height - 2.0f};
}

Area boxOf(const Layout& l, int k) {
    const float middle = ground(l, 0.0f).x + l.stripW / 2.0f;
    const float size = BOX * l.unit;
    return {middle - size / 2.0f, (TOP + PITCH * (float)k) * l.unit, size, size};
}

int itemAt(const Layout& l, float x, float y) {
    for (int k = 0; k < (int)ITEMS.size(); k++) {
        if (boxOf(l, k).contains(x, y)) return k;
    }
    return -1;
}

std::array<Look, ITEMS.size()> looksOf(const std::array<bool, ITEMS.size()>& open, int hot) {
    std::array<Look, ITEMS.size()> looks{};
    for (size_t k = 0; k < ITEMS.size(); k++) {
        looks[k] = open[k] ? Look::Open : (int)k == hot ? Look::Hot : Look::Plain;
    }
    return looks;
}

bool pointerTakesStrip(Front front, bool shows, bool onStrip) {
    return front == Front::Game && shows && onStrip;
}

bool clickThrough(bool overlay, Front front, bool switchOn, bool stripTaken, bool now) {
    if (!overlay || !switchOn || stripTaken) return false;
    if (front == Front::None) return STAYS_BETWEEN_WINDOWS && now;
    return front == Front::Game;
}

bool dragsOverlay(Front front) {
    return front != Front::Game;
}

bool framed(bool overlay, bool bedrockInFront) {
    return overlay && bedrockInFront;
}

Press pressOf(bool open, bool minimised) {
    if (!open) return Press::Open;
    return minimised ? Press::Restore : Press::Close;
}

bool holdsWindowsKey(Front front, bool held) {
    switch (front) {
        case Front::Game: return true;
        case Front::Bedrock:
        case Front::Other: return false;
        case Front::None: break;
    }
    return held;
}

namespace {

// `box` moved onto `screen` as little as it takes to lie whole on it, as the overlay keeps itself on its screen
Box wholeOnScreen(const Box& box, const Box& screen) {
    const POINT at = OverlayScreens::wholeOn({box.left, box.top}, box.width(), box.height(),
                                             {screen.left, screen.top, screen.right, screen.bottom});
    return {(int)at.x, (int)at.y, (int)at.x + box.width(), (int)at.y + box.height()};
}

}  // namespace

float windowHeight(size_t items) {
    return TOP + PITCH * (float)items + GRIP + TOP;
}

Layout alone(float width, float unit) {
    Layout l;
    l.side = Side::Left;
    l.scanW = 0.0f;
    l.stripW = width - 2.0f;
    l.unit = unit;
    return l;
}

Area gripOf(const Layout& l, size_t items) {
    const Area below = boxOf(l, (int)items);   // where one more icon's box would be
    return {below.x, below.y, below.w, GRIP * l.unit};
}

Box beside(const Box& card, Side side, int width, int height, const Box& screen) {
    const int left = side == Side::Left ? card.left - width : card.right;
    return wholeOnScreen({left, card.top, left + width, card.top + height}, screen);
}

Box placeOf(const std::optional<Box>& own, const Box& ownScreen, const Box& card, Side side, int width, int height,
            const Box& cardScreen) {
    if (own) return wholeOnScreen({own->left, own->top, own->left + width, own->top + height}, ownScreen);
    return beside(card, side, width, height, cardScreen);
}

Box dragged(const Box& from, int dx, int dy, const Box& screen) {
    return wholeOnScreen({from.left + dx, from.top + dy, from.right + dx, from.bottom + dy}, screen);
}

std::optional<Box> keptPlace(const Box& kept, const std::vector<Box>& screens) {
    const int x = kept.left + kept.width() / 2, y = kept.top + kept.height() / 2;
    for (const Box& screen : screens) {
        if (screen.contains(x, y)) return wholeOnScreen(kept, screen);
    }
    return std::nullopt;
}

std::optional<Side> dockSide(const Box& strip, const Box& card) {
    if (strip.bottom <= card.top || strip.top >= card.bottom || strip.width() <= 0) return std::nullopt;
    const float reach = DOCK_NEAR / WIDTH * (float)strip.width();
    const int toRight = std::abs(strip.left - card.right), toLeft = std::abs(strip.right - card.left);
    if (toRight <= toLeft && (float)toRight <= reach) return Side::Right;
    if ((float)toLeft <= reach) return Side::Left;
    return std::nullopt;
}

}  // namespace OverlayStrip
}  // namespace SCMiner
