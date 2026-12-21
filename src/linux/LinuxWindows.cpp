// Bedrock's own windows on a Linux desktop (LinuxWindows.h): the pure part,
// which the self-test checks without a desktop.
#include "LinuxWindows.h"
#include "MarkerLabelX11.h"

#include <Windows.h>

namespace SCMiner {
namespace LinuxWindows {

namespace {

bool given(const char* s) { return s && *s; }

// "wayland", "wayland-egl", "wayland;xcb" - what a Wayland session puts there
bool waylandPlugin(const char* qt) { return std::string(qt).rfind("wayland", 0) == 0; }

std::string& kept() {
    static std::string note = "not told";
    return note;
}

}  // namespace

std::string qtPlatform(const char* bedrock, const char* qt, const char* waylandDisplay, const char* display) {
    if (given(bedrock)) return bedrock;
    if (given(qt) && !waylandPlugin(qt)) return {};
    if (given(waylandDisplay) && given(display)) return "xcb";
    return {};
}

bool ownChoice(const char* bedrock, const char* qt) {
    return !given(bedrock) && !(given(qt) && !waylandPlugin(qt));
}

bool withoutXInput2(const std::string& asked, const char* waylandDisplay) {
    return asked == "xcb" && given(waylandDisplay);
}

bool bypassesWindowManager(bool xcb, bool topLevel, bool topMost, bool caption) {
    return xcb && topLevel && topMost && !caption;
}

Point dragTo(Point windowAtPress, Point pointerAtPress, Point pointerNow) {
    return {windowAtPress.x + pointerNow.x - pointerAtPress.x, windowAtPress.y + pointerNow.y - pointerAtPress.y};
}

bool followsDrag(long msSinceGuiMove, bool buttonDown, bool pointerMoved) {
    return buttonDown && pointerMoved && msSinceGuiMove >= FOLLOW_AFTER_MS;
}

std::string describe(const std::string& qtTook, const std::string& asked, bool ownChoice, bool wayland) {
    if (qtTook == "xcb") {
        std::string line = wayland ? "X11 through XWayland on a Wayland desktop" : "X11";
        if (wayland && asked == "xcb" && ownChoice)
            line += " (Bedrock's choice; BEDROCK_QT_PLATFORM=wayland keeps them on Wayland)";
        return line + " - the overlay bypasses the window manager and stays over a full-screen game";
    }
    if (qtTook.rfind("wayland", 0) == 0) {
        std::string line = "Wayland itself";
        if (!asked.empty()) line += " (BEDROCK_QT_PLATFORM)";
        else if (wayland) line += " (no XWayland to speak X11 through)";
        return line + " - the desktop places the overlay, and a full-screen game covers it";
    }
    return qtTook.empty() ? "no window system" : qtTook;
}

void setNote(const std::string& note) { kept() = note; }
const std::string& note() { return kept(); }

OverlayStrip::Front frontOf(bool bedrockActive, const std::optional<std::uint32_t>& active, std::uint32_t activePid,
                            std::uint32_t ownPid, std::uint32_t game, bool portalGame) {
    using Front = OverlayStrip::Front;
    if (bedrockActive) return Front::Bedrock;
    // a window of Bedrock's, also one the scan took for the game (LinuxCapture's fair guess: the one big window with
    // a title, measured: the overlay itself before a game was up)
    const bool ours = activePid != 0 && activePid == ownPid;
    if (game) {
        if (active && *active == game && !ours) return Front::Game;
    } else if (portalGame && MarkerLabelX11::waylandGameInFront(active, activePid, ownPid)) {
        return Front::Game;
    }
    if (!active || *active == 0 || ours) return Front::None;
    return Front::Other;
}

bool activatesOnPress(bool noActivate, long answer) {
    return !noActivate && (answer == MA_ACTIVATE || answer == MA_ACTIVATEANDEAT);
}

bool cursorShown(const std::uint32_t* argb, std::size_t count) {
    for (std::size_t i = 0; i < count; i++)
        if (argb[i] >> 24) return true;
    return false;
}

bool doubleClicksCaption(long hit) { return hit == HTCAPTION; }

}  // namespace LinuxWindows
}  // namespace SCMiner
