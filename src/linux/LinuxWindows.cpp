// Bedrock's own windows on a Linux desktop (LinuxWindows.h): the pure part,
// which the self-test checks without a desktop.
#include "LinuxWindows.h"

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

}  // namespace LinuxWindows
}  // namespace SCMiner
