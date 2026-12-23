// Shots of the overlay's strip in a window of its own (OverlayStripWindow.cpp): the window alone, and on a desk the
// way it stands - beside the overlay's card on the right and on the left (OverlayStrip::beside). The pictures are the
// two windows' own, set on the desk where the rules put them.
// Its grip pressed, and the window dragged to a place of its own (OverlayStrip::dragged); the run's log says what the
// grip answered. Let go at the card's side it docks there, and that side is kept on a screen of its own - at a start,
// at the screen's edge and back (OverlayStrip::sideKept).
#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "ShotRun.h"
#include "OverlayStrip.h"
#include "RefineryOrders.h"

#include <algorithm>
#include <iostream>

namespace SCMiner::dev_detail {

namespace {

namespace S = SCMiner::OverlayStrip;

// The desk under the windows: the draft's page (overlay_wallet_leiste_entwurf.png, luminance 25)
const cv::Scalar DESK(25, 25, 25);
// A screen for the rules, large enough that neither window touches its edges
const S::Box SCREEN{-4000, -4000, 4000, 4000};

// `card` and `strip` on a desk, at their places on SCREEN, the desk as large as both take
cv::Mat onDesk(const cv::Mat& card, const S::Box& cardAt, const cv::Mat& strip, const S::Box& stripAt) {
    const int left = std::min(cardAt.left, stripAt.left), top = std::min(cardAt.top, stripAt.top);
    const int right = std::max(cardAt.right, stripAt.right), bottom = std::max(cardAt.bottom, stripAt.bottom);
    cv::Mat desk(bottom - top, right - left, card.type(), DESK);
    card.copyTo(desk(cv::Rect(cardAt.left - left, cardAt.top - top, card.cols, card.rows)));
    strip.copyTo(desk(cv::Rect(stripAt.left - left, stripAt.top - top, strip.cols, strip.rows)));
    return desk;
}

// ...or on all of `screen`, its edges seen against a darker margin round it and its middle as a line
const cv::Scalar OFF_SCREEN(8, 8, 8), MIDDLE(70, 70, 70);
constexpr int MARGIN = 12;
cv::Mat onScreen(const cv::Mat& card, const S::Box& cardAt, const cv::Mat& strip, const S::Box& stripAt,
                 const S::Box& screen) {
    cv::Mat desk(screen.height() + 2 * MARGIN, screen.width() + 2 * MARGIN, card.type(), OFF_SCREEN);
    desk(cv::Rect(MARGIN, MARGIN, screen.width(), screen.height())).setTo(DESK);
    desk(cv::Rect(MARGIN + screen.width() / 2, MARGIN, 1, screen.height())).setTo(MIDDLE);
    const auto put = [&](const cv::Mat& picture, const S::Box& at) {
        picture.copyTo(desk(cv::Rect(at.left - screen.left + MARGIN, at.top - screen.top + MARGIN, picture.cols,
                                     picture.rows)));
    };
    put(card, cardAt);
    put(strip, stripAt);
    return desk;
}

}  // namespace

void ShotRun::shootStripWindow() {
    using R = SCMiner::MinerGUI::RailItem;
    // the Refinery's count and the Refinery and Blueprints open, as on the strip's own pictures
    std::vector<SCMiner::RefineryOrder> orders(2);
    for (size_t i = 0; i < orders.size(); i++) {
        orders[i].station = "ARC-L1 Wide Forest Station";
        orders[i].number = (int)i + 1;
    }
    gui.setRefineryOrders(orders);
    gui.toggleOverlayMode();
    pump();
    gui.pressOverlayStripForShot(0);
    gui.pressOverlayStripForShot(2);
    pump();
    const HWND strip = gui.stripWindowHandle();
    bool ok = true, stripOk = true;
    const cv::Mat alone = grab(strip, false, stripOk);
    const cv::Mat card = grab(gui.windowHandle(), false, ok);
    if (alone.empty() || card.empty()) {
        std::cout << "strip window: no window" << std::endl;
    } else {
        save(alone, "strip_window.png", stripOk);
        const S::Box cardAt{0, 0, card.cols, card.rows};
        const S::Box right = S::beside(cardAt, S::Side::Right, alone.cols, alone.rows, SCREEN);
        save(onDesk(card, cardAt, alone, right), "strip_desk_right.png", ok && stripOk);
        save(onDesk(card, cardAt, alone, S::beside(cardAt, S::Side::Left, alone.cols, alone.rows, SCREEN)),
             "strip_desk_left.png", ok && stripOk);
        // ...dragged by its grip from beside the card to under the card's middle
        const S::Box moved = S::dragged(right, -card.cols / 2, card.rows + alone.cols / 2, SCREEN);
        save(onDesk(card, cardAt, alone, moved), "strip_desk_moved.png", ok && stripOk);
        // ...and back, let go with its edge a little over the card's left side and lower than its top: docked there
        // again, level with the card's top (OverlayStrip::dockSide, beside)
        const S::Box dropped = S::dragged(moved, cardAt.left + alone.cols / 4 - moved.right,
                                          cardAt.top + card.rows / 3 - moved.top, SCREEN);
        const std::optional<S::Side> side = S::dockSide(dropped, cardAt);
        save(onDesk(card, cardAt, alone, dropped), "strip_desk_dropped.png", ok && stripOk);
        save(onDesk(card, cardAt, alone, side ? S::beside(cardAt, *side, alone.cols, alone.rows, SCREEN) : dropped),
             "strip_desk_docked.png", ok && stripOk);
        std::cout << "strip window let go at the card's left side: "
                  << (!side ? "kept there" : *side == S::Side::Left ? "docked on the left" : "docked on the right")
                  << std::endl;
        if (side) shootStripSide(card, alone, *side, ok && stripOk);
    }
    // its grip pressed the way the mouse does it: lit while held; let go where it stood, it stays beside the card
    std::cout << "strip window, grip pressed: " << gui.pressStripGripForShot(true) << std::endl;
    pump();
    shoot(strip, "strip_window_grip.png");
    std::cout << "strip window, grip let go: " << gui.pressStripGripForShot(false) << std::endl;
    // the windows shut again, the full window
    gui.pressOverlayStripForShot(0);
    gui.railPickForShot(R::Blueprints);
    gui.toggleOverlayMode();
    gui.setRefineryOrders({});
    pump();
}

// The card and the strip's window on a desk as they stand by default, the strip beside the card on the right
// (OverlayStrip::beside): the pictures of what the strip shows
void ShotRun::shootStripDesk(const std::string& name) {
    bool ok = true, stripOk = true;
    const cv::Mat strip = grab(gui.stripWindowHandle(), false, stripOk);
    const cv::Mat card = grab(gui.windowHandle(), false, ok);
    if (strip.empty() || card.empty()) {
        std::cout << name << ": no window" << std::endl;
        return;
    }
    const S::Box cardAt{0, 0, card.cols, card.rows};
    save(onDesk(card, cardAt, strip, S::beside(cardAt, S::Side::Right, strip.cols, strip.rows, SCREEN)), name,
         ok && stripOk);
}

// The side the drop docked it on, kept (OverlayStrip::sideKept) on a screen of its own: through window.txt's word as
// a start reads it, the card in the screen's other half; the card dragged to that screen edge, the strip on its other
// side (OverlayStrip::settle, the card where it was let go); dragged back, the kept side again
void ShotRun::shootStripSide(const cv::Mat& card, const cv::Mat& strip, S::Side docked, bool ok) {
    const int w = strip.cols, h = strip.rows;
    const S::Box screen{0, 0, card.cols * 11 / 4, std::max(card.rows, h) + 2 * w};
    const std::optional<S::Side> kept = S::sideNamed(S::sideWord(docked));   // strip_side=..., read back
    const auto cardOn = [&](int left) { return S::Box{left, w, left + card.cols, w + card.rows}; };
    const auto shot = [&](const S::Box& cardAt, S::Side side, const std::string& name) {
        save(onScreen(card, cardAt, strip, S::beside(cardAt, side, w, h, screen), screen), name, ok);
    };
    const auto word = [](S::Side side) { return std::string(S::sideWord(side)); };
    // the start: the card in the half away from the kept side, where the screen's half alone gives the other side
    const S::Box away = cardOn(kept == S::Side::Left ? screen.right - card.cols - 2 * w : screen.left + 2 * w);
    const S::Side started = S::sideKept(away, screen, kept, S::Side::Right, w);
    shot(away, started, "strip_side_restart.png");
    // the card dragged to the kept side's screen edge, then back where it started
    const S::Box edge = cardOn(kept == S::Side::Left ? screen.left : screen.right - card.cols);
    const S::Settled there = S::settle(S::windowOf(edge, started, w), started, w, screen, kept);
    shot(S::restOf(there.window, there.side, w), there.side, "strip_side_edge.png");
    const S::Settled back = S::settle(S::windowOf(away, there.side, w), there.side, w, screen, kept);
    shot(S::restOf(back.window, back.side, w), back.side, "strip_side_back.png");
    std::cout << "strip side kept (strip_side=" << (kept ? word(*kept) : "none") << "), the card in the screen's other "
              << "half at a start: " << word(started) << " (its half alone: " << word(S::sideFor(away, screen, started))
              << "); dragged to that screen edge: " << word(there.side) << ", the card "
              << (S::restOf(there.window, there.side, w) == edge ? "where it was let go" : "moved")
              << "; dragged back: " << word(back.side) << std::endl;
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
