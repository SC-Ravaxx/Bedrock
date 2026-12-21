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

// What is in front (Windows' foreground window, OverlayStrip::Front): Bedrock while one of its windows has the
// keyboard (`bedrockActive`, Qt's application state); the game while X11's window manager names the game's X11 window
// active (`active`; `game` is the window the scan reads, never one of Bedrock's own) - or, for a game on the Wayland
// desktop itself read through the portal (`portalGame`, no X11 window), while it names none of another program's
// (MarkerLabelX11::waylandGameInFront); another program while it names another; None otherwise, one of Bedrock's
// windows named while Qt says none has the keyboard too (between two)
OverlayStrip::Front frontOf(bool bedrockActive, const std::optional<std::uint32_t>& active, std::uint32_t activePid,
                            std::uint32_t ownPid, std::uint32_t game, bool portalGame);
// ...as it is now: X11's _NET_ACTIVE_WINDOW kept from the root's PropertyNotify (X11Front.cpp), no round trip per
// call - it is asked on every round of the window's loop. None where Qt does not run on X11 and Bedrock is not in front.
OverlayStrip::Front frontNow();

// Whether the X cursor's picture (XFixes GetCursorImage, ARGB) shows anything: Wine hides the game's pointer with an
// empty cursor. Measured under Xwayland 24.1 with a stand-in: hidden 1x1, no pixel set; shown, the arrow 10x16 with
// 94 pixels set - read where the overlay lets clicks through, the X pointer being in the game's window then.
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
// window class of Bedrock's asks for double clicks in its client area (CS_DBLCLKS).
bool doubleClicksCaption(long hit);

}  // namespace LinuxWindows
}  // namespace SCMiner

#endif
