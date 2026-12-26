// The cards the header and footer open over the main window: the keys
// card and the About card, and showing the backup and keys cards.
#include "Cockpit.h"
#include "Lang.h"
#include "PageScroll.h"

namespace SCMiner {

namespace K = cockpit;

namespace {

// The keys card and About as their approved sheet has them (dichte\keys_about_cockpit, mockup_keys_about_cockpit.py),
// px at 100 %
constexpr float CARD_INSET = 8.0f;    // the panels inside the card, left and right
constexpr float PANEL_GAP = 8.0f;
constexpr float TEXT_LINE = 16.0f;    // from one line of running text to the next

// The keys card: its title band above the list and the line at its foot below it. Where the window is too short for
// the card the list between them scrolls, and fades over KEYS_FADE at an edge with more beyond, as What's New's does
constexpr float KEYS_HEAD = 48.0f;
constexpr float KEYS_FOOT = 28.0f;
constexpr float KEYS_FADE = 40.0f;
constexpr float KEY_ROW = 28.0f;      // a key's row in a group's panel
constexpr float HINT_ROW = 22.0f;     // a hint's line in "In windows"
constexpr float KEY_TEXT_X = 114.0f;  // from the card's edge to what a key does, one column for all panels
constexpr float CAP_H = 20.0f;
constexpr float CAP_LEAST = 28.0f;

// The sheet's icons the kit has not (kit candidates), on its 16 px grid
constexpr const char* ICON_WINDOW = "M3.4 2.8H12.6A1.6 1.6 0 0 1 14.2 4.4V11.6A1.6 1.6 0 0 1 12.6 13.2H3.4A1.6 1.6 "
                                    "0 0 1 1.8 11.6V4.4A1.6 1.6 0 0 1 3.4 2.8ZM1.8 6H14.2";
constexpr const char* ICON_GLOBE = "M1.8 8a6.2 6.2 0 1 1 12.4 0a6.2 6.2 0 1 1-12.4 0ZM1.8 8h12.4M8 1.8c-3.6 3.4-3.6 9 "
                                   "0 12.4M8 1.8c3.6 3.4 3.6 9 0 12.4";
constexpr const char* ICON_CLOSE = "M3.8 3.8l8.4 8.4M12.2 3.8l-8.4 8.4";
constexpr const char* ICON_KEYBOARD = "M3 3.6H13A1.6 1.6 0 0 1 14.6 5.2V10.8A1.6 1.6 0 0 1 13 12.4H3A1.6 1.6 0 0 1 "
                                      "1.4 10.8V5.2A1.6 1.6 0 0 1 3 3.6ZM4 6.4v.1M6.7 6.4v.1M9.4 6.4v.1M12 6.4v.1M5 "
                                      "9.6h6";

// A part of a sentence: words in one style, or a key drawn as a cap. `gap` px before it on the same line
struct Piece {
    std::wstring words;
    K::Style style = K::Style::Small;
    Gdiplus::Color colour = COL_TEXT_DIM;
    bool cap = false;
    float gap = 5.0f;
};
// ...placed: `x` from the sentence's left edge, `line` counted from 0
struct Run {
    Piece piece;
    float x = 0;
    int line = 0;
};
struct Sentence {
    std::vector<Run> runs;
    int lines = 1;
};

// "O" in Bahnschrift reads as the zero of "Ctrl 0"
K::Style capStyle(const std::wstring& key) { return key == L"O" ? K::Style::Button : K::Style::Count; }

float keyCapWidth(Gdiplus::Graphics& g, float px, const std::wstring& key) {
    return (std::max)(CAP_LEAST * px, K::textWidth(g, px, key, capStyle(key)) + 16.0f * px);
}

// A key on its cap, its middle on `mid`
void drawKeyCap(Gdiplus::Graphics& g, float px, float x, float mid, const std::wstring& key) {
    const float w = keyCapWidth(g, px, key);
    fillRoundRect(g, Gdiplus::RectF(x, mid - CAP_H * px / 2, w, CAP_H * px), 4.0f * px, COL_CARD_HI);
    K::text(g, px, x + w / 2, mid + (capStyle(key) == K::Style::Button ? 4.5f : 4.0f) * px, key, capStyle(key),
            COL_TEXT, K::Align::Centre);
}

// Where a line may be broken before letter `i`: at a space, or beside a character of a script written without
size_t breakBefore(const std::wstring& words, size_t i) {
    while (i > 1) {
        i--;
        if (words[i] == L' ' || words[i] >= 0x2E80 || words[i - 1] >= 0x2E80) return i;
    }
    return 0;
}

// The pieces in lines `room` wide: a translation longer than the English goes on to the next line
Sentence layOut(Gdiplus::Graphics& g, float px, const std::vector<Piece>& pieces, float room) {
    Sentence out;
    float x = 0;
    int line = 0;
    for (const Piece& piece : pieces) {
        std::wstring rest = piece.words;
        while (!rest.empty()) {
            const float gap = x > 0 ? piece.gap * px : 0.0f;
            size_t end = rest.size();
            auto width = [&](size_t n) {
                return piece.cap ? keyCapWidth(g, px, rest) : K::textWidth(g, px, rest.substr(0, n), piece.style);
            };
            while (end > 0 && x + gap + width(end) > room) end = piece.cap ? 0 : breakBefore(rest, end);
            if (end == 0 && x > 0) {
                line++;
                x = 0;
                continue;
            }
            if (end == 0) end = rest.size();   // one word wider than the line: cut where it is drawn
            Run run{piece, x + gap, line};
            run.piece.words = rest.substr(0, end);
            x += gap + width(end);
            out.runs.push_back(run);
            rest.erase(0, (std::min)(rest.find_first_not_of(L' ', end), rest.size()));
            if (!rest.empty()) {
                line++;
                x = 0;
            }
        }
    }
    out.lines = line + 1;
    return out;
}

// ...drawn from `x`, the first baseline on `base`, the lines `pitch` apart
void drawSentence(Gdiplus::Graphics& g, float px, const Sentence& sentence, float x, float base, float pitch,
                  float room) {
    for (const Run& run : sentence.runs) {
        const float y = base + (float)run.line * pitch;
        if (run.piece.cap) {
            drawKeyCap(g, px, x + run.x, y - 4.0f * px, run.piece.words);
        } else {
            K::text(g, px, x + run.x, y, K::cut(g, px, run.piece.words, run.piece.style, room), run.piece.style,
                    run.piece.colour);
        }
    }
}

}  // namespace

std::pair<std::wstring, std::wstring> MinerGUI::keyLinePieces(const std::wstring& sentence) {
    const size_t at = sentence.find(L"{0}");
    if (at == std::wstring::npos) return {sentence, std::wstring()};
    auto trimmed = [](std::wstring s) {
        while (!s.empty() && s.back() == L' ') s.pop_back();
        s.erase(0, s.find_first_not_of(L' '));
        return s;
    };
    return {trimmed(sentence.substr(0, at)), trimmed(sentence.substr(at + 3))};
}

// The keys, on a card instead of along the bottom edge. Grouped by what a
// hand is doing at the time, not alphabetically: the overlay, the size, what
// works in the game too, closing, and what is worth knowing once a window is
// open - each group a panel.
void MinerGUI::drawKeysCard(Gdiplus::Graphics& g, int cw, int ch) {
    // what is behind is frosted by the caller before this is drawn
    const float px = scaleF(1.0f);
    const float cardX = (float)scale(MARGIN) - scaleF(6);
    const float cardW = (float)cw - 2 * (float)scale(MARGIN) + scaleF(12);
    const float cardY = (float)scale(52);
    const float panelX = cardX + scaleF(CARD_INSET);
    const float panelW = cardW - 2 * scaleF(CARD_INSET);
    const float keyX = panelX + scaleF(K::PANEL_PAD);
    const float textX = cardX + scaleF(KEY_TEXT_X);
    const float room = panelX + panelW - scaleF(K::PANEL_PAD) - textX;

    struct Key {
        const wchar_t* key;
        const wchar_t* does;
        const wchar_t* detail;
    };
    struct Group {
        const wchar_t* name;
        K::Sign icon;
        std::vector<Key> keys;
    };
    std::vector<Group> groups = {
        {tr(L"WINDOWS"), ICON_WINDOW, {{tr(L"O"), tr(L"Overlay"), tr(L"Compact view over the game")}}},
        {tr(L"SIZE"),
         K::Icon::Resize,
         {{tr(L"Ctrl +"), tr(L"Larger"), tr(L"Text only in the overlay")},
          {tr(L"Ctrl -"), tr(L"Smaller"), tr(L"Text only in the overlay")},
          {tr(L"Ctrl 0"), tr(L"Default size"), L""}}},
        {tr(L"GLOBAL, ALSO IN GAME"),
         ICON_GLOBE,
         {{tr(L"Ctrl+Alt+S"), tr(L"Bug report snapshot, saved to debug\\"), L""}}},
        {tr(L"CLOSING"), ICON_CLOSE, {{tr(L"Esc"), tr(L"Close current window"), L""}}},
    };
#ifdef _WIN32
    groups[2].keys.push_back({tr(L"Delete"), tr(L"Open windows in front of the game, again back to it"), L""});
#endif
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    groups[2].keys.push_back({L"Ctrl+Alt+R", L"Session recording on / off (dev build)", L""});
#endif

    // The things that are only true inside one window, said once here rather than in each window's footer. A key
    // inside a sentence is a cap, where the translation puts its {0}
    auto hint = [](const wchar_t* sentence, const wchar_t* key = nullptr) {
        const auto [before, after] = keyLinePieces(sentence);
        std::vector<Piece> pieces = {{before}};
        if (key) pieces.push_back({key, K::Style::Count, COL_TEXT, true});
        pieces.push_back({after});
        return pieces;
    };
    const struct {
        const wchar_t* window;
        std::vector<std::vector<Piece>> hints;
    } windows[] = {
        {tr(L"Blueprints"),
         {hint(tr(L"Type to search")), hint(tr(L"{0} move the quality sliders"), tr(L"Arrow keys"))}},
        {tr(L"Notes"),
         {hint(tr(L"Type to start a note")), hint(tr(L"Drag a note onto a folder to move it")),
          hint(tr(L"{0} pastes a picture from the clipboard into the note"), tr(L"Ctrl+V")),
          hint(tr(L"Type an ore, location or recipe and press {0} to link it"), tr(L"Enter"))}},
    };

    // Laid out first: how high the list is says how high the card is, and what there is to scroll
    std::vector<std::vector<Sentence>> rows;
    std::vector<float> groupH;
    float list = scaleF(4 + 4);
    for (const Group& group : groups) {
        rows.emplace_back();
        float h = scaleF(K::HEAD_H + 1 + 4);
        for (const Key& key : group.keys) {
            rows.back().push_back(layOut(g, px, {{key.does, K::Style::Strong, COL_TEXT},
                                                 {key.detail, K::Style::Body, COL_TEXT_DIM, false, 10.0f}},
                                         room));
            h += scaleF(KEY_ROW + TEXT_LINE * (float)(rows.back().back().lines - 1));
        }
        groupH.push_back(h);
        list += h + scaleF(PANEL_GAP);
    }
    std::vector<std::vector<Sentence>> notes;
    float notesH = scaleF(K::HEAD_H + 1 - 1);
    for (const auto& window : windows) {
        notes.emplace_back();
        notesH += scaleF(9);
        for (const auto& pieces : window.hints) {
            notes.back().push_back(layOut(g, px, pieces, room));
            notesH += scaleF(HINT_ROW) * (float)notes.back().back().lines;
        }
    }
    list += notesH;

    // As tall as its contents; where the window is shorter, the list between the title and the foot scrolls
    const float cardH =
        (std::min)(scaleF(KEYS_HEAD) + list + scaleF(KEYS_FOOT), (float)ch - (float)scale(104));
    K::panel(g, px, cardX, cardY, cardW, cardH, COL_BG, K::boxInk());
    const float cardRight = cardX + cardW;
    K::text(g, px * 22 / 13, cardX + scaleF(20), cardY + scaleF(37), tr(L"Keys"), K::Style::Strong);
    K::text(g, px, cardRight - scaleF(24), cardY + scaleF(34), tr(L"Click anywhere to close"), K::Style::Small,
            COL_TEXT_FAINT, K::Align::Right);

    // The list, moved by the scroll in whole pixels; a list that fits but for a rounding has nothing to scroll
    const float viewTop = cardY + scaleF(KEYS_HEAD);
    const float viewBottom = cardY + cardH - scaleF(KEYS_FOOT);
    keysViewH_ = (int)std::lround(viewBottom - viewTop);
    keysListH_ = keysViewH_ + (std::max)(0, (int)std::lround(list - (viewBottom - viewTop)));
    keysTop_ = PageScroll::clampTop(keysTop_, keysListH_, keysViewH_);
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(Gdiplus::RectF(cardX + 1, viewTop, cardW - 2, viewBottom - viewTop));
    float y = viewTop + scaleF(4) - (float)keysTop_;

    for (size_t i = 0; i < groups.size(); i++) {
        K::panel(g, px, panelX, y, panelW, groupH[i]);
        float rowY = K::panelHead(g, px, panelX, y, panelW, groups[i].icon, groups[i].name).content + scaleF(2);
        for (size_t k = 0; k < rows[i].size(); k++) {
            if (k > 0) K::rowRule(g, px, panelX, rowY, panelW);
            drawKeyCap(g, px, keyX, rowY + scaleF(KEY_ROW / 2), groups[i].keys[k].key);
            drawSentence(g, px, rows[i][k], textX, rowY + scaleF(19), scaleF(TEXT_LINE), room);
            rowY += scaleF(KEY_ROW + TEXT_LINE * (float)(rows[i][k].lines - 1));
        }
        y += groupH[i] + scaleF(PANEL_GAP);
    }

    K::panel(g, px, panelX, y, panelW, notesH);
    float lineY = K::panelHead(g, px, panelX, y, panelW, ICON_KEYBOARD, tr(L"IN WINDOWS")).content;
    for (size_t i = 0; i < notes.size(); i++) {
        if (i > 0) K::rowRule(g, px, panelX, lineY, panelW);
        lineY += scaleF(4);
        K::text(g, px, keyX, lineY + scaleF(15),
                K::cut(g, px, windows[i].window, K::Style::Strong, textX - keyX - scaleF(8)), K::Style::Strong);
        for (const Sentence& sentence : notes[i]) {
            drawSentence(g, px, sentence, textX, lineY + scaleF(15), scaleF(HINT_ROW), room);
            lineY += scaleF(HINT_ROW) * (float)sentence.lines;
        }
        lineY += scaleF(5);
    }
    g.Restore(unclipped);

    // More beyond an edge: the list goes out into the card's own ground there
    const float fade = (std::min)(scaleF(KEYS_FADE), viewBottom - viewTop);
    if (keysTop_ > 0) {
        Gdiplus::LinearGradientBrush shade(Gdiplus::RectF(cardX, viewTop - 1, cardW, fade + 2), COL_BG,
                                           tint(COL_BG, 0), Gdiplus::LinearGradientModeVertical);
        g.FillRectangle(&shade, Gdiplus::RectF(cardX + 1, viewTop, cardW - 2, fade));
    }
    if (keysTop_ < PageScroll::maxTop(keysListH_, keysViewH_)) {
        Gdiplus::LinearGradientBrush shade(Gdiplus::RectF(cardX, viewBottom - fade - 1, cardW, fade + 2),
                                           tint(COL_BG, 0), COL_BG, Gdiplus::LinearGradientModeVertical);
        g.FillRectangle(&shade, Gdiplus::RectF(cardX + 1, viewBottom - fade, cardW - 2, fade));
    }

    // A bar down the right of the card while there is more than fits, as
    // What's New has
    if (keysListH_ > keysViewH_) {
        const PageScroll::Thumb thumb = PageScroll::thumbOf(keysViewH_, keysListH_, keysViewH_, keysTop_, scale(28));
        scrollBar(g, Gdiplus::RectF(cardRight - scaleF(6), viewTop, scaleF(3), (float)keysViewH_), (float)thumb.y,
                  (float)thumb.h);
    }

    K::text(g, px, cardRight - scaleF(24), cardY + cardH - scaleF(11), tr(L"Game data 5.0"), K::Style::Small,
            COL_TEXT_FAINT, K::Align::Right);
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
