#pragma once
// The overlay on a desk of screens of different scale: where its fit puts it
// (MinerGUI::fitOverlay, overlayOnMonitor) and the rect it takes when Windows
// gives it another screen's DPI (MinerGUI::overlayAtNewDpi) - plain rectangles,
// so the self-test can drag it across the border of two screens.

#ifdef _WIN32
#include <windows.h>
#else
#include "Win32Shim.h"
#endif

namespace SCMiner {
namespace OverlayScreens {

// Grown or shrunk towards the middle of its screen: the edge nearer the
// screen's stays where it is
inline POINT towardsMiddle(const RECT& window, int width, int height, const RECT& screen) {
    POINT at = {window.left, window.top};
    if (window.left + window.right > screen.left + screen.right) at.x = window.right - width;
    if (window.top + window.bottom > screen.top + screen.bottom) at.y = window.bottom - height;
    return at;
}

// ...and all of it on that screen
inline POINT wholeOn(POINT at, int width, int height, const RECT& screen) {
    if (at.x + width > screen.right) at.x = screen.right - width;
    if (at.x < screen.left) at.x = screen.left;
    if (at.y + height > screen.bottom) at.y = screen.bottom - height;
    if (at.y < screen.top) at.y = screen.top;
    return at;
}

// WM_DPICHANGED's rect, kept whole on the screen that gave the DPI where Windows' (the new size at the old top left
// corner) has its larger part on another: that screen's DPI came back inside the SetWindowPos, on and on (19 Dec 2026)
template <class ScreenOf>
RECT atNewDpi(const RECT& suggested, const RECT& gave, const ScreenOf& screenOf) {
    const RECT on = screenOf(suggested);
    if (on.left == gave.left && on.top == gave.top && on.right == gave.right && on.bottom == gave.bottom) {
        return suggested;
    }
    const int width = suggested.right - suggested.left, height = suggested.bottom - suggested.top;
    const POINT at = wholeOn({suggested.left, suggested.top}, width, height, gave);
    return {at.x, at.y, at.x + width, at.y + height};
}

}  // namespace OverlayScreens
}  // namespace SCMiner
