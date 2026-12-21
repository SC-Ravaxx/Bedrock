#pragma once
// Bedrock's side of the X11 desktop, for the scan's picture through the
// screen-cast portal (ScreenCapture::setDesktop): the monitors, and Bedrock's
// own windows that are surely over a game on the Wayland desktop itself.
//
// A monitor's stream carries all that is on the monitor: the overlay laid
// over the game, the marker label, a menu of Bedrock's. Their figures would
// be read as the game's - the label shows a signature's own figures. Windows
// blacks such windows out of its own picture of the screen (ScreenCapture's
// ownWindows); here the same is done to the portal's frame, once it is known
// where on the root the frame stands (PortalCapture::onRoot).
//
// Which of Bedrock's windows are over the game: X11 says nothing of how its
// windows stand to a Wayland window, so it is the desktop's own rule -
// every Wayland desktop keeps the windows that bypass the window manager
// (override-redirect) above all others (LinuxWindows.h), and a window that
// has the keyboard stands over the game, which then has not. So: those that
// bypass the window manager, always; all of Bedrock's, while one of them has
// the focus. Not the frame round the search area (OverlayWindow): put away
// before every look, as on Windows.
#ifndef _WIN32

#include <opencv2/core.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace SCMiner {
namespace LinuxDesktop {

// The monitors in RandR 1.5's GetMonitors reply (`bytes`, `length` of them, in
// this machine's byte order as xcb hands a reply over): each one's place on
// the root, and in `primary` (where asked) which of them RandR names the
// primary, -1 for none. Nothing for a reply shorter than what it says it holds.
std::vector<cv::Rect> monitorsOf(const std::uint8_t* bytes, std::size_t length, int* primary = nullptr);

// A window of Bedrock's in the portal's picture, by what X11 says of it: its
// place on the root (`inside`: the window itself; `frame`: the window
// manager's frame round it, _NET_FRAME_EXTENTS left, right, top, bottom),
// whether it bypasses the window manager, and whether Bedrock has the focus.
// Empty for one that is not over the game.
cv::Rect onTop(const cv::Rect& inside, const int frame[4], bool overrideRedirect, bool bedrockFocused);

// Hands ScreenCapture the look at the desktop (setDesktop), on the calling -
// the GUI's - thread. Only where Qt speaks X11 (xcb): elsewhere it does nothing.
void install();

}  // namespace LinuxDesktop
}  // namespace SCMiner

#endif
