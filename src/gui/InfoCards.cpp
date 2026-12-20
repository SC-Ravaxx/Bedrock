// The cards the header and footer open over the main window: the keys
// card and the About card, and showing the backup and keys cards.
#include "GuiInternal.h"
#include "Lang.h"
#include "PageScroll.h"

namespace SCMiner {

// The keys card's name above its list and the line at its foot below it, in
// unscaled pixels: where the window is too short for the card, the list
// between them scrolls, and its lines fade over KEYS_FADE at an edge with more
// beyond, as What's New's do
constexpr int KEYS_HEAD = 48;
constexpr int KEYS_FOOT = 30;
constexpr int KEYS_FADE = 40;

// The keys, on a card instead of along the bottom edge. Grouped by what a
// hand is doing at the time, not alphabetically: what to open, what the
// scanner does, and what is worth knowing once a window is open.
void MinerGUI::drawKeysCard(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font groupFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font keyFont(&markFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);

    // what is behind is frosted by the caller before this is drawn

    const float M = (float)scale(MARGIN);
    // As tall as its own contents: the name, five groups, sixteen rows, the
    // rule and its label, five notes and the line at the foot. The counts
    // must follow what is drawn below, or the last line sits on the edge.
    // Where the window is shorter, the list between the name and the foot
    // scrolls (keysTop_).
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    const int keyRows = 17;   // Ctrl+Alt+R below
#else
    const int keyRows = 16;
#endif
    const int list = 5 * 26 + keyRows * 27 + 42 + 5 * 18;
    const float wanted = scaleF(KEYS_HEAD + list + KEYS_FOOT);
    Gdiplus::RectF card(M - scaleF(6), (float)scale(52), (float)cw - 2 * M + scaleF(12),
                        (std::min)(wanted, (float)ch - (float)scale(104)));
    glassSheet(g, card, scaleF(R_CARD), scaleF(18));

    const float left = card.X + scaleF(16);
    const float right = card.GetRight() - scaleF(16);
    float y = card.Y + scaleF(14);
    g.DrawString(tr(L"Keys"), -1, &markFont, Gdiplus::PointF(left, y), &textBrush);
    g.DrawString(tr(L"Click anywhere to close"), -1, &subFont,
                 Gdiplus::RectF(left, y + scaleF(8), right - left, scaleF(16)), &rightAlign, &faintBrush);
    y += scaleF(34);

    // The list, from here to the foot: moved by the scroll in whole pixels,
    // and a list that fits but for a rounding has nothing to scroll
    const float viewTop = y;
    const float viewBottom = card.GetBottom() - scaleF(KEYS_FOOT);
    keysViewH_ = (int)std::lround(viewBottom - viewTop);
    keysListH_ = keysViewH_ + (std::max)(0, (int)std::lround(scaleF(list) - (viewBottom - viewTop)));
    keysTop_ = PageScroll::clampTop(keysTop_, keysListH_, keysViewH_);
    const bool moreAbove = keysTop_ > 0;
    const bool moreBelow = keysTop_ < PageScroll::maxTop(keysListH_, keysViewH_);
    y -= (float)keysTop_;
    // ...and how much of a line from y down `height` is left to see there
    auto shown = [&](float height) {
        return edgeFade(y, height, viewTop, viewBottom, moreAbove, moreBelow, scaleF(KEYS_FADE));
    };

    // One row: the key on a cap, what it does beside it. The cap is a key -
    // a face with a darker lip under it - in the words' own colour: amber is
    // for what is chosen, and fifteen amber caps would make the card shout.
    // Where a row names a window, the name is bright and what it is for is
    // not.
    const float descX = left + scaleF(96);
    auto row = [&](const wchar_t* key, const wchar_t* name, const wchar_t* what) {
        const float k = shown(scaleF(23));   // the cap and the lip under it
        if (k > 0.0f) {
            Gdiplus::SolidBrush bright(fadedBy(COL_TEXT, k));
            Gdiplus::SolidBrush dim(fadedBy(COL_TEXT_DIM, k));
            Gdiplus::RectF w;
            g.MeasureString(key, -1, &keyFont, Gdiplus::PointF(0, 0), &w);
            const float capW = (std::max)(w.Width + scaleF(14), scaleF(30));
            const Gdiplus::RectF cap(left, y, capW, scaleF(21));
            fillRoundRect(g, Gdiplus::RectF(cap.X, cap.Y + scaleF(2), cap.Width, cap.Height), scaleF(R_CONTROL),
                          fadedBy(tint(COL_BG, 230), k));
            fillRoundRect(g, cap, scaleF(R_CONTROL), fadedBy(COL_HOVER, k));
            strokeRoundRect(g, cap, scaleF(R_CONTROL), fadedBy(tint(COL_TEXT, 26), k));
            g.DrawString(key, -1, &keyFont, cap, &centred, &bright);
            float x = descX;
            if (name) {
                Gdiplus::RectF nameW;
                g.MeasureString(name, -1, &textFont, Gdiplus::PointF(0, 0), &nameW);
                g.DrawString(name, -1, &textFont, Gdiplus::PointF(x, y + scaleF(2)), &bright);
                x += nameW.Width;
            }
            g.DrawString(what, -1, &textFont, Gdiplus::PointF(x, y + scaleF(2)), name ? &dim : &bright);
        }
        y += scaleF(27);
    };
    // A group's name, and the label over the notes at the end
    auto label = [&](const wchar_t* name) {
        const float k = shown(scaleF(14));
        if (k <= 0.0f) return;
        Gdiplus::SolidBrush faint(fadedBy(COL_TEXT_FAINT, k));
        g.DrawString(name, -1, &groupFont, Gdiplus::PointF(left, y), &faint);
    };
    auto group = [&](const wchar_t* name) {
        y += scaleF(8);
        label(name);
        y += scaleF(18);
    };

    group(tr(L"WINDOWS"));
    row(tr(L"F"), tr(L"Ore Finder"), tr(L"\u2013 Locations and prices per ore"));
    row(tr(L"R"), tr(L"Refinery"), tr(L"\u2013 Refining yield, cost and time per station"));
    row(tr(L"B"), tr(L"Blueprints"), tr(L"\u2013 All recipes and owned blueprints"));
    row(tr(L"G"), tr(L"Missions"), tr(L"\u2013 Every mission, and the Grind Planner"));
    row(tr(L"N"), tr(L"Notes"), tr(L"\u2013 Personal notebook"));
    row(tr(L"O"), tr(L"Overlay"), tr(L"\u2013 Compact view over the game"));

    group(tr(L"SIZE"));
    row(tr(L"Ctrl +"), nullptr, tr(L"Larger \u2013 Text only in the overlay"));
    row(tr(L"Ctrl -"), nullptr, tr(L"Smaller \u2013 Text only in the overlay"));
    row(tr(L"Ctrl 0"), nullptr, tr(L"Default size"));

    group(tr(L"SCANNING"));
    row(tr(L"L"), nullptr, tr(L"Live scanning on / off"));
    row(tr(L"S"), nullptr, tr(L"Single scan"));
    row(L"+ -", nullptr, tr(L"Scan rate"));

    group(tr(L"GLOBAL, ALSO IN GAME"));
    row(tr(L"Ctrl+Alt+S"), nullptr, tr(L"Bug report snapshot, saved to debug\\"));
#ifdef _WIN32
    row(tr(L"Delete"), nullptr, tr(L"Open windows in front of the game, again back to it"));
#endif
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    row(L"Ctrl+Alt+R", nullptr, L"Session recording on / off (dev build)");
#endif

    group(tr(L"CLOSING"));
    row(tr(L"Esc"), nullptr, tr(L"Close current window"));
    row(tr(L"Q"), nullptr, tr(L"Quit"));

    // The things that are only true inside one window, said once here rather
    // than in four footers
    y += scaleF(10);
    hairline(g, left, y, right, shown(1.0f));
    y += scaleF(12);
    label(tr(L"IN WINDOWS"));
    y += scaleF(20);
    // ...the window in the column of the keys, what it does in the column
    // of what they do. A window with several lines is named on the first of
    // them only: the same bright word three times over would be the loudest
    // thing on the card.
    const struct { const wchar_t* window; const wchar_t* what; } notes[] = {
        {tr(L"Blueprints"), tr(L"Type to search \u00B7 Arrow keys move the quality sliders")},
        {tr(L"Notes"), tr(L"Type to start a note \u00B7 Drag a note onto a folder to move it")},
        {tr(L"Notes"), tr(L"Ctrl+V pastes a picture from the clipboard into the note")},
        {tr(L"Notes"), tr(L"Type an ore, location or recipe and press Enter to link it")},
        {tr(L"Ore Finder"), tr(L"F, B, N and O also work here")},
    };
    const wchar_t* named = nullptr;
    for (const auto& line : notes) {
        const bool first = !named || wcscmp(named, line.window) != 0;
        named = line.window;
        const float k = shown(scaleF(15));
        if (k > 0.0f) {
            Gdiplus::SolidBrush bright(fadedBy(COL_TEXT, k));
            Gdiplus::SolidBrush dim(fadedBy(COL_TEXT_DIM, k));
            if (first) g.DrawString(line.window, -1, &subFont, Gdiplus::PointF(left, y), &bright);
            g.DrawString(line.what, -1, &subFont, Gdiplus::PointF(descX, y), &dim);
        }
        y += scaleF(18);
    }

    // A bar down the right of the card while there is more than fits, as
    // What's New has
    if (keysListH_ > keysViewH_) {
        const PageScroll::Thumb thumb = PageScroll::thumbOf(keysViewH_, keysListH_, keysViewH_, keysTop_, scale(28));
        scrollBar(g, Gdiplus::RectF(card.GetRight() - scaleF(9), viewTop, scaleF(3), (float)keysViewH_),
                  (float)thumb.y, (float)thumb.h);
    }

    g.DrawString(tr(L"Game data 5.0"), -1, &subFont,
                 Gdiplus::RectF(left, card.GetBottom() - scaleF(22), right - left, scaleF(16)),
                 &rightAlign, &faintBrush);
}

void MinerGUI::openAboutForShot() { showAbout(!aboutOpen_); }

void MinerGUI::showAbout(bool on) {
    if (on) closeOtherSheets(aboutOpen_);
    aboutOpen_ = on;
    if (on && keysOpen_) showKeys(false);   // one card at a time
    // Same as the keys card: a card drawn by the parent cannot cover a child
    // window, so the buttons take turns with it.
    buttonsUnderCard(on);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

// Who to tell when it reads wrong, and where to put something if it earned it.
// Two lines on it can be clicked; everything else closes it.
void MinerGUI::drawAboutCard(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font groupFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font linkFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);

    // what is behind is frosted by the caller before this is drawn

    // The name, then three parts - each a label and a pane round what it
    // says - then the foot. What is on each pane is counted where it is
    // drawn, below; these are the same figures. A pane that opens with a
    // link starts closer to its top: the link's own line has air above the
    // letters, and at the same padding as the others its words sit low.
    const float M = (float)scale(MARGIN);
    const float paneA = 7 + 24 + 2 * 16 + 11;
    const float paneB = 7 + 24 + 3 * 16 + 11;
    const float wanted = scaleF(64 + 2 * 18 + paneA + paneB + 14 + 14 + 42);
    Gdiplus::RectF card(M - scaleF(6), (float)scale(52), (float)cw - 2 * M + scaleF(12),
                        (std::min)(wanted, (float)ch - (float)scale(104)));
    glassSheet(g, card, scaleF(R_CARD), scaleF(18));

    const float left = card.X + scaleF(16);
    const float right = card.GetRight() - scaleF(16);
    const float width = right - left;
    float y = card.Y + scaleF(14);

    g.DrawString(L"Bedrock", -1, &markFont, Gdiplus::PointF(left, y), &textBrush);
    g.DrawString(tr(L"Click anywhere to close"), -1, &subFont,
                 Gdiplus::RectF(left, y + scaleF(8), width, scaleF(16)), &rightAlign, &faintBrush);
    y += scaleF(26);
    g.DrawString(fill(tr(L"Version {0}  ·  commit {1}  ·  Mining companion for Star Citizen"),
                      {BEDROCK_VERSION_W, BEDROCK_GIT_SHORT_W})
                     .c_str(),
                 -1, &subFont, Gdiplus::PointF(left, y), &dimBrush);
    y += scaleF(24);

    // Each part lies on a pane of its own, a breath lighter than the glass,
    // so the card reads as three things rather than one run of lines. What
    // is on a pane is set in from its edge.
    const float inner = left + scaleF(12);
    auto group = [&](const wchar_t* name, float paneHeight, float padTop) {
        g.DrawString(name, -1, &groupFont, Gdiplus::PointF(left, y), &faintBrush);
        y += scaleF(18);
        fillRoundRect(g, Gdiplus::RectF(left, y, width, scaleF(paneHeight)), scaleF(R_CONTROL),
                      tint(COL_TEXT, 10));
        const float paneBottom = y + scaleF(paneHeight);
        y += scaleF(padTop);
        return paneBottom;
    };
    auto note = [&](const wchar_t* line) {
        g.DrawString(line, -1, &textFont, Gdiplus::PointF(inner, y), &dimBrush);
        y += scaleF(16);
    };
    // A line that answers a click. Amber, because in this window amber is the
    // colour of the thing you are meant to press.
    auto link = [&](const wchar_t* label, const wchar_t* tail, bool done) -> Gdiplus::RectF {
        Gdiplus::RectF measured;
        g.MeasureString(label, -1, &linkFont, Gdiplus::PointF(0, 0), &measured);
        // (in a phone's picture the words alone: the clipboard and the
        // browser are the PC's)
        if (phonePainting_) {
            g.DrawString(label, -1, &linkFont, Gdiplus::PointF(inner, y), &textBrush);
            if (tail) {
                g.DrawString(tail, -1, &subFont, Gdiplus::PointF(inner + measured.Width + scaleF(8), y + scaleF(3)),
                             &faintBrush);
            }
            y += scaleF(24);
            return Gdiplus::RectF();
        }
        Gdiplus::RectF hit(inner - scaleF(4), y - scaleF(3), measured.Width + scaleF(8), scaleF(22));
        if (isHot(hoverMain_, hit)) fillRoundRect(g, hit, scaleF(R_CONTROL), COL_HOVER);
        g.DrawString(label, -1, &linkFont, Gdiplus::PointF(inner, y), &accentBrush);
        // Underlined under the letters only - not the room GDI+ keeps either
        // side of them, a sixth of the em - and softer than the words
        const float pad = scaleF(13) / 6.0f;
        Gdiplus::SolidBrush rule(tint(COL_ACCENT, 120));
        g.FillRectangle(&rule, inner + pad, y + measured.Height - scaleF(2),
                        measured.Width - 2 * pad, scaleF(1));
        if (tail) {
            g.DrawString(tail, -1, &subFont,
                         Gdiplus::PointF(inner + measured.Width + scaleF(8), y + scaleF(3)),
                         done ? &dimBrush : &faintBrush);
        }
        y += scaleF(24);
        return hit;
    };

    float paneBottom = group(tr(L"BUG REPORTS AND IDEAS"), paneA, 7);
    const Gdiplus::RectF discord = link(L".ravaxx",
                                        phonePainting_  ? tr(L"Discord")
                                        : aboutCopied_ ? tr(L"Copied - Paste it into Discord")
                                                       : tr(L"Discord · Click to copy"),
                                        aboutCopied_);
    if (!phonePainting_) aboutDiscordHit_ = discord;
    note(tr(L"Please report wrong readings. Ctrl+Alt+S saves a snapshot to debug\\"));
    note(tr(L"while the game runs, which makes the issue traceable."));
    y = paneBottom + scaleF(14);

    paneBottom = group(tr(L"SUPPORT DEVELOPMENT"), paneB, 7);
    const Gdiplus::RectF kofi = link(L"ko-fi.com/ravaxx", phonePainting_ ? nullptr : tr(L"Click to open"), false);
    if (!phonePainting_) aboutKofiHit_ = kofi;
    note(tr(L"Bedrock is free and will stay free, with no features held back. If you would"));
    note(tr(L"like to support its development and the server it gets its updates from, a"));
    note(tr(L"tip jar is available. Entirely optional."));

    // The footer of the card, at its foot rather than after the text, so the
    // disclaimer sits where a disclaimer belongs
    const float fy = card.GetBottom() - scaleF(34);
    hairline(g, left, fy - scaleF(8), right);
    g.DrawString(tr(L"Unofficial. Not made by, endorsed by or affiliated with Cloud Imperium Games."),
                 -1, &subFont, Gdiplus::PointF(left, fy), &faintBrush);
    g.DrawString(tr(L"It reads the game the way you do: from the screen."),
                 -1, &subFont, Gdiplus::PointF(left, fy + scaleF(14)), &faintBrush);
}

void MinerGUI::showBackup(bool on) {
    if (on) closeOtherSheets(backupOpen_);
    backupOpen_ = on;
    if (on) {
        backupNotice_.clear();
        backupNoticeBad_ = false;
    }
    // The same trade the keys card and the ore pick make: a card drawn
    // by the parent cannot cover a child window, so the action row steps
    // aside while it is up.
    buttonsUnderCard(on);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::showKeys(bool on) {
    if (on) closeOtherSheets(keysOpen_);
    keysOpen_ = on;
    if (on) keysTop_ = 0;
    // Every button on the main window, out of the way and back again. A card
    // drawn by the parent cannot cover a child window, so the card and the
    // buttons take turns.
    buttonsUnderCard(on);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

// The wheel, and the keys that mean the same thing, while the card is up
void MinerGUI::scrollKeys(int by) {
    keysTop_ = PageScroll::clampTop(keysTop_ + by, keysListH_, keysViewH_);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

float MinerGUI::cardScrollStep(WPARAM key, float view, float list) const {
    switch (key) {
        case VK_HOME: return -list;
        case VK_END: return list;
        case VK_NEXT: return view - scaleF(24);
        case VK_PRIOR: return -(view - scaleF(24));
        case VK_DOWN: return scaleF(40);
        case VK_UP: return -scaleF(40);
        default: return 0.0f;
    }
}

}  // namespace SCMiner
