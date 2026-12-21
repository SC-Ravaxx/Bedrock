// The overlay's strip of Bedrock's windows (OverlayStrip.h): drawn in a window of its own (OverlayStripWindow.cpp),
// its icons' clicks, its place; the switch that keeps the overlay from passing clicks through to the game; and, on
// Windows, the windows key, Delete, which brings Bedrock's open windows in front of the game and back.
#include "GuiInternal.h"
#include "Lang.h"
#include "LinuxWindows.h"

#include <cwchar>
#include <optional>
#include <vector>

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
        case S::Item::Wallet: return MinerGUI::RailItem::Wallet;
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
        case S::Item::Wallet: name = "Wallet"; break;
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

// The screens there are now
std::vector<S::Box> screensNow() {
    std::vector<S::Box> screens;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR monitor, HDC, LPRECT, LPARAM list) -> BOOL {
            MONITORINFO mi = {};
            mi.cbSize = sizeof(mi);
            auto* screens = reinterpret_cast<std::vector<S::Box>*>(list);
            if (GetMonitorInfo(monitor, &mi)) screens->push_back(asBox(mi.rcMonitor));
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&screens));
    return screens;
}

}  // namespace

int MinerGUI::overlayStripPx() const {
    return overlayZoomed(scale((int)S::WIDTH));
}

int MinerGUI::stripWindowH() const {
    return overlayZoomed(scale((int)std::lround(S::windowHeight(S::ITEMS.size()))));
}

int MinerGUI::dockedStripPx() const {
    return stripPlaced_ ? 0 : overlayStripPx();
}

int MinerGUI::dockedLeftPx() const {
    return stripSide_ == S::Side::Left ? dockedStripPx() : 0;
}

S::Layout MinerGUI::stripLayout(float width) const {
    return S::alone(width, scaleF(1.0f));
}

// The strip's window: the rail's darker ground in a rim as the card has one, and the rail's icons - an open window's
// on the box the rail gives the page shown, the one under the pointer as the rail lights it - and the grip under them
void MinerGUI::drawOverlayStrip(Gdiplus::Graphics& g, float width, float height) {
    const S::Layout l = stripLayout(width);
    Gdiplus::SolidBrush railBrush(COL_RAIL);
    g.FillRectangle(&railBrush, 0.0f, 0.0f, width, height);
    Gdiplus::SolidBrush rim(COL_GLASS_RIM);
    g.FillRectangle(&rim, 0.0f, 0.0f, width, 1.0f);
    g.FillRectangle(&rim, 0.0f, height - 1.0f, width, 1.0f);
    g.FillRectangle(&rim, 0.0f, 0.0f, 1.0f, height);
    g.FillRectangle(&rim, width - 1.0f, 0.0f, 1.0f, height);
    std::array<bool, S::ITEMS.size()> open{};
    for (size_t k = 0; k < open.size(); k++) open[k] = stripWindowOpen(S::ITEMS[k]);
    const int hot = stripHover_.x >= 0 ? S::itemAt(l, stripHover_.x / overlayZoom_, stripHover_.y / overlayZoom_) : -1;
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
    drawStripGrip(g, l);
}

// The grip under the icons, the draft's six dots in the icons' plain ink; lit as an icon is under the pointer, and
// while it drags
void MinerGUI::drawStripGrip(Gdiplus::Graphics& g, const S::Layout& l) const {
    const S::Area grip = S::gripOf(l, S::ITEMS.size());
    const float s = l.unit;
    const bool hot = stripDragging_ ||
                     (stripHover_.x >= 0 && grip.contains(stripHover_.x / overlayZoom_, stripHover_.y / overlayZoom_));
    if (hot) fillRoundRect(g, Gdiplus::RectF(grip.x, grip.y, grip.w, grip.h), S::RADIUS * s, COL_CARD);
    Gdiplus::SolidBrush ink(hot ? COL_TEXT : COL_TEXT_DIM);
    const float dot = S::GRIP_DOT * s, pitch = S::GRIP_PITCH * s;
    const float middleX = grip.x + grip.w / 2, middleY = grip.y + grip.h / 2;
    for (int column = 0; column < 2; column++) {
        for (int row = 0; row < 3; row++) {
            const float x = middleX + ((float)column - 0.5f) * pitch, y = middleY + (float)(row - 1) * pitch;
            g.FillEllipse(&ink, x - dot / 2, y - dot / 2, dot, dot);
        }
    }
}

int MinerGUI::overlayStripItem(int clientX, int clientY) const {
    if (!overlayMode_ || !strip_) return -1;
    RECT rc = {};
    GetClientRect(strip_, &rc);
    return S::itemAt(stripLayout(rc.right / overlayZoom_), clientX / overlayZoom_, clientY / overlayZoom_);
}

bool MinerGUI::overStripGrip(int x, int y) const {
    if (!overlayMode_ || !strip_) return false;
    RECT rc = {};
    GetClientRect(strip_, &rc);
    const S::Area grip = S::gripOf(stripLayout(rc.right / overlayZoom_), S::ITEMS.size());
    return grip.contains(x / overlayZoom_, y / overlayZoom_);
}

// A click on an icon (S::pressOf): its window opened where it is shut and shut where it is open, as the rail's click
// and its key (F R B G N) do it, and restored where it was minimised - over the game without its keys where the click
// came from the game. False off the icons. Noted for the pointer's log, with the window in front.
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
    InvalidateRect(strip_, nullptr, FALSE);
    return true;
}

HWND MinerGUI::stripWindow(S::Item item) const {
    switch (item) {
        case S::Item::Refinery: return refinery_;
        case S::Item::Finder: return planner_;
        case S::Item::Blueprints: return crafting_;
        case S::Item::Missions: return grind_;
        case S::Item::Wallet: return walletWindow_;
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
        case S::Item::Wallet: toggleWalletWindow(); break;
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

// Opening: the side for the overlay's rest at `restAt` on the screen its middle is on - the side he docked it on where
// the strip fits beside it there (S::sideKept) -, and the corner of the card with the strip's column beside it
// (dockedStripPx). Pictures are taken off every screen: theirs is the side the shot sets.
POINT MinerGUI::stripSideAt(POINT restAt, int restW, int height) {
    const S::Box rest{(int)restAt.x, (int)restAt.y, (int)restAt.x + restW, (int)restAt.y + height};
    if (!headless_) {
        const S::Box screen = screenAt({restAt.x + restW / 2, restAt.y + scale(12)});
        if (screen.width() > 0) stripSide_ = S::sideKept(rest, screen, stripKept_, stripSide_, overlayStripPx());
    }
    const S::Box window = S::windowOf(rest, stripSide_, dockedStripPx());
    return {window.left, window.top};
}

// ...the card's corner: the card and the strip's column beside it kept whole on their screen as one, as the window
// round both was before the strip had a window of its own
POINT MinerGUI::overlayOpensAt(POINT restAt, int width, int height) {
    restoreStripPlace();
    const POINT both = overlayOnMonitor(stripSideAt(restAt, width, height), width + dockedStripPx(), height);
    return {both.x + dockedLeftPx(), both.y};
}

// ...and the strip's own place where a screen still holds it (S::keptPlace); else none, and it stands beside the
// card again
void MinerGUI::restoreStripPlace() {
    if (!stripPlaced_ || headless_) return;
    const int w = overlayStripPx(), h = stripWindowH();
    const S::Box kept{(int)stripPlace_.x, (int)stripPlace_.y, (int)stripPlace_.x + w, (int)stripPlace_.y + h};
    const auto back = S::keptPlace(kept, screensNow());
    stripPlaced_ = back.has_value();
    if (back) stripPlace_ = {back->left, back->top};
}

// The strip's window where it stands (S::placeOf): at its own place, whole on that screen - where it stands is its
// place then -, or beside the card; at the size the overlay's scale gives it. Not while its grip drags it; pictures
// are taken off every screen.
void MinerGUI::placeStripWindow() {
    if (!strip_ || !hwnd_ || !overlayMode_ || stripDragging_) return;
    const int w = overlayStripPx(), h = stripWindowH();
    if (headless_) {
        SetWindowPos(strip_, nullptr, -32000, -32000, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }
    RECT card = {};
    if (!GetWindowRect(hwnd_, &card)) return;
    std::optional<S::Box> own;
    S::Box ownScreen;
    if (stripPlaced_) {
        own = S::Box{(int)stripPlace_.x, (int)stripPlace_.y, (int)stripPlace_.x + w, (int)stripPlace_.y + h};
        ownScreen = screenAt({stripPlace_.x + w / 2, stripPlace_.y + h / 2});
    }
    const S::Box cardScreen = screenAt({(card.left + card.right) / 2, card.top + scale(12)});
    const S::Box to = S::placeOf(own, ownScreen, asBox(card), stripSide_, w, h, cardScreen);
    if (own) stripPlace_ = {to.left, to.top};
    SetWindowPos(strip_, nullptr, to.left, to.top, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

// The grip dragged: the window as far from where it was as the pointer went, whole on the pointer's screen
// (S::dragged). Pictures show the look of it, the window staying off every screen.
void MinerGUI::dragStrip() {
    POINT now = {};
    if (!strip_ || headless_ || !GetCursorPos(&now)) return;
    const S::Box to = S::dragged(asBox(stripDragRect_), now.x - stripDragFrom_.x, now.y - stripDragFrom_.y,
                                 screenAt(now));
    SetWindowPos(strip_, nullptr, to.left, to.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// A drag let go at the card's side (S::dockSide): beside the card there again, no place of its own (window.txt loses
// strip_left/strip_top and keeps the side: strip_side), card and column whole on the card's screen as one. False
// where it was let go elsewhere.
bool MinerGUI::dockDroppedStrip() {
    RECT strip = {}, card = {};
    if (!strip_ || !hwnd_ || !GetWindowRect(strip_, &strip) || !GetWindowRect(hwnd_, &card)) return false;
    const std::optional<S::Side> side = S::dockSide(asBox(strip), asBox(card));
    if (!side) return false;
    stripPlaced_ = false;
    stripSide_ = *side;
    stripKept_ = *side;
    const int w = (int)(card.right - card.left), h = (int)(card.bottom - card.top);
    const POINT at = overlayOnMonitor({card.left - dockedLeftPx(), card.top}, w + dockedStripPx(), h);
    SetWindowPos(hwnd_, nullptr, at.x + dockedLeftPx(), at.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    placeStripWindow();
    return true;
}

// The way back, a double click on the grip (S::backBeside): beside the card as if it had never been docked or moved by
// hand - the side of the card's screen half, no side kept, no place of its own (window.txt loses strip_side,
// strip_left and strip_top) -, card and column whole on the card's screen as one. Pictures keep the side the shot set.
void MinerGUI::putStripBack() {
    RECT card = {};
    if (!hwnd_ || !GetWindowRect(hwnd_, &card)) return;
    const S::Box screen = screenAt({(card.left + card.right) / 2, card.top + scale(12)});
    const S::Standing back = S::backBeside(asBox(card), screen, stripSide_);
    stripKept_ = back.kept;
    stripPlaced_ = back.placed;
    if (!headless_ && screen.width() > 0) {
        stripSide_ = back.side;
        const int w = (int)(card.right - card.left), h = (int)(card.bottom - card.top);
        const POINT at = overlayOnMonitor({card.left - dockedLeftPx(), card.top}, w + dockedStripPx(), h);
        SetWindowPos(hwnd_, nullptr, at.x + dockedLeftPx(), at.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    placeStripWindow();
}

// A drag ended: the strip to the side of the screen's edge the overlay is nearer now - to the side he docked it on
// where it fits beside the card there (S::sideKept). On a flip the card stays where it was dropped and the strip goes
// to its other side, the two kept on their screen - decided once more where that move brought another screen's DPI
// (S::settleAgain). A strip with a place of its own has no side.
void MinerGUI::settleOverlayStrip() {
    if (!overlayMode_ || !hwnd_ || headless_ || stripPlaced_) return;
    const auto flip = [this] {
        RECT card = {};
        if (!GetWindowRect(hwnd_, &card)) return false;
        const S::Box screen = screenAt({(card.left + card.right) / 2, card.top + scale(12)});
        if (screen.width() <= 0) return false;
        const S::Box both = S::windowOf(asBox(card), stripSide_, overlayStripPx());
        const S::Settled settled = S::settle(both, stripSide_, overlayStripPx(), screen, stripKept_);
        if (settled.side == stripSide_) return false;
        stripSide_ = settled.side;
        const POINT at = overlayOnMonitor({settled.window.left, settled.window.top}, settled.window.width(),
                                          (int)(card.bottom - card.top));
        SetWindowPos(hwnd_, nullptr, at.x + dockedLeftPx(), at.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        placeStripWindow();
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

// Clicks through to the game or taken (S::clickThrough), `taken` where the game's pointer takes the strip's window
// (stripTakesPointer) or its grip is held: the card, which no longer holds the strip, never takes the game's pointer
LONG_PTR MinerGUI::overlayExStyle(LONG_PTR now, bool taken) const {
    const bool through =
        S::clickThrough(overlayMode_, frontNow(), overlayClicksThrough_, taken, (now & WS_EX_TRANSPARENT) != 0);
    return through ? (now | WS_EX_TRANSPARENT) : (now & ~WS_EX_TRANSPARENT);
}

// The strip's window as the card, taking the clicks where the game's pointer shows on it and while its grip drags
// it; WS_EX_NOACTIVATE always - a click from the game never brings Bedrock in front: in the pointer's log of 20 Dec
// 2026 Bedrock came in front 0.2 s after the strip took the game's pointer, twice, while it was part of the overlay
void MinerGUI::updateStripClickThrough() {
    if (!strip_) return;
    const LONG_PTR ex = GetWindowLongPtr(strip_, GWL_EXSTYLE);
    const LONG_PTR want = overlayExStyle(ex, stripDragging_ || stripTakesPointer(frontNow())) | WS_EX_NOACTIVATE;
    if (want != ex) SetWindowLongPtr(strip_, GWL_EXSTYLE, want);
}

// The pointer as Windows shows it (a picture, on the strip's window) for S::pointerTakesStrip; on Linux the X cursor's
// picture (LinuxWindows::pointerNow), only with the game in front - Bedrock's own while taken, so taken till it leaves
bool MinerGUI::stripTakesPointer(S::Front front) const {
#ifdef _WIN32
    CURSORINFO pointer = {};
    pointer.cbSize = sizeof(pointer);
    RECT window = {};
    if (!overlayMode_ || !strip_ || !IsWindowVisible(strip_) || !GetCursorInfo(&pointer) ||
        !GetWindowRect(strip_, &window)) {
        return false;
    }
    const bool shows = (pointer.flags & CURSOR_SHOWING) != 0 && pointer.hCursor != nullptr;
    return S::pointerTakesStrip(front, shows, asBox(window).contains(pointer.ptScreenPos.x, pointer.ptScreenPos.y));
#else
    RECT window = {};
    if (!overlayMode_ || !strip_ || !IsWindowVisible(strip_) || front != S::Front::Game ||
        !GetWindowRect(strip_, &window)) {
        return false;
    }
    const LinuxWindows::Pointer pointer = LinuxWindows::pointerNow();
    return S::pointerTakesStrip(front, pointer.shown, asBox(window).contains(pointer.x, pointer.y));
#endif
}

// The accent round the whole overlay while Bedrock is in front (S::framed), drawn last, over the grip's corner - and
// round the strip's window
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
    if (!strip_ || !overlayMode_ || k < 0 || k >= (int)S::ITEMS.size()) return "no overlay";
    RECT rc = {};
    GetClientRect(strip_, &rc);
    const S::Area b = S::boxOf(stripLayout(rc.right / overlayZoom_), k);
    const POINT middle = {(LONG)std::lround((b.x + b.w / 2) * overlayZoom_),
                          (LONG)std::lround((b.y + b.h / 2) * overlayZoom_)};
    POINT onScreen = middle;
    ClientToScreen(strip_, &onScreen);
    const LRESULT where = SendMessageW(strip_, WM_NCHITTEST, 0, MAKELPARAM(onScreen.x, onScreen.y));
    const bool was = stripWindowOpen(S::ITEMS[(size_t)k]);
    SendMessageW(strip_, WM_LBUTTONDOWN, 0, MAKELPARAM(middle.x, middle.y));
    const bool is = stripWindowOpen(S::ITEMS[(size_t)k]);
    return std::string(where == HTCLIENT ? "HTCLIENT" : "not client") + ", " + (was ? "open" : "shut") + " -> " +
           (is ? "open" : "shut");
}

// ...and its grip, pressed at its middle or let go there
std::string MinerGUI::pressStripGripForShot(bool down) {
    if (!strip_ || !overlayMode_) return "no overlay";
    RECT rc = {};
    GetClientRect(strip_, &rc);
    const S::Area grip = S::gripOf(stripLayout(rc.right / overlayZoom_), S::ITEMS.size());
    const POINT middle = {(LONG)std::lround((grip.x + grip.w / 2) * overlayZoom_),
                          (LONG)std::lround((grip.y + grip.h / 2) * overlayZoom_)};
    POINT onScreen = middle;
    ClientToScreen(strip_, &onScreen);
    const LRESULT where = SendMessageW(strip_, WM_NCHITTEST, 0, MAKELPARAM(onScreen.x, onScreen.y));
    SendMessageW(strip_, down ? WM_LBUTTONDOWN : WM_LBUTTONUP, 0, MAKELPARAM(middle.x, middle.y));
    return std::string(where == HTCLIENT ? "HTCLIENT" : "not client") + (stripDragging_ ? ", dragging" : ", let go") +
           (stripPlaced_ ? ", a place of its own" : ", beside the overlay");
}

}  // namespace SCMiner
