// Shots of the overlay's strip of Bedrock's windows (OverlayStrip.h): on the right of an overlay in a screen's right
// half, the Refinery and Blueprints open and the Refinery's count on its flask, on Windows once more with Bedrock in
// front (the accent frame), then on the left; and the keys' card with Delete. The icons are pressed the way the mouse
// does it - a second press shuts a window - and the run's log says what answered.
#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "ShotRun.h"
#include "RefineryOrders.h"

#include <iostream>

namespace SCMiner::dev_detail {

void ShotRun::shootOverlayStrip() {
    using R = SCMiner::MinerGUI::RailItem;
    // two work orders done: the count the rail shows on the Refinery
    std::vector<SCMiner::RefineryOrder> orders(2);
    for (size_t i = 0; i < orders.size(); i++) {
        orders[i].station = "ARC-L1 Wide Forest Station";
        orders[i].number = (int)i + 1;
    }
    gui.setRefineryOrders(orders);
    gui.toggleOverlayMode();
    pump();
    // the Refinery and Blueprints opened by their icons, as on the player's stream
    std::cout << "overlay strip, Refinery: " << gui.pressOverlayStripForShot(0) << std::endl;
    std::cout << "overlay strip, Blueprints: " << gui.pressOverlayStripForShot(2) << std::endl;
    pump();
#ifdef _WIN32
    // the game in front, as mostly, then Bedrock: the accent round it (Linux is never told what is in front)
    gui.overlayInFrontForShot(false);
    pump();
#endif
    shoot(gui.windowHandle(), "overlay_strip_right.png");
#ifdef _WIN32
    gui.overlayInFrontForShot(true);
    pump();
    shoot(gui.windowHandle(), "overlay_strip_front.png");
    gui.overlayInFrontForShot(false);
#endif
    gui.overlayStripSideForShot(true);
    pump();
    shoot(gui.windowHandle(), "overlay_strip_left.png");
    std::cout << "overlay strip on the left, Notes: " << gui.pressOverlayStripForShot(5) << std::endl;
    // ...an open one pressed again: shut
    std::cout << "overlay strip, Refinery again: " << gui.pressOverlayStripForShot(0) << std::endl;
    // the others shut as the rail shuts them, the strip back on the right, the full window
    gui.railPickForShot(R::Blueprints);
    gui.railPickForShot(R::Notes);
    gui.overlayStripSideForShot(false);
    gui.toggleOverlayMode();
    gui.setRefineryOrders({});
    pump();
    // the keys' card, Delete among the keys that work in the game
    gui.showKeysForShot(true);
    pump();
    shoot(gui.windowHandle(), "keys.png");
    // ...and at the end of its list, on a screen too short for all of it (the same picture where it fits)
    gui.scrollKeysForShot(100000);
    pump();
    shoot(gui.windowHandle(), "keys_end.png");
    gui.showKeysForShot(false);
    pump();
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
