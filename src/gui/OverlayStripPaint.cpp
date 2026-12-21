// The overlay's strip of Bedrock's windows (OverlayStrip.h): drawn along the overlay's side, its icons' clicks, its
// side kept to the nearer screen edge; the switch that keeps the overlay from passing clicks through to the game; and,
// on Windows, the windows key, Delete, which brings Bedrock's open windows in front of the game and back.
#include "GuiInternal.h"
#include "Lang.h"
#include "LinuxWindows.h"

#include <cwchar>

namespace SCMiner {

namespace {

namespace S = OverlayStrip;

#ifdef _WIN32
// The windows key asked for again while another program holds it, as often as ensureHotkeys asks for Ctrl+Alt+S
constexpr auto HOTKEY_RETRY = std::chrono::seconds(5);
// Star Citizen's window
constexpr const wchar_t* GAME_CLASS = L"CryENGINE";

// What is in front, for the windows key and the overlay's clicks
S::Front frontNow() {
    const HWND front = GetForegroundWindow();
    if (!front) return S::Front::None;
    DWORD pid = 0;
    GetWindowThreadProcessId(front, &pid);
    if (pid == GetCurrentProcessId()) return S::Front::Bedrock;
    wchar_t name[16] = {};
    GetClassNameW(front, name, 16);
    return std::wcscmp(name, GAME_CLASS) == 0 ? S::Front::Game : S::Front::Other;
}
#else
// What is in front on Linux: Qt's application state and X11's active window (LinuxWindows::frontNow)
S::Front frontNow() {
    return LinuxWindows::frontNow();
}
#endif

MinerGUI::RailItem railItemOf(S::Item item) {
    switch (item) {
        case S::Item::Refinery: return MinerGUI::RailItem::Refinery;
        case S::Item::Finder: return MinerGUI::RailItem::Finder;
        case S::Item::Blueprints: return MinerGUI::RailItem::Blueprints;
        case S::Item::Missions: return MinerGUI::RailItem::Missions;
        case S::Item::Notes: return MinerGUI::RailItem::Notes;
    }
    return MinerGUI::RailItem::Refinery;
}

S::Box asBox(const RECT& r) {
    return {(int)r.left, (int)r.top, (int)r.right, (int)r.bottom};
}

// A press on the strip, for the pointer's log: "strip: Missions opened, game in front"
std::string stripNote(S::Item item, S::Press press, bool fromGame) {
    const char* name = "";
    switch (item) {
        case S::Item::Refinery: name = "Refinery"; break;
        case S::Item::Finder: name = "Ore Finder"; break;
        case S::Item::Blueprints: name = "Blueprints"; break;
        case S::Item::Missions: name = "Missions"; break;
        case S::Item::Notes: name = "Notes"; break;
    }
    const char* done = press == S::Press::Open ? " opened" : press == S::Press::Close ? " shut" : " restored";
    return std::string("strip: ") + name + done + (fromGame ? ", game in front" : "");
}

// The screen a point is on, else the nearest - as overlayOnMonitor finds the overlay's; empty where none answers
S::Box screenAt(POINT p) {
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfo(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi)) return {};
    return asBox(mi.rcMonitor);
}

}  // namespace

int MinerGUI::overlayStripPx() const {
    return overlayZoomed(scale((int)S::WIDTH));
}

int MinerGUI::overlayScanRight() const {
    RECT rc = {};
    if (hwnd_) GetClientRect(hwnd_, &rc);
    return (int)rc.right - (stripSide_ == S::Side::Right ? overlayStripPx() : 0);
}

RECT MinerGUI::overlayRest(const RECT& window) const {
    const S::Box rest = S::restOf(asBox(window), stripSide_, overlayStripPx());
    return {rest.left, rest.top, rest.right, rest.bottom};
}

S::Layout MinerGUI::stripLayout(float width) const {
    S::Layout l;
    l.side = stripSide_;
    l.stripW = overlayStripPx() / overlayZoom_;
    l.scanW = width - l.stripW;
    l.unit = scaleF(1.0f);
    return l;
}

// The overlay in its own pixels: the scan part as it always was - moved right by the strip where that is on the
// left - and the strip
void MinerGUI::drawOverlayPane(Gdiplus::Graphics& g, float width, float height) {
    const S::Layout l = stripLayout(width);
    const float x = S::scanLeft(l);
    const Gdiplus::GraphicsState plain = g.Save();
    g.TranslateTransform(x, 0.0f);
    drawCompact(g, (int)std::lround(l.scanW), (int)std::lround(height));
    g.Restore(plain);
    // (the update chip is placed in the scan part's pixels; its clicks are tested in the window's)
    if (updateHit_.Width > 0) updateHit_.X += x;
    drawOverlayStrip(g, l, height);
}

// The strip: the rail's darker ground, the frame round it as round the rest, and the rail's icons - an open window's
// on the box the rail gives the page shown, the one under the pointer as the rail lights it
void MinerGUI::drawOverlayStrip(Gdiplus::Graphics& g, const S::Layout& l, float height) {
    const S::Area ground = S::ground(l, height);
    Gdiplus::SolidBrush railBrush(COL_RAIL);
    g.FillRectangle(&railBrush, ground.x, ground.y, ground.w, ground.h);
    {
        const float from = l.side == S::Side::Left ? 0.0f : l.scanW;
        const float edge = l.side == S::Side::Left ? 0.0f : l.scanW + l.stripW - 1.0f;
        Gdiplus::SolidBrush rim(COL_GLASS_RIM);
        g.FillRectangle(&rim, from, 0.0f, l.stripW, 1.0f);
        g.FillRectangle(&rim, from, height - 1.0f, l.stripW, 1.0f);
        g.FillRectangle(&rim, edge, 0.0f, 1.0f, height);
    }
    std::array<bool, S::ITEMS.size()> open{};
    for (size_t k = 0; k < open.size(); k++) open[k] = stripWindowOpen(S::ITEMS[k]);
    const int hot = hoverMain_.x >= 0 ? S::itemAt(l, hoverMain_.x / overlayZoom_, hoverMain_.y / overlayZoom_) : -1;
    const auto looks = S::looksOf(open, hot);
    const float s = l.unit;
    for (size_t k = 0; k < looks.size(); k++) {
        const S::Area b = S::boxOf(l, (int)k);
        const Gdiplus::RectF box(b.x, b.y, b.w, b.h);
        const Gdiplus::Color under = looks[k] == S::Look::Open  ? COL_CARD_HI
                                     : looks[k] == S::Look::Hot ? COL_CARD
                                                                : COL_RAIL;
        if (looks[k] != S::Look::Plain) fillRoundRect(g, box, S::RADIUS * s, under);
        const Gdiplus::Color ink = looks[k] == S::Look::Plain ? COL_TEXT_DIM : COL_TEXT;
        drawRailIcon(g, railItemOf(S::ITEMS[k]), box.X + (box.Width - 20 * s) / 2, box.Y + (box.Height - 20 * s) / 2, s,
                     ink);
        // the Refinery's count of work orders done, over the flask's upper right - beside it, as in the rail, it does
        // not fit - ringed in the colour under it
        const int done = S::ITEMS[k] == S::Item::Refinery ? refineryDoneCount() : 0;
        if (done > 0) {
            railBadge(g, box.X + box.Width / 2 + S::BADGE_RIGHT * s, box.Y + box.Height / 2 - S::BADGE_ABOVE * s, done,
                      COL_GREEN, s, under);
        }
    }
}

int MinerGUI::overlayStripItem(int clientX, int clientY) const {
    if (!overlayMode_ || !hwnd_) return -1;
    RECT rc = {};
    GetClientRect(hwnd_, &rc);
    return S::itemAt(stripLayout(rc.right / overlayZoom_), clientX / overlayZoom_, clientY / overlayZoom_);
}

// A click on an icon (S::pressOf): its window opened where it is shut and shut where it is open, as the rail's click
// and its key (F R B G N) do it, and restored where it was minimised - over the game without its keys where the click
// came from the game. False off the icons: there the overlay drags, but not over the game (S::dragsOverlay). Noted
// for the pointer's log, with the window in front.
bool MinerGUI::pressOverlayStrip(int clientX, int clientY) {
    const bool fromGame = inFront() == S::Front::Game;
    const int k = overlayStripItem(clientX, clientY);
    if (k < 0) {
        if (fromGame) noteCursorLog("strip: pressed off the icons, game in front");
        return false;
    }
    const S::Item item = S::ITEMS[(size_t)k];
    const HWND window = stripWindow(item);
    const bool open = stripWindowOpen(item);
    const S::Press press = S::pressOf(open, open && IsIconic(window));
    if (press == S::Press::Restore) {
        if (!bringUpOverGame(window)) {
            ShowWindow(window, SW_RESTORE);
            SetForegroundWindow(window);
        }
    } else {
        toggleStripWindow(item);
    }
    noteCursorLog(stripNote(item, press, fromGame));
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

HWND MinerGUI::stripWindow(S::Item item) const {
    switch (item) {
        case S::Item::Refinery: return refinery_;
        case S::Item::Finder: return planner_;
        case S::Item::Blueprints: return crafting_;
        case S::Item::Missions: return grind_;
        case S::Item::Notes: return notes_;
    }
    return nullptr;
}

// Open: its window there and shown - minimised too
bool MinerGUI::stripWindowOpen(S::Item item) const {
    HWND window = stripWindow(item);
    return window && IsWindow(window) && IsWindowVisible(window);
}

// Opened where shut, shut where open: the window's own toggle, as its key in the main window
void MinerGUI::toggleStripWindow(S::Item item) {
    switch (item) {
        case S::Item::Refinery: toggleRefinery(); break;
        case S::Item::Finder: togglePlanner(); break;
        case S::Item::Blueprints: toggleCrafting(); break;
        case S::Item::Missions: toggleGrind(); break;
        case S::Item::Notes: toggleNotes(); break;
    }
}

S::Front MinerGUI::inFront() const {
    return headless_ ? S::Front::None : frontNow();
}

// With the game in front a click on the strip leaves it there (WM_MOUSEACTIVATE), and so does the window it brings up:
// shown or restored without the keys, and put in front of the game
bool MinerGUI::bringUpOverGame(HWND window) {
    if (inFront() != S::Front::Game) return false;
    ShowWindow(window, SW_SHOWNOACTIVATE);
    SetWindowPos(window, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    return true;
}

// Opening: the side for the overlay's rest at `restAt` on the screen its middle is on, and the window's corner with
// the strip there. Pictures are taken off every screen: theirs is the side the shot sets.
POINT MinerGUI::stripSideAt(POINT restAt, int restW, int height) {
    const S::Box rest{(int)restAt.x, (int)restAt.y, (int)restAt.x + restW, (int)restAt.y + height};
    if (!headless_) {
        const S::Box screen = screenAt({restAt.x + restW / 2, restAt.y + scale(12)});
        if (screen.width() > 0) stripSide_ = S::sideFor(rest, screen, stripSide_);
    }
    const S::Box window = S::windowOf(rest, stripSide_, overlayStripPx());
    return {window.left, window.top};
}

// A drag ended: the strip to the side of the screen's edge the overlay is nearer now. On a flip the rest stays where
// it was dropped and the window grows on the other side, kept on its screen - decided once more where that move
// brought another screen's DPI (S::settleAgain).
void MinerGUI::settleOverlayStrip() {
    if (!overlayMode_ || !hwnd_ || headless_) return;
    const auto flip = [this] {
        RECT win = {};
        if (!GetWindowRect(hwnd_, &win)) return false;
        const RECT rest = overlayRest(win);
        const S::Box screen = screenAt({(rest.left + rest.right) / 2, rest.top + scale(12)});
        if (screen.width() <= 0) return false;
        const S::Settled settled = S::settle(asBox(win), stripSide_, overlayStripPx(), screen);
        if (settled.side == stripSide_) return false;
        stripSide_ = settled.side;
        const POINT at = overlayOnMonitor({settled.window.left, settled.window.top}, settled.window.width(),
                                          (int)(win.bottom - win.top));
        SetWindowPos(hwnd_, nullptr, at.x, at.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        layoutControls();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return true;
    };
    const int was = (int)dpi_;
    const bool flipped = flip();
    if (S::settleAgain(flipped, was, (int)dpi_)) flip();
}

// Settings > Overlay: off, the overlay takes clicks while the game is in front too
void MinerGUI::setOverlayClicksThrough(bool on) {
    if (on == overlayClicksThrough_) return;
    overlayClicksThrough_ = on;
    updateClickThrough();
    if (settings_ && settingsVisible_) InvalidateRect(settings_, nullptr, FALSE);
    if (!headless_) saveWindowPlace();
}

#ifdef _WIN32
// Takes the windows key for the whole desktop while the game is in front and gives it back otherwise
// (S::holdsWindowsKey). Asked for again while another program holds it, as ensureHotkeys asks for Ctrl+Alt+S, and
// said once on each change. Pictures and self-tests take no key from the desktop. Windows only: only there do the
// overlay's clicks go through to the game, so that its strip needs a key.
void MinerGUI::ensureWindowsHotkey() {
    if (!hwnd_ || headless_) return;
    if (!S::holdsWindowsKey(frontNow(), windowsHotkey_)) {
        if (windowsHotkey_) UnregisterHotKey(hwnd_, HOTKEY_WINDOWS);
        windowsHotkey_ = false;
        return;
    }
    if (windowsHotkey_) return;
    const auto now = std::chrono::steady_clock::now();
    if (windowsHotkeyRefused_.time_since_epoch().count() != 0 && now - windowsHotkeyRefused_ < HOTKEY_RETRY) return;
    windowsHotkey_ = RegisterHotKey(hwnd_, HOTKEY_WINDOWS, MOD_NOREPEAT, WINDOWS_KEY) != 0;
    windowsHotkeyRefused_ = windowsHotkey_ ? std::chrono::steady_clock::time_point{} : now;
    static bool complained = false;
    if (windowsHotkey_ && complained) {
        std::cout << "[GUI] Delete is available again" << std::endl;
        noteCursorLog("windows key: held again");
        complained = false;
    } else if (!windowsHotkey_ && !complained) {
        std::cerr << "[GUI] Delete is taken by another program - still asking" << std::endl;
        noteCursorLog("windows key: taken by another program");
        complained = true;
    }
}

// The windows key, in the game (WM_HOTKEY) and in Bedrock's main window (a key of its own): Bedrock's open windows in
// front of the game - the overlay or the full window, and each window of the strip that is open, restored where
// minimised. The main window keeps the keys, so the key pressed again there brings the window they were brought in
// front of back in front of them.
void MinerGUI::windowsInFront() {
    if (!hwnd_) return;
    if (appActive_) {
        HWND game = gameInFront_ && IsWindow(gameInFront_) ? gameInFront_ : nullptr;
        if (!game) game = FindWindowW(GAME_CLASS, nullptr);   // Bedrock brought up some other way
        if (game) SetForegroundWindow(game);
        return;
    }
    gameInFront_ = GetForegroundWindow();
    if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
    noteCursorLog(takeFront());
    for (const S::Item item : S::ITEMS) {
        if (!stripWindowOpen(item)) continue;
        const HWND window = stripWindow(item);
        if (IsIconic(window)) ShowWindow(window, SW_SHOWNOACTIVATE);
        SetWindowPos(window, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

// Bedrock's main window in front, from the game. Windows may refuse that to a program not in front (the foreground
// lock), even on its own key; then the way window managers take it: Bedrock's input joined to that of the window in
// front for the one call, and parted again. Says how it went, for the pointer's log.
const char* MinerGUI::takeFront() {
    if (SetForegroundWindow(hwnd_) && frontNow() == S::Front::Bedrock) return "windows key: in front";
    const DWORD ours = GetCurrentThreadId();
    const DWORD theirs = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    if (theirs == 0 || theirs == ours || !AttachThreadInput(ours, theirs, TRUE)) return "windows key: refused";
    SetForegroundWindow(hwnd_);
    AttachThreadInput(ours, theirs, FALSE);
    return frontNow() == S::Front::Bedrock ? "windows key: in front (joined)" : "windows key: refused";
}
#endif

// Taking a click from the game - the game's pointer on the strip - the overlay is WS_EX_NOACTIVATE besides answering
// WM_MOUSEACTIVATE with MA_NOACTIVATE: in the pointer's log of 20 Dec 2026 Bedrock came in front 0.2 s after the strip
// took the game's pointer, twice, the pointer on an icon at the last look before one of them. Alt-Tab leaves such a
// window out, while the game's pointer is on the strip.
LONG_PTR MinerGUI::overlayExStyle(LONG_PTR now) const {
    const S::Front front = frontNow();
    const bool taken = stripTakesPointer(front);
    const bool through =
        S::clickThrough(overlayMode_, front, overlayClicksThrough_, taken, (now & WS_EX_TRANSPARENT) != 0);
    const LONG_PTR clicks = through ? (now | WS_EX_TRANSPARENT) : (now & ~WS_EX_TRANSPARENT);
    return taken ? (clicks | WS_EX_NOACTIVATE) : (clicks & ~WS_EX_NOACTIVATE);
}

// The pointer as Windows shows it - with a picture, on the strip's columns of the window - for S::pointerTakesStrip.
// No strip but the overlay's. On Linux the X cursor's picture (LinuxWindows::pointerNow), asked only with the game in
// front: while the strip takes the pointer the picture is Bedrock's own, so it keeps it until the pointer leaves it.
bool MinerGUI::stripTakesPointer(S::Front front) const {
#ifdef _WIN32
    CURSORINFO pointer = {};
    pointer.cbSize = sizeof(pointer);
    RECT window = {};
    if (!overlayMode_ || !hwnd_ || !GetCursorInfo(&pointer) || !GetWindowRect(hwnd_, &window)) return false;
    const S::Box strip = S::stripOf(asBox(window), stripSide_, overlayStripPx());
    const bool shows = (pointer.flags & CURSOR_SHOWING) != 0 && pointer.hCursor != nullptr;
    return S::pointerTakesStrip(front, shows, strip.contains(pointer.ptScreenPos.x, pointer.ptScreenPos.y));
#else
    RECT window = {};
    if (!overlayMode_ || !hwnd_ || front != S::Front::Game || !GetWindowRect(hwnd_, &window)) return false;
    const LinuxWindows::Pointer pointer = LinuxWindows::pointerNow();
    const S::Box strip = S::stripOf(asBox(window), stripSide_, overlayStripPx());
    return S::pointerTakesStrip(front, pointer.shown, strip.contains(pointer.x, pointer.y));
#endif
}

// The accent round the whole overlay while Bedrock is in front (S::framed), drawn last, over the grip's corner
void MinerGUI::drawOverlayFrame(Gdiplus::Graphics& g, float width, float height) const {
    if (!S::framed(overlayMode_, appActive_)) return;
    const float t = scaleF(S::FRAME);
    Gdiplus::SolidBrush accent(COL_ACCENT);
    g.FillRectangle(&accent, 0.0f, 0.0f, width, t);
    g.FillRectangle(&accent, 0.0f, height - t, width, t);
    g.FillRectangle(&accent, 0.0f, 0.0f, t, height);
    g.FillRectangle(&accent, width - t, 0.0f, t, height);
}

void MinerGUI::overlayStripSideForShot(bool left) {
    stripSide_ = left ? S::Side::Left : S::Side::Right;
    if (!hwnd_ || !overlayMode_) return;
    layoutControls();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// The way the mouse clicks it: the hit test at the icon's middle, then the press there
std::string MinerGUI::pressOverlayStripForShot(int k) {
    if (!hwnd_ || !overlayMode_ || k < 0 || k >= (int)S::ITEMS.size()) return "no overlay";
    RECT rc = {};
    GetClientRect(hwnd_, &rc);
    const S::Area b = S::boxOf(stripLayout(rc.right / overlayZoom_), k);
    const POINT middle = {(LONG)std::lround((b.x + b.w / 2) * overlayZoom_),
                          (LONG)std::lround((b.y + b.h / 2) * overlayZoom_)};
    POINT onScreen = middle;
    ClientToScreen(hwnd_, &onScreen);
    const LRESULT where = SendMessageW(hwnd_, WM_NCHITTEST, 0, MAKELPARAM(onScreen.x, onScreen.y));
    const bool was = stripWindowOpen(S::ITEMS[(size_t)k]);
    SendMessageW(hwnd_, WM_LBUTTONDOWN, 0, MAKELPARAM(middle.x, middle.y));
    const bool is = stripWindowOpen(S::ITEMS[(size_t)k]);
    return std::string(where == HTCLIENT ? "HTCLIENT" : "not client") + ", " + (was ? "open" : "shut") + " -> " +
           (is ? "open" : "shut");
}

}  // namespace SCMiner
