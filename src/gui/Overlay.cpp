// The overlay: switching the window to it and back, its size and place on
// the monitor, the grip, text size, zoom and opacity, and the compact
// drawing that stands over the game (drawCompact*). Not the main window's pages.
#include "GuiInternal.h"
#include "Lang.h"
#include "OverlayScreens.h"

namespace SCMiner {

void MinerGUI::toggleOverlayMode() {
    setLookingOpen(false);   // the panel belongs to the full window alone
    // ...and so does the first start's UEX offer: it comes back with it
    if (uexWelcome_.step) {
        showUexWelcome(0);
        uexOfferPending_ = true;
    }
    // ...the Datarunner's card too: the foot of the full window leads back to it
    if (datarunnerOpen_) showDatarunner(false);
    // Leaving the overlay: where it stands now is where it opens next time
    if (overlayMode_) keepOverlayPlace();
    overlayMode_ = !overlayMode_;
    // The planner is a desk tool; in the compact in-game mode it goes away
    if (overlayMode_ && planner_ && plannerVisible_) {
        ShowWindow(planner_, SW_HIDE);
        plannerVisible_ = false;
    }

    if (overlayMode_) {
        GetWindowRect(hwnd_, &restoreRect_);

        SetWindowLongPtr(hwnd_, GWL_STYLE, WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN);
        LONG_PTR ex = GetWindowLongPtr(hwnd_, GWL_EXSTYLE);
        SetWindowLongPtr(hwnd_, GWL_EXSTYLE, ex | WS_EX_LAYERED);
        SetLayeredWindowAttributes(hwnd_, 0, overlayAlpha(), LWA_ALPHA);  // a little of the game through it
        // In screen captures or out of them (keepOutOfCaptures). The scan reads
        // the desktop, and the overlay's own figures must not come back as a
        // signature: kept out ("Show in screen captures" off, while scanning;
        // Windows 10 2004+), the picture has the game under it; left in, or
        // where keeping it out fails, ownWindows blacks it out.
        keepOutOfCaptures();

        SetWindowTextW(btnOverlay_, tr(L"Full"));
        // Where it was put last, while that screen is still there; else the
        // full window's corner.
        const int width = overlayZoomed(scale(OVERLAY_WIDTH)), height = overlayZoomed(scale(overlayHeight()));
        POINT at = {restoreRect_.left, restoreRect_.top};
        if (overlayPlaceKnown_ && overlayPlaceOnScreen(overlayPlace_, width)) at = overlayPlace_;
        at = overlayOpensAt(at, width, height);
        SetWindowPos(hwnd_, HWND_TOPMOST, at.x, at.y, width, height, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
        // through to the game at once where it went to the overlay without
        // Bedrock in front
#ifdef _WIN32
        DWORD front = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &front);
        appActive_ = front == GetCurrentProcessId();
#else
        appActive_ = inFront() == OverlayStrip::Front::Bedrock;
#endif
        updateClickThrough();
    } else {
        SetWindowLongPtr(hwnd_, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_CLIPCHILDREN);
        LONG_PTR ex = GetWindowLongPtr(hwnd_, GWL_EXSTYLE);
        SetWindowLongPtr(hwnd_, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
        updateClickThrough();
#ifdef _WIN32
        SetWindowDisplayAffinity(hwnd_, WDA_NONE);
#endif

        SetWindowTextW(btnOverlay_, tr(L"Overlay"));
        SetWindowPos(hwnd_, HWND_NOTOPMOST,
                     restoreRect_.left, restoreRect_.top,
                     restoreRect_.right - restoreRect_.left,
                     restoreRect_.bottom - restoreRect_.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }

    if (headless_) {
        SetWindowPos(hwnd_, HWND_BOTTOM, -32000, -32000, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    showStripWindow(overlayMode_);

    layoutControls();
    // Focus may sit on a control that was just hidden - reclaim it so the
    // window's own keys (mainKeyOf: O back again) keep working after the switch
    if (!headless_) SetFocus(hwnd_);
    InvalidateRect(hwnd_, nullptr, TRUE);
    // written now, not only at the close: the console's X ends the app
    // without one
    if (!overlayMode_) saveWindowPlace();
}

// How tall the overlay opens: three matches, or the rock's figures, what
// it holds, the verdict's three lines and the gadget - and under either
// the ship on a line of its own. Without a ship to name, 178. (212: three
// matches, "no exact match" over them and the ship under them.)
int MinerGUI::overlayHeight() const {
    // Two rows taller where a rock's ores stand one to a row: three of them,
    // and the verdict under them still in view
    const int extra = overlayOreRows_ ? 34 : 0;
    return (fitTitle().empty() ? 178 : 212) + extra;
}

// In the overlay's lower right corner while it shows a rock's ores, which
// it switches between one to a row and all on one line; its word is the
// way it is.
void MinerGUI::placeOreRowsButton() {
    if (!btnOreRows_ || !hwnd_) return;
    const bool wanted = overlayMode_ && rockInView_ && !rockContents_.parts.empty();
    if (!wanted) {
        if (IsWindowVisible(btnOreRows_)) ShowWindow(btnOreRows_, SW_HIDE);
        return;
    }
    RECT rc;
    GetClientRect(hwnd_, &rc);
    // its word set only when it changes: a button given its text is drawn
    // again at once, and this runs with every scan
    const wchar_t* word = overlayOreRows_ ? tr(L"Rows") : tr(L"Line");
    // (read back whole: a translated word may be longer than the English)
    std::wstring was((size_t)(std::max)(0, GetWindowTextLengthW(btnOreRows_)) + 1, L'\0');
    was.resize((size_t)(std::max)(0, GetWindowTextW(btnOreRows_, was.data(), (int)was.size())));
    if (was != word) SetWindowTextW(btnOreRows_, word);
    // ...left of the grip in the corner, at the overlay's size (buttonPlaces)
    for (const ButtonPlace& place : buttonPlaces(true, rc.right, rc.bottom, overlayZoom_)) {
        if (place.button != btnOreRows_) continue;
        MoveWindow(btnOreRows_, place.rect.left, place.rect.top, place.rect.right - place.rect.left,
                   place.rect.bottom - place.rect.top, TRUE);
    }
    if (!IsWindowVisible(btnOreRows_)) ShowWindow(btnOreRows_, SW_SHOWNOACTIVATE);
    RedrawWindow(btnOreRows_, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
}

void MinerGUI::setOverlayOreRows(bool rows) {
    if (overlayOreRows_ == rows) return;
    overlayOreRows_ = rows;
    // switched by hand: smaller at once, not after the usual wait
    fitSmallerSince_ = std::chrono::steady_clock::now() - std::chrono::milliseconds(FIT_SHRINK_MS);
    keepOverlayHeight();
    placeOreRowsButton();
    if (!headless_) saveWindowPlace();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::keepOverlayPlace() {
    if (!hwnd_ || headless_ || !overlayMode_) return;
    RECT now = {};
    if (!GetWindowRect(hwnd_, &now)) return;
    overlayPlace_ = {now.left, now.top};
    // Kept for the overlay at its own size: grown, it grows towards the middle
    // of its screen (fitOverlay), and the place it opens at next time is the
    // one its edge nearer the screen's had - not a step further in each time
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfo(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi)) {
        const RECT& screen = mi.rcMonitor;
        if (now.left + now.right > screen.left + screen.right) {
            overlayPlace_.x = now.right - overlayZoomed(scale(OVERLAY_WIDTH));
        }
        if (now.top + now.bottom > screen.top + screen.bottom) {
            overlayPlace_.y = now.bottom - overlayZoomed(scale(overlayHeight()));
        }
    }
    overlayPlaceKnown_ = true;
}

// On a screen that is still there: its top edge, which is what it is
// dragged by, as restoreWindowPlace asks of the full window
bool MinerGUI::overlayPlaceOnScreen(const POINT& at, int width) const {
    const POINT grip = {at.x + width / 2, at.y + scale(12)};
    return MonitorFromPoint(grip, MONITOR_DEFAULTTONULL) != nullptr;
}

// ...and all of it on that screen, not only its top edge: parked at the
// foot of the screen, the extra line for a ship's name would otherwise end
// up below the screen's edge.
POINT MinerGUI::overlayOnMonitor(POINT at, int width, int height) const {
    const POINT grip = {at.x + width / 2, at.y + scale(12)};
    HMONITOR monitor = MonitorFromPoint(grip, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!monitor || !GetMonitorInfo(monitor, &mi)) return at;
    return OverlayScreens::wholeOn(at, width, height, mi.rcMonitor);
}

// The overlay's height, when whether there is a ship to name changes while
// it is up: taken only once at opening, a ship named later would cost the
// matches a row to the ship's line.
void MinerGUI::keepOverlayHeight() {
    // The height follows what is shown (fitOverlay), never under this one:
    // the next paint measures, and the fit takes it from there
    if (overlayMode_ && hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

// ---- the overlay's size, after what it shows ----------------------------
// Before each paint the overlay is drawn once more, unseen, as big as it may
// get - 40 % over its own height - and every line says where it ended
// (wantHeight). The window takes that: taller at once, shorter only once its
// content has wanted less for FIT_SHRINK_MS, so it does not jump from rock to
// rock, and towards the middle of its screen, so it stays on it.
// The width is fixed at OVERLAY_WIDTH: following the content, it was too
// restless from rock to rock. A line too long for it goes on more lines,
// broken where its parts meet, instead of ending on "...".
int MinerGUI::overlayMaxWidth() const {
    return scale(OVERLAY_WIDTH);
}

int MinerGUI::overlayMaxHeight() const {
    // ...and as much more as its text was made bigger, so a line is not left
    // off for it
    return (int)std::lround(scale(overlayHeight()) * 1.4f * (std::max)(1.0f, overlayText_));
}

void MinerGUI::measureOverlay() {
    fitWantW_ = 0.0f;
    fitWantH_ = 0.0f;
    Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&scratch);
    prepareGraphics(g);
    const Gdiplus::RectF keptHit = updateHit_;   // the real paint places the update chip
    measuring_ = true;
    drawCompact(g, overlayMaxWidth(), overlayMaxHeight());
    measuring_ = false;
    updateHit_ = keptHit;
    if (!fitPosted_ && hwnd_) {
        fitPosted_ = true;
        PostMessage(hwnd_, WM_APP_FIT_OVERLAY, 0, 0);
    }
}

void MinerGUI::fitOverlay() {
    fitPosted_ = false;
    if (!overlayMode_ || !hwnd_ || gripDragging_) return;
    RECT win = {};
    if (!GetWindowRect(hwnd_, &win)) return;
    const int curW = win.right - win.left, curH = win.bottom - win.top;
    // the width is the overlay's own, whatever it shows; only the height
    // fits - both at the size it was grown or shrunk to
    const int w = overlayZoomed(scale(OVERLAY_WIDTH));
    const int wantH = overlayZoomed(
        (std::max)(scale(overlayHeight()), (std::min)(overlayMaxHeight(), (int)std::ceil(fitWantH_))));
    int h = (std::max)(curH, wantH);
    const auto now = std::chrono::steady_clock::now();
    if (wantH < curH) {
        if (fitSmallerSince_ == std::chrono::steady_clock::time_point{}) {
            fitSmallerSince_ = now;
            SetTimer(hwnd_, TIMER_FIT, FIT_SHRINK_MS + 100, nullptr);
        } else if (now - fitSmallerSince_ >= std::chrono::milliseconds(FIT_SHRINK_MS)) {
            h = wantH;
            fitSmallerSince_ = {};
        }
    } else {
        fitSmallerSince_ = {};
    }
    if (w == curW && h == curH) return;
    if (headless_) {
        // pictures are taken off every screen: the size alone
        SetWindowPos(hwnd_, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }
    // towards the middle of its screen: the edge nearer the screen's stays - the card and the strip's column beside
    // it as one, as the window round both was placed
    const int both = w + dockedStripPx();
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    POINT at = {win.left - dockedLeftPx(), win.top};
    if (GetMonitorInfo(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi)) {
        const RECT was = {at.x, win.top, at.x + curW + dockedStripPx(), win.bottom};
        at = OverlayScreens::towardsMiddle(was, both, h, mi.rcMonitor);
    }
    at = overlayOnMonitor(at, both, h);
    SetWindowPos(hwnd_, nullptr, at.x + dockedLeftPx(), at.y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

// The rect WM_DPICHANGED puts the overlay at: Windows' own, unless that would
// hand the DPI straight back (OverlayScreens::atNewDpi)
RECT MinerGUI::overlayAtNewDpi(const RECT& suggested) const {
#ifdef _WIN32
    const auto screenOf = [](HMONITOR monitor) {
        MONITORINFO mi = {};
        mi.cbSize = sizeof(mi);
        GetMonitorInfo(monitor, &mi);
        return mi.rcMonitor;
    };
    return OverlayScreens::atNewDpi(suggested, screenOf(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST)),
                                    [&](const RECT& rect) {
                                        return screenOf(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST));
                                    });
#else
    return suggested;   // (one DPI for every window in the Linux build)
#endif
}

int MinerGUI::overlayZoomed(int pixels) const {
    return (int)std::lround(pixels * overlayZoom_);
}

// The overlay's lower right corner, OVERLAY_GRIP across at its size: a drag
// there grows or shrinks it
bool MinerGUI::overGrip(int clientX, int clientY) const {
    if (!overlayMode_ || !hwnd_) return false;
    RECT rc = {};
    GetClientRect(hwnd_, &rc);
    const int reach = overlayZoomed(scale(OVERLAY_GRIP));
    return clientX >= rc.right - reach && clientY >= rc.bottom - reach && clientX < rc.right && clientY < rc.bottom;
}

// ...drawn in it as a window's size grip is, three short strokes across
// the corner, faint
void MinerGUI::drawOverlayGrip(Gdiplus::Graphics& g, float width, float height) const {
    Gdiplus::Pen stroke(COL_TEXT_FAINT, scaleF(1.2f));
    for (int i = 1; i <= 3; i++) {
        const float d = scaleF(3.0f * i + 1.0f);
        g.DrawLine(&stroke, width - d, height - scaleF(2), width - scaleF(2), height - d);
    }
}

// The grip dragged: the overlay grown or shrunk as a whole by how far its
// corner has gone - across or down, whichever went further for its size -
// from 60 to 200 %, its top left corner staying where it is
void MinerGUI::dragOverlayGrip() {
    if (!hwnd_) return;
    POINT now = {};
    GetCursorPos(&now);
    const float w0 = (float)(std::max)(1L, (long)(gripFromRect_.right - gripFromRect_.left));
    const float h0 = (float)(std::max)(1L, (long)(gripFromRect_.bottom - gripFromRect_.top));
    const float across = (now.x - gripFrom_.x) / w0, down = (now.y - gripFrom_.y) / h0;
    const float grown = std::abs(across) >= std::abs(down) ? across : down;
    const float zoom = std::clamp(gripFromZoom_ * (1.0f + grown), OVERLAY_ZOOM_MIN, OVERLAY_ZOOM_MAX);
    if (std::abs(zoom - overlayZoom_) < 0.005f) return;
    overlayZoom_ = zoom;
    // what it shows now, at the new size: the fit takes the height on from
    // there once the drag is over
    const int w = overlayZoomed(scale(OVERLAY_WIDTH));
    const int h = (int)std::lround(h0 / gripFromZoom_ * zoom);
    SetWindowPos(hwnd_, nullptr, gripFromRect_.left, gripFromRect_.top, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    layoutControls();
    InvalidateRect(hwnd_, nullptr, FALSE);
    if (settings_ && settingsVisible_) InvalidateRect(settings_, nullptr, FALSE);   // its slider
}

// The overlay's text a size bigger or smaller: the overlay keeps its width,
// margins and buttons, and is only as much taller as the bigger lines need
// (fitOverlay) - smaller at once, not after the usual wait
void MinerGUI::setOverlayText(float text, bool keep) {
    text = std::clamp(text, OVERLAY_TEXT_MIN, OVERLAY_TEXT_MAX);
    if (std::abs(text - overlayText_) < 0.005f) return;
    overlayText_ = text;
    if (overlayMode_ && hwnd_) {
        // measured and fitted here and now: a fit still on its way from the
        // last paint would find the old lines' height and start the wait
        fitSmallerSince_ = std::chrono::steady_clock::now() - std::chrono::milliseconds(FIT_SHRINK_MS);
        measureOverlay();
        fitOverlay();
    }
    if (keep && !headless_) saveWindowPlace();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    if (settings_ && settingsVisible_) InvalidateRect(settings_, nullptr, FALSE);
}

// The overlay grown or shrunk as a whole, as its grip does it - from the
// settings' slider, its top left corner staying where it is
void MinerGUI::setOverlayZoom(float zoom, bool keep) {
    zoom = std::clamp(zoom, OVERLAY_ZOOM_MIN, OVERLAY_ZOOM_MAX);
    if (std::abs(zoom - overlayZoom_) < 0.005f) return;
    overlayZoom_ = zoom;
    if (overlayMode_ && hwnd_) {
        SetWindowPos(hwnd_, nullptr, 0, 0, overlayZoomed(scale(OVERLAY_WIDTH)),
                     overlayZoomed(scale(overlayHeight())), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        layoutControls();
        fitSmallerSince_ = std::chrono::steady_clock::now() - std::chrono::milliseconds(FIT_SHRINK_MS);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    if (settings_ && settingsVisible_) InvalidateRect(settings_, nullptr, FALSE);
    if (keep && !headless_) saveWindowPlace();
}

// ...whether screen captures show it while the scan runs
void MinerGUI::setOverlayInCaptures(bool on) {
    if (on == overlayInCaptures_) return;
    overlayInCaptures_ = on;
    keepOutOfCaptures();
    if (settings_ && settingsVisible_) InvalidateRect(settings_, nullptr, FALSE);
    if (!headless_) saveWindowPlace();
}

// ...and how much of the game shows through it
void MinerGUI::setOverlayOpacity(int percent, bool keep) {
    percent = std::clamp(percent, OVERLAY_OPACITY_MIN, 100);
    if (percent == overlayOpacity_) return;
    overlayOpacity_ = percent;
    if (overlayMode_ && hwnd_) SetLayeredWindowAttributes(hwnd_, 0, overlayAlpha(), LWA_ALPHA);
    if (overlayMode_ && strip_) SetLayeredWindowAttributes(strip_, 0, overlayAlpha(), LWA_ALPHA);
    if (settings_ && settingsVisible_) InvalidateRect(settings_, nullptr, FALSE);
    if (keep && !headless_) saveWindowPlace();
}

void MinerGUI::stepOverlayText(int direction) {
    static const int notches[] = {80, 90, 100, 110, 125, 150, 175, 200};
    const int now = (int)std::lround(overlayText_ * 100);
    int to = now;
    if (direction > 0) {
        for (int n : notches) {
            if (n > now) {
                to = n;
                break;
            }
        }
    } else {
        for (int n : notches) {
            if (n < now) to = n;
        }
    }
    setOverlayText(to / 100.0f);
}

void MinerGUI::setOverlayTextForShot(float text) { setOverlayText(text); }

void MinerGUI::setOverlayOpacityForShot(int percent) { setOverlayOpacity(percent, false); }

void MinerGUI::setOverlayZoomForShot(float zoom) {
    overlayZoom_ = std::clamp(zoom, OVERLAY_ZOOM_MIN, OVERLAY_ZOOM_MAX);
    if (!hwnd_ || !overlayMode_) return;
    SetWindowPos(hwnd_, nullptr, 0, 0, overlayZoomed(scale(OVERLAY_WIDTH)),
                 overlayZoomed(scale(overlayHeight())), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    layoutControls();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// A click meant for the game that landed on the overlay took the game out of
// focus - the overlay is a window of its own, and the whole of it a handle to
// drag it by (andydsm, 20 October 2026). So while the game is in front, the
// overlay is layered and transparent to the mouse: every click goes through
// to the game under it - but where the game shows its pointer on the strip,
// which then takes the click and leaves the game in front (WM_MOUSEACTIVATE,
// WS_EX_NOACTIVATE: overlayExStyle). Nor is it a handle to drag it by over
// the game (OverlayStrip::dragsOverlay). Alt-Tab to Bedrock, or another
// program in front, and it takes clicks again - LIVE, Full, Rows and dragging
// it. Asked again on every round of the window's loop: neither the game's
// pointer nor another program's window says when it changes. On Linux the
// shim makes the overlay's X input shape empty for it (Win32Shim.cpp).
// Settings > Overlay can switch it off (OverlayStrip.h).
void MinerGUI::updateClickThrough() {
    if (!hwnd_) return;
    const LONG_PTR ex = GetWindowLongPtr(hwnd_, GWL_EXSTYLE);
    const LONG_PTR want = overlayExStyle(ex, false);
    if (want != ex) SetWindowLongPtr(hwnd_, GWL_EXSTYLE, want);
    updateStripClickThrough();
}

void MinerGUI::frontChanged(bool inFront) {
    appActive_ = inFront;
    heldKeys_.forget();   // a key held now was pressed in another program, or is let go in one
    updateClickThrough();
    if (hwnd_ && overlayMode_) InvalidateRect(hwnd_, nullptr, FALSE);
}

// An update, where somebody playing can see it: the strip that says so
// lives in the footer, and the compact mode has no footer, so a player
// who keeps the overlay up while flying would never be told.
//
// In the top right, where LIVE and FULL are - to their LEFT, because those
// two are real child windows and draw over anything painted here. One word,
// because that is what the gap between the big figure and those buttons
// holds: the sentence with the version in it is the footer's job, and this
// is the way in. Two clicks, one to fetch and one to install; while it
// downloads it is a label. `leftOf` is where the big figure ends: rather
// nothing than a word sitting on it.
void MinerGUI::drawCompactUpdateChip(Gdiplus::Graphics& g, int cw, float leftOf) {
    updateHit_ = Gdiplus::RectF(0, 0, 0, 0);
    if (!(updateState_ == 3 || updateState_ == 4 || updateState_ == 5)) return;
    if (phonePainting_) return;   // (an update is fetched and installed at the PC)
    // A button of the same row as LIVE and FULL: their face, height and
    // corner, their words in sentence case. Amber ink and an amber hairline
    // because it is the one thing up here that asks to be pressed; while it
    // downloads it is a plain label.
    Gdiplus::Font chipFont(&markFamily(), fontPixelsAtZoom(scaleF(12), overlayDrawZoom()), Gdiplus::FontStyleRegular,
                           Gdiplus::UnitPixel);
    std::wstring label = updateState_ == 3   ? std::wstring(tr(L"Update"))
                         : updateState_ == 4 ? std::to_wstring(updatePercent_) + L" %"
                                             : std::wstring(tr(L"Install"));
    Gdiplus::RectF measured;
    g.MeasureString(label.c_str(), -1, &chipFont, Gdiplus::PointF(0, 0), &measured);
    // Where layoutControls puts LIVE, the leftmost of the two buttons, and
    // the face drawOwnerButton gives them: half a pixel in from the window
    const float buttonsLeft = (float)cw - scaleF(8) - scaleF(46) - scaleF(4) - scaleF(58);
    const float chipW = measured.Width + scaleF(14);
    Gdiplus::RectF chip(buttonsLeft - scaleF(6) - chipW, scaleF(8), chipW, scaleF(20));
    if (chip.X <= leftOf + scaleF(8)) return;
    const Gdiplus::RectF face(chip.X + 0.5f, chip.Y + 0.5f, chip.Width - 1.0f, chip.Height - 1.0f);
    const bool pressable = updateState_ != 4;
    fillRoundRect(g, face, scaleF(R_CONTROL), COL_CARD_HI);
    strokeRoundRect(g, face, scaleF(R_CONTROL), pressable ? tint(COL_ACCENT, 160) : COL_BORDER);
    Gdiplus::StringFormat centre;
    centre.SetAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush chipBrush(pressable ? COL_ACCENT : COL_TEXT_DIM);
    g.DrawString(label.c_str(), -1, &chipFont, face, &centre, &chipBrush);
    if (pressable) updateHit_ = chip;
}

// The rock, in the compact overlay: the same verdict as the full window on
// a few lines, because the overlay is the window that is up while the player
// is in the seat. Nothing here can be pressed - the whole overlay drags - so
// the gadget is fitted in the full window, and this says what it does. Lines
// that the window has no room for are left off the bottom, the same way the
// match rows are.
void MinerGUI::drawCompactRock(Gdiplus::Graphics& g, int cw, int ch) {
    // (the letters, and the lines they stand on, in the overlay's text size;
    // its margins and widths are the overlay's own)
    Gdiplus::Font massFont(&numeralFamily(), textFont(26), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font lineFont(&textFamily(), textFont(11), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font infoFont(&textFamily(), textFont(10), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font labelFont(&textFamily(), textFont(10), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush yellowBrush(COL_YELLOW);

    const float M = scaleF(10);
    const float rowW = (float)cw - 2 * M;

    // the mass, big, where the signature stands otherwise, and the ore beside it
    const std::wstring massStr = rock_.mass > 0 ? formatNumber((int)rock_.mass) : L"—";
    g.DrawString(massStr.c_str(), -1, &massFont, Gdiplus::PointF(M + scaleF(4), scaleF(4)), &accentBrush);
    Gdiplus::RectF measured;
    g.MeasureString(massStr.c_str(), -1, &massFont, Gdiplus::PointF(0, 0), &measured);
    float right = M + scaleF(4) + measured.Width;
    // ...cut before LIVE and FULL, which are real child windows and draw
    // over anything painted under them. The unit is faint; the ore is the
    // answer to "what is it" and reads a step brighter.
    const float buttonsLeft = (float)cw - scaleF(8) - scaleF(46) - scaleF(4) - scaleF(58);
    Gdiplus::StringFormat tagLine;
    tagLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    tagLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    {
        Gdiplus::RectF unitW;
        g.MeasureString(tr(L"kg"), -1, &infoFont, Gdiplus::PointF(0, 0), &unitW);
        const float room = (std::max)(0.0f, buttonsLeft - scaleF(10) - right);
        g.DrawString(tr(L"kg"), -1, &infoFont, Gdiplus::RectF(right, scaleF(4) + textF(11), room, textF(16)), &tagLine,
                     &faintBrush);
        right += (std::min)(unitW.Width, room);
        if (!rock_.ore.empty()) {
            const std::wstring ore = L" \u00B7  " + toW(rock_.ore);
            Gdiplus::RectF oreW;
            g.MeasureString(ore.c_str(), -1, &infoFont, Gdiplus::PointF(0, 0), &oreW);
            const float oreRoom = (std::max)(0.0f, buttonsLeft - scaleF(10) - right);
            g.DrawString(ore.c_str(), -1, &infoFont, Gdiplus::RectF(right, scaleF(4) + textF(11), oreRoom, textF(16)),
                         &tagLine, &dimBrush);
            right += (std::min)(oreW.Width, oreRoom);
            wantWidth(M + scaleF(4) + measured.Width + unitW.Width + oreW.Width + ((float)cw - buttonsLeft) + scaleF(10));
        } else {
            wantWidth(M + scaleF(4) + measured.Width + unitW.Width + ((float)cw - buttonsLeft) + scaleF(10));
        }
    }
    drawCompactUpdateChip(g, cw, right);

    float y = scaleF(4) + textF(36);
    const float step = textF(17);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    const auto fits = [&](float need) { return y + need <= (float)ch - scaleF(6); };
    // A line as wide as it is (wantWidth); one too long even for the widest
    // overlay goes on as many lines as it takes rather than ending on "...",
    // broken where its parts meet first, at Windows' widths (fitLines), as
    // on the full window's rock card
    const float widest = (float)overlayMaxWidth() - 2 * M;
    Gdiplus::StringFormat lines;
    lines.SetTrimming(Gdiplus::StringTrimmingNone);
    const auto line = [&](const std::wstring& text, const Gdiplus::Font& font, Gdiplus::Brush& brush) {
        if (text.empty()) return;
        Gdiplus::RectF w;
        g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &w);
        wantWidth(M + w.Width + M);
        if (lineWidth(g, text, font) > widest) {
            const Fitted fitted = fitLines(g, text, font, rowW);
            const int n = 1 + (int)std::count(fitted.text.begin(), fitted.text.end(), L'\n');
            if (!fits(n * step)) return;
            g.DrawString(fitted.text.c_str(), -1, &font, Gdiplus::RectF(M, y, rowW, n * step + scaleF(2)), &lines, &brush);
            y += n * step;
            return;
        }
        if (!fits(step)) return;
        g.DrawString(text.c_str(), -1, &font, Gdiplus::RectF(M, y, rowW, step + scaleF(2)), &oneLine, &brush);
        y += step;
    };
    // (which ship the figures are worked out for stands on the last line:
    // drawCompactShip, once the lines above are down)

    // the figures on one line: the resistance as printed, its own figure
    // when the panel printed it through a head, and what a gadget made of
    // it. Each is a faint name and a bright value, as on the full window's
    // rock card, so the eye goes to the numbers.
    {
        struct Figure { std::wstring name, value, after; };
        std::vector<Figure> figures;
        wchar_t part[64];
        if (rock_.resistance < 0) {
            figures.push_back({tr(L"RES"), L"—", L""});
        } else {
            const float own = rockOwnResistanceBare();
            if (fittedGadget_ && fittedGadget_->resistance != 0 && own > 0) {
                std::swprintf(part, 64, L"%.0f → %.0f %%", own, rockResistanceForBreak());
                figures.push_back({tr(L"RES"), part, L""});
            } else if (rock_.resistanceAdjusted && rock_.resistance > 0) {
                std::swprintf(part, 64, L"%.0f %%", rock_.resistance);
                wchar_t ownPart[64];
                printInto(ownPart, 64, tr(L"(base %.0f %%)"), own);
                figures.push_back({tr(L"RES"), part, ownPart});
            } else {
                std::swprintf(part, 64, L"%.0f %%", rock_.resistance);
                figures.push_back({tr(L"RES"), part, L""});
            }
        }
        if (rock_.instability < 0) {
            figures.push_back({tr(L"INST"), L"—", L""});
        } else {
            const RockStats shown = withGadget(rock_, fittedGadget_);
            if (fittedGadget_ && fittedGadget_->instability != 0 && rock_.instability > 0) {
                std::swprintf(part, 64, L"%.1f → %.1f", rock_.instability, shown.instability);
            } else {
                std::swprintf(part, 64, L"%.2f", rock_.instability);
            }
            figures.push_back({tr(L"INST"), part, L""});
        }
        if (rock_.scu > 0) {
            std::swprintf(part, 64, L"%.2f", rock_.scu);
            figures.push_back({L"", part, tr(L"SCU")});
        }
        // A figure goes on whole or not at all: the overlay can be dragged
        // down to 240 wide, and a row that runs out of room there drops the
        // load first and the instability next rather than cutting a number
        // in half. The resistance is what the verdict turns on and stays.
        const auto afterFont = [&](const Figure& f) -> const Gdiplus::Font& {
            return f.name.empty() ? labelFont : infoFont;
        };
        const auto widthOf = [&](const std::wstring& text, const Gdiplus::Font& font) {
            if (text.empty()) return 0.0f;
            Gdiplus::RectF w;
            g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &w);
            return w.Width + scaleF(1);
        };
        float wide = 0;
        for (const Figure& f : figures) {
            wide += (wide > 0 ? scaleF(10) : 0.0f) + widthOf(f.name, labelFont) + widthOf(f.value, infoFont) +
                    widthOf(f.after, afterFont(f));
        }
        wantWidth(M + wide + M);
        while (figures.size() > 1 && wide > rowW) {
            const Figure& f = figures.back();
            wide -= scaleF(10) + widthOf(f.name, labelFont) + widthOf(f.value, infoFont) +
                    widthOf(f.after, afterFont(f));
            figures.pop_back();
        }
        if (fits(step)) {
            // ...and should even the one left not fit, it ends on an ellipsis
            // like every other line here
            float x = M;
            auto put = [&](const std::wstring& text, const Gdiplus::Font& font, Gdiplus::Brush& brush) {
                if (text.empty() || x >= M + rowW) return;
                g.DrawString(text.c_str(), -1, &font, Gdiplus::RectF(x, y, M + rowW - x, step + scaleF(2)),
                             &oneLine, &brush);
                x += widthOf(text, font);
            };
            for (const Figure& f : figures) {
                put(f.name, labelFont, faintBrush);
                put(f.value, infoFont, textBrush);
                put(f.after, afterFont(f), faintBrush);
                x += scaleF(10);
            }
            y += step;
        }
    }

    // What it holds, two ways - the player's choice (overlayOreRows_):
    //  - an ore to a row, its name in a column of its own, then each of its
    //    parts: "BEXALITE  597 0.41SCU  302 3.16SCU" over "GOLD  553 0.27SCU".
    //    All on one line it runs together once the SCU is shown; three rows
    //    at most, and the overlay two rows taller for them.
    //  - all on one line, ore after ore, at the overlay's normal height, for
    //    a screen with no room to spare.
    // Either way the best quality first, an ore by its best part and its
    // parts best first, and an ore looked for always among those shown. A
    // quality in the colour of its rarity (qualityColor), what it comes to
    // in bold so it is noticed, with the unit on the figure; an ore looked
    // for named in amber with the figures of its parts on the red beat -
    // which is also what says a recipe on the list takes the part.
    if (!rockContents_.parts.empty() && fits(step)) {
        const auto widthOf = [&](const std::wstring& text, const Gdiplus::Font& font) {
            Gdiplus::RectF w;
            g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &w);
            return w.Width;
        };
        struct OreRow {
            std::string ore;
            bool wanted = false;
            std::vector<const RockPartRead*> parts;
        };
        std::vector<OreRow> rows;
        for (const RockPartRead* p : rockPartsInOrder(rockContents_)) {
            if (rows.empty() || rows.back().ore != p->ore) {
                OreRow row;
                row.ore = p->ore;
                row.wanted = wantedByCart(p->ore) || lookingForOre(p->ore) || wantedByOrder(p->ore);
                rows.push_back(row);
            }
            rows.back().parts.push_back(p);
        }
        const auto bestOf = [](const OreRow& r) {
            int best = 0;
            for (const RockPartRead* p : r.parts) best = (std::max)(best, p->quality);
            return best;
        };
        std::stable_sort(rows.begin(), rows.end(),
                         [&](const OreRow& a, const OreRow& b) { return bestOf(a) > bestOf(b); });
        if (overlayOreRows_ && rows.size() > 3) {
            const size_t looked = (size_t)std::count_if(rows.begin(), rows.end(), [](const OreRow& r) { return r.wanted; });
            size_t room = looked < 3 ? 3 - looked : 0;
            std::vector<OreRow> kept;
            for (const OreRow& r : rows) {
                if (kept.size() == 3) break;
                if (r.wanted) {
                    kept.push_back(r);
                } else if (room > 0) {
                    kept.push_back(r);
                    room--;
                }
            }
            rows = kept;
        }
        std::vector<std::wstring> names;
        for (const OreRow& row : rows) {
            std::wstring name = toW(row.ore);
            std::transform(name.begin(), name.end(), name.begin(), ::towupper);
            names.push_back(name);
        }
        // a part: its quality, a 1000 in bold, and what it comes to - the share
        // to two places while the panel has not said the rock's SCU. The
        // figure bold and white, its unit small and grey on it: the quality
        // and the amount differ in colour and in weight, so the eye tells
        // them apart at a glance, and the unit - the same on every line -
        // stays out of the way. Both plain are harder to read at a glance;
        // all bold runs the number and the SCU together.
        Gdiplus::Font unitFont(&textFamily(), textFont(7.5f), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const Gdiplus::Font& numberFont = labelFont;
        Gdiplus::Brush& unitBrush = dimBrush;
        const float numberAsc = fontAscent(numberFont), unitAsc = fontAscent(unitFont);
        const auto numberOf = [&](const RockPartRead* p) {
            const std::wstring amount = partScu(rock_.scu, p->percent);
            if (!amount.empty()) return amount;
            wchar_t share[32];
            std::swprintf(share, 32, L"%.2f %%", p->percent);
            return std::wstring(share);
        };
        const auto unitOf = [&](const RockPartRead* p) {
            return partScu(rock_.scu, p->percent).empty() ? std::wstring() : std::wstring(tr(L"SCU"));
        };
        const auto qualityFontOf = [&](const RockPartRead* p) -> const Gdiplus::Font& {
            return p->quality >= QUALITY_BAND_EDGES[7] ? labelFont : infoFont;
        };
        const auto figureWidth = [&](const RockPartRead* p) {
            const std::wstring unit = unitOf(p);
            return widthOf(numberOf(p), numberFont) + (unit.empty() ? 0.0f : widthOf(unit, unitFont) - scaleF(2));
        };
        const auto partWidth = [&](const RockPartRead* p) {
            return widthOf(std::to_wstring(p->quality), qualityFontOf(p)) + scaleF(4) + figureWidth(p);
        };
        const auto drawPart = [&](const RockPartRead* p, float x) {
            const bool beats = rockPartWanted(*p);
            const std::wstring quality = std::to_wstring(p->quality);
            const std::wstring number = numberOf(p), unit = unitOf(p);
            const Gdiplus::Font& qualityFont = qualityFontOf(p);
            const float qualityW = widthOf(quality, qualityFont), numberW = widthOf(number, numberFont);
            if (beats) {
                drawWantedBeat(g, Gdiplus::RectF(x - scaleF(2), y, qualityW + scaleF(4) + figureWidth(p) + scaleF(4),
                                                 textF(14)),
                               scaleF(3));
            }
            Gdiplus::SolidBrush tone(qualityColor(p->quality));
            g.DrawString(quality.c_str(), -1, &qualityFont, Gdiplus::RectF(x, y, qualityW + scaleF(2), step + scaleF(2)),
                         &oneLine, &tone);
            // (white, so it is not taken for a quality of the grey of Common)
            const float nx = x + qualityW + scaleF(4);
            g.DrawString(number.c_str(), -1, &numberFont, Gdiplus::RectF(nx, y, numberW + scaleF(2), step + scaleF(2)),
                         &oneLine, &textBrush);
            if (!unit.empty()) {
                // on the figure, its foot on the figure's line
                const float ux = nx + numberW - scaleF(2);
                g.DrawString(unit.c_str(), -1, &unitFont,
                             Gdiplus::RectF(ux, y + numberAsc - unitAsc, widthOf(unit, unitFont) + scaleF(2),
                                            step + scaleF(2)),
                             &oneLine, &unitBrush);
            }
        };
        if (overlayOreRows_) {
            float nameW = 0;
            for (const std::wstring& name : names) nameW = (std::max)(nameW, widthOf(name, labelFont));
            nameW += scaleF(8);
            for (const OreRow& row : rows) {
                float wide = nameW;
                for (const RockPartRead* p : row.parts) wide += partWidth(p) + scaleF(12);
                wantWidth(M + wide - scaleF(12) + M);
            }
            for (size_t i = 0; i < rows.size() && fits(step); i++) {
                g.DrawString(names[i].c_str(), -1, &labelFont, Gdiplus::RectF(M, y, nameW, step + scaleF(2)), &oneLine,
                             rows[i].wanted ? &accentBrush : &faintBrush);
                float x = M + nameW;
                for (const RockPartRead* p : rows[i].parts) {
                    const float wide = partWidth(p);
                    if (x + wide > M + rowW) break;   // a part goes on whole or not at all
                    drawPart(p, x);
                    x += wide + scaleF(12);
                }
                y += step;
            }
        } else {
            // On one line: an ore goes on whole or not at all, and while the
            // line is too long the last of those not looked for comes off
            std::vector<float> oreW;
            for (size_t i = 0; i < rows.size(); i++) {
                float wide = widthOf(names[i], labelFont);
                for (const RockPartRead* p : rows[i].parts) wide += scaleF(5) + partWidth(p);
                oreW.push_back(wide);
            }
            std::vector<bool> shown(rows.size(), true);
            {
                float all = 0;
                for (size_t i = 0; i < rows.size(); i++) all += (i ? scaleF(10) : 0.0f) + oreW[i];
                wantWidth(M + all + M);
            }
            const auto lineWidth = [&]() {
                float wide = 0;
                bool first = true;
                for (size_t i = 0; i < rows.size(); i++) {
                    if (!shown[i]) continue;
                    wide += (first ? 0.0f : scaleF(10)) + oreW[i];
                    first = false;
                }
                return wide;
            };
            for (size_t k = rows.size(); k-- > 1 && lineWidth() > rowW;) {
                if (!rows[k].wanted) shown[k] = false;
            }
            float x = M;
            bool first = true;
            for (size_t i = 0; i < rows.size(); i++) {
                if (!shown[i]) continue;
                if (!first) x += scaleF(10);
                if (!first && x + oreW[i] > M + rowW) break;
                first = false;
                g.DrawString(names[i].c_str(), -1, &labelFont, Gdiplus::RectF(x, y, M + rowW - x, step + scaleF(2)),
                             &oneLine, rows[i].wanted ? &accentBrush : &faintBrush);
                x += widthOf(names[i], labelFont);
                for (const RockPartRead* p : rows[i].parts) {
                    const float wide = partWidth(p);
                    if (x + scaleF(5) + wide > M + rowW) break;
                    x += scaleF(5);
                    drawPart(p, x);
                    x += wide;
                }
            }
            y += step;
        }
    }

    // ...and what a player on the UEX marketplace pays for its best part of
    // quality 900 or more, as under the full window's list
    line(rockMarketLine(), infoFont, accentBrush);

    // the verdict, the way the full window puts it
    const RockVerdict v = rockVerdict();
    Gdiplus::Color tone = COL_TEXT_DIM;
    switch (v.kind) {
        case RockVerdict::Solo: tone = v.good ? COL_GREEN : COL_YELLOW; break;
        case RockVerdict::SoloOverpowered: tone = COL_YELLOW; break;
        case RockVerdict::Crew: tone = COL_YELLOW; break;
        case RockVerdict::AllHeads: tone = COL_YELLOW; break;
        case RockVerdict::WontHold: tone = COL_RED; break;
        case RockVerdict::OutOfRange: tone = COL_RED; break;
        default: break;
    }
    Gdiplus::SolidBrush toneBrush(tone);
    line(v.who.empty() ? v.headline : v.headline + L"  ·  " + v.who, lineFont, toneBrush);
    line(v.instruction, infoFont, textBrush);
    if (v.kind == RockVerdict::NoLoadout || v.kind == RockVerdict::Unread || v.kind == RockVerdict::HeadsOff) {
        line(v.note, infoFont, faintBrush);
        drawCompactShip(g, cw, ch, y);
        return;
    }
    if (v.kind == RockVerdict::WontHold) {
        // ...and what would, off the shelf
        const Suggestion s = headSuggestion();
        if (!s.line.empty()) {
            Gdiplus::SolidBrush sBrush(s.good ? COL_GREEN : COL_YELLOW);
            line(s.good       ? tr(L"RECOMMENDED LOADOUT - ") + s.line
                 : s.together ? tr(L"ALTERNATIVE LOADOUT - ") + s.line
                              : s.line,
                 infoFont, sBrush);
            line(s.note, infoFont, faintBrush);
        }
    } else {
        line(v.note, infoFont, faintBrush);
    }

    // the gadget, in one line
    {
        const GadgetWords words = gadgetWords();
        if (words.gadget) {
            Gdiplus::SolidBrush wBrush(fittedGadget_ ? COL_ACCENT : words.tone);
            const std::wstring name = toW(words.gadget->name);
            std::wstring text;
            switch (words.advice) {
                case GadgetWords::Applied: text = name + tr(L" APPLIED TO DEPOSIT"); break;
                case GadgetWords::IfApplied: text = name + tr(L" IF APPLIED TO DEPOSIT"); break;
                case GadgetWords::Required: text = name + tr(L" REQUIRED ON DEPOSIT"); break;
                case GadgetWords::Recommended: text = name + tr(L" RECOMMENDED"); break;
                default: text = tr(L"Optional: ") + name; break;
            }
            if (!words.line.empty()) text += L"  ·  " + words.line;
            line(text, infoFont, fittedGadget_ || words.advice == GadgetWords::Required ? wBrush : dimBrush);
        } else if (!words.line.empty()) {
            line(words.line, infoFont, faintBrush);
        }
    }

    // (No laser power scale under it: the hold line says it, in the overlay
    // and the big view alike.)
    drawCompactShip(g, cw, ch, y);
}

// Which ship the figures are worked out for, on the overlay's last line -
// the fit picked by hand, found by its hull or read off the ship's own
// HUD, under the name the player gave it, and behind the name what it
// carries: a module swapped shows here. In the rock's view and the
// signature's alike. Only where nothing above runs into it - the lines
// above come first - and the overlay opens tall enough for both
// (overlayHeight).
void MinerGUI::drawCompactShip(Gdiplus::Graphics& g, int cw, int ch, float above) {
    wantHeight(above + scaleF(8));
    const std::wstring name = fitTitle();
    if (name.empty()) return;
    const float M = scaleF(10);
    const bool button = btnOreRows_ && IsWindowVisible(btnOreRows_);
    // ...short of the switch, and of the grip in the corner (OVERLAY_GRIP)
    const float right = (float)cw - M - (button ? scaleF(ORE_ROWS_BUTTON_W + 4) : scaleF(4));
    const float nameH = textF(14);
    const float nameY = (float)ch - scaleF(6) - nameH;
    if (nameY < above + scaleF(2)) return;
    Gdiplus::Font infoFont(&textFamily(), textFont(10), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font labelFont(&textFamily(), textFont(10), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    const auto widthOf = [&](const std::wstring& text, const Gdiplus::Font& font) {
        Gdiplus::RectF w;
        g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &w);
        return w.Width;
    };
    float x = M;
    g.DrawString(tr(L"SHIP"), -1, &labelFont, Gdiplus::RectF(x, nameY, right - x, nameH), &oneLine, &faintBrush);
    x += widthOf(tr(L"SHIP"), labelFont) + scaleF(2);
    g.DrawString(name.c_str(), -1, &infoFont, Gdiplus::RectF(x, nameY, right - x, nameH), &oneLine, &dimBrush);
    x += widthOf(name, infoFont);
    // ...and what it carries, as far as the line has room for it. The head
    // on the card is the live one (storeHead).
    std::vector<MiningLoadout> heads = heads_;
    if (headShown_ >= 0 && headShown_ < (int)heads.size()) heads[(size_t)headShown_] = loadout_;
    const std::wstring carries = fitCarries(heads);
    {
        // the whole line, the switch in its corner beside it, and its height
        const float switchW = button || (overlayMode_ && rockInView_ && !rockContents_.parts.empty())
                                  ? scaleF(ORE_ROWS_BUTTON_W + 4)
                                  : 0.0f;
        const float carriesW = carries.empty() ? 0.0f : widthOf(L"\u00B7  " + carries, infoFont);
        wantWidth(x + carriesW + switchW + M);
        wantHeight(above + scaleF(2) + nameH + scaleF(6));
    }
    if (!carries.empty() && x + scaleF(40) < right) {
        const std::wstring behind = L"\u00B7  " + carries;
        g.DrawString(behind.c_str(), -1, &infoFont, Gdiplus::RectF(x, nameY, right - x, nameH), &oneLine,
                     &faintBrush);
    }
}

void MinerGUI::drawCompact(Gdiplus::Graphics& g, int cw, int ch) {
    // (the letters, and the rows they stand in, in the overlay's text size)
    Gdiplus::Font sigFont(&numeralFamily(), textFont(26), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font nameFont(&markFamily(), textFont(12), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font infoFont(&textFamily(), textFont(10), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font pctFont(&numeralFamily(), textFont(13), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush textBrush(COL_TEXT);

    // The overlay is a pane over the game - the window itself lets a little
    // of it through, see toggleOverlayMode - so its edge is the sheets' rim
    // of light rather than a frame. Not their sheen: LIVE and FULL are child
    // windows painted on the plain background, and under a sheen they stood
    // out as two darker boxes. The live state is a dot, not a red border.
    Gdiplus::Pen framePen(COL_GLASS_RIM, 1.0f);
    g.DrawRectangle(&framePen, 0.5f, 0.5f, cw - 1.0f, ch - 1.0f);
    if (liveModeActive_) {
        Gdiplus::SolidBrush dot(pulseOn_ ? COL_WANTED : tint(COL_WANTED, 110));
        g.FillEllipse(&dot, scaleF(6), scaleF(6), scaleF(5), scaleF(5));
    }
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    // a session recording (Ctrl+Alt+R) runs: the dot red and steady
    if (!recLabel_.empty()) {
        Gdiplus::SolidBrush recDot(COL_RED);
        g.FillEllipse(&recDot, scaleF(5), scaleF(5), scaleF(7), scaleF(7));
    }
#endif

    // The scan panel is up: the rock is the question, here as in the full
    // window, and the overlay goes back to the signature when the panel does
    if (rockInView_) {
        drawCompactRock(g, cw, ch);
        return;
    }

    const float M = scaleF(10);

    float sigRight = M + scaleF(4);
    if (currentSignature_ > 0) {
        std::wstring sigStr = formatNumber(currentSignature_);
        g.DrawString(sigStr.c_str(), -1, &sigFont, Gdiplus::PointF(M + scaleF(4), scaleF(4)), &accentBrush);
        Gdiplus::RectF measured;
        g.MeasureString(sigStr.c_str(), -1, &sigFont, Gdiplus::PointF(0, 0), &measured);
        sigRight = M + scaleF(4) + measured.Width;
        if (currentConfidence_ >= 0) {
            std::wstring conf = std::to_wstring((int)currentConfidence_) + L" %";
            Gdiplus::RectF confW;
            g.MeasureString(conf.c_str(), -1, &infoFont, Gdiplus::PointF(0, 0), &confW);
            g.DrawString(conf.c_str(), -1, &infoFont,
                         Gdiplus::PointF(sigRight, scaleF(4) + textF(11)), &faintBrush);
            sigRight += confW.Width;
        }
    } else {
        g.DrawString(L"\u2014", -1, &sigFont, Gdiplus::PointF(M + scaleF(4), scaleF(4)), &faintBrush);
        sigRight += textF(20);
    }
    // ...clear of LIVE and FULL
    wantWidth(sigRight + scaleF(10) + scaleF(8 + 46 + 4 + 58));

    drawCompactUpdateChip(g, cw, sigRight);

    float y = scaleF(4) + textF(38);
    if (currentResults_.empty()) {
        if (currentSignature_ > MAX_VALID_SIGNATURE) {
            Gdiplus::SolidBrush warnBrush(COL_YELLOW);
            Gdiplus::RectF r(M, y, (float)cw - 2 * M, textF(60));
            g.DrawString(tr(L"Signature not matching known values - Probable misread"),
                         -1, &infoFont, r, nullptr, &warnBrush);
        } else {
            g.DrawString(tr(L"AWAITING SCAN"), -1, &infoFont, Gdiplus::PointF(M, y + textF(8)), &faintBrush);
        }
        drawCompactShip(g, cw, ch, y + textF(40));
        return;
    }

    if (currentResults_[0].difference >= 1.0) {
        Gdiplus::SolidBrush warnBrush(COL_YELLOW);
        g.DrawString(tr(L"NO EXACT MATCH - NEAREST VALUES SHOWN"), -1, &infoFont, Gdiplus::PointF(M, y - textF(4)), &warnBrush);
        y += textF(12);
    }

    int count = 0;
    const float rowW = (float)cw - 2 * M;
    // Rows 38 high: at 31 the rarity under the name is clipped by the row's
    // own frame, and the red blink draws a line through it. The rows are
    // spaced, and as many are shown as the window has room for: it is
    // resizable, and a window dragged bigger should show more rather than
    // the same three with a void beneath them.
    const float rowH = textF(38);
    const float radius = scaleF(R_CONTROL);
    // ...under them the ship, on a line the rows leave free: three matches
    // and "no exact match" filling the window must not push it off
    const float shipLine = fitTitle().empty() ? 0.0f : textF(20);
    const int fits = (std::max)(1, (int)(((float)ch - y - scaleF(8) - shipLine) / (rowH + scaleF(4))));
    wantHeight(y + (float)(std::min)(currentResults_.size(), (size_t)5) * (rowH + scaleF(4)) + scaleF(8) + shipLine);
    for (const auto& result : currentResults_) {
        if (count >= (std::min)(fits, 5)) break;
        const bool dimmed = !result.inSelectedSystem && !resultsOutOfPlace_;
        const bool best = (count == 0 && !dimmed);

        // Every row a card, as on the full window, and one shape for all of
        // them: the best match picked out in green, the others a quiet
        // surface, the ones from another place fainter still. An ore the
        // shopping list wants blinks red here too - this is the window that
        // is on screen while the player is flying.
        const Gdiplus::RectF card(M, y, rowW, rowH);
        const bool wanted = !dimmed && blinkFor(result);
        if (wanted) {
            fillRoundRect(g, card, radius, tint(COL_WANTED, pulseOn_ ? 64 : 24));
            strokeRoundRect(g, card, radius, pulseOn_ ? COL_WANTED : tint(COL_WANTED, 150),
                            pulseOn_ ? scaleF(1.5f) : 1.0f);
        } else if (best) {
            fillRoundRect(g, card, radius, COL_CARD);
            selectionFrame(g, card, radius, COL_GREEN);
        } else {
            fillRoundRect(g, card, radius, dimmed ? tint(COL_CARD, 130) : COL_CARD);
        }

        // the ore's own colour, as a dot beside its name - red with the row
        // while the blink is on, as on the full window, so the row reads as
        // one thing rather than an ore-coloured dot on a red card
        Gdiplus::Color chipColor = getMineralColor(result.name);
        if (dimmed) chipColor = tint(chipColor, 110);
        Gdiplus::SolidBrush oreDot((wanted && pulseOn_) ? COL_WANTED : chipColor);
        const float dot = textF(6);
        g.FillEllipse(&oreDot, M + scaleF(9), y + (rowH - dot) / 2.0f, dot, dot);
        const float textX = M + scaleF(13) + dot;

        std::wstring label = groupNameW(result.name);
        if (result.clusterSize > 1) label += L" \u00D7" + std::to_wstring(result.clusterSize);
        Gdiplus::SolidBrush nameBrush(dimmed ? COL_TEXT_FAINT : COL_TEXT);
        // what stands on the right of the row, measured first: the name ends
        // before it rather than running into it ("Gold x3" over "not at Pyro II
        // (Monox)"), and the row is as wide as both want
        std::wstring rightText;
        if (dimmed) {
            rightText = outOfScopeNote(result);
        } else {
            std::wstringstream pct;
            pct << std::fixed << std::setprecision(0) << result.probability << L" %";
            rightText = pct.str();
        }
        Gdiplus::RectF labelW, rightW;
        g.MeasureString(label.c_str(), -1, &nameFont, Gdiplus::PointF(0, 0), &labelW);
        g.MeasureString(rightText.c_str(), -1, dimmed ? &infoFont : &pctFont, Gdiplus::PointF(0, 0), &rightW);
        wantWidth(textX + labelW.Width + scaleF(12) + rightW.Width + scaleF(8) + M);
        {
            Gdiplus::StringFormat nameLine;
            nameLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            nameLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            const float nameRoom = (std::max)(scaleF(20), M + rowW - scaleF(8) - rightW.Width - scaleF(12) - textX);
            g.DrawString(label.c_str(), -1, &nameFont, Gdiplus::RectF(textX, y + textF(5), nameRoom, textF(18)),
                         &nameLine, &nameBrush);
        }

        if (result.category == SignalCategory::ShipMining && result.rarity != Rarity::None) {
            Gdiplus::Color rc = getRarityColor(result.rarity);
            if (dimmed) rc = tint(rc, 110);
            Gdiplus::SolidBrush rarityBrush(rc);
            g.DrawString(shownW(rarityName(result.rarity)).c_str(), -1, &infoFont,
                         Gdiplus::PointF(textX, y + textF(20)), &rarityBrush);
        }

        Gdiplus::StringFormat rightAlign;
        rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
        Gdiplus::RectF r(M, y + textF(11), rowW - scaleF(8), textF(16));
        if (dimmed) {
            const std::wstring note = outOfScopeNote(result);
            g.DrawString(note.c_str(), -1, &infoFont, r, &rightAlign, &faintBrush);
        } else {
            std::wstringstream pct;
            pct << std::fixed << std::setprecision(0) << result.probability << L" %";
            Gdiplus::SolidBrush pctBrush(best ? COL_GREEN : COL_TEXT);
            g.DrawString(pct.str().c_str(), -1, &pctFont, r, &rightAlign, &pctBrush);
        }

        y += rowH + scaleF(4);
        count++;
    }
    // the ship on the last line, as in the rock's view
    drawCompactShip(g, cw, ch, y - scaleF(4));
}

}  // namespace SCMiner
