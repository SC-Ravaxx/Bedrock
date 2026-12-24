#pragma once
// Bedrock's own windows on a Linux desktop: which window system they speak,
// and how the overlay stays over the game.
//
// Star Citizen runs full screen, also in its "borderless" mode: Wine and
// Proton hand a window that covers its monitor to the desktop as a full-
// screen one (_NET_WM_STATE_FULLSCREEN under X11, xdg_toplevel's fullscreen
// on Wayland). While it has the focus, KWin puts it in a layer of its own
// above every window that only asks to stay on top - X11's
// _NET_WM_STATE_ABOVE, Qt's WindowStaysOnTopHint - and a Wayland client
// cannot even ask: xdg-shell has no "on top" and no "put me there", the
// desktop places the window. Measured on 21 Dec 2026 with a full-screen
// window standing in for the game (docs/linux-wayland.md):
//
//                          sway 1.11            KWin 6.6
//   Qt on Wayland          hidden, centred      under the game, centred
//   X11, stays on top      hidden, centred      under the game (AboveLayer)
//   X11 override-redirect  over it, in place    over it, in place (OverlayLayer)
//   layer-shell, overlay   over it, in place    over it, in place
//
// Mutter (GNOME) keeps override-redirect windows in its topmost layer too
// (its source; GNOME Shell does not run without logind to measure it), and
// has no layer-shell. So the one way that works on every desktop is the
// X11 window that bypasses the window manager - the marker label has been
// one from the start (MarkerLabelX11.h), Wingman AI's HUD on Linux is one
// too. Bedrock's windows therefore speak X11 also on a Wayland desktop,
// through XWayland, and its captionless windows that stay on top - the
// overlay, the notes' suggestions - bypass the window manager.
//
// The window manager does not move such a window, so the shim drags it
// itself (Win32Shim.cpp), the window following the pointer. sway hands the
// pointer to such a window only while it is over it: a flick faster than the
// window lets go of it where it got to.
#ifndef _WIN32

#include "OverlayStrip.h"

#include <cstdint>
#include <cstddef>
#include <optional>
#include <string>

namespace SCMiner {
namespace LinuxWindows {

// The Qt platform plugin Bedrock asks for before Qt starts; empty leaves the
// choice to Qt:
//   - BEDROCK_QT_PLATFORM (`bedrock`), when set: the player's word, whatever it is
//   - QT_QPA_PLATFORM (`qt`), when set to anything but a Wayland plugin: the
//     player's or a script's (offscreen for the self-test, xcb, ...)
//   - on a Wayland desktop with XWayland (WAYLAND_DISPLAY and DISPLAY set): xcb,
//     also where the desktop's session put "wayland" into QT_QPA_PLATFORM
std::string qtPlatform(const char* bedrock, const char* qt, const char* waylandDisplay, const char* display);

// Whether xcb was Bedrock's own choice (the third case above), not a word of
// the player's: only then is XWayland asked first whether it answers
bool ownChoice(const char* bedrock, const char* qt);

// Whether Qt is to leave XInput 2 alone: where Bedrock asks for xcb on a
// Wayland desktop (`asked`, from qtPlatform). Qt 6's xcb plugin dies in
// QInputDevice::seatName() when XWayland adds or changes a pointer device
// under it - measured with Qt 6.10 under sway, a virtual pointer plugged in;
// Fedora's crash reports show the same calls with Qt 6.9. Without XInput 2
// Qt reads X11's core events: buttons, wheel and motion all reach Bedrock, a
// touch screen or a tablet comes as the mouse. Set as QT_XCB_NO_XI2 unless
// the player has set it.
bool withoutXInput2(const std::string& asked, const char* waylandDisplay);

// Whether a top-level window bypasses the window manager (an X11
// override-redirect window): under X11 (`xcb`), one without a caption that
// stays on top - HWND_TOPMOST or WS_EX_TOPMOST
bool bypassesWindowManager(bool xcb, bool topLevel, bool topMost, bool caption);

// The X11 property gamescope (SteamOS's game mode) composites a window over
// the game by, as its own overlays and Steam's do. Set on every window that
// bypasses the window manager; any other desktop ignores it.
constexpr const char* GAMESCOPE_OVERLAY = "GAMESCOPE_EXTERNAL_OVERLAY";

// Where a window dragged by the shim goes: where it stood when the button
// went down, moved as far as the pointer has since
struct Point {
    int x = 0, y = 0;
};
Point dragTo(Point windowAtPress, Point pointerAtPress, Point pointerNow);

// The session file's line on Bedrock's windows: `qtTook` is the platform Qt
// runs on (QGuiApplication::platformName), `asked` what Bedrock asked for
// (qtPlatform; empty for nothing), `wayland` whether the desktop is a
// Wayland one
std::string describe(const std::string& qtTook, const std::string& asked, bool ownChoice, bool wayland);

// What describe() said at the start, kept for the session file
void setNote(const std::string& note);
const std::string& note();

// What is in front: Bedrock while Qt says it has the keyboard; the game while X11 names `game` active (never a window
// of Bedrock's own); another program; None where X11 names no window. So a game on Wayland itself is never said to be
// in front: X11 names none then, as with the desktop or a browser there, and nothing tells the one from the other.
OverlayStrip::Front frontOf(bool bedrockActive, const std::optional<std::uint32_t>& active, std::uint32_t activePid,
                            std::uint32_t ownPid, std::uint32_t game);
// ...as it is now: X11's _NET_ACTIVE_WINDOW kept from the root's PropertyNotify (X11Front.cpp), no round trip per
// call - asked on every round of the window's loop. None where Qt does not run on X11 and Bedrock is not in front.
OverlayStrip::Front frontNow();

// Whether the X cursor's picture (XFixes, ARGB) shows anything - Wine hides the pointer with an empty cursor. Xwayland
// 24.1, stand-in game: hidden 1x1 with no pixel set, shown the arrow 10x16 with 94 set
bool cursorShown(const std::uint32_t* argb, std::size_t count);
// The pointer as X shows it (X11Front.cpp): where it is, and whether its cursor shows anything
struct Pointer {
    int x = 0, y = 0;
    bool shown = false;
};
Pointer pointerNow();

// Whether a press gives a window that bypasses the window manager the keyboard. No window manager activates such a
// window, nor does Qt on a click (qxcbwindow.cpp handleButtonPressEvent): the shim asks the window as Windows does -
// WM_MOUSEACTIVATE, `answer`; the overlay answers MA_NOACTIVATE with the game in front - unless it is
// WS_EX_NOACTIVATE (`noActivate`)
bool activatesOnPress(bool noActivate, long answer);

// Whether a second press in quick succession is Windows' WM_NCLBUTTONDBLCLK: where the window says the point is its
// caption (`hit` HTCAPTION - the overlay goes back to the full window). Elsewhere it is a press as the first was: no
// window class of Bedrock's asks for double clicks in its client area (CS_DBLCLKS) - the strip's grip counts its
// double click from the two presses itself (OverlayStrip::doubleClicks).
bool doubleClicksCaption(long hit);

// A dragged window that bypasses the window manager is moved off the GUI thread (X11DragFollow.cpp) while the GUI is
// behind with the button down and the pointer moved: sway gives it no implicit grab, the pointer off it ends the press
constexpr long FOLLOW_AFTER_MS = 20;   // the GUI moves the strip 2-6 ms after the pointer; a 150 ms scan stage lost it
bool followsDrag(long msSinceGuiMove, bool buttonDown, bool pointerMoved);

}  // namespace LinuxWindows
}  // namespace SCMiner

#endif
