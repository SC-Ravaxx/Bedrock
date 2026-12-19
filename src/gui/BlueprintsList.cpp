// The Blueprints list: search on top, materials on the left, recipes on
// the right (paintCraftingList).
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

namespace {

// A switch with a surface of its own: a tick box and its words, amber once
// on, the way a picked segment is
float toggleWidth(Gdiplus::Graphics& g, const wchar_t* label, const Gdiplus::Font& font, float s) {
    Gdiplus::RectF w;
    g.MeasureString(label, -1, &font, Gdiplus::PointF(0, 0), &w);
    return 10.0f * s + 11.0f * s + 5.0f * s + w.Width + 8.0f * s;
}

void drawToggle(Gdiplus::Graphics& g, const Gdiplus::RectF& r, const wchar_t* label, const Gdiplus::Font& font,
                bool on, bool hot, float s) {
    const float radius = R_CONTROL * s;
    fillRoundRect(g, r, radius, COL_CARD_HI);
    const Gdiplus::Color ink = choiceFace(g, r, radius, on, hot, false);
    const float boxS = 11.0f * s;
    const Gdiplus::RectF box(r.X + 10.0f * s, r.Y + (r.Height - boxS) / 2.0f, boxS, boxS);
    if (on) {
        fillRoundRect(g, box, 2.0f * s, COL_ACCENT);
        Gdiplus::Pen tick(COL_ACCENT_INK, 1.8f * s);
        g.DrawLine(&tick, box.X + 2.5f * s, box.Y + 5.5f * s, box.X + 4.5f * s, box.Y + 8.0f * s);
        g.DrawLine(&tick, box.X + 4.5f * s, box.Y + 8.0f * s, box.X + 8.5f * s, box.Y + 3.0f * s);
    } else {
        strokeRoundRect(g, box, 2.0f * s, hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
    }
    Gdiplus::StringFormat middleLeft;
    middleLeft.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    middleLeft.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush brush(ink);
    const float tx = box.GetRight() + 5.0f * s;
    g.DrawString(label, -1, &font, Gdiplus::RectF(tx, r.Y, r.GetRight() - tx, r.Height), &middleLeft, &brush);
}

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
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font searchFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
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

    float y = listTop + scaleF(26);
    const float mrowH = scaleF(19);

    // One row shape for both lists: a dot, a name, a count, and the pick
    // marked as a selection, its count in amber. "All", which is no pick at
    // all, is marked in plain ink instead, so amber in this list always
    // means it is narrowed.
    Gdiplus::StringFormat trimmed;
    trimmed.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    trimmed.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    auto filterRow = [&](const wchar_t* label, int kind, int index, bool chosen, const std::wstring& right,
                         const Gdiplus::Color& chipColor, bool hasChip) {
        Gdiplus::RectF row(M, y, leftW, mrowH);
        const bool hot = isHot(hoverCraft_, row);
        const bool narrows = chosen && index >= 0;
        if (narrows) {
            selectionFrame(g, row, scaleF(R_CONTROL));
        } else if (chosen) {
            // a firm rim, so it does not read as the row under the pointer
            fillRoundRect(g, row, scaleF(R_CONTROL), COL_HOVER);
            strokeRoundRect(g, row, scaleF(R_CONTROL), tint(COL_TEXT, 90));
        } else if (hot) {
            fillRoundRect(g, row, scaleF(R_CONTROL), COL_HOVER);
        }
        if (hasChip) {
            Gdiplus::SolidBrush chip(chipColor);
            g.FillEllipse(&chip, M + scaleF(10), y + mrowH / 2 - scaleF(3), scaleF(6), scaleF(6));
        }
        // the name ends before the count, a long one on "..." as the Ore
        // Finder's places do (Recycled Material Composite ran into its 10)
        const float nx = M + scaleF(22);
        const float nameW = M + leftW - scaleF(8) - lineWidth(g, right, numFont) - scaleF(6) - nx;
        g.DrawString(label, -1, &rowFont, Gdiplus::RectF(nx, y + scaleF(1), nameW, mrowH), &trimmed,
                     (chosen || hot) ? &textBrush : &dimBrush);
        Gdiplus::RectF num(M, y + scaleF(3), leftW - scaleF(8), mrowH);
        g.DrawString(right.c_str(), -1, &numFont, num, &rightAlign, narrows ? &accentBrush : &faintBrush);
        craftHits_.push_back({row, kind, index});
        y += mrowH;
    };

    if (!craftByComponent_) {
        filterRow(tr(L"All materials"), 0, -1, craftMaterial_ < 0,
                  std::to_wstring(CRAFT_BLUEPRINT_COUNT), COL_TEXT_FAINT, false);
    } else {
        filterRow(tr(L"All components"), 7, -1, craftType_ < 0 && craftGroup_ < 0,
                  std::to_wstring(CRAFT_BLUEPRINT_COUNT), COL_TEXT_FAINT, false);
    }
    y += scaleF(4);

    // Under "All" the materials, or the component types under their three
    // groups. Where the column is shorter than the list - 43 materials need
    // 817 px, and the column has 805 at the window's full height - the wheel
    // walks it (craftFilterScroll_) and a bar beside it shows where.
    const std::vector<FilterEntry> entries = filterEntries(craftByComponent_, mrowH, scaleF(18), scaleF(4));
    const float top = y;
    const float room = (float)ch - scaleF(44) - top;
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
    craftFilterList_ = Gdiplus::RectF(0, top, M + leftW + scaleF(9), room);
    std::vector<int> perType(CRAFT_TYPE_COUNT, 0);   // how many recipes each type has, counted once
    if (craftByComponent_) {
        for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) perType[CRAFT_BLUEPRINTS[b].type]++;
    }
    for (int e = first; e < first + shown; e++) {
        const FilterEntry& entry = entries[(size_t)e];
        const float rowTop = y;
        if (entry.kind == FilterEntry::Material) {
            const std::wstring name = toW(CRAFT_MATERIALS[entry.index].name);
            filterRow(name.c_str(), 0, entry.index, craftMaterial_ == entry.index,
                      std::to_wstring(CRAFT_MATERIALS[entry.index].blueprints),
                      getMineralColor(CRAFT_MATERIALS[entry.index].name), true);
        } else if (entry.kind == FilterEntry::Heading) {
            // The heading is a filter of its own: the whole group at once,
            // which is the only way to ask for "armour" rather than "helmets"
            const int gi = entry.index;
            int inGroup = 0;
            for (int t = 0; t < CRAFT_TYPE_COUNT; t++) {
                if (typeInGroup(t, gi)) inGroup += perType[t];
            }
            const bool on = (craftGroup_ == gi);
            Gdiplus::RectF head(M, y, leftW, scaleF(17));
            const bool hot = isHot(hoverCraft_, head);
            if (on) selectionFrame(g, head, scaleF(R_CONTROL));
            else if (hot) fillRoundRect(g, head, scaleF(R_CONTROL), COL_HOVER);
            g.DrawString(tr(typeGroups()[gi].title), -1, &smallFont,
                         Gdiplus::PointF(M + scaleF(8), y + scaleF(3)),
                         on ? &accentBrush : (hot ? &dimBrush : &faintBrush));
            Gdiplus::RectF cnt(M, y + scaleF(3), leftW - scaleF(8), scaleF(14));
            g.DrawString(std::to_wstring(inGroup).c_str(), -1, &subFont, cnt, &rightAlign,
                         on ? &accentBrush : &faintBrush);
            craftHits_.push_back({head, 24, gi});
        } else {
            // "Helmet (Armor)" reads better as plain "Helmet" under a
            // heading that already says Armor
            const int t = entry.index;
            std::string plain = CRAFT_TYPES[t];
            const size_t bracket = plain.find(" (");
            if (entry.grouped && bracket != std::string::npos) plain = plain.substr(0, bracket);
            filterRow(toW(plain).c_str(), 7, t, craftType_ == t, std::to_wstring(perType[t]),
                      entry.grouped ? COL_ACCENT : COL_TEXT_FAINT, false);
        }
        y = rowTop + entry.height;
    }
    if (lastFirst > 0) {
        const float thumb = (std::max)(scaleF(28), room * (float)shown / (float)entries.size());
        scrollBar(g, Gdiplus::RectF(M + leftW + scaleF(4), top, scaleF(3), room),
                  (room - thumb) * (float)first / (float)lastFirst, thumb);
    }

    // ---- right: the recipes ----
    const float rx = M + leftW + scaleF(18);
    const float rw = (float)cw - M - rx;
    Gdiplus::Pen divider(COL_BORDER, 1.0f);
    g.DrawLine(&divider, rx - scaleF(9), listTop, rx - scaleF(9), (float)ch - scaleF(44));

    const std::vector<int> rows = craftRows();
    std::wstring title;
    if (craftMaterial_ >= 0 && craftType_ >= 0) {
        title = toW(CRAFT_TYPES[craftType_]) + tr(L"  \u00B7  WITH ") + toW(CRAFT_MATERIALS[craftMaterial_].name);
    } else if (craftMaterial_ >= 0) {
        title = tr(L"BUILT WITH  \u00B7  ") + toW(CRAFT_MATERIALS[craftMaterial_].name);
    } else if (craftType_ >= 0) {
        title = toW(CRAFT_TYPES[craftType_]);
    } else {
        title = tr(L"EVERY BLUEPRINT");
    }
    std::transform(title.begin(), title.end(), title.begin(), ::towupper);
    g.DrawString(title.c_str(), -1, &smallFont, Gdiplus::PointF(rx, listTop), &faintBrush);
    {
        std::wstring count = std::to_wstring((int)rows.size()) + tr(L" of ") + std::to_wstring(CRAFT_BLUEPRINT_COUNT);
        if (craftGrade_) { count += tr(L"  \u00B7  grade "); count += (wchar_t)craftGrade_; }
        if (craftSize_ >= 0) count += tr(L"  \u00B7  size ") + std::to_wstring(craftSize_);
        if (craftClass_ >= 0) count += L"  \u00B7  " + toW(CRAFT_CLASSES[craftClass_]);
        if (craftOwned_ == 1) count += tr(L"  \u00B7  In library");
        if (craftOwned_ == 2) count += tr(L"  \u00B7  Not in library");
        if (craftContract_ == 1) count += tr(L"  \u00B7  Contract reward");
        if (craftSystem_ >= 1 && craftSystem_ <= 3) {
            count += std::wstring(tr(L"  \u00B7  in ")) + CRAFT_SYSTEM_NAMES[craftSystem_];
        }
        for (size_t i = 0; i < craftFactions_.size(); i++) {
            count += (i == 0 ? std::wstring(tr(L"  \u00B7  from ")) : std::wstring(L", "));
            count += toW(craftFactions_[i]);
        }
        if (craftMaterial_ >= 0) count += tr(L"  \u00B7  Lowest first");
        Gdiplus::RectF r(rx, listTop, rw, scaleF(14));
        g.DrawString(count.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
    }

    // ---- the filters: a grid of three rows ----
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
    float ry = listTop + scaleF(20);
    {
        // The pick's offer (craftOffer), and every blueprint's for the
        // widths of the columns
        static const CraftOffer every = craftOffer(-1, -1, -1);
        const CraftOffer offer = craftOffer(craftMaterial_, craftType_, craftGroup_);
        const std::vector<char>& grades = offer.grades;
        const std::vector<int>& sizes = offer.sizes;
        const std::vector<int>& classes = offer.classes;
        const std::vector<char>& everyGrade = every.grades;
        const std::vector<int>& everySize = every.sizes;
        const std::vector<int>& everyClass = every.classes;
        const unsigned systemMask = offer.systems;
        using Outfit = CraftOffer::Outfit;
        std::vector<Outfit> factions = offer.factions;
        // A faction that is picked but no longer in the selection still gets
        // a chip, or there would be no way back out of it
        for (const auto& picked : craftFactions_) {
            if (std::find_if(factions.begin(), factions.end(),
                             [&](const Outfit& f) { return f.name == picked; }) ==
                factions.end()) {
                factions.push_back({picked, 0});
            }
        }

        {
            const float sc = scaleF(1.0f);
            const float ctrlH = scaleF(26);
            const float rowGap = scaleF(8);
            const float labelGap = scaleF(9);
            Gdiplus::Font chipFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular,
                                     Gdiplus::UnitPixel);
            Gdiplus::StringFormat centred;
            centred.SetAlignment(Gdiplus::StringAlignmentCenter);
            centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            Gdiplus::StringFormat leftMid;
            leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            Gdiplus::StringFormat labelRight;
            labelRight.SetAlignment(Gdiplus::StringAlignmentFar);
            labelRight.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            labelRight.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            auto textWidth = [&](const std::wstring& text, const Gdiplus::Font& font) {
                Gdiplus::RectF w;
                g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &w);
                return w.Width;
            };

            // A group: its segments, and what a click on each sets
            struct Group {
                std::vector<Segment> segs;
                std::vector<int> values;
                void add(const std::wstring& text, bool figure, bool on, int value) {
                    Segment seg;
                    seg.text = text;
                    seg.figure = figure;
                    seg.on = on;
                    segs.push_back(seg);
                    values.push_back(value);
                }
            };
            const std::wstring have = std::to_wstring(ownedCount()) + tr(L" owned");
            Group library;
            library.add(tr(L"All"), false, craftOwned_ == 0, 0);
            library.add(have, false, craftOwned_ == 1, 1);
            library.add(tr(L"Missing"), false, craftOwned_ == 2, 2);
            auto gradeGroup = [&](const std::vector<char>& list) {
                Group one;
                one.add(tr(L"Any"), false, craftGrade_ == 0, 0);
                for (char gr : list) one.add(std::wstring(1, (wchar_t)gr), true, craftGrade_ == gr, (int)gr);
                return one;
            };
            auto sizeGroup = [&](const std::vector<int>& list) {
                Group one;
                one.add(tr(L"Any"), false, craftSize_ < 0, -1);
                for (int sz : list) one.add(std::to_wstring(sz), true, craftSize_ == sz, sz);
                return one;
            };
            auto classGroup = [&](const std::vector<int>& list) {
                Group one;
                one.add(tr(L"Any"), false, craftClass_ < 0, -1);
                for (int cl : list) one.add(toW(CRAFT_CLASSES[cl]), false, craftClass_ == cl, cl);
                return one;
            };
            auto systemGroup = [&](unsigned mask) {
                Group one;
                one.add(tr(L"Any"), false, craftSystem_ == 0, 0);
                for (int i = 0; i < 3; i++) {
                    if (!(mask & (1u << i)) && craftSystem_ != i + 1) continue;
                    one.add(CRAFT_SYSTEM_NAMES[i + 1], false, craftSystem_ == i + 1, i + 1);
                }
                return one;
            };
            // Two segments, and the twenty-odd factions themselves only when
            // they are asked for. How many are picked is on the second
            // segment, so a closed list never hides that the view is
            // narrowed - and it stays amber while it narrows, open or shut.
            auto fromGroup = [&](const std::wstring& pick) {
                Group one;
                one.add(tr(L"Any"), false, craftFactions_.empty(), -1);
                one.add(pick, false, !craftFactions_.empty(), craftFactionPick_ ? 0 : 1);
                one.segs.back().open = craftFactionPick_;
                one.segs.back().chevron = true;
                return one;
            };
            std::wstring pick = tr(L"Select faction");
            if (!craftFactions_.empty()) pick += L"  \u00B7  " + std::to_wstring((int)craftFactions_.size());
            // ...the widest it gets, every outfit there is picked, for the room
            static const int everyOutfit = [] {
                std::set<std::string> all;
                for (int i = 0; i < CRAFT_SOURCE_COUNT; i++) {
                    if (*CRAFT_SOURCES[i].faction) all.insert(CRAFT_SOURCES[i].faction);
                }
                return (int)all.size();
            }();
            const std::wstring widestPick = tr(L"Select faction  \u00B7  ") + std::to_wstring(everyOutfit);

            // The shopping list: how many are on it as a badge at its end,
            // amber, the one number on the bar that is yours rather than
            // the game's
            const int inCart = cartTotal();
            Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::Font badgeFont(&markFamily(), scaleF(Type::MICRO), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            const wchar_t* listText = tr(L"Shopping list");
            const std::wstring badgeText = inCart > 0 ? std::to_wstring(inCart) : std::wstring();
            const float badgeH = scaleF(14);
            const float badgeW = inCart > 0 ? (std::max)(badgeH, textWidth(badgeText, badgeFont) + scaleF(4)) : 0.0f;
            // room for the trolley in front of the words: the button and
            // the plus on every row then carry the same mark, and one
            // explains the other
            const float icon = scaleF(15);
            const float listWordsW = textWidth(listText, buttonFont);
            const float listW = scaleF(9) + icon + scaleF(4) + listWordsW + (inCart > 0 ? scaleF(2) + badgeW : 0.0f) +
                                scaleF(7);
            const wchar_t* contractText = tr(L"Has contract");
            const float contractW = toggleWidth(g, contractText, chipFont, sc);

            // The slots the labels stand in, right-aligned
            const float slot1 = (std::max)({textWidth(tr(L"LIBRARY"), smallFont), textWidth(tr(L"SIZE"), smallFont),
                                            textWidth(tr(L"CLASS"), smallFont)});
            const float slot2 = (std::max)(textWidth(tr(L"GRADE"), smallFont), textWidth(tr(L"SYSTEM"), smallFont));
            const float fromLabel = textWidth(tr(L"FROM"), smallFont);

            // Room either side of a segment's words, and the gap between the
            // columns: the most the tightest row allows. Measured with every
            // blueprint's groups, so it holds whatever the list is cut to;
            // the outfits' segment as it reads with none picked, and with
            // every one of them picked it still clears CLASS.
            const Group everyGrades = gradeGroup(everyGrade), everySizes = sizeGroup(everySize),
                        everyClasses = classGroup(everyClass), everySystems = systemGroup(7u),
                        plainFrom = fromGroup(tr(L"Select faction")), widestFrom = fromGroup(widestPick);
            static const float FITS[][2] = {{8, 26}, {7, 26}, {6, 26}, {5, 26}, {5, 20},
                                            {4, 20}, {4, 14}, {3, 14}, {3, 10}, {2, 8}};
            float pad = 0, gap = 0, col1 = 0;
            for (const auto& fit : FITS) {
                pad = scaleF(fit[0]);
                gap = scaleF(fit[1]);
                const float edgeGap = (std::min)(gap, scaleF(12));   // to the right-hand column
                auto width = [&](const Group& one) {
                    return segmentedWidth(g, one.segs, chipFont, figureFont, pad, sc);
                };
                col1 = (std::max)(width(library), width(everySizes));
                const float x2 = slot1 + labelGap + col1 + gap + slot2 + labelGap;
                const float classEnd = slot1 + labelGap + width(everyClasses);
                const bool first = x2 + width(everyGrades) + edgeGap <= rw - listW;
                const bool second = x2 + width(everySystems) + edgeGap <= rw - contractW;
                const bool third = classEnd + edgeGap <= rw - fromLabel - labelGap - width(plainFrom) &&
                                   classEnd + scaleF(4) <= rw - fromLabel - labelGap - width(widestFrom);
                if (first && second && third) break;
            }
            const float x1 = rx + slot1 + labelGap;        // column 1's controls
            const float slot2X = x1 + col1 + gap;          // column 2's label slot
            const float x2 = slot2X + slot2 + labelGap;    // column 2's controls

            auto label = [&](const wchar_t* text, float slotX, float slotW, float y) {
                g.DrawString(text, -1, &smallFont, Gdiplus::RectF(slotX - scaleF(8), y, slotW + scaleF(8), ctrlH),
                             &labelRight, &faintBrush);
            };
            auto drawGroup = [&](const Group& one, float x, float y, int kind) {
                const std::vector<Gdiplus::RectF> places =
                    drawSegmented(g, x, y, ctrlH, one.segs, chipFont, figureFont, pad, sc, hoverCraft_);
                for (size_t i = 0; i < places.size(); i++) craftHits_.push_back({places[i], kind, one.values[i]});
            };

            const bool manySystems = systemMask && (systemMask & (systemMask - 1));
            const bool showSystem = manySystems || craftSystem_ > 0;
            const bool showFrom = factions.size() > 1 || !craftFactions_.empty();
            // Whether a contract hands it out: one switch and no heading,
            // because "any" is simply it being off. 926 of the 1,606 recipes
            // are dropped by nothing at all, so a recipe you do not own is
            // worth a second look only when there is a way to earn it.
            const bool showContract = offer.drawsContract();

            // The library first: what you have, what you still need
            float rowY = ry;
            label(tr(L"LIBRARY"), rx, slot1, rowY);
            drawGroup(library, x1, rowY, 16);
            if (!grades.empty()) {
                label(tr(L"GRADE"), slot2X, slot2, rowY);
                drawGroup(gradeGroup(grades), x2, rowY, 8);
            }
            // The shopping list keeps the right-hand end of the first row, so
            // the number in it does not shove the filters about as things go
            // on and off the list
            {
                const Gdiplus::RectF box(rx + rw - listW, rowY, listW, ctrlH);
                const bool hot = isHot(hoverCraft_, box);
                drawButton(g, box, L"", buttonFont, cartOpen_ ? ButtonKind::Selected : ButtonKind::Secondary, hot,
                           scaleF(R_CONTROL));
                // ...in the ink drawButton gives the words of that kind
                const Gdiplus::Color ink = cartOpen_ ? COL_ACCENT : (hot ? COL_TEXT : tint(COL_TEXT, 215));
                drawTrolley(g, Gdiplus::RectF(box.X + scaleF(9), box.Y + (ctrlH - icon) / 2.0f, icon, icon), ink);
                Gdiplus::SolidBrush inkBrush(ink);
                g.DrawString(listText, -1, &buttonFont,
                             Gdiplus::RectF(box.X + scaleF(9) + icon + scaleF(4), box.Y, listWordsW + scaleF(2), ctrlH),
                             &leftMid, &inkBrush);
                if (inCart > 0) {
                    Gdiplus::RectF badge(box.GetRight() - scaleF(7) - badgeW, box.Y + (ctrlH - badgeH) / 2.0f,
                                         badgeW, badgeH);
                    fillRoundRect(g, badge, badgeH / 2.0f, COL_ACCENT);
                    Gdiplus::SolidBrush dark(COL_ACCENT_INK);
                    g.DrawString(badgeText.c_str(), -1, &badgeFont, badge, &centred, &dark);
                }
                craftHits_.push_back({box, 22, 0});
            }
            float bottom = rowY + ctrlH;

            if (offer.drawsSizes() || showSystem || showContract) {
                rowY = bottom + rowGap;
                if (offer.drawsSizes()) {
                    label(tr(L"SIZE"), rx, slot1, rowY);
                    drawGroup(sizeGroup(sizes), x1, rowY, 9);
                }
                if (showSystem) {
                    label(tr(L"SYSTEM"), slot2X, slot2, rowY);
                    drawGroup(systemGroup(systemMask), x2, rowY, 26);
                }
                if (showContract) {
                    const Gdiplus::RectF box(rx + rw - contractW, rowY, contractW, ctrlH);
                    drawToggle(g, box, contractText, chipFont, craftContract_ == 1, isHot(hoverCraft_, box), sc);
                    craftHits_.push_back({box, 18, craftContract_ == 1 ? 0 : 1});
                }
                bottom = rowY + ctrlH;
            }

            if (!classes.empty() || showFrom) {
                rowY = bottom + rowGap;
                if (!classes.empty()) {
                    label(tr(L"CLASS"), rx, slot1, rowY);
                    drawGroup(classGroup(classes), x1, rowY, 10);
                }
                if (showFrom) {
                    const Group from = fromGroup(pick);
                    const float fromX = rx + rw - segmentedWidth(g, from.segs, chipFont, figureFont, pad, sc);
                    label(tr(L"FROM"), fromX - labelGap - fromLabel, fromLabel, rowY);
                    const std::vector<Gdiplus::RectF> places =
                        drawSegmented(g, fromX, rowY, ctrlH, from.segs, chipFont, figureFont, pad, sc, hoverCraft_);
                    craftHits_.push_back({places[0], 27, from.values[0]});
                    craftHits_.push_back({places[1], 28, from.values[1]});
                }
                bottom = rowY + ctrlH;
            }

            // The outfits, once asked for: under the grid, as many lines as
            // they take, each its own switch
            if (showFrom) {
                factionHits_.clear();
                if (craftFactionPick_) {
                    const float pickH = ctrlH - 2.0f * SEGMENT_INSET * sc;
                    const float radius = (R_CONTROL - SEGMENT_INSET) * sc;
                    float px = rx, py = bottom + rowGap;
                    for (const auto& outfit : factions) {
                        const bool on = std::find(craftFactions_.begin(), craftFactions_.end(), outfit.name) !=
                                        craftFactions_.end();
                        const std::wstring text = toW(outfit.name);
                        const float pw = textWidth(text, chipFont) + 2.0f * pad;
                        if (px > rx && px + pw > rx + rw) {
                            px = rx;
                            py += pickH + scaleF(6);
                        }
                        const Gdiplus::RectF box(px, py, pw, pickH);
                        fillRoundRect(g, box, radius, COL_CARD_HI);
                        Gdiplus::SolidBrush ink(choiceFace(g, box, radius, on, isHot(hoverCraft_, box), false));
                        g.DrawString(text.c_str(), -1, &chipFont, box, &centred, &ink);
                        craftHits_.push_back({box, 27, (int)factionHits_.size()});
                        factionHits_.push_back(outfit.name);
                        px += pw + scaleF(4);
                    }
                    bottom = py + pickH;
                }
            }
            ry = bottom + scaleF(10);
        }
    }

    // A strip at the right of every row belongs to the shopping list. It is
    // kept clear whether or not anything is drawn in it, so the time and the
    // contract count do not jump sideways as the pointer moves.
    const float cartW = scaleF(76);
    const float browH = scaleF(34);
    // ...and the rows stop above the "showing 1-22" line, not under it
    const int fit = (std::max)(1, (int)(((float)ch - scaleF(62) - ry) / browH));
    if (craftScroll_ > (int)rows.size() - fit) craftScroll_ = (int)rows.size() - fit;
    if (craftScroll_ < 0) craftScroll_ = 0;

    // An empty card where the rows would be, the way the empty shopping list
    // has one - and only while the rows are showing: with the shopping list
    // open it was written over that list's heading
    if (rows.empty() && !cartOpen_) {
        const Gdiplus::RectF card(rx, ry, rw, scaleF(56));
        fillRoundRect(g, card, scaleF(R_CARD), COL_CARD);
        cardLight(g, card, scaleF(R_CARD), scaleF(44));
        cardEdge(g, card, scaleF(R_CARD));
        // Esc takes the search first and the filters after it, so the
        // sentence names whichever of the two it is going to clear
        const wchar_t* why = craftSearch_.empty() ? tr(L"No results for these filters. Esc to clear.")
                                                  : tr(L"No results. Esc to clear the search.");
        g.DrawString(why, -1, &rowFont, card, &centre, &dimBrush);
    }

    for (int i = craftScroll_; i < (int)rows.size() && i < craftScroll_ + fit && !cartOpen_; i++) {
        const int index = rows[i];
        const CraftBlueprint& bp = CRAFT_BLUEPRINTS[index];
        Gdiplus::RectF row(rx, ry, rw, browH - scaleF(2));
        if (isHot(hoverCraft_, row)) fillRoundRect(g, row, scaleF(R_CONTROL), COL_HOVER);
        // Everything in the row stands a little in from its edges, so the
        // wash under the pointer has a margin round what it lights
        const float inset = scaleF(8);

        // A tick box first: filled when the library has it, empty when not,
        // so the list reads as the checklist it is. A click on it ticks or
        // unticks the blueprint, a click anywhere else in the row opens it -
        // the box answers for the row's height up to the name.
        {
            Gdiplus::RectF box(rx + inset, ry + scaleF(4), scaleF(11), scaleF(11));
            const Gdiplus::RectF tickHit(rx, ry, inset + scaleF(16), browH - scaleF(2));
            craftHits_.push_back({tickHit, 17, index});
            if (isOwned(index)) {
                fillRoundRect(g, box, scaleF(3), COL_ACCENT);
                Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.6f));
                tick.SetStartCap(Gdiplus::LineCapRound);
                tick.SetEndCap(Gdiplus::LineCapRound);
                tick.SetLineJoin(Gdiplus::LineJoinRound);
                const Gdiplus::PointF mark[3] = {
                    Gdiplus::PointF(box.X + scaleF(2.8f), box.Y + scaleF(5.6f)),
                    Gdiplus::PointF(box.X + scaleF(4.7f), box.Y + scaleF(7.8f)),
                    Gdiplus::PointF(box.X + scaleF(8.3f), box.Y + scaleF(3.3f))};
                g.DrawLines(&tick, mark, 3);
            } else {
                strokeRoundRect(g, box, scaleF(3), isHot(hoverCraft_, tickHit) ? COL_TEXT_DIM : tint(COL_TEXT, 50));
            }
        }
        const std::wstring name = toW(bp.name);
        g.DrawString(name.c_str(), -1, &nameFont, Gdiplus::PointF(rx + inset + scaleF(16), ry), &textBrush);
        Gdiplus::RectF measured;
        g.MeasureString(name.c_str(), -1, &nameFont, Gdiplus::PointF(0, 0), &measured);
        // What the bench calls the thing: its class, its size, its grade.
        // (The blueprint's own "grade" field is a recipe tier, not this.)
        std::wstring type = L"  \u00B7  " + toW(CRAFT_TYPES[bp.type]);
        if (bp.size >= 0) type += tr(L"  S") + std::to_wstring(bp.size);
        if (bp.grade) { type += L"  "; type += (wchar_t)bp.grade; }
        if (bp.itemClass >= 0) type += L"  \u00B7  " + toW(CRAFT_CLASSES[bp.itemClass]);
        g.DrawString(type.c_str(), -1, &subFont,
                     Gdiplus::PointF(rx + inset + scaleF(16) + measured.Width, ry + scaleF(4)), &faintBrush);

        // The figures end a clear gap short of the stepper, which ends the
        // same margin short of the row's right edge as the tick box starts
        // from its left
        const float stepX = rx + rw - inset - cartW;
        const float figW = stepX - scaleF(12) - rx;
        std::wstring time;
        if (bp.seconds >= 3600) time = std::to_wstring(bp.seconds / 3600) + tr(L" h ") +
                                       std::to_wstring((bp.seconds % 3600) / 60) + tr(L" min");
        else if (bp.seconds >= 60) time = std::to_wstring(bp.seconds / 60) + tr(L" min");
        else time = std::to_wstring(bp.seconds) + tr(L" s");
        Gdiplus::RectF timeRect(rx, ry + scaleF(1), figW, scaleF(16));
        g.DrawString(time.c_str(), -1, &numFont, timeRect, &rightAlign, &dimBrush);

        float sx = rx + inset + scaleF(16);
        for (int s = 0; s < bp.count; s++) {
            const CraftSlot& in = CRAFT_SLOTS[bp.first + s];
            const bool mine = (craftMaterial_ >= 0 && in.material == craftMaterial_);
            std::wstring t = toW(CRAFT_MATERIALS[in.material].name) + L" ";
            if (in.scu > 0) {
                std::wstringstream v;
                v << std::fixed << std::setprecision(in.scu < 1.0f ? 2 : 1) << in.scu << tr(L" SCU");
                t += v.str();
            } else {
                t += L"\u00D7" + std::to_wstring(in.units);
            }
            Gdiplus::Color c = getMineralColor(CRAFT_MATERIALS[in.material].name);
            if (!mine) c = Gdiplus::Color(190, c.GetR(), c.GetG(), c.GetB());
            Gdiplus::SolidBrush brush(mine ? COL_TEXT : c);
            if (mine) {
                Gdiplus::SolidBrush chip(getMineralColor(CRAFT_MATERIALS[in.material].name));
                g.FillRectangle(&chip, sx - scaleF(3), ry + scaleF(19), scaleF(2), scaleF(11));
            }
            g.DrawString(t.c_str(), -1, &subFont, Gdiplus::PointF(sx, ry + scaleF(18)), &brush);
            Gdiplus::RectF w;
            g.MeasureString(t.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &w);
            sx += w.Width + scaleF(10);
        }

        if (bp.knownFromStart) {
            Gdiplus::RectF note(rx, ry + scaleF(18), figW, scaleF(14));
            Gdiplus::SolidBrush green(COL_GREEN);
            g.DrawString(tr(L"Known from start"), -1, &subFont, note, &rightAlign, &green);
        } else if (bp.missions) {
            Gdiplus::RectF note(rx, ry + scaleF(18), figW, scaleF(14));
            const std::wstring m =
                bp.missions == 1 ? std::wstring(tr(L"1 contract")) : fill(tr(L"{0} contracts"), {std::to_wstring(bp.missions)});
            g.DrawString(m.c_str(), -1, &subFont, note, &rightAlign, &faintBrush);
        }

        // How many of this you mean to build. A plus on all 1,606 rows at
        // once would be a wall of buttons, so it is offered where the pointer
        // is and stays put once there is a number to show.
        cartStepper(g, index, stepX, ry + scaleF(6), isHot(hoverCraft_, row), subFont, numFont, centre);

        // Last, so the buttons above are asked about first: the row itself
        // covers them, and whichever hit is found first is the one that acts
        craftHits_.push_back({row, 1, index});
        ry += browH;
    }

    // ---- the shopping list, where the recipes would be ----
    // Two cards: what is on the list, and what it all comes to. Each is a
    // surface of its own with what is on it set in from the edge, and the
    // tone of the card tells the list and the bill apart.
    if (cartOpen_) {
        const float radius = scaleF(R_CARD);
        const float pad = scaleF(12);
        const float ix = rx + pad, iw = rw - 2 * pad;
        Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font fieldFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        g.DrawString(tr(L"SHOPPING LIST"), -1, &smallFont, Gdiplus::PointF(rx, ry + scaleF(4)), &faintBrush);
        {
            const int n = cartTotal();
            std::wstring sub = std::to_wstring(n) + (n == 1 ? tr(L" item from ") : tr(L" items from ")) +
                               std::to_wstring((int)cart_.size()) +
                               (cart_.size() == 1 ? tr(L" recipe") : tr(L" recipes"));
            float right = rx + rw;
            if (!cart_.empty()) {
                // Quiet: it throws the whole list away in one click, and
                // nothing about it should draw the eye or the pointer
                const wchar_t* text = tr(L"Clear all");
                Gdiplus::RectF w;
                g.MeasureString(text, -1, &buttonFont, Gdiplus::PointF(0, 0), &w);
                Gdiplus::RectF clear(rx + rw - w.Width - scaleF(16), ry, w.Width + scaleF(16), scaleF(20));
                drawButton(g, clear, text, buttonFont, ButtonKind::Ghost, isHot(hoverCraft_, clear),
                           scaleF(R_CONTROL));
                craftHits_.push_back({clear, 25, 0});
                right = clear.X - scaleF(10);
            }
            Gdiplus::RectF r(rx, ry + scaleF(4), right - rx, scaleF(14));
            g.DrawString(sub.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
        }
        ry += scaleF(28);
        if (cart_.empty()) {
            // An empty card rather than a sentence on the bare window: the
            // place the list will be, saying how it gets filled
            const Gdiplus::RectF card(rx, ry, rw, scaleF(56));
            fillRoundRect(g, card, radius, COL_CARD);
            cardEdge(g, card, radius);
            g.DrawString(tr(L"List is empty. Add recipes with the + on the right of "
                         L"a recipe, or with Add to list inside an open recipe."),
                         -1, &rowFont, Gdiplus::RectF(ix, ry, iw, card.Height), &centre, &dimBrush);
            ry = card.GetBottom();
        }

        int seconds = 0;
        const float half = (float)ch - scaleF(48) - ry;
        const int room = (std::max)(1, (int)(half * 0.45f / scaleF(30)));
        if (!cart_.empty()) {
            const float lineH = scaleF(30);
            const int listed = (std::min)((int)cart_.size(), room);
            const bool more = (int)cart_.size() > room;
            const Gdiplus::RectF card(rx, ry, rw,
                                      scaleF(8) + listed * lineH + (more ? scaleF(20) : 0.0f));
            fillRoundRect(g, card, radius, COL_CARD);
            cardEdge(g, card, radius);
            float ly = ry + scaleF(4);
            for (int i = 0; i < (int)cart_.size() && i < room; i++) {
                const CartLine& line = cart_[i];
                if (line.blueprint < 0 || line.blueprint >= CRAFT_BLUEPRINT_COUNT) continue;
                const CraftBlueprint& bp = CRAFT_BLUEPRINTS[line.blueprint];
                seconds += (int)bp.seconds * line.count;
                Gdiplus::RectF row(rx + scaleF(4), ly + scaleF(1), rw - scaleF(8), lineH - scaleF(2));
                if (isHot(hoverCraft_, row)) fillRoundRect(g, row, scaleF(R_CONTROL), COL_HOVER);
                const std::wstring name = toW(bp.name);
                g.DrawString(name.c_str(), -1, &nameFont, Gdiplus::PointF(ix, ly + scaleF(6)), &textBrush);
                Gdiplus::RectF w;
                g.MeasureString(name.c_str(), -1, &nameFont, Gdiplus::PointF(0, 0), &w);
                std::wstring type = L"  \u00B7  " + toW(CRAFT_TYPES[bp.type]);
                if (bp.size >= 0) type += tr(L"  S") + std::to_wstring(bp.size);
                g.DrawString(type.c_str(), -1, &subFont, Gdiplus::PointF(ix + w.Width, ly + scaleF(10)),
                             &faintBrush);
                // No trolley in here, so the stepper's three circles end on
                // the card's inner edge, where the figures under it end too
                cartStepper(g, line.blueprint, ix + iw - scaleF(60), ly + scaleF(5), true, subFont, numFont,
                            centre);
                craftHits_.push_back({row, 1, line.blueprint});
                ly += lineH;
            }
            if (more) {
                g.DrawString((L"+" + std::to_wstring((int)cart_.size() - room) + tr(L" more on the list"))
                                 .c_str(),
                             -1, &subFont, Gdiplus::PointF(ix, ly + scaleF(2)), &faintBrush);
            }
            ry = card.GetBottom();
        }

        // ---- and what that comes to in material ----
        if (!cart_.empty()) {
            ry += scaleF(12);

            // The station and whether it publishes cost and time factors of
            // its own. Both are wanted twice: up here for the two pickers,
            // and again down in the table, where a figure that leans on an
            // assumed 1.0 has to say so.
            const int stIndex = std::clamp(cartStation_, 0, REFINERY_COUNT - 1);
            const bool stationPriced = STATION_FULL[stIndex];

            std::vector<double> scu(CRAFT_MATERIAL_COUNT, 0.0);
            std::vector<int> units(CRAFT_MATERIAL_COUNT, 0), minQ(CRAFT_MATERIAL_COUNT, 0);
            for (const auto& line : cart_) {
                if (line.blueprint < 0 || line.blueprint >= CRAFT_BLUEPRINT_COUNT) continue;
                const CraftBlueprint& bp = CRAFT_BLUEPRINTS[line.blueprint];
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
                return (double)(oreNeeded((float)(scu[m] * CSCU_PER_SCU), stIndex, ore, refineryMethod_) /
                                CSCU_PER_SCU);
            };

            // Wrapped inside the column, not one line running off the window's
            // edge; what the numbers rest on is in the README.
            std::wstring legend = tr(L"—  No data for this ore at this station");
            if (!stationPriced) {
                legend += tr(L"      ~  Approximate: this station publishes no cost "
                          L"or time factors, the ore's defaults are used");
            }
            Gdiplus::RectF legendSize;
            g.MeasureString(legend.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, iw, scaleF(200)), &legendSize);

            // The card goes down before what is on it, so how tall it will be
            // is worked out first, by the rules the drawing below keeps: the
            // rows that fit above the footer - the last of them given up for
            // a line saying so when not all do - and the bill under them only
            // where there is room for all of it.
            const float mrow = scaleF(22);
            const float cardTop = ry;
            const float limit = (float)ch - scaleF(48) - pad;
            const float rowsTop = cardTop + pad + scaleF(22) + scaleF(30) + scaleF(20);
            int shown = (int)order.size();
            const bool cut = rowsTop + shown * mrow > limit;
            if (cut) shown = (std::max)(0, (int)((limit - rowsTop - scaleF(16)) / mrow));
            double rawSeen = 0.0;
            for (int i = 0; i < shown; i++) rawSeen += rawOf(order[i]);
            const float rowsEnd = rowsTop + shown * mrow + (cut ? scaleF(16) : 0.0f);
            const float billH = scaleF(8 + 10 + 20 + 18 + 2) + legendSize.Height;
            const bool bill = rawSeen > 0.0 && !cut && rowsEnd + billH <= limit;
            const Gdiplus::RectF card(rx, cardTop, rw, (bill ? rowsEnd + billH : rowsEnd) + pad - cardTop);
            fillRoundRect(g, card, radius, COL_CARD);
            cardEdge(g, card, radius);
            ry = cardTop + pad;

            g.DrawString(tr(L"MATERIALS TO MINE"), -1, &smallFont, Gdiplus::PointF(ix, ry), &faintBrush);
            {
                std::wstring t;
                if (seconds >= 3600) t = std::to_wstring(seconds / 3600) + tr(L" h ") +
                                         std::to_wstring((seconds % 3600) / 60) + tr(L" min crafting");
                else t = std::to_wstring((seconds + 59) / 60) + tr(L" min crafting");
                Gdiplus::RectF r(ix, ry + scaleF(1), iw, scaleF(14));
                g.DrawString(t.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
            }
            ry += scaleF(22);

            // Where and how it gets refined. The recipes ask for REFINED
            // material; what has to come out of a rock is more, by however
            // much the refinery keeps. Both cycle on a click - two settings
            // are not worth a dialog.
            {
                const Refinery& st = REFINERIES[stIndex];
                const RefiningMethod& me = REFINING_METHODS[refineryMethod_];
                // Two dropped lists, drawn like every field that drops one:
                // a surface and a hairline, brighter under the pointer, amber
                // while its list is down, and a chevron saying which way it
                // goes. Accent-coloured words that cycle on a click read as a
                // caption, not as something to pick.
                Gdiplus::StringFormat oneLine;
                oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
                const Gdiplus::RectF lineBox(ix, ry - scaleF(2), iw, scaleF(22));
                g.DrawString(tr(L"Refined at"), -1, &subFont, lineBox, &oneLine, &faintBrush);
                Gdiplus::RectF w1;
                g.MeasureString(tr(L"refined at"), -1, &subFont, Gdiplus::PointF(0, 0), &w1);
                float px = ix + w1.Width + scaleF(6);
                auto pick = [&](const std::wstring& text, int kind) {
                    Gdiplus::RectF w;
                    g.MeasureString(text.c_str(), -1, &fieldFont, Gdiplus::PointF(0, 0), &w);
                    Gdiplus::RectF box(px, ry - scaleF(2), w.Width + scaleF(34), scaleF(22));
                    const bool open = cartPickOpen_ == kind;
                    const bool hot = isHot(hoverCraft_, box);
                    fillRoundRect(g, box, scaleF(R_CONTROL), (open || hot) ? COL_HOVER : COL_CARD_HI);
                    strokeRoundRect(g, box, scaleF(R_CONTROL),
                                    open ? tint(COL_ACCENT, 200) : (hot ? tint(COL_TEXT, 40) : COL_BORDER));
                    Gdiplus::RectF nameRect(box.X + scaleF(9), box.Y, box.Width - scaleF(28), box.Height);
                    g.DrawString(text.c_str(), -1, &fieldFont, nameRect, &oneLine, &textBrush);
                    chevron(g, box.X + box.Width - scaleF(13), box.Y + box.Height / 2, scaleF(3.5f), scaleF(1.4f),
                            open ? COL_ACCENT : (hot ? COL_TEXT : COL_TEXT_DIM), open);
                    craftHits_.push_back({box, kind, 0});
                    if (open) cartPickAnchor_ = box;
                    px += box.Width + scaleF(8);
                };
                pick(toW(st.name), 30);
                g.DrawString(tr(L"by"), -1, &subFont, Gdiplus::RectF(px, lineBox.Y, scaleF(20), lineBox.Height), &oneLine,
                             &faintBrush);
                px += scaleF(18);
                pick(toW(me.name), 31);

                // Which station would leave the least to mine. Suggested,
                // never applied: the player may be flying somewhere for
                // reasons this window knows nothing about. Clicking it takes
                // the suggestion, which is a choice and not an override.
                //
                // Weighted by how much of each material the list wants, not a
                // flat average over them: a station that is kind to the one
                // ore you need a hundred of beats one that is kind to three
                // you need a pinch of.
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
                            const float need = (float)in.scu * l.count * CSCU_PER_SCU;
                            raw += oreNeeded(need, s, o, refineryMethod_);
                            any = true;
                        }
                    }
                    if (!any) continue;
                    if (best < 0 || raw < bestRaw) { best = s; bestRaw = raw; }
                }
                if (best >= 0) {
                    // A quiet button at the right end of the line: words, and
                    // a surface under the pointer. Where the two fields are
                    // long enough to reach it, it says less rather than
                    // running into them, and at the last it gives up letters.
                    const bool already = (best == stIndex);
                    const std::wstring where = toW(REFINERIES[best].name);
                    std::wstring text = tr(L"Best refinery: ") + where;
                    if (already) text += L"  ✓";
                    Gdiplus::RectF w;
                    g.MeasureString(text.c_str(), -1, &fieldFont, Gdiplus::PointF(0, 0), &w);
                    if (ix + iw - w.Width - scaleF(12) < px) {
                        text = tr(L"Best: ") + where;
                        if (already) text += L"  ✓";
                        g.MeasureString(text.c_str(), -1, &fieldFont, Gdiplus::PointF(0, 0), &w);
                    }
                    const bool squeezed = ix + iw - w.Width - scaleF(12) < px;
                    const float boxX = squeezed ? px : ix + iw - w.Width - scaleF(12);
                    Gdiplus::RectF box(boxX, ry - scaleF(2), ix + iw - boxX, scaleF(22));
                    const bool hot = !already && isHot(hoverCraft_, box);
                    if (!already && !squeezed) {
                        drawButton(g, box, text.c_str(), fieldFont, ButtonKind::Ghost, hot, scaleF(R_CONTROL));
                    } else {
                        // Taken already, or cut short: the same words, set
                        // against the right end and trimmed where they must be
                        if (hot) fillRoundRect(g, box, scaleF(R_CONTROL), COL_HOVER);
                        Gdiplus::RectF at(box.X, box.Y, box.Width - scaleF(6), box.Height);
                        Gdiplus::StringFormat rightLine;
                        rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
                        rightLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                        rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                        rightLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
                        g.DrawString(text.c_str(), -1, &fieldFont, at, &rightLine,
                                     already ? &faintBrush : (hot ? &textBrush : &dimBrush));
                    }
                    if (!already) craftHits_.push_back({box, 32, best});
                }
            }
            ry += scaleF(30);

            double rawTotal = 0.0, refinedTotal = 0.0, costTotal = 0.0, refineSeconds = 0.0;

            // Four columns of fixed width rather than a run of text ending
            // wherever it ends. Every figure is a number to compare with the
            // one above it, and comparing is what columns are for.
            const float colGap = scaleF(10);
            const float wTime = scaleF(64), wCost = scaleF(80);
            const float wRefined = scaleF(86), wMined = scaleF(92);
            const float xTime = ix + iw - wTime;
            const float xCost = xTime - colGap - wCost;
            const float xRefined = xCost - colGap - wRefined;
            const float xMined = xRefined - colGap - wMined;
            auto column = [&](float x, float w, float top, const std::wstring& text,
                              Gdiplus::Font& face, Gdiplus::Brush* ink) {
                if (text.empty()) return;
                Gdiplus::RectF box(x, top, w, scaleF(16));
                g.DrawString(text.c_str(), -1, &face, box, &rightAlign, ink);
            };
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
            // the heading says what each column is AND what it is counted
            // in, so the total needs no units line under it
            column(xMined, wMined, ry, tr(L"TO MINE · SCU"), subFont, &faintBrush);
            column(xRefined, wRefined, ry, tr(L"REFINED · SCU"), subFont, &faintBrush);
            column(xCost, wCost, ry, tr(L"COST · aUEC"), subFont, &faintBrush);
            column(xTime, wTime, ry, tr(L"TIME"), subFont, &faintBrush);
            ry += scaleF(16);
            hairline(g, ix, ry - scaleF(3), ix + iw);
            ry += scaleF(4);

            for (int i = 0; i < shown; i++) {
                const int m = order[i];
                // the ore finder knows where it comes out of the ground, and
                // the name lights up as the link it is
                const Gdiplus::RectF link(ix - scaleF(6), ry, iw * 0.4f, mrow);
                const bool hot = isHot(hoverCraft_, link);
                Gdiplus::SolidBrush chipBrush(getMineralColor(CRAFT_MATERIALS[m].name));
                g.FillEllipse(&chipBrush, ix, ry + scaleF(6), scaleF(8), scaleF(8));
                g.DrawString(toW(CRAFT_MATERIALS[m].name).c_str(), -1, &rowFont,
                             Gdiplus::PointF(ix + scaleF(14), ry), hot ? &accentBrush : &textBrush);
                if (minQ[m] > 1) {
                    // Beside the name, where there is room; the right is where
                    // the figures are.
                    Gdiplus::RectF nw;
                    g.MeasureString(toW(CRAFT_MATERIALS[m].name).c_str(), -1, &rowFont,
                                    Gdiplus::PointF(0, 0), &nw);
                    g.DrawString((tr(L"Quality ") + std::to_wstring(minQ[m]) + L"+").c_str(), -1,
                                 &subFont,
                                 Gdiplus::PointF(ix + scaleF(20) + nw.Width, ry + scaleF(3)),
                                 &faintBrush);
                }
                // What the recipes want is REFINED. What has to come out of
                // the rock is that divided by what the refinery keeps - which
                // is the number to go mining with, so it leads.
                const int ore = refineryIndexOfCraftMaterial(m);
                const double raw = rawOf(m);
                // Both figures on one line: the row is wide and stacking them
                // would waste it. Mined leads because that is what you go and do;
                // refined trails in the quieter ink because that is what the
                // recipe actually asked for.
                // Everything this ONE material costs, on this one line. A
                // total in SCU across different ores only says whether it
                // fits in the hold; what a trip is planned from is per ore.
                RefiningResult job{0.0f, 0.0f, 0.0f, false};
                if (raw > 0.0) {
                    job = refine((float)(raw * CSCU_PER_SCU), stIndex, ore, refineryMethod_);
                }
                auto two = [](double v) {
                    std::wstringstream s;
                    s << std::fixed << std::setprecision(2) << v;
                    return s.str();
                };
                if (raw > 0.0) {
                    // The amount always holds - the yield base is measured and
                    // the station modifier is game data. The bill and the wait
                    // only hold where the ore has published factors, so where
                    // it has not they are dashes rather than a plausible 1.0.
                    const bool priced = ORE_REFINING[ore].known;
                    // Nine of the twenty stations have no cost or time factors
                    // of their own either - Levski among them - and there a 1.0
                    // stands in for them. The ore factors still carry the figure,
                    // so a dash would throw away something useful; the sibling
                    // stations that DO publish theirs sit between 0.79 and 1.18,
                    // so it is a figure with about a tenth of slack in it. That
                    // is what the tilde says, and the footer spells it out.
                    const std::wstring about = stationPriced ? L"" : L"~";
                    column(xMined, wMined, ry + scaleF(1), two(raw), numFont, &textBrush);
                    column(xRefined, wRefined, ry + scaleF(2), two(scu[m]), subFont, &faintBrush);
                    column(xCost, wCost, ry + scaleF(2),
                           priced ? about + money(job.cost) : std::wstring(L"—"), subFont, &faintBrush);
                    column(xTime, wTime, ry + scaleF(2),
                           priced ? about + clock(job.seconds) : std::wstring(L"—"), subFont,
                           &faintBrush);
                } else if (scu[m] > 0.0) {
                    // This ore is in no refinery profile at all - Ouratite,
                    // Aslarite, Riccite and Stileron are the four - so whether
                    // a refinery even takes it is not known here, never mind
                    // at what rate. A dash in every column says that; a blank
                    // would leave the reader to spot the gap and guess why.
                    column(xMined, wMined, ry + scaleF(1), L"—", numFont, &faintBrush);
                    column(xRefined, wRefined, ry + scaleF(1), two(scu[m]), numFont, &textBrush);
                    column(xCost, wCost, ry + scaleF(2), L"—", subFont, &faintBrush);
                    column(xTime, wTime, ry + scaleF(2), L"—", subFont, &faintBrush);
                }
                if (units[m] > 0) {
                    // counted in pieces, not volume - it has no refining step
                    column(xMined, wMined, ry + scaleF(1),
                           std::to_wstring(units[m]) + tr(L" pcs"), numFont, &textBrush);
                }
                rawTotal += raw;
                refinedTotal += (raw > 0.0) ? scu[m] : 0.0;
                // Only priced ores go into the bill; adding a zero for one
                // whose cost is unknown would read as "free"
                if (raw > 0.0 && ORE_REFINING[ore].known) {
                    costTotal += job.cost;
                    refineSeconds += job.seconds;
                }
                craftHits_.push_back({link, 3, m});
                ry += mrow;
            }
            if (cut && !order.empty()) {
                g.DrawString(tr(L"(Window too short - Enlarge it to see the rest)"), -1,
                             &subFont, Gdiplus::PointF(ix + scaleF(14), ry), &faintBrush);
                ry += scaleF(16);
            }

            // ---- and what the whole run comes to, added up like a bill ----
            if (bill) {
                ry += scaleF(8);
                hairline(g, ix, ry, ix + iw);
                ry += scaleF(10);
                // The totals sit in the same columns the rows above use, so
                // the footer reads as the last line of the table rather than
                // a paragraph stuck underneath it. Only what genuinely adds
                // up across different ores is here: volume, money, time. The
                // figures are the amber; the word in front of them is not.
                {
                    std::wstringstream v;
                    v << std::fixed << std::setprecision(2) << rawTotal;
                    g.DrawString(tr(L"TOTAL"), -1, &smallFont, Gdiplus::PointF(ix, ry), &dimBrush);
                    column(xMined, wMined, ry - scaleF(1), v.str(), numFont, &accentBrush);
                    const std::wstring about = stationPriced ? L"" : L"~";
                    column(xCost, wCost, ry, about + money(costTotal), numFont, &accentBrush);
                    column(xTime, wTime, ry, about + clock(refineSeconds), numFont,
                           &accentBrush);
                    ry += scaleF(20);
                }
                {
                    g.DrawString(tr(L"Then crafting"), -1, &subFont,
                                 Gdiplus::PointF(ix, ry - scaleF(3)), &faintBrush);
                    column(xTime, wTime, ry - scaleF(4), clock((double)seconds), subFont, &textBrush);
                    ry += scaleF(18);
                }
                // The yield is measured: nine work orders at Levski pin it
                // exactly. The bill and the clock are measured for aluminium;
                // other ores keep their proportions scaled to it.
                {
                    Gdiplus::RectF box(ix, ry + scaleF(2), iw, legendSize.Height + scaleF(4));
                    g.DrawString(legend.c_str(), -1, &subFont, box, nullptr, &faintBrush);
                }
            }
            ry = card.GetBottom();
        }
    }

    if ((int)rows.size() > fit && !cartOpen_) {
        std::wstring more = tr(L"Showing ") + std::to_wstring(craftScroll_ + 1) + L"\u2013" +
                            std::to_wstring((std::min)((int)rows.size(), craftScroll_ + fit)) +
                            tr(L"  \u00B7  Scroll with mouse wheel");
        Gdiplus::RectF r(rx, (float)ch - scaleF(58), rw, scaleF(14));
        g.DrawString(more.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
    }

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
}

}  // namespace SCMiner
