// The Blueprints list: search on top, materials on the left, recipes on
// the right (paintCraftingList).
#include "Cockpit.h"
#include "Lang.h"

namespace SCMiner {

namespace K = cockpit;

namespace {

// One entry of the left column under "All"
struct FilterEntry {
    enum Kind { Material, Heading, Type } kind;
    int index;      // the material, the group or the type
    bool grouped;   // a type under one of the three headings
    float height;   // its row, with the air under a group's last
};

// The left column's entries: every material, most recipes first, or the
// component types under their three groups, then those no group names
std::vector<FilterEntry> filterEntries(bool byComponent, float rowH, float headH, float groupGap) {
    std::vector<FilterEntry> entries;
    if (!byComponent) {
        std::vector<int> mats(CRAFT_MATERIAL_COUNT);
        for (int i = 0; i < CRAFT_MATERIAL_COUNT; i++) mats[i] = i;
        std::sort(mats.begin(), mats.end(), [](int a, int b) {
            if (CRAFT_MATERIALS[a].blueprints != CRAFT_MATERIALS[b].blueprints) {
                return CRAFT_MATERIALS[a].blueprints > CRAFT_MATERIALS[b].blueprints;
            }
            return std::string(CRAFT_MATERIALS[a].name) < std::string(CRAFT_MATERIALS[b].name);
        });
        for (int i : mats) entries.push_back({FilterEntry::Material, i, false, rowH});
        return entries;
    }
    std::vector<bool> placed(CRAFT_TYPE_COUNT, false);
    for (int gi = 0; gi < 3; gi++) {
        const MinerGUI::TypeGroup& group = MinerGUI::typeGroups()[gi];
        entries.push_back({FilterEntry::Heading, gi, false, headH});
        for (int i = 0; i < group.count; i++) {
            for (int t = 0; t < CRAFT_TYPE_COUNT; t++) {
                if (placed[t] || std::string(CRAFT_TYPES[t]) != group.names[i]) continue;
                placed[t] = true;
                entries.push_back({FilterEntry::Type, t, true, rowH});
            }
        }
        entries.back().height += groupGap;
    }
    for (int t = 0; t < CRAFT_TYPE_COUNT; t++) {
        if (!placed[t]) entries.push_back({FilterEntry::Type, t, false, rowH});
    }
    return entries;
}

}  // namespace

// ---- the list: search on top, materials left, recipes right --------------

std::wstring MinerGUI::craftSubtitle(int recipes, int owned, const std::wstring& note, float room,
                                     const std::function<float(const std::wstring&)>& width) {
    const std::wstring count = std::to_wstring(recipes) + tr(L" recipes");
    std::wstring library;
    if (owned > 0) library += L"  \u00B7  " + std::to_wstring(owned) + tr(L" in library");
    if (!note.empty()) library += L"  \u00B7  " + note;
    const std::wstring whole = count + tr(L"  \u00B7  Click one for slots and quality effects") + library;
    if (library.empty() || width(whole) <= room) return whole;
    return count + library;
}

void MinerGUI::paintCraftingList(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font searchFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
    Gdiplus::StringFormat centre;
    centre.SetAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetLineAlignment(Gdiplus::StringAlignmentCenter);

    const float M = (float)scale(MARGIN);
    g.FillRectangle(&accentBrush, M, (float)scale(18), scaleF(8), scaleF(8));
    g.DrawString(tr(L"Blueprints"), -1, &markFont, Gdiplus::PointF(M + scaleF(14), (float)scale(8)), &textBrush);
    // Where the planner button starts, worked out first - with the very font
    // and padding it is drawn with below: the box beside it and the line
    // under the heading both have to stop short of it
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::RectF grindText;
    g.MeasureString(tr(L"Grind Planner"), -1, &buttonFont, Gdiplus::PointF(0, 0), &grindText);
    const float grindLeft = (float)cw - M - grindText.Width - scaleF(32);

    // The boxes that write into the game's own texts (see GameTexts): the
    // marks on the contracts - [BP] on the titles, the blueprints listed, the
    // missing ones blue - and, left of it, the names: class and grade before
    // a component's, tracking signal and size before a missile's. Beside the
    // planner: both are about what to go and get. Drawn the way the recipe's
    // "Mark as owned" is - a quiet button that carries its tick box - so the
    // switches read alike. What the last write said sits under the contracts
    // box, between the buttons and the search, and never further left than
    // it: the heading's line runs there.
    float textsLeft = grindLeft;   // where the contracts box begins
    {
        struct Box {
            const wchar_t* label;
            bool on;
            int hit;
        };
        const Box boxes[2] = {{tr(L"Show them in the game's contracts"), gameTextsOn_, 44},
                              {tr(L"Show class and grade in component names"), gameNamesOn_, 45}};
        const float boxS = scaleF(11), pad = scaleF(10);
        float right = grindLeft - scaleF(10);
        Gdiplus::RectF texts;
        for (int i = 0; i < 2; i++) {
            const Box& one = boxes[i];
            Gdiplus::RectF w;
            g.MeasureString(one.label, -1, &buttonFont, Gdiplus::PointF(0, 0), &w);
            const float bw = pad + boxS + scaleF(7) + w.Width + pad;
            const Gdiplus::RectF b(right - bw, (float)scale(14), bw, scaleF(28));
            const bool hot = isHot(hoverCraft_, b);
            drawButton(g, b, L"", buttonFont, ButtonKind::Secondary, hot, scaleF(R_CONTROL));
            const Gdiplus::RectF box(b.X + pad, b.Y + (b.Height - boxS) / 2.0f, boxS, boxS);
            if (one.on) {
                fillRoundRect(g, box, scaleF(2), COL_ACCENT);
                Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.8f));
                g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(5.5f), box.X + scaleF(4.5f), box.Y + scaleF(8));
                g.DrawLine(&tick, box.X + scaleF(4.5f), box.Y + scaleF(8), box.X + scaleF(8.5f), box.Y + scaleF(3));
            } else {
                strokeRoundRect(g, box, scaleF(2), hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
            }
            Gdiplus::StringFormat middleLeft;
            middleLeft.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            Gdiplus::SolidBrush ink(hot ? COL_TEXT : tint(COL_TEXT, 215));
            g.DrawString(one.label, -1, &buttonFont,
                         Gdiplus::RectF(box.GetRight() + scaleF(7), b.Y, w.Width + pad, b.Height), &middleLeft, &ink);
            craftHits_.push_back({b, one.hit, 0});
            if (i == 0) texts = b;
            right = b.X - scaleF(10);
        }
        textsLeft = texts.X;
        if ((gameTextsOn_ || gameNamesOn_) && !gameTextsNote_.empty()) {
            Gdiplus::StringFormat note;
            note.SetAlignment(Gdiplus::StringAlignmentFar);
            note.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            note.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            const Gdiplus::RectF where(texts.X, texts.GetBottom() + scaleF(2), texts.Width, scaleF(14));
            g.DrawString(shownW(gameTextsNote_).c_str(), -1, &subFont, where, &note, &faintBrush);
        }
    }
    {
        // Under the boxes, on the line of what the last write said, and cut
        // short of that rather than running under it: beside the heading two
        // boxes would leave it too little room. With nothing said there, it
        // runs on to the window's edge.
        const bool noteRight = (gameTextsOn_ || gameNamesOn_) && !gameTextsNote_.empty();
        const float left = M + scaleF(15);
        const float end = noteRight ? textsLeft - scaleF(16) : (float)cw - M;
        const std::wstring sub = craftSubtitle(CRAFT_BLUEPRINT_COUNT, ownedCount(), shownW(ownedNote_), end - left,
                                               [&](const std::wstring& text) {
                                                   Gdiplus::RectF need;
                                                   g.MeasureString(text.c_str(), -1, &subFont, Gdiplus::PointF(0, 0),
                                                                   &need);
                                                   return need.Width;
                                               });
        Gdiplus::StringFormat cut;
        cut.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        cut.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        const Gdiplus::RectF where(left, (float)scale(44), end - left, scaleF(18));
        g.DrawString(sub.c_str(), -1, &subFont, where, &cut, &dimBrush);
    }

    // The way out of "what can I build" and into "what should I go and earn".
    // The window's one primary button, because it is the one thing in this
    // window that opens another, and the eye should find it without looking.
    {
        Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const wchar_t* text = tr(L"Grind Planner");
        Gdiplus::RectF w;
        g.MeasureString(text, -1, &buttonFont, Gdiplus::PointF(0, 0), &w);
        const Gdiplus::RectF box((float)cw - M - w.Width - scaleF(32), (float)scale(14),
                                 w.Width + scaleF(32), scaleF(28));
        drawButton(g, box, text, buttonFont, ButtonKind::Primary, isHot(hoverCraft_, box), scaleF(R_CONTROL));
        craftHits_.push_back({box, 29, 0});
    }

    // The search leads: it is how anyone finds one recipe among 1,600. A
    // hairline at rest, brighter under the pointer, amber once it holds
    // something - the one field on the window, marked the way the main
    // window marks its own.
    {
        const float sy = (float)scale(60);
        Gdiplus::RectF box(M, sy, (float)cw - 2 * M, scaleF(30));
        const bool typed = !craftSearch_.empty();
        fillRoundRect(g, box, scaleF(R_CONTROL), COL_CARD);
        strokeRoundRect(g, box, scaleF(R_CONTROL),
                        typed ? tint(COL_ACCENT, 200) : (isHot(hoverCraft_, box) ? tint(COL_TEXT, 40) : COL_BORDER));
        // A magnifier at the front, drawn, so the box says what it is for
        // before a word is read
        {
            const float cx = M + scaleF(19), cy = sy + scaleF(14), r = scaleF(5);
            Gdiplus::Pen lens(typed ? COL_ACCENT : COL_TEXT_FAINT, scaleF(1.5f));
            lens.SetStartCap(Gdiplus::LineCapRound);
            lens.SetEndCap(Gdiplus::LineCapRound);
            g.DrawEllipse(&lens, cx - r, cy - r, 2 * r, 2 * r);
            g.DrawLine(&lens, cx + r * 0.75f, cy + r * 0.75f, cx + r * 1.65f, cy + r * 1.65f);
        }
        // The caret is there whether or not anything has been typed: an empty
        // box with no caret in it reads as a label, not as somewhere to type.
        const float tx = M + scaleF(34);
        float caretX = tx;
        if (!typed) {
            g.DrawString(tr(L"Type to search - Item, material, outfit or contract, e.g. helmet, aslarite, foxwell"),
                         -1, &searchFont, Gdiplus::PointF(tx + scaleF(8), sy + scaleF(6)), &faintBrush);
        } else {
            const std::u32string& text = craftSearch_.text();
            const std::wstring shown = Chars::toWide(text);
            const Gdiplus::PointF typedAt(tx, sy + scaleF(6));
            // what is marked (Ctrl+A, Shift with an arrow) behind the words
            if (craftSearch_.marked()) {
                drawTypedMark(g, shown, wideAt(text, craftSearch_.markFrom()), wideAt(text, craftSearch_.markTo()),
                              searchFont, typedAt, nullptr, sy + scaleF(6), scaleF(18), box.GetRight() - scaleF(8));
            }
            g.DrawString(shown.c_str(), -1, &searchFont, typedAt, &textBrush);
            // where the caret stands as the line is drawn: after the last
            // letter, or space, while typing on
            caretX = std::round(typedCaretX(g, shown, wideAt(text, craftSearch_.caret()), searchFont, typedAt));
            Gdiplus::RectF hint(M, sy + scaleF(8), (float)cw - 2 * M - scaleF(12), scaleF(16));
            g.DrawString(tr(L"Esc to clear"), -1, &subFont, hint, &rightAlign, &faintBrush);
        }
        if (caretOn_) {
            g.FillRectangle(&accentBrush, caretX, sy + scaleF(7), scaleF(1.5f), scaleF(16));
        }
    }

    const float listTop = (float)scale(102);
    const float leftW = scaleF(196);

    // ---- left: narrow the list by the ore you have, or by the thing you
    // want to build. Two switches, because those are the two questions.
    // Tabs the way every tab in the app is drawn: the words alone, the
    // chosen one in full ink on a short amber rule, both on one hairline.
    {
        Gdiplus::Font tabFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const wchar_t* tabs[2] = {tr(L"By material"), tr(L"By component")};
        hairline(g, M, listTop + scaleF(17), M + leftW);
        float tx = M;
        for (int i = 0; i < 2; i++) {
            const bool on = (craftByComponent_ == (i == 1));
            Gdiplus::RectF tab(tx, listTop - scaleF(4), leftW / 2 - scaleF(2), scaleF(22));
            const bool hot = isHot(hoverCraft_, tab);
            g.DrawString(tabs[i], -1, &tabFont, tab, &centre, (on || hot) ? &textBrush : &dimBrush);
            if (on) {
                Gdiplus::RectF w;
                g.MeasureString(tabs[i], -1, &tabFont, Gdiplus::PointF(0, 0), &w);
                const float lineW = w.Width - scaleF(2);
                fillRoundRect(g, Gdiplus::RectF(tab.X + (tab.Width - lineW) / 2, tab.GetBottom() - scaleF(2),
                                                lineW, scaleF(2)),
                              scaleF(1), COL_ACCENT);
            }
            craftHits_.push_back({tab, 6, i});
            tx += leftW / 2 + scaleF(4);
        }
    }

    // ---- left: the materials or the components; right: the filters over
    // the recipes, or over the shopping list
    craftHint_.clear();
    drawCraftMaterialList(g, listTop + scaleF(22), (float)ch - scaleF(46));
    const std::vector<int> rows = craftRows();
    const float rx = M + scaleF(212), rw = (float)cw - M - rx;
    const float below = drawCraftFilters(g, rx, listTop - scaleF(2), rw, (int)rows.size()) + scaleF(8);
    if (cartOpen_) drawCartMaterials(g, rx, drawCartList(g, rx, below, rw, ch) + scaleF(8), rw, ch);
    else drawCraftRecipes(g, rx, below, rw, ch, rows);

    const float fy = (float)ch - scaleF(24);
    hairline(g, M, fy - scaleF(10), (float)cw - M);
    // Esc alone: every letter is the search's (bf0a95c), B among them
    g.DrawString(cartOpen_ ? tr(L"Click a recipe to open it  \u00B7  Click a material "
                           L"for mining locations  \u00B7  Esc: Close")
                           : tr(L"Click a blueprint for its slots  \u00B7  + adds "
                             L"it to the shopping list  \u00B7  Esc: Close"),
                 -1, &subFont, Gdiplus::PointF(M, fy), &faintBrush);
    Gdiplus::RectF fr(M, fy, (float)cw - 2 * M, scaleF(16));
    std::wstring src = tr(L"Game data  \u00B7  ") + toW(CRAFT_DATA_VERSION);
    g.DrawString(src.c_str(), -1, &subFont, fr, &rightAlign, &faintBrush);
    // the info mark's card lies over everything
    if (!craftHint_.empty()) drawCraftHintCard(g, craftHintAt_, craftHint_, cw, ch);
}

// ---- the left column ----------------------------------------------------

// One panel: "All", then the materials, or the component types under their
// groups; the pick is raised and marked, its count in amber
void MinerGUI::drawCraftMaterialList(Gdiplus::Graphics& g, float top, float bottom) {
    const float px = scaleF(1.0f);
    const float x = (float)scale(MARGIN), w = scaleF(196);
    const float allH = scaleF(26), rowH = scaleF(19);
    K::panel(g, px, x, top, w, bottom - top);

    auto row = [&](float y, float h, const std::wstring& name, int kind, int index, bool chosen, int count,
                   const Gdiplus::Color* dot) {
        const Gdiplus::RectF at(x, y, w, h);
        const bool hot = isHot(hoverCraft_, at), narrows = chosen && index >= 0;
        // amber means narrowed: "All" chosen is raised without the mark
        if (chosen || hot) {
            K::rowGround(g, px, x, y, w, h, narrows ? K::RowKind::Selected : K::RowKind::Hovered);
        }
        const float mid = y + h / 2.0f, base = std::round(mid + 4.5f * px);
        if (dot) {
            Gdiplus::SolidBrush brush(*dot);
            g.FillEllipse(&brush, x + scaleF(10), mid - scaleF(3), scaleF(6), scaleF(6));
        }
        const std::wstring number = std::to_wstring(count);
        const float right = x + w - scaleF(10);
        K::text(g, px, right, base, number, K::Style::Count, narrows ? COL_ACCENT : COL_TEXT_DIM, K::Align::Right);
        const float nx = x + scaleF(24);
        const float room = right - K::textWidth(g, px, number, K::Style::Count) - scaleF(8) - nx;
        K::text(g, px, nx, base, K::cut(g, px, name, K::Style::Body, room), K::Style::Body);
        craftHits_.push_back({at, kind, index});
    };

    float y = top;
    if (!craftByComponent_) {
        row(y, allH, tr(L"All materials"), 0, -1, craftMaterial_ < 0, CRAFT_BLUEPRINT_COUNT, nullptr);
    } else {
        row(y, allH, tr(L"All components"), 7, -1, craftType_ < 0 && craftGroup_ < 0, CRAFT_BLUEPRINT_COUNT,
            nullptr);
    }
    drawCraftCutCorner(g, x, top);
    y += allH;

    // Under "All" the materials, or the component types under their three
    // groups. Where the column is shorter than the list the wheel walks it
    // (craftFilterScroll_) and a bar beside it shows where.
    const std::vector<FilterEntry> entries = filterEntries(craftByComponent_, rowH, scaleF(19), scaleF(4));
    const float first_y = y;
    const float room = bottom - scaleF(2) - first_y;
    // how many fit from `first` on, never a heading last with none of its rows
    auto fitFrom = [&](int first) {
        float h = 0;
        int n = 0;
        for (int i = first; i < (int)entries.size() && h + entries[(size_t)i].height <= room; i++, n++) {
            h += entries[(size_t)i].height;
        }
        if (n > 1 && entries[(size_t)(first + n - 1)].kind == FilterEntry::Heading) n--;
        return n;
    };
    int lastFirst = 0;   // the first entry in view with the list's end in view
    while (lastFirst < (int)entries.size() && lastFirst + fitFrom(lastFirst) < (int)entries.size()) lastFirst++;
    craftFilterScroll_ = std::clamp(craftFilterScroll_, 0, lastFirst);
    const int first = craftFilterScroll_;
    const int shown = entries.empty() ? 0 : fitFrom(first);
    craftFilterList_ = Gdiplus::RectF(0, first_y, x + w + scaleF(9), room);
    std::vector<int> perType(CRAFT_TYPE_COUNT, 0);   // how many recipes each type has, counted once
    if (craftByComponent_) {
        for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) perType[CRAFT_BLUEPRINTS[b].type]++;
    }
    for (int e = first; e < first + shown; e++) {
        const FilterEntry& entry = entries[(size_t)e];
        K::rowRule(g, px, x, y, w);
        if (entry.kind == FilterEntry::Material) {
            const Gdiplus::Color dot = getMineralColor(CRAFT_MATERIALS[entry.index].name);
            row(y, rowH, toW(CRAFT_MATERIALS[entry.index].name), 0, entry.index, craftMaterial_ == entry.index,
                CRAFT_MATERIALS[entry.index].blueprints, &dot);
        } else if (entry.kind == FilterEntry::Heading) {
            // The heading is a filter of its own: the whole group at once,
            // which is the only way to ask for "armour" rather than "helmets"
            const int gi = entry.index;
            int inGroup = 0;
            for (int t = 0; t < CRAFT_TYPE_COUNT; t++) {
                if (typeInGroup(t, gi)) inGroup += perType[t];
            }
            const bool on = (craftGroup_ == gi);
            const Gdiplus::RectF head(x, y, w, scaleF(19));
            const bool hot = isHot(hoverCraft_, head);
            if (on || hot) {
                K::rowGround(g, px, x, y, w, head.Height, on ? K::RowKind::Selected : K::RowKind::Hovered);
            }
            K::groupLabel(g, px, x + scaleF(10), y + scaleF(13), tr(typeGroups()[gi].title));
            K::text(g, px, x + w - scaleF(10), y + scaleF(13), std::to_wstring(inGroup), K::Style::Count,
                    on ? COL_ACCENT : COL_TEXT_FAINT, K::Align::Right);
            craftHits_.push_back({head, 24, gi});
        } else {
            // "Helmet (Armor)" reads better as plain "Helmet" under a
            // heading that already says Armor
            const int t = entry.index;
            std::string plain = CRAFT_TYPES[t];
            const size_t bracket = plain.find(" (");
            if (entry.grouped && bracket != std::string::npos) plain = plain.substr(0, bracket);
            row(y, rowH, toW(plain), 7, t, craftType_ == t, perType[t], nullptr);
        }
        y += entry.height;
    }
    if (lastFirst > 0) {
        const float thumb = (std::max)(scaleF(28), room * (float)shown / (float)entries.size());
        scrollBar(g, Gdiplus::RectF(x + w + scaleF(4), first_y, scaleF(3), room),
                  (room - thumb) * (float)first / (float)lastFirst, thumb);
    }
}

// A row ground is a rectangle: the panel's cut top left corner is taken out
// of it again, and its outline redrawn
void MinerGUI::drawCraftCutCorner(Gdiplus::Graphics& g, float x, float y) {
    const float cut = std::round(K::PANEL_CUT * scaleF(1.0f));
    const float left = std::round(x), top = std::round(y);
    Gdiplus::GraphicsPath corner;
    corner.AddLine(left, top, left + cut, top);
    corner.AddLine(left + cut, top, left, top + cut);
    corner.CloseFigure();
    Gdiplus::SolidBrush ground(COL_BG);
    g.FillPath(&ground, &corner);
    Gdiplus::Pen edge(K::lineInk(), 1.0f);
    g.DrawLine(&edge, left + 0.5f, top + cut + 0.5f, left + cut + 0.5f, top + 0.5f);
}

// ---- the filters --------------------------------------------------------

// A translated piece of a heading without the separator it was joined with
std::wstring MinerGUI::craftWords(const std::wstring& text) {
    const wchar_t* separators = L" \u00B7";
    const size_t from = text.find_first_not_of(separators);
    if (from == std::wstring::npos) return L"";
    return text.substr(from, text.find_last_not_of(separators) - from + 1);
}

// The head (what the list is built with, how many, sorted how) and the grid
// of filters under it. Gives back the panel's bottom.
float MinerGUI::drawCraftFilters(Gdiplus::Graphics& g, float x, float top, float w, int count) {
    const float px = scaleF(1.0f);
    const float inner = x + w - scaleF(16);

    // Offered from what the current selection actually contains, so a group
    // never shows a grade or a size that would empty the list, and a group
    // with nothing to choose between is not there - and a new pick on the
    // left lets go of a filter it no longer draws (craftFiltersKept). Two
    // columns of segmented controls, each column's labels right-aligned in
    // one slot, and a third column against the right edge:
    //   LIBRARY  GRADE                 Shopping list
    //   SIZE     SYSTEM                Has contract
    //   CLASS, across both columns     FROM
    // The two columns are as wide as their widest group over every
    // blueprint, so they stay put while the list is cut down.
    static const CraftOffer every = craftOffer(-1, -1, -1);
    const CraftOffer offer = craftOffer(craftMaterial_, craftType_, craftGroup_);
    using Outfit = CraftOffer::Outfit;
    std::vector<Outfit> factions = offer.factions;
    // A faction that is picked but no longer in the selection still gets
    // a button, or there would be no way back out of it
    for (const auto& picked : craftFactions_) {
        if (std::find_if(factions.begin(), factions.end(),
                         [&](const Outfit& f) { return f.name == picked; }) == factions.end()) {
            factions.push_back({picked, 0});
        }
    }

    // A group: its segments' words, what a click on each sets, the chosen one
    struct Group {
        std::vector<std::wstring> words;
        std::vector<int> values;
        int on = 0;
        void add(const std::wstring& word, bool chosen, int value) {
            if (chosen) on = (int)words.size();
            words.push_back(word);
            values.push_back(value);
        }
    };
    Group library;
    library.add(tr(L"All"), craftOwned_ == 0, 0);
    library.add(std::to_wstring(ownedCount()) + tr(L" owned"), craftOwned_ == 1, 1);
    library.add(tr(L"Missing"), craftOwned_ == 2, 2);
    auto gradeGroup = [&](const std::vector<char>& list) {
        Group one;
        one.add(tr(L"Any"), craftGrade_ == 0, 0);
        for (char gr : list) one.add(std::wstring(1, (wchar_t)gr), craftGrade_ == gr, (int)gr);
        return one;
    };
    auto sizeGroup = [&](const std::vector<int>& list) {
        Group one;
        one.add(tr(L"Any"), craftSize_ < 0, -1);
        for (int sz : list) one.add(std::to_wstring(sz), craftSize_ == sz, sz);
        return one;
    };
    auto classGroup = [&](const std::vector<int>& list) {
        Group one;
        one.add(tr(L"Any"), craftClass_ < 0, -1);
        for (int cl : list) one.add(toW(CRAFT_CLASSES[cl]), craftClass_ == cl, cl);
        return one;
    };
    auto systemGroup = [&](unsigned mask) {
        Group one;
        one.add(tr(L"Any"), craftSystem_ == 0, 0);
        for (int i = 0; i < 3; i++) {
            if (!(mask & (1u << i)) && craftSystem_ != i + 1) continue;
            one.add(CRAFT_SYSTEM_NAMES[i + 1], craftSystem_ == i + 1, i + 1);
        }
        return one;
    };
    const bool manySystems = offer.systems && (offer.systems & (offer.systems - 1));
    const bool showSystem = manySystems || craftSystem_ > 0;
    const bool showFrom = factions.size() > 1 || !craftFactions_.empty();
    // Whether a contract hands it out: one switch and no heading, because
    // "any" is simply it being off
    const bool showContract = offer.drawsContract();

    // ---- where the columns stand
    auto labelWidth = [&](const wchar_t* word) { return K::textWidth(g, px, K::caps(word), K::Style::Label); };
    auto groupWidth = [&](const Group& one) { return K::segmentedWidth(g, px, one.words); };
    const float labelGap = scaleF(8), columnGap = scaleF(8);
    const float slot1 = (std::max)({labelWidth(tr(L"LIBRARY")), labelWidth(tr(L"SIZE")), labelWidth(tr(L"CLASS"))});
    const float slot2 = (std::max)(labelWidth(tr(L"GRADE")), labelWidth(tr(L"SYSTEM")));
    const float x1 = x + scaleF(16) + slot1 + labelGap;
    const float col1 = (std::max)(groupWidth(library), groupWidth(sizeGroup(every.sizes)));
    const float slot2X = x1 + col1 + columnGap;
    const float x2 = slot2X + slot2 + labelGap;
    const int inCart = cartTotal();
    const std::wstring listWord = tr(L"Shopping list"), contractWord = tr(L"Has contract");
    const float listW = K::buttonWidth(g, px, listWord, {.icon = K::Icon::Cart, .count = 1});
    const float contractW = K::buttonWidth(g, px, contractWord, {.check = false});
    // In a wordy language the two buttons would run into the columns: they
    // then get a row of their own under the grid
    const bool ownRow = x2 + groupWidth(gradeGroup(every.grades)) + columnGap > inner - listW ||
                        x2 + groupWidth(systemGroup(7u)) + columnGap > inner - contractW;

    // ---- the rows, then the panel under them, then what is on it
    const bool secondRow = offer.drawsSizes() || showSystem || (showContract && !ownRow);
    const bool thirdRow = !offer.classes.empty() || showFrom;
    const float rowStep = scaleF(28);
    const float mid1 = top + scaleF(48);
    const float mid2 = mid1 + (secondRow ? rowStep : 0.0f);
    const float mid3 = mid2 + (thirdRow ? rowStep : 0.0f);
    const float midOwn = ownRow ? mid3 + rowStep : mid3;

    // The outfits, once asked for: under the grid, as many lines as they take
    std::vector<Gdiplus::RectF> picks;
    float bottom = midOwn + scaleF(20);
    if (showFrom && craftFactionPick_) {
        float at = x + scaleF(16), mid = midOwn + rowStep;
        for (const auto& outfit : factions) {
            const float wide = K::buttonWidth(g, px, toW(outfit.name));
            if (at > x + scaleF(16) && at + wide > inner) {
                at = x + scaleF(16);
                mid += rowStep;
            }
            picks.push_back(Gdiplus::RectF(at, mid, wide, 0));
            at += wide + scaleF(4);
            bottom = mid + scaleF(20);
        }
    }
    K::panel(g, px, x, top, w, bottom - top);

    // ---- the head: what the list is built with, or the type it shows
    std::wstring title = tr(L"EVERY BLUEPRINT"), sub;
    if (craftMaterial_ >= 0 && craftType_ >= 0) {
        title = toW(CRAFT_TYPES[craftType_]);
        sub = craftWords(tr(L"  \u00B7  WITH ")) + L" " + toW(CRAFT_MATERIALS[craftMaterial_].name);
    } else if (craftMaterial_ >= 0) {
        title = craftWords(tr(L"BUILT WITH  \u00B7  "));
        sub = toW(CRAFT_MATERIALS[craftMaterial_].name);
    } else if (craftType_ >= 0) {
        title = toW(CRAFT_TYPES[craftType_]);
    }
    // the filters that are lit say themselves; FROM shows only a number, so
    // the outfits are named here
    std::wstring number = std::to_wstring(count) + tr(L" of ") + std::to_wstring(CRAFT_BLUEPRINT_COUNT);
    for (size_t i = 0; i < craftFactions_.size(); i++) {
        number += (i == 0 ? std::wstring(tr(L"  \u00B7  from ")) : std::wstring(L", "));
        number += toW(craftFactions_[i]);
    }
    number = K::cut(g, px, number, K::Style::Value, w * 0.45f);
    const K::Head head = K::panelHead(g, px, x, top, w, K::Icon::Filter, title, {.sub = sub, .right = number});
    if (craftMaterial_ >= 0) {
        const std::wstring lowest = craftWords(tr(L"  \u00B7  Lowest first"));
        const float at = head.room.GetRight() - K::iconValueWidth(g, px, lowest) - scaleF(4);
        if (at >= head.room.X) K::iconValue(g, px, at, top + scaleF(21), K::Icon::Sort, lowest);
    }

    // ---- the grid
    auto label = [&](const wchar_t* word, float xr, float mid) {
        K::text(g, px, xr, std::round(mid + 3.5f * px), K::caps(word), K::Style::Label, COL_TEXT_FAINT,
                K::Align::Right);
    };
    auto drawGroup = [&](const Group& one, float at, float mid, int kind) {
        const K::SegmentPlaces places =
            K::segmented(g, px, at, mid, one.words, {.on = {one.on}, .hover = hoverCraft_});
        for (size_t i = 0; i < places.segments.size(); i++) {
            craftHits_.push_back({places.segments[i], kind, one.values[i]});
        }
    };
    // The library first: what you have, what you still need
    label(tr(L"LIBRARY"), x1 - labelGap, mid1);
    drawGroup(library, x1, mid1, 16);
    if (!offer.grades.empty()) {
        label(tr(L"GRADE"), x2 - labelGap, mid1);
        drawGroup(gradeGroup(offer.grades), x2, mid1, 8);
    }
    // The shopping list keeps the right-hand end of its row, so the number in
    // it does not shove the filters about as things go on and off the list
    const float listMid = ownRow ? midOwn : mid1;
    craftHits_.push_back({drawCartButton(g, inner, listMid, listW, inCart), 22, 0});
    if (offer.drawsSizes()) {
        label(tr(L"SIZE"), x1 - labelGap, mid2);
        drawGroup(sizeGroup(offer.sizes), x1, mid2, 9);
    }
    if (showSystem) {
        label(tr(L"SYSTEM"), x2 - labelGap, mid2);
        drawGroup(systemGroup(offer.systems), x2, mid2, 26);
    }
    if (showContract) {
        const float xr = ownRow ? inner - listW - scaleF(8) : inner;
        const Gdiplus::RectF box = K::button(g, px, xr, ownRow ? midOwn : mid2, contractWord,
                                             {.check = craftContract_ == 1, .hover = hoverCraft_});
        craftHits_.push_back({box, 18, craftContract_ == 1 ? 0 : 1});
    }
    if (!offer.classes.empty()) {
        label(tr(L"CLASS"), x1 - labelGap, mid3);
        drawGroup(classGroup(offer.classes), x1, mid3, 10);
    }
    factionHits_.clear();
    if (showFrom) {
        // Two segments, and the twenty-odd factions themselves only when they
        // are asked for. How many are picked is on the second segment, so a
        // closed list never hides that the view is narrowed
        std::wstring pick = tr(L"Select faction");
        if (!craftFactions_.empty()) pick += L"  \u00B7  " + std::to_wstring((int)craftFactions_.size());
        const K::SegmentPlaces from = K::segmented(
            g, px, inner, mid3, {tr(L"Any"), pick},
            {.on = {craftFactions_.empty() ? 0 : 1}, .chevronAt = 1, .open = craftFactionPick_,
             .align = K::Align::Right, .hover = hoverCraft_});
        // with many outfits picked the segment grows: its label gives way
        const float classEnd = offer.classes.empty() ? x1 : x1 + groupWidth(classGroup(offer.classes));
        if (from.box.X - labelGap - labelWidth(tr(L"FROM")) >= classEnd + columnGap) {
            label(tr(L"FROM"), from.box.X - labelGap, mid3);
        }
        craftHits_.push_back({from.segments[0], 27, -1});
        craftHits_.push_back({from.segments[1], 28, craftFactionPick_ ? 0 : 1});
    }
    for (size_t i = 0; i < picks.size(); i++) {
        const auto& outfit = factions[i];
        const bool on = std::find(craftFactions_.begin(), craftFactions_.end(), outfit.name) != craftFactions_.end();
        const Gdiplus::RectF box = K::button(g, px, picks[i].GetRight(), picks[i].Y, toW(outfit.name),
                                             {.on = on, .hover = hoverCraft_});
        craftHits_.push_back({box, 27, (int)factionHits_.size()});
        factionHits_.push_back(outfit.name);
    }
    return bottom;
}

// The trolley button. Open, it is on with its count; closed with things on
// the list it keeps the count as an amber badge
Gdiplus::RectF MinerGUI::drawCartButton(Gdiplus::Graphics& g, float xr, float mid, float wide, int inCart) {
    const float px = scaleF(1.0f);
    const std::wstring word = tr(L"Shopping list");
    if (cartOpen_) {
        return K::button(g, px, xr, mid, word,
                         {.icon = K::Icon::Cart, .on = true, .count = inCart > 0 ? inCart : -1, .hover = hoverCraft_});
    }
    if (inCart <= 0) return K::button(g, px, xr, mid, word, {.icon = K::Icon::Cart, .hover = hoverCraft_});
    const Gdiplus::RectF r =
        K::button(g, px, xr, mid, word, {.w = wide, .icon = K::Icon::Cart, .hover = hoverCraft_});
    const float cx = r.GetRight() - scaleF(15), radius = scaleF(8);
    Gdiplus::SolidBrush badge(COL_ACCENT);
    g.FillEllipse(&badge, cx - radius, mid - radius, 2 * radius, 2 * radius);
    K::text(g, px, cx, std::round(mid + 4.0f * px), std::to_wstring(inCart), K::Style::Count, inkOn(COL_ACCENT),
            K::Align::Centre);
    return r;
}

// ---- the recipes --------------------------------------------------------

// A recipe row's right side, from the panel's right edge: the stepper's room
// is kept in every row, the two figure columns end left of it
MinerGUI::CraftColumns MinerGUI::craftColumns(float right, float s) {
    CraftColumns c;
    c.actions = right - 12.0f * s;
    c.stepper = c.actions - 88.0f * s;
    c.contracts = c.stepper - 12.0f * s;
    c.time = c.contracts - 76.0f * s;
    return c;
}

void MinerGUI::drawCraftRecipes(Gdiplus::Graphics& g, float x, float top, float w, int ch,
                                const std::vector<int>& rows) {
    const float px = scaleF(1.0f);
    const float browH = scaleF(33);
    // head and column labels above the rows, the "Showing" line under them
    const float rowsTop = top + std::round(K::HEAD_H * px) + 1.0f + std::round(K::LABEL_ROW * px);
    const int fit = (std::max)(1, (int)(((float)ch - scaleF(53) - rowsTop) / browH));
    if (craftScroll_ > (int)rows.size() - fit) craftScroll_ = (int)rows.size() - fit;
    if (craftScroll_ < 0) craftScroll_ = 0;
    const int shown = (std::min)(fit, (int)rows.size() - craftScroll_);

    K::panel(g, px, x, top, w, rowsTop - top + (std::max)(shown, 2) * browH);
    const K::Head head = K::panelHead(g, px, x, top, w, K::Icon::Document, tr(L"Recipes"));
    const CraftColumns col = craftColumns(x + w, px);
    float ry = K::columnLabels(g, px, head.content,
                               {{col.time, tr(L"Craft time"), K::Align::Right},
                                {col.contracts, tr(L"Contracts"), K::Align::Right}});
    if (rows.empty()) {
        // Esc takes the search first and the filters after it, so the
        // sentence names whichever of the two it is going to clear
        const wchar_t* why = craftSearch_.empty() ? tr(L"No results for these filters. Esc to clear.")
                                                  : tr(L"No results. Esc to clear the search.");
        K::text(g, px, x + w / 2.0f, ry + browH, why, K::Style::Body, COL_TEXT_DIM, K::Align::Centre);
        return;
    }
    for (int i = 0; i < shown; i++) {
        if (i > 0) K::rowRule(g, px, x, ry, w);
        drawCraftRecipeRow(g, rows[(size_t)(craftScroll_ + i)], x, ry, w);
        ry += browH;
    }
    if ((int)rows.size() > fit) {
        std::wstring more = tr(L"Showing ") + std::to_wstring(craftScroll_ + 1) + L"\u2013" +
                            std::to_wstring(craftScroll_ + shown) + tr(L"  \u00B7  Scroll with mouse wheel");
        K::text(g, px, x + w, (float)ch - scaleF(43), more, K::Style::Small, COL_TEXT_FAINT, K::Align::Right);
    }
}

void MinerGUI::drawCraftRecipeRow(Gdiplus::Graphics& g, int index, float x, float y, float w) {
    const float px = scaleF(1.0f);
    const CraftBlueprint& bp = CRAFT_BLUEPRINTS[index];
    const Gdiplus::RectF row(x, y, w, scaleF(33));
    const bool hot = isHot(hoverCraft_, row);
    if (hot) K::rowGround(g, px, x, y, w, row.Height, K::RowKind::Hovered);
    const CraftColumns col = craftColumns(x + w, px);

    // A tick box first: filled when the library has it, empty when not, so
    // the list reads as the checklist it is. A click on it ticks or unticks
    // the blueprint, a click anywhere else in the row opens it
    const Gdiplus::RectF tickHit(x, y, scaleF(30), row.Height);
    craftHits_.push_back({tickHit, 17, index});
    K::checkbox(g, px, x + scaleF(14), y + scaleF(5), isOwned(index), COL_ACCENT,
                {.hover = isHot(hoverCraft_, tickHit)});

    // the name, then what the bench calls the thing: type, size, grade, class
    const float left = x + scaleF(32), base = y + scaleF(15);
    const float lineEnd = col.time - scaleF(72);
    float at = K::text(g, px, left, base, K::cut(g, px, toW(bp.name), K::Style::Strong, lineEnd - left),
                       K::Style::Strong);
    auto fact = [&](const std::wstring& word, K::Style style, const Gdiplus::Color& ink, float gap) {
        const float room = lineEnd - at - gap * px;
        if (K::textWidth(g, px, word, style) <= room) {
            at = K::text(g, px, at + gap * px, base, word, style, ink);
        }
    };
    fact(toW(CRAFT_TYPES[bp.type]), K::Style::Small, COL_TEXT_FAINT, 10);
    if (bp.size >= 0) fact(craftWords(tr(L"  S")) + std::to_wstring(bp.size), K::Style::Count, COL_TEXT_DIM, 8);
    if (bp.grade) fact(std::wstring(1, (wchar_t)bp.grade), K::Style::Count, COL_TEXT_DIM, 6);
    if (bp.itemClass >= 0) fact(toW(CRAFT_CLASSES[bp.itemClass]), K::Style::Small, COL_TEXT_FAINT, 8);
    if (bp.knownFromStart) fact(tr(L"Known from start"), K::Style::Small, COL_GREEN, 10);

    std::wstring time;
    if (bp.seconds >= 3600) time = std::to_wstring(bp.seconds / 3600) + tr(L" h ") +
                                   std::to_wstring((bp.seconds % 3600) / 60) + tr(L" min");
    else if (bp.seconds >= 60) time = std::to_wstring(bp.seconds / 60) + tr(L" min");
    else time = std::to_wstring(bp.seconds) + tr(L" s");
    const float figure = y + scaleF(22);
    K::text(g, px, col.time, figure, time, K::Style::Value, COL_TEXT, K::Align::Right);
    if (bp.missions) {
        K::text(g, px, col.contracts, figure, std::to_wstring(bp.missions), K::Style::Value, COL_TEXT_DIM,
                K::Align::Right);
    }

    // what goes in, the picked material in full ink behind a bar of its colour
    std::vector<std::wstring> words;
    std::vector<bool> mine;
    float total = 0.0f;
    for (int s = 0; s < bp.count; s++) {
        const CraftSlot& in = CRAFT_SLOTS[bp.first + s];
        std::wstring t = toW(CRAFT_MATERIALS[in.material].name) + L" ";
        if (in.scu > 0) {
            std::wstringstream v;
            v << std::fixed << std::setprecision(in.scu < 1.0f ? 2 : 1) << in.scu << tr(L" SCU");
            t += v.str();
        } else {
            t += L"\u00D7" + std::to_wstring(in.units);
        }
        words.push_back(t);
        mine.push_back(craftMaterial_ >= 0 && in.material == craftMaterial_);
        total += K::textWidth(g, px, t, K::Style::Small) + (mine.back() ? scaleF(6) : 0.0f);
    }
    // up to the time column; a long recipe stands closer before it is cut
    const float end = col.time - scaleF(52);
    const float gap = left + total + scaleF(14) * (float)(words.size() - 1) <= end ? scaleF(14) : scaleF(8);
    float mx = left;
    for (size_t s = 0; s < words.size(); s++) {
        const CraftSlot& in = CRAFT_SLOTS[bp.first + (int)s];
        const Gdiplus::Color own = getMineralColor(CRAFT_MATERIALS[in.material].name);
        if (mine[s]) {
            Gdiplus::SolidBrush bar(own);
            g.FillRectangle(&bar, mx, y + scaleF(19), scaleF(2), scaleF(11));
            mx += scaleF(6);
        }
        const std::wstring shown = K::cut(g, px, words[s], K::Style::Small, end - mx);
        if (shown.empty()) break;
        mx = K::text(g, px, mx, y + scaleF(29), shown, K::Style::Small,
                     mine[s] ? COL_TEXT : Gdiplus::Color(190, own.GetR(), own.GetG(), own.GetB())) +
             gap;
    }

    // How many of this you mean to build: the plus on every row, the stepper
    // once there is a number
    const float mid = y + scaleF(16.5f);
    const int have = cartCountOf(index);
    if (have > 0) {
        const K::StepperPlaces step =
            K::stepper(g, px, col.actions, mid, L"\u00D7" + std::to_wstring(have), L"", hoverCraft_);
        craftHits_.push_back({step.less, 20, index});
        craftHits_.push_back({step.more, 21, index});
    } else {
        craftHits_.push_back({K::iconButton(g, px, col.actions, mid, K::Icon::Plus, {.hover = hoverCraft_}), 21,
                              index});
    }

    // Last, so the buttons above are asked about first: the row itself covers
    // them, and whichever hit is found first is the one that acts
    craftHits_.push_back({row, 1, index});
}

// ---- the shopping list, where the recipes would be ----------------------

float MinerGUI::drawCartList(Gdiplus::Graphics& g, float x, float top, float w, int ch) {
    const float px = scaleF(1.0f);
    const float headH = std::round(K::HEAD_H * px) + 1.0f, lineH = scaleF(32);
    const float half = (float)ch - scaleF(48) - top - scaleF(28);
    const int room = (std::max)(1, (int)(half * 0.45f / scaleF(30)));
    const int listed = (std::min)((int)cart_.size(), room);
    const bool more = (int)cart_.size() > room;
    const float body = cart_.empty() ? scaleF(56)
                                     : (float)listed * lineH + (more ? scaleF(22) : 0.0f) + scaleF(3);
    K::panel(g, px, x, top, w, headH + body);
    const K::Head head = K::panelHead(g, px, x, top, w, K::Icon::Cart, tr(L"SHOPPING LIST"));
    const int n = cartTotal();
    const std::wstring sub = std::to_wstring(n) + (n == 1 ? tr(L" item from ") : tr(L" items from ")) +
                             std::to_wstring((int)cart_.size()) +
                             (cart_.size() == 1 ? tr(L" recipe") : tr(L" recipes"));
    const float actions = x + w - scaleF(12);
    float right = x + w - scaleF(16);
    if (!cart_.empty()) {
        // it throws the whole list away in one click
        const Gdiplus::RectF clear =
            K::button(g, px, actions, top + scaleF(16.5f), tr(L"Clear all"), {.hover = hoverCraft_});
        craftHits_.push_back({clear, 25, 0});
        right = clear.X - scaleF(14);
    }
    K::text(g, px, right, top + scaleF(21), sub, K::Style::Small, COL_TEXT_DIM, K::Align::Right);

    float y = head.content;
    if (cart_.empty()) {
        Gdiplus::Font rowFont = K::font(K::Style::Body, px);
        Gdiplus::StringFormat centre;
        centre.SetAlignment(Gdiplus::StringAlignmentCenter);
        centre.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::SolidBrush dim(COL_TEXT_DIM);
        g.DrawString(tr(L"List is empty. Add recipes with the + on the right of "
                        L"a recipe, or with Add to list inside an open recipe."),
                     -1, &rowFont, Gdiplus::RectF(x + scaleF(16), y, w - scaleF(32), body), &centre, &dim);
        return top + headH + body;
    }
    for (int i = 0; i < (int)cart_.size() && i < room; i++) {
        const CartLine& line = cart_[i];
        if (line.blueprint < 0 || line.blueprint >= CRAFT_BLUEPRINT_COUNT) continue;
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[line.blueprint];
        const Gdiplus::RectF row(x, y, w, lineH);
        if (i > 0) K::rowRule(g, px, x, y, w);
        if (isHot(hoverCraft_, row)) K::rowGround(g, px, x, y + 1.0f, w, lineH - 1.0f, K::RowKind::Hovered);
        const float base = y + scaleF(20.5f);
        const float end = actions - scaleF(100);
        float at = x + scaleF(16);
        at = K::text(g, px, at, base, K::cut(g, px, toW(bp.name), K::Style::Strong, end - at), K::Style::Strong);
        at = K::text(g, px, at + scaleF(10), base,
                     K::cut(g, px, toW(CRAFT_TYPES[bp.type]), K::Style::Small, end - at - scaleF(10)),
                     K::Style::Small, COL_TEXT_FAINT);
        if (bp.size >= 0 && at + scaleF(24) <= end) {
            K::text(g, px, at + scaleF(8), base, craftWords(tr(L"  S")) + std::to_wstring(bp.size),
                    K::Style::Count, COL_TEXT_DIM);
        }
        const K::StepperPlaces step = K::stepper(g, px, actions, y + scaleF(16),
                                                 L"\u00D7" + std::to_wstring(line.count), L"", hoverCraft_);
        craftHits_.push_back({step.less, 20, line.blueprint});
        craftHits_.push_back({step.more, 21, line.blueprint});
        craftHits_.push_back({row, 1, line.blueprint});
        y += lineH;
    }
    if (more) {
        K::text(g, px, x + scaleF(16), y + scaleF(15),
                L"+" + std::to_wstring((int)cart_.size() - room) + tr(L" more on the list"), K::Style::Small,
                COL_TEXT_FAINT);
    }
    return top + headH + body;
}

// A total with its unit apart: "2 h 14 min" is the figure "2 h 14" and MIN
std::pair<std::wstring, std::wstring> MinerGUI::craftFigure(const std::wstring& words) {
    const size_t space = words.find_last_of(L' ');
    if (space == std::wstring::npos) return {words, L""};
    return {words.substr(0, space), words.substr(space + 1)};
}

// What the list comes to in material, refined where and how it is picked
void MinerGUI::drawCartMaterials(Gdiplus::Graphics& g, float x, float top, float w, int ch) {
    if (cart_.empty()) return;
    const float px = scaleF(1.0f);
    const float inset = x + scaleF(16), inner = x + w - scaleF(16);

    // The station and whether it publishes cost and time factors of its own.
    // Both are wanted twice: for the two pickers, and in the table, where a
    // figure that leans on an assumed 1.0 has to say so.
    const int stIndex = std::clamp(cartStation_, 0, REFINERY_COUNT - 1);
    const bool stationPriced = STATION_FULL[stIndex];

    int seconds = 0;
    std::vector<double> scu(CRAFT_MATERIAL_COUNT, 0.0);
    std::vector<int> units(CRAFT_MATERIAL_COUNT, 0), minQ(CRAFT_MATERIAL_COUNT, 0);
    for (const auto& line : cart_) {
        if (line.blueprint < 0 || line.blueprint >= CRAFT_BLUEPRINT_COUNT) continue;
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[line.blueprint];
        seconds += (int)bp.seconds * line.count;
        for (int s = 0; s < bp.count; s++) {
            const CraftSlot& in = CRAFT_SLOTS[bp.first + s];
            if (in.scu > 0) scu[in.material] += (double)in.scu * line.count;
            else units[in.material] += (int)in.units * line.count;
            minQ[in.material] = (std::max)(minQ[in.material], (int)in.minQuality);
        }
    }
    std::vector<int> order;
    for (int m = 0; m < CRAFT_MATERIAL_COUNT; m++) {
        if (scu[m] > 0.0 || units[m] > 0) order.push_back(m);
    }
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        if (scu[a] != scu[b]) return scu[a] > scu[b];
        return units[a] > units[b];
    });
    // What has to come out of the rock for one material, in SCU; nothing
    // where no refinery profile knows the ore
    auto rawOf = [&](int m) {
        const int ore = refineryIndexOfCraftMaterial(m);
        if (ore < 0 || scu[m] <= 0.0) return 0.0;
        return (double)(oreNeeded((float)(scu[m] * CSCU_PER_SCU), stIndex, ore, refineryMethod_) / CSCU_PER_SCU);
    };

    // The panel goes down before what is on it, so how tall it will be is
    // worked out first: the rows that fit above the footer - the last of
    // them given up for a line saying so when not all do - and the totals
    // under them only where there is room for all of them.
    const float headH = std::round(K::HEAD_H * px) + 1.0f;
    const float mrow = scaleF(22), billH = scaleF(68);
    const float rowsTop = top + headH + scaleF(39) + std::round(K::LABEL_ROW * px);
    const float limit = (float)ch - scaleF(46);
    int shown = (int)order.size();
    const bool cut = rowsTop + shown * mrow > limit;
    if (cut) shown = (std::max)(0, (int)((limit - rowsTop - scaleF(18)) / mrow));
    double rawSeen = 0.0;
    for (int i = 0; i < shown; i++) rawSeen += rawOf(order[i]);
    const float rowsEnd = rowsTop + shown * mrow + (cut ? scaleF(18) : 0.0f);
    const bool bill = rawSeen > 0.0 && !cut && rowsEnd + billH <= limit;
    K::panel(g, px, x, top, w, (bill ? rowsEnd + billH : rowsEnd + scaleF(4)) - top);

    // What the dashes and tildes mean stands behind the head's info mark
    const K::Head head = K::panelHead(g, px, x, top, w, K::Icon::Cube, tr(L"MATERIALS TO MINE"),
                                      {.info = bill, .hover = hoverCraft_});
    if (bill) {
        craftHits_.push_back({head.info, 38, -1});
        std::wstring means = tr(L"\u2014  No data for this ore at this station");
        if (!stationPriced) {
            means += L"\n" + craftWords(tr(L"      ~  Approximate: this station publishes no cost "
                                          L"or time factors, the ore's defaults are used"));
        }
        if (isHot(hoverCraft_, head.info)) askCraftHint(head.info, means);
    }
    {
        std::wstring t;
        if (seconds >= 3600) t = std::to_wstring(seconds / 3600) + tr(L" h ") +
                                 std::to_wstring((seconds % 3600) / 60) + tr(L" min crafting");
        else t = std::to_wstring((seconds + 59) / 60) + tr(L" min crafting");
        K::iconValue(g, px, inner - K::iconValueWidth(g, px, t) + scaleF(2), top + scaleF(21), K::Icon::Hourglass, t);
    }
    drawCartRefinery(g, x, std::round(head.content + scaleF(20)), w, stIndex);

    double rawTotal = 0.0, costTotal = 0.0, refineSeconds = 0.0;
    // Four columns of fixed places: every figure is a number to compare with
    // the one above it
    const float colMined = inner - scaleF(258), colRefined = inner - scaleF(162), colCost = inner - scaleF(72);
    float ry = K::columnLabels(g, px, head.content + scaleF(39),
                               {{colMined, tr(L"TO MINE \u00B7 SCU"), K::Align::Right},
                                {colRefined, tr(L"REFINED \u00B7 SCU"), K::Align::Right},
                                {colCost, tr(L"COST \u00B7 aUEC"), K::Align::Right},
                                {inner, tr(L"TIME"), K::Align::Right}});
    auto money = [](double v) {
        std::wstringstream s;
        s << std::fixed << std::setprecision(0) << v;
        std::wstring d = s.str();
        for (int i = (int)d.size() - 3; i > 0; i -= 3) d.insert(i, L",");
        return d;
    };
    auto clock = [](double sec) {
        std::wstringstream s;
        const int mins = (int)std::lround(sec / 60.0);
        if (mins < 90) { s << mins << tr(L" min"); return s.str(); }
        const int hours = mins / 60;
        if (hours < 48) { s << hours << tr(L" h ") << (mins % 60) << tr(L" min"); return s.str(); }
        s << (hours / 24) << tr(L" d ") << (hours % 24) << tr(L" h");
        return s.str();
    };
    auto two = [](double v) {
        std::wstringstream s;
        s << std::fixed << std::setprecision(2) << v;
        return s.str();
    };
    for (int i = 0; i < shown; i++) {
        const int m = order[i];
        K::rowRule(g, px, x, ry, w);
        const float base = ry + scaleF(15.5f);
        // the ore finder knows where it comes out of the ground, and the
        // name lights up as the link it is
        const Gdiplus::RectF link(x, ry, w * 0.4f, mrow);
        const bool hot = isHot(hoverCraft_, link);
        Gdiplus::SolidBrush dot(getMineralColor(CRAFT_MATERIALS[m].name));
        g.FillEllipse(&dot, inset, base - scaleF(8), scaleF(8), scaleF(8));
        const float after = K::text(g, px, inset + scaleF(16), base, toW(CRAFT_MATERIALS[m].name), K::Style::Body,
                                    hot ? COL_ACCENT : COL_TEXT);
        if (minQ[m] > 1) {
            K::text(g, px, after + scaleF(8), base, tr(L"Quality ") + std::to_wstring(minQ[m]) + L"+",
                    K::Style::Small, COL_TEXT_FAINT);
        }
        auto figure = [&](float xr, const std::wstring& word, const Gdiplus::Color& ink) {
            K::text(g, px, xr, base, word, K::Style::Value, ink, K::Align::Right);
        };
        // What the recipes want is REFINED. What has to come out of the rock
        // is that divided by what the refinery keeps - which is the number to
        // go mining with, so it leads.
        const int ore = refineryIndexOfCraftMaterial(m);
        const double raw = rawOf(m);
        RefiningResult job{0.0f, 0.0f, 0.0f, false};
        if (raw > 0.0) job = refine((float)(raw * CSCU_PER_SCU), stIndex, ore, refineryMethod_);
        if (raw > 0.0) {
            // The amount always holds. The bill and the wait only hold where
            // the ore has published factors, so where it has not they are
            // dashes rather than a plausible 1.0. Where the station has none
            // of its own, a 1.0 stands in and the tilde says so
            const bool priced = ORE_REFINING[ore].known;
            const std::wstring about = stationPriced ? L"" : L"~";
            figure(colMined, two(raw), COL_TEXT);
            figure(colRefined, two(scu[m]), COL_TEXT_DIM);
            figure(colCost, priced ? about + money(job.cost) : std::wstring(L"\u2014"), COL_TEXT_DIM);
            figure(inner, priced ? about + clock(job.seconds) : std::wstring(L"\u2014"), COL_TEXT_DIM);
        } else if (scu[m] > 0.0) {
            // This ore is in no refinery profile at all, so whether a
            // refinery even takes it is not known here
            figure(colMined, L"\u2014", COL_TEXT_FAINT);
            figure(colRefined, two(scu[m]), COL_TEXT);
            figure(colCost, L"\u2014", COL_TEXT_FAINT);
            figure(inner, L"\u2014", COL_TEXT_FAINT);
        }
        if (units[m] > 0) {
            // counted in pieces, not volume - it has no refining step
            figure(colMined, std::to_wstring(units[m]) + tr(L" pcs"), COL_TEXT);
        }
        rawTotal += raw;
        // Only priced ores go into the bill; adding a zero for one whose
        // cost is unknown would read as "free"
        if (raw > 0.0 && ORE_REFINING[ore].known) {
            costTotal += job.cost;
            refineSeconds += job.seconds;
        }
        craftHits_.push_back({link, 3, m});
        ry += mrow;
    }
    if (cut && !order.empty()) {
        K::text(g, px, inset, ry + scaleF(13), tr(L"(Window too short - Enlarge it to see the rest)"),
                K::Style::Small, COL_TEXT_FAINT);
    }

    // ---- and what the whole run comes to, added up like a bill
    if (!bill) return;
    Gdiplus::SolidBrush rule(K::boxInk());
    g.FillRectangle(&rule, x + 1.0f, ry, w - 2.0f, scaleF(2));
    const float base = ry + scaleF(32);
    K::groupLabel(g, px, inset, base, tr(L"TOTAL"));
    const std::wstring about = stationPriced ? L"" : L"~";
    K::keyValue(g, px, colMined, base, two(rawTotal), L"", COL_ACCENT, K::Align::Right);
    K::keyValue(g, px, colCost, base, about + money(costTotal), L"", COL_ACCENT, K::Align::Right);
    const std::pair<std::wstring, std::wstring> wait = craftFigure(clock(refineSeconds));
    K::keyValue(g, px, inner, base, about + wait.first, wait.second, COL_ACCENT, K::Align::Right);
    K::text(g, px, inset, base + scaleF(24), tr(L"Then crafting"), K::Style::Small, COL_TEXT_DIM);
    K::text(g, px, inner, base + scaleF(24), clock((double)seconds), K::Style::Value, COL_TEXT, K::Align::Right);
}

// Where it is refined and by which method - two dropped lists - and which
// station would leave the least to mine
void MinerGUI::drawCartRefinery(Gdiplus::Graphics& g, float x, float mid, float w, int stIndex) {
    const float px = scaleF(1.0f);
    const float inset = x + scaleF(16), inner = x + w - scaleF(16);
    const float base = std::round(mid + 4.5f * px);
    float at = K::text(g, px, inset, base, tr(L"Refined at"), K::Style::Small, COL_TEXT_DIM) + scaleF(8);
    auto pick = [&](const std::wstring& word, int kind) {
        const bool open = cartPickOpen_ == kind;
        const Gdiplus::RectF box = K::dropdown(g, px, at, mid, word, {.open = open, .hover = hoverCraft_});
        craftHits_.push_back({box, kind, 0});
        if (open) cartPickAnchor_ = box;
        at = box.GetRight() + scaleF(8);
    };
    pick(toW(REFINERIES[stIndex].name), 30);
    at = K::text(g, px, at, base, tr(L"by"), K::Style::Small, COL_TEXT_DIM) + scaleF(8);
    pick(toW(REFINING_METHODS[refineryMethod_].name), 31);

    // Suggested, never applied: the player may be flying somewhere for
    // reasons this window knows nothing about. Weighted by how much of each
    // material the list wants, not a flat average over them.
    int best = -1;
    double bestRaw = 0.0;
    for (int s = 0; s < REFINERY_COUNT; s++) {
        double raw = 0.0;
        bool any = false;
        for (const auto& l : cart_) {
            if (l.blueprint < 0 || l.blueprint >= CRAFT_BLUEPRINT_COUNT) continue;
            const CraftBlueprint& b = CRAFT_BLUEPRINTS[l.blueprint];
            for (int k = 0; k < b.count; k++) {
                const CraftSlot& in = CRAFT_SLOTS[b.first + k];
                if (in.scu <= 0) continue;
                const int o = refineryIndexOfCraftMaterial(in.material);
                if (o < 0) continue;
                raw += oreNeeded((float)in.scu * l.count * CSCU_PER_SCU, s, o, refineryMethod_);
                any = true;
            }
        }
        if (!any) continue;
        if (best < 0 || raw < bestRaw) { best = s; bestRaw = raw; }
    }
    if (best < 0) return;
    // Taken already: the words behind a tick. Else a button that takes it;
    // where the two fields leave it too little room it says less
    const bool already = (best == stIndex);
    const std::wstring where = toW(REFINERIES[best].name);
    const float room = inner - at;
    auto wide = [&](const std::wstring& word) {
        return already ? K::iconValueWidth(g, px, word) : K::buttonWidth(g, px, word);
    };
    std::wstring word = tr(L"Best refinery: ") + where;
    if (wide(word) > room) word = tr(L"Best: ") + where;
    if (already) {
        word = K::cut(g, px, word, K::Style::Small, room - scaleF(19));
        K::iconValue(g, px, inner - K::iconValueWidth(g, px, word) + scaleF(2), base, K::Icon::Check, word);
    } else {
        const Gdiplus::RectF box = K::button(g, px, inner, mid, word,
                                             {.w = (std::min)(wide(word), room), .hover = hoverCraft_});
        craftHits_.push_back({box, 32, best});
    }
}

// What a part under the pointer says about itself, drawn once all else is
void MinerGUI::askCraftHint(const Gdiplus::RectF& at, const std::wstring& text) {
    craftHintAt_ = at;
    craftHint_ = text;
}

// The card under it, or over it where the window ends first
void MinerGUI::drawCraftHintCard(Gdiplus::Graphics& g, const Gdiplus::RectF& anchor, const std::wstring& text, int cw,
                                 int ch) {
    const float px = scaleF(1.0f), pad = scaleF(10), M = scaleF(16);
    float widest = 0.0f;
    std::wstringstream lines(text);
    for (std::wstring line; std::getline(lines, line);) {
        widest = (std::max)(widest, K::textWidth(g, px, line, K::Style::Small));
    }
    const float wide = (std::min)(widest * 1.06f + 2 * pad + scaleF(6), (float)cw - 2 * M);
    Gdiplus::Font face = K::font(K::Style::Small, px);
    Gdiplus::RectF need;
    g.MeasureString(text.c_str(), -1, &face, Gdiplus::RectF(0, 0, wide - 2 * pad, (float)ch), &need);
    const float high = need.Height + 2 * pad;
    const float left = std::clamp(anchor.X - pad, M, (float)cw - M - wide);
    float top = anchor.GetBottom() + scaleF(6);
    if (top + high > (float)ch - M) top = (std::max)(M, anchor.Y - scaleF(6) - high);
    K::panel(g, px, left, top, wide, high, COL_CARD_HI, K::boxInk());
    Gdiplus::SolidBrush ink(COL_TEXT);
    g.DrawString(text.c_str(), -1, &face, Gdiplus::RectF(left + pad, top + pad, wide - 2 * pad, need.Height + pad),
                 nullptr, &ink);
}

}  // namespace SCMiner
