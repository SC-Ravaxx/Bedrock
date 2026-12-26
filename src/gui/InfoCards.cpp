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
constexpr const char* ICON_HEART = "M8 13.6C4 10.9 2 8.7 2 6.3a3 3 0 0 1 6-.8 3 3 0 0 1 6 .8c0 2.4-2 4.6-6 7.3Z";
constexpr const char* ICON_COPY = "M6.8 5.4H12.4A1.4 1.4 0 0 1 13.8 6.8V12.4A1.4 1.4 0 0 1 12.4 13.8H6.8A1.4 1.4 0 0 "
                                  "1 5.4 12.4V6.8A1.4 1.4 0 0 1 6.8 5.4ZM3.4 10.6H2.2V2.2h8.4v1.2";
constexpr const char* ICON_OPEN = "M9.4 2.4h4.2v4.2M13.6 2.4L7.6 8.4M11.8 9.4v4.2H2.4V4.2h4.2";
constexpr const char* ICON_COMMIT = "M5 8a3 3 0 1 1 6 0a3 3 0 1 1-6 0ZM1.6 8H5M11 8h3.4";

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
    // what is behind is frosted by the caller before this is drawn
    const float px = scaleF(1.0f);
    const float cardX = (float)scale(MARGIN) - scaleF(6);
    const float cardW = (float)cw - 2 * (float)scale(MARGIN) + scaleF(12);
    const float cardY = (float)scale(52);
    const float left = cardX + scaleF(20);
    const float room = cardW - scaleF(40);
    const float panelX = cardX + scaleF(CARD_INSET);
    const float panelW = cardW - 2 * scaleF(CARD_INSET);
    const float textX = panelX + scaleF(K::PANEL_PAD);
    const float textRight = panelX + panelW - scaleF(K::PANEL_PAD);

    // The two sections, a panel each: its link with what a click on it does, then what it is for
    struct Part {
        const wchar_t* title;
        K::Sign icon;
        const wchar_t* link;
        const wchar_t* place;
        K::Sign actionIcon;
        const wchar_t* action;
        std::vector<const wchar_t*> lines;
    };
    const Part parts[] = {
        {tr(L"BUG REPORTS AND IDEAS"), K::Icon::Discord, L".ravaxx", tr(L"Discord"),
         aboutCopied_ ? K::Sign(K::Icon::Check) : K::Sign(ICON_COPY),
         aboutCopied_ ? tr(L"Copied - Paste it into Discord") : tr(L"Click to copy"),
         {tr(L"Please report wrong readings. Ctrl+Alt+S saves a snapshot to debug\\"),
          tr(L"while the game runs, which makes the issue traceable.")}},
        {tr(L"SUPPORT DEVELOPMENT"), ICON_HEART, L"ko-fi.com/ravaxx", nullptr, ICON_OPEN, tr(L"Click to open"),
         {tr(L"Bedrock is free and will stay free, with no features held back. If you would"),
          tr(L"like to support its development and the server it gets its updates from, a"),
          tr(L"tip jar is available. Entirely optional.")}},
    };

    // Laid out first, as a translated line may take two
    auto lines = [&](const std::vector<const wchar_t*>& words, K::Style style, const Gdiplus::Color& colour,
                     float wide, int& count) {
        std::vector<Sentence> out;
        count = 0;
        for (const wchar_t* line : words) {
            out.push_back(layOut(g, px, {{line, style, colour}}, wide));
            count += out.back().lines;
        }
        return out;
    };
    std::vector<std::vector<Sentence>> texts;
    std::vector<float> partH;
    float high = scaleF(98 + 46);
    for (const Part& part : parts) {
        int count = 0;
        texts.push_back(lines(part.lines, K::Style::Body, COL_TEXT_DIM, textRight - textX, count));
        partH.push_back(scaleF(K::HEAD_H + 1 + 30 + TEXT_LINE * (float)count + 12));
        high += partH.back() + scaleF(PANEL_GAP);
    }
    int legalCount = 0;
    const std::vector<Sentence> legal =
        lines({tr(L"Unofficial. Not made by, endorsed by or affiliated with Cloud Imperium Games."),
               tr(L"It reads the game the way you do: from the screen.")},
              K::Style::Small, COL_TEXT_FAINT, room, legalCount);
    high += scaleF(TEXT_LINE * (float)(legalCount - 2));

    const float cardH = (std::min)(high, (float)ch - (float)scale(104));
    K::panel(g, px, cardX, cardY, cardW, cardH, COL_BG, K::boxInk());
    K::text(g, px * 22 / 13, left, cardY + scaleF(37), L"Bedrock", K::Style::Strong);
    K::text(g, px, cardX + cardW - scaleF(24), cardY + scaleF(34), tr(L"Click anywhere to close"), K::Style::Small,
            COL_TEXT_FAINT, K::Align::Right);
    K::text(g, px, left, cardY + scaleF(57), tr(L"Mining companion for Star Citizen"), K::Style::Body, COL_TEXT_DIM);
    const float facts = K::iconValue(g, px, left, cardY + scaleF(81), K::Icon::Tag,
                                     fill(tr(L"Version {0}"), {BEDROCK_VERSION_W}));
    K::iconValue(g, px, facts + scaleF(16), cardY + scaleF(81), ICON_COMMIT,
                 fill(tr(L"commit {0}"), {BEDROCK_GIT_SHORT_W}));

    float y = cardY + scaleF(98);
    for (size_t i = 0; i < std::size(parts); i++) {
        const Part& part = parts[i];
        K::panel(g, px, panelX, y, panelW, partH[i]);
        const float top = K::panelHead(g, px, panelX, y, panelW, part.icon, part.title).content;
        const float base = top + scaleF(22);
        // (in a phone's picture the words alone: the clipboard and the browser are the PC's)
        const Gdiplus::RectF hit(panelX + scaleF(12), top + scaleF(6), panelW - scaleF(24), scaleF(22));
        if (!phonePainting_ && isHot(hoverMain_, hit)) fillRoundRect(g, hit, scaleF(R_CONTROL), COL_HOVER);
        // Amber and underlined: in this window that is the thing to press
        const float linkEnd = K::text(g, px, textX, base, part.link, K::Style::Strong,
                                      phonePainting_ ? COL_TEXT : COL_ACCENT);
        float actionX = textRight;
        if (!phonePainting_) {
            Gdiplus::SolidBrush underline(COL_ACCENT);
            g.FillRectangle(&underline, textX, std::floor(top + scaleF(25)), linkEnd - textX,
                            (std::max)(1.0f, std::floor(px)));
            actionX -= K::iconValueWidth(g, px, part.action);
            K::iconValue(g, px, actionX, base, part.actionIcon, part.action,
                         i == 0 && aboutCopied_ ? COL_TEXT : COL_TEXT_DIM);
        }
        // "Discord" gives way to a long "Copied" in a translation
        if (part.place && linkEnd + scaleF(20) + K::textWidth(g, px, part.place, K::Style::Small) <= actionX) {
            K::text(g, px, linkEnd + scaleF(12), base, part.place, K::Style::Small, COL_TEXT_DIM);
        }
        if (!phonePainting_) (i == 0 ? aboutDiscordHit_ : aboutKofiHit_) = hit;
        float line = top + scaleF(46);
        for (const Sentence& sentence : texts[i]) {
            drawSentence(g, px, sentence, textX, line, scaleF(TEXT_LINE), textRight - textX);
            line += scaleF(TEXT_LINE * (float)sentence.lines);
        }
        y += partH[i] + scaleF(PANEL_GAP);
    }

    // The disclaimer under the panels
    float line = y + scaleF(17);
    for (const Sentence& sentence : legal) {
        drawSentence(g, px, sentence, left, line, scaleF(TEXT_LINE), room);
        line += scaleF(TEXT_LINE * (float)sentence.lines);
    }
}

void MinerGUI::showBackup(bool on) {
    if (on) closeOtherSheets(backupOpen_);
    backupOpen_ = on;
    if (on) {
        backupOutcome_ = {};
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
