// Shots of the overlay's strip in a window of its own (OverlayStripWindow.cpp): the window alone, and on a desk the
// way it stands - beside the overlay's card on the right and on the left (OverlayStrip::beside). The pictures are the
// two windows' own, set on the desk where the rules put them.
// Its grip pressed, and the window dragged to a place of its own (OverlayStrip::dragged); the run's log says what the
// grip answered.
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

}  // namespace SCMiner::dev_detail
