// Shots of the Wallet on the overlay's strip (OverlayStrip.h, WalletWindow.cpp): the Wallet window on the day the
// page's pictures show; the overlay's card with the strip's window beside it, the Wallet opened by its icon between
// Missions and Notes - its box open - and shut again by a second press; and the card at its least - no ship to name,
// nothing scanned, the ores on one line, 178 high - beside the strip, every icon whole in the strip's own window. The
// icon is pressed the way the mouse does it, and the run's log says what answered.
#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "ShotRun.h"
#include "OverlayStrip.h"

#include <iostream>

namespace SCMiner::dev_detail {

namespace {

// The Wallet's place on the strip
int walletOnStrip() {
    for (size_t k = 0; k < OverlayStrip::ITEMS.size(); k++) {
        if (OverlayStrip::ITEMS[k] == OverlayStrip::Item::Wallet) return (int)k;
    }
    return -1;
}

}  // namespace

void ShotRun::shootWalletWindow() {
    gui.walletWindowForShot(true);
    pump();
    shoot(gui.walletWindowHandle(), "wallet_window.png", true);
    gui.walletWindowForShot(false);
    pump();
}

void ShotRun::shootStripWallet() {
    gui.toggleOverlayMode();
    pump();
    std::cout << "overlay strip, Wallet: " << gui.pressOverlayStripForShot(walletOnStrip()) << std::endl;
    pump();
    shootStripDesk("overlay_strip_wallet.png");
    std::cout << "overlay strip, Wallet again: " << gui.pressOverlayStripForShot(walletOnStrip()) << std::endl;
    gui.toggleOverlayMode();
    pump();   // (the fit the overlay's last paint asked for is spent on the full window, which takes none)
    // ...opened at its least; afterwards the ship, the rows and the scan of the main window's pictures (22,180 read
    // at 91 %) back
    const int fit = gui.fitShownForShot(-1);
    gui.updateResults(0, {});
    gui.setOverlayOreRows(false);
    gui.toggleOverlayMode();
    pump();
    shootStripDesk("overlay_strip_least.png");
    gui.toggleOverlayMode();
    pump();
    gui.setOverlayOreRows(true);
    gui.fitShownForShot(fit);
    scanned(22180, 91);
    pump();
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
