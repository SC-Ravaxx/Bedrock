// The Edit ship card: a fit's heads, modules and gadgets, the place picker
// and the ship picker. The fits themselves are kept by ShipFits.cpp.
#include "Cockpit.h"
#include "Lang.h"

namespace SCMiner {

namespace K = cockpit;

// The places list as its approved sheet has it (dichte\backup_places_cockpit), px at 100 %
constexpr float PLACE_ROW = 21.0f;     // a place's row: today's pitch
constexpr float FOLLOW_H = 32.0f;      // "Follow game log", the first row under the head
constexpr float PLACE_LABEL = 25.0f;   // the systems' names over their columns
constexpr float PLACE_FOOT = 6.0f;

std::wstring MinerGUI::moduleListWords(const MiningModule& m) {
    std::wstring out = m.active ? tr(L"Active") : L"";
    for (const GearEffect& e : moduleEffects(m)) {
        // signed as the i prints it: a whole figure as such, a part where
        // the file has one (Overrun's resistance -24.8)
        wchar_t figure[32];
        std::swprintf(figure, 32, e.by == std::round(e.by) ? L"%+.0f %%" : L"%+.1f %%", e.by);
        if (!out.empty()) out += L"  \u00B7  ";
        out += figure;
        out += L' ';
        out += shownW(e.what);
    }
    return out;
}

// What a typed filter is matched against: the short name, the words the
// row shows, and a word for each figure that moved as the module's file
// names it - "filter" finds the FLTRs, "danger" what moves the
// catastrophic charge rate.
static std::wstring moduleSearchText(const MiningModule& m) {
    std::wstring text = toW(moduleShortName(m));
    const std::wstring effect = MinerGUI::moduleListWords(m);
    if (!effect.empty()) {
        text += L' ';
        text += effect;
    }
    text += m.active ? tr(L" active") : tr(L" passive");
    struct Word { float by; const wchar_t* name; };
    const Word words[] = {
        {(m.power - 1.0f) * 100.0f, tr(L"power")},
        {m.window, tr(L"window")},
        {m.rate, tr(L"rate")},
        {m.filter, tr(L"filter")},
        {m.resistance, tr(L"resistance")},
        {m.instability, tr(L"instability")},
        {m.shatter, tr(L"shatter")},
        {m.danger, tr(L"danger")},
        {m.extraction, tr(L"extraction")},
    };
    for (const Word& w : words) {
        if (w.by == 0) continue;
        text += L' ';
        text += w.name;
    }
    return text;
}

// What stands behind an info mark, under it while the pointer is on the mark: a card its words wide, kept left of
// `right` (kit candidate)
static void drawInfoCard(Gdiplus::Graphics& g, float px, const Gdiplus::RectF& mark,
                         const std::vector<std::wstring>& lines, float right) {
    float wide = 0;
    for (const std::wstring& line : lines) wide = (std::max)(wide, K::textWidth(g, px, line, K::Style::Small));
    wide += 24 * px;
    const float x = (std::max)(16 * px, (std::min)(mark.X - 12 * px, right - wide));
    const float y = mark.GetBottom() + 6 * px;
    K::panel(g, px, x, y, wide, (16 * (float)lines.size() + 12) * px, COL_CARD_HI, K::boxInk());
    for (size_t i = 0; i < lines.size(); i++) {
        K::text(g, px, x + 12 * px, y + (18 + 16 * (float)i) * px, lines[i], K::Style::Small);
    }
}

// ---- Edit ship: a page of panels, as its approved sheet has it (dichte\loadout_feedback_cockpit) -------------------
// Heights and places in px at 100 %, from each panel's top
constexpr float LOADOUT_TOP = 57.0f;    // the first panel, under the window's header
constexpr float SHIP_HEAD = 33.0f;      // the ship panel without its head tiles ...
constexpr float SHIP_TILES = 56.0f;     // ... which add this
constexpr float TILE_H = 40.0f;
constexpr float KIND_LINE = 18.0f;      // the kind of ship under its name, where it does not fit beside it
constexpr float SLOT_GAP = 8.0f;
constexpr float NOTE_LINE = 15.0f;

// Laser power, range and module slots (kit candidates), from the sheet's script
constexpr const char* ICON_BOLT = "M9.2 1.8L3.8 9h3.8l-.8 5.2L12.2 7H8.4Z";
constexpr const char* ICON_RANGE = "M2 4.4v7.2M14 4.4v7.2M4.4 8h7.2M6.4 6L4.4 8l2 2M9.6 6l2 2-2 2";
constexpr const char* ICON_SLOTS = "M2.4 2.4h4.4v4.4H2.4ZM9.2 2.4h4.4v4.4H9.2ZM2.4 9.2h4.4v4.4H2.4Z";

// A head's stock figures on one line, as its list row has them and the head panel splits them (laserFacts)
static std::wstring laserStock(const MiningLaser& l) {
    wchar_t stats[96];
    printInto(stats, 96, l.slots == 1 ? tr(L"%ls  ·  %.0f m  ·  %d slot") : tr(L"%ls  ·  %.0f m  ·  %d slots"),
              formatNumber((int)std::lround(l.fracture)).c_str(), l.fullRange, l.slots);
    return std::wstring(stats);
}

std::vector<std::wstring> MinerGUI::laserFacts(const std::wstring& stock) {
    const std::wstring between = L"  \u00B7  ";
    std::vector<std::wstring> facts;
    size_t from = 0;
    for (size_t at = stock.find(between); at != std::wstring::npos; at = stock.find(between, from)) {
        facts.push_back(stock.substr(from, at - from));
        from = at + between.size();
    }
    facts.push_back(stock.substr(from));
    return facts;
}

// The ship: its name (a click types over it), Remove, the way out, and a tile for each head it flies
float MinerGUI::drawShipPanel(Gdiplus::Graphics& g, float x, float y, float w) {
    const float px = scaleF(1.0f);
    Gdiplus::Font titleFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat titleLine;
    titleLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    titleLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    const float mid = y + scaleF(16.5f);
    const float nameX = x + scaleF(K::PANEL_PAD + 22);
    const Gdiplus::RectF close(x + w - scaleF(30), mid - scaleF(12), scaleF(24), scaleF(24));
    // ...and beside it the way to be rid of this ship. Twice: the first
    // press only asks, and anything else pressed in between forgets it.
    const wchar_t* removeText = removeArmed_ ? tr(L"Click again to remove") : tr(L"Remove");
    const float removeW = K::buttonWidth(g, px, removeText);
    const Gdiplus::RectF removeRect(x + w - scaleF(34) - removeW, mid - scaleF(12), removeW, scaleF(24));

    // The title is the ship's own name, the player's to choose - a click
    // on it and it is typed over where it stands. The kind of ship beside it,
    // where the name does not say; under it, where it does not fit beside it
    // whole (chosen without the hover's words, so nothing moves under the
    // pointer).
    const float fieldEnd = (fit_ >= 0 ? removeRect.X : close.X) - scaleF(8);
    const Gdiplus::RectF titleField(nameX - scaleF(6), y + scaleF(3), fieldEnd - (nameX - scaleF(6)), scaleF(27));
    const bool titleHot = fit_ >= 0 && isHot(hoverMain_, titleField);
    const std::wstring title = fit_ >= 0 ? fitTitle() : std::wstring(tr(L"Edit ship"));
    const float titleRoom = titleField.GetRight() - nameX - scaleF(6);
    Gdiplus::RectF titleW;
    g.MeasureString(title.c_str(), -1, &titleFont, Gdiplus::PointF(0, 0), &titleW);
    const float after = nameX + (std::min)(titleW.Width, titleRoom) + scaleF(6);
    std::wstring kind;
    if (ship_ && title != toW(ship_->name)) kind = toW(ship_->name);
    const bool kindBelow = !kind.empty() && lineWidth(g, kind, rowFont) > titleField.GetRight() - scaleF(6) - after;
    const bool tiles = heads_.size() > 1;
    const float band = scaleF(SHIP_HEAD + (kindBelow ? KIND_LINE : 0.0f));
    const float h = band + (tiles ? scaleF(SHIP_TILES) : 0.0f);

    K::panel(g, px, x, y, w, h);
    K::panelHead(g, px, x, y, w, K::Icon::Ship, L"", {.rule = tiles && !kindBelow});
    if (tiles && kindBelow) K::rowRule(g, px, x, y + band - 1, w);

    // the way out, top right: quiet until the pointer is on it
    if (isHot(hoverMain_, close)) fillRoundRect(g, close, scaleF(12), COL_HOVER);
    {
        Gdiplus::Pen cross(isHot(hoverMain_, close) ? COL_TEXT : COL_TEXT_DIM, scaleF(1.5f));
        const float cx = close.X + close.Width / 2, r = scaleF(4);
        g.DrawLine(&cross, cx - r, mid - r, cx + r, mid + r);
        g.DrawLine(&cross, cx + r, mid - r, cx - r, mid + r);
    }
    loadoutHits_.push_back({close, 4, 0});
    if (fit_ >= 0) {
        if (removeArmed_) {
            drawButton(g, removeRect, removeText, K::font(K::Style::Button, px), ButtonKind::Danger,
                       isHot(hoverMain_, removeRect), scaleF(R_CONTROL));
        } else {
            K::button(g, px, removeRect.GetRight(), mid, removeText, {.hover = hoverMain_});
        }
        loadoutHits_.push_back({removeRect, 7, 0});
    }

    // The name's capitals in the band's middle, where Remove and the x
    // stand too - placed by their ink, not by the face's line (inkMiddle);
    // what stands beside it on its baseline
    const float titleTop =
        std::round(mid - inkMiddle(tr(L"H"), markFamily(), Gdiplus::FontStyleRegular, scaleF(Type::TITLE)));
    const float besideTop = std::round(titleTop + fontAscent(titleFont) - fontAscent(rowFont));
    if (nameEditing_) {
        fillRoundRect(g, titleField, scaleF(R_CONTROL), COL_CARD_HI);
        strokeRoundRect(g, titleField, scaleF(R_CONTROL), tint(COL_ACCENT, 220));
        // What is typed, then the caret - a bar, not a "|": the glyph hangs
        // below the line into the frame. The name as it stood, untouched,
        // is marked; nothing typed shows the name it will keep, quietly,
        // behind the caret. Mark and caret share the field's middle with
        // the letters.
        Gdiplus::StringFormat typedLine;   // (a typed space moves the caret on)
        typedLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
        const float pad = lineLead(titleFont);
        const float textX = nameX - pad;
        // (as the line is drawn, where the caret stands after it)
        const float typedW =
            typedCaretX(g, nameEntry_, nameEntry_.size(), titleFont, Gdiplus::PointF(textX, titleTop), &typedLine) -
            (textX + pad);
        const float barH = std::round(scaleF(20));
        const float barY = std::round(mid - barH / 2);
        if (nameSelected_ && !nameEntry_.empty()) {
            fillRoundRect(g,
                          Gdiplus::RectF(std::round(textX + pad - scaleF(3)), barY - scaleF(1), typedW + scaleF(6),
                                         barH + scaleF(2)),
                          scaleF(4), tint(COL_ACCENT, 77));
        }
        g.DrawString(nameEntry_.c_str(), -1, &titleFont, Gdiplus::PointF(textX, titleTop), &typedLine, &textBrush);
        const float caretX = std::round(textX + pad + typedW + (nameEntry_.empty() ? 0.0f : scaleF(3)));
        g.FillRectangle(&textBrush, Gdiplus::RectF(caretX, barY, (std::max)(1.0f, std::round(scaleF(2))), barH));
        if (nameEntry_.empty()) {
            g.DrawString(fitTitle().c_str(), -1, &titleFont, Gdiplus::PointF(caretX + scaleF(5) - pad, titleTop),
                         &faintBrush);
        }
    } else {
        if (titleHot) fillRoundRect(g, titleField, scaleF(R_CONTROL), COL_HOVER);
        // (a box as tall as the line: the descenders of "Prospector" hang
        // below the 26 px the name itself takes)
        g.DrawString(title.c_str(), -1, &titleFont,
                     Gdiplus::RectF(nameX - lineLead(titleFont), titleTop, titleRoom + lineLead(titleFont), scaleF(31)),
                     &titleLine, &textBrush);
        std::wstring beside = kindBelow ? std::wstring() : kind;
        if (titleHot) beside += beside.empty() ? tr(L"Click to rename") : tr(L"  ·  Click to rename");
        if (!beside.empty() && after < titleField.GetRight() - scaleF(20)) {
            g.DrawString(beside.c_str(), -1, &rowFont,
                         Gdiplus::RectF(after, besideTop, titleField.GetRight() - scaleF(6) - after, scaleF(16)),
                         &titleLine, &faintBrush);
        }
    }
    if (kindBelow) {
        g.DrawString(kind.c_str(), -1, &rowFont,
                     Gdiplus::RectF(nameX - lineLead(rowFont), y + scaleF(29), titleRoom, scaleF(18)), &titleLine,
                     &faintBrush);
    }
    if (fit_ >= 0) loadoutHits_.push_back({titleField, 6, 0});

    // --- which head, when the ship flies more than one: a tile each, its
    // place over its laser, the one being edited tinted and outlined
    if (tiles) {
        const float gap = scaleF(SLOT_GAP);
        const float tileW = (w - 2 * scaleF(K::PANEL_PAD) - gap * (float)(heads_.size() - 1)) / (float)heads_.size();
        float tx = x + scaleF(K::PANEL_PAD);
        for (size_t i = 0; i < heads_.size(); i++) {
            const Gdiplus::RectF tab(tx, y + band + scaleF(8), tileW, scaleF(TILE_H));
            const bool here = ((int)i == headShown_);
            fillRoundRect(g, tab, scaleF(R_CONTROL),
                          here ? K::chosenFace() : isHot(hoverMain_, tab) ? COL_HOVER : COL_CARD_HI);
            if (here) strokeRoundRect(g, tab, scaleF(R_CONTROL), COL_ACCENT);
            // The same names the rock view uses. It says to hold the LEFT arm at 61 %,
            // so this is where the player says which laser the left arm carries - the
            // two have to agree or neither means anything.
            K::text(g, px, tx + scaleF(12), tab.Y + scaleF(16), K::caps(headPlace((int)i)), K::Style::Label,
                    here ? COL_ACCENT : COL_TEXT_FAINT);
            if (const MiningLaser* l = heads_[i].laser) {
                K::text(g, px, tx + scaleF(12), tab.Y + scaleF(32),
                        K::cut(g, px, laserShortName(*l), K::Style::Body, tileW - scaleF(20)), K::Style::Body,
                        here ? COL_TEXT : COL_TEXT_DIM);
            }
            loadoutHits_.push_back({tab, 5, (int)i});
            tx += tileW + gap;
        }
    }
    return y + h;
}

// The head: its laser out of a list, that laser's stock figures, and what a crafted one prints on itself. Gives back
// the laser's field, under which its list drops
float MinerGUI::drawHeadPanel(Gdiplus::Graphics& g, float x, float y, float w, Gdiplus::RectF& laserField) {
    const float px = scaleF(1.0f);
    const float left = x + scaleF(K::PANEL_PAD);
    const float wide = w - 2 * scaleF(K::PANEL_PAD);
    // A one-seat ship shows what it carries on its mining HUD, and what is
    // read there is this fit's from then on (setSeenLoadout) - said here, or
    // a head picked on this card would seem not to stick
    const std::vector<std::wstring> fromHud =
        ship_ && ship_->heads == 1
            ? fittedRows(fitLines(g, tr(L"Laser head and modules read from the mining HUD in flight"),
                                  K::font(K::Style::Small, px), wide))
            : std::vector<std::wstring>();
    // from the panel's top: the rule over the crafted bonus
    const float rule = !ship_ ? 33.0f : loadout_.laser ? 99.0f : 75.0f;
    const float h = scaleF(rule + 42 + (fromHud.empty() ? 0.0f : NOTE_LINE * (float)fromHud.size() + 3));
    K::panel(g, px, x, y, w, h);
    K::panelHead(g, px, x, y, w, K::Icon::Laser, tr(L"LASER HEAD"),
                 {.sub = heads_.size() > 1 ? headPlace(headShown_) : std::wstring()});
    if (ship_) {
        // A field, not a standing list: six heads open took the room the
        // stats need. The list drops under the field, drawn last so it lies
        // over the page, and a click anywhere else puts it away - in the
        // phone's picture as well, where a tap on the field opens it.
        const MiningLaser* l = loadout_.laser;
        laserField = K::dropdown(g, px, left, y + scaleF(54),
                                 l ? toW(l->name) : std::wstring(tr(L"Select a laser head")),
                                 {.w = wide, .empty = !l, .open = laserPickerOpen_, .hover = hoverMain_});
        loadoutHits_.push_back({laserField, 8, 0});
        if (l) {
            const std::vector<std::wstring> facts = laserFacts(laserStock(*l));
            const char* const marks[] = {ICON_BOLT, ICON_RANGE, ICON_SLOTS};
            float at = left;
            for (size_t i = 0; i < facts.size() && i < std::size(marks); i++) {
                at = K::iconValue(g, px, at, y + scaleF(86), marks[i], facts[i]) + scaleF(16);
            }
        }
        K::rowRule(g, px, x, y + scaleF(rule), w);
    }

    // --- what a crafted head prints on itself
    // Per head, not per ship: three heads on a MOLE are three separate
    // items, and a crafted one among stock ones is the normal case.
    const float base = y + scaleF(rule + 25);
    const float labelEnd = K::groupLabel(g, px, left, base, tr(L"CRAFTED BONUS"));
    const Gdiplus::RectF field(left + wide - scaleF(96), y + scaleF(rule + 9), scaleF(96), scaleF(24));
    if (phonePainting_) {
        // A phone's picture has the figure, not the field: it is typed at
        // the PC, and the words on how to read it off the item go with it
        const std::wstring shown = (craftedEntry_.empty() ? std::wstring(L"0") : toW(craftedEntry_)) + L" %";
        K::text(g, px, left + wide, base, shown, K::Style::Body, craftedEntry_.empty() ? COL_TEXT_FAINT : COL_TEXT,
                K::Align::Right);
    } else {
        craftInfo_ = K::infoMark(g, px, labelEnd + scaleF(12), base - scaleF(4), COL_TEXT_FAINT);
        if (isHot(hoverMain_, craftInfo_)) K::infoMark(g, px, labelEnd + scaleF(12), base - scaleF(4), COL_ACCENT);
        const std::wstring typed = toW(craftedEntry_);
        const bool written = craftedEditing_ || !typed.empty();
        K::field(g, px, field.X, field.Y, field.Width, written ? typed + L" %" : std::wstring(),
                 {.hint = L"0 %", .focus = craftedEditing_, .caret = typed.size(), .hover = hoverMain_});
        loadoutHits_.push_back({field, 3, 0});
    }
    float noteBase = y + scaleF(rule + 49);
    for (const std::wstring& line : fromHud) {
        K::text(g, px, left, noteBase, line, K::Style::Small, COL_TEXT_FAINT);
        noteBase += scaleF(NOTE_LINE);
    }
    return y + h;
}

// What the head puts out. Two rows of the same five figures: the laser on its
// own, then that laser once the modules and the craft have had their say. Both
// come from outputOf, so the card and the rock cannot disagree, and a stock
// head with nothing fitted prints the same number twice. Power is the fracture
// figure. The other four are the change from a stock 100, the way instability
// already was: 90 reads as -10 %.
float MinerGUI::drawStatsPanel(Gdiplus::Graphics& g, float x, float y, float w) {
    const float px = scaleF(1.0f);
    const float left = x + scaleF(K::PANEL_PAD);
    MiningLoadout bare;
    bare.laser = loadout_.laser;
    const LaserOutput base = outputOf(bare);
    const LaserOutput out = outputOf(loadout_);
    auto lineOf = [](const LaserOutput& o) {
        // Window, rate and resistance arrive as a percent of stock.
        // Instability arrives as the change itself. All four print as
        // that change: 90 is -10 %.
        auto rel = [](double fromStock) {
            const long n = std::lround(fromStock);
            return (n >= 0 ? L"+" : L"") + std::to_wstring(n) + L" %";
        };
        return std::array<std::wstring, 5>{
            formatNumber((int)std::lround(o.fracture)),
            rel(o.window - 100.0),
            rel(o.rate - 100.0),
            rel(o.resistance - 100.0),
            rel(o.instability),
        };
    };
    const std::array<std::wstring, 5> baseFigures = lineOf(base);
    const std::array<std::wstring, 5> finalFigures = lineOf(out);
    // FINAL counts an active module as running, as the rock view does,
    // and says for how long in its words, under its figures
    std::wstring runs = shownW(whileRuns(countedModules(loadout_)));   // " while Surge runs, 15 s"
    while (!runs.empty() && runs[0] == L' ') runs.erase(0, 1);
    if (!runs.empty()) runs[0] = (wchar_t)::towupper(runs[0]);

    const float h = scaleF(runs.empty() ? 118.0f : 134.0f);
    K::panel(g, px, x, y, w, h);
    K::panelHead(g, px, x, y, w, K::Icon::Chart, tr(L"LASER STATS"),
                 {.sub = heads_.size() > 1 ? headPlace(headShown_) : std::wstring()});
    // (the rock card's words; the overlay alone has RES and INST, for room)
    static const wchar_t* const names[5] = {TR_NOOP(L"POWER"), TR_NOOP(L"WINDOW"), TR_NOOP(L"RATE"), TR_NOOP(L"RESISTANCE"), TR_NOOP(L"INSTABILITY")};
    // the columns' places from the panel's edge: the sheet's, at 460 wide
    const float at[5] = {64, 146, 214, 282, 368};
    std::vector<K::Column> columns;
    for (int i = 0; i < 5; i++) columns.push_back({x + scaleF(at[i]), tr(names[i])});
    K::columnLabels(g, px, y + scaleF(36), columns);
    K::groupLabel(g, px, left, y + scaleF(74), tr(L"BASE"));
    K::groupLabel(g, px, left, y + scaleF(103), tr(L"FINAL"));
    for (int i = 0; i < 5; i++) {
        const float cx = columns[(size_t)i].x;
        K::text(g, px, cx, y + scaleF(74), baseFigures[(size_t)i], K::Style::Number, COL_TEXT_DIM);
        K::text(g, px, cx, y + scaleF(103), finalFigures[(size_t)i], i == 0 ? K::Style::Key : K::Style::Number,
                i == 0 ? COL_ACCENT : COL_TEXT);
    }
    if (!runs.empty()) {
        K::text(g, px, columns[0].x, y + scaleF(121),
                K::cut(g, px, runs, K::Style::Small, x + w - scaleF(K::PANEL_PAD) - columns[0].x), K::Style::Small,
                COL_TEXT_FAINT);
    }
    return y + h;
}

// One field per slot. Three always, in a row: a head with fewer leaves the
// spare fields where they are and dead, so the row does not change shape as
// the laser changes. The open field's list is drawn last, over the page.
float MinerGUI::drawModulesPanel(Gdiplus::Graphics& g, float x, float y, float w,
                                 Gdiplus::RectF (&moduleFields)[3]) {
    const float px = scaleF(1.0f);
    const float left = x + scaleF(K::PANEL_PAD);
    const float wide = w - 2 * scaleF(K::PANEL_PAD);
    const int slots = loadout_.laser ? loadout_.laser->slots : 0;
    int fittedCount = 0;
    for (const MiningModule* m : loadout_.modules)
        if (m) fittedCount++;

    // Of the active modules that cut each other off, only one runs at a
    // time - a second Stampede replaces the first, a Brandt fired after
    // it ends it - so of those one counts here, and the card says which.
    // Surge is the exception and counts every time (see countedModules).
    std::vector<std::wstring> warning;
    {
        std::vector<std::pair<const MiningModule*, int>> cut;
        int copies = 0;
        for (const MiningModule* f : loadout_.modules) {
            if (!f || !cutsOthersOff(*f)) continue;
            copies++;
            bool seen = false;
            for (auto& c : cut) {
                if (c.first == f) { c.second++; seen = true; }
            }
            if (!seen) cut.push_back({f, 1});
        }
        if (copies > 1) {
            std::wstring names;
            for (const auto& c : cut) {
                if (!names.empty()) names += tr(L" and ");
                names += toW(moduleShortName(*c.first));
                if (c.second > 1) names += L" \u00D7" + std::to_wstring(c.second);
            }
            const MiningModule* counted = nullptr;
            for (const MiningModule* m : countedModules(loadout_)) {
                if (cutsOthersOff(*m)) counted = m;
            }
            const std::wstring line = names + tr(L" cannot run at the same time. Activating one cancels the other, so only ") +
                                      (counted ? toW(moduleShortName(*counted)) : tr(L"one")) +
                                      tr(L" is counted. Surge is the exception and stacks.");
            warning = fittedRows(fitLines(g, line, K::font(K::Style::Small, px), wide));
        }
    }

    const float h = scaleF(78 + (warning.empty() ? 0.0f : NOTE_LINE * (float)warning.size() + 6));
    K::panel(g, px, x, y, w, h);
    wchar_t count[32] = L"";
    if (slots > 0) printInto(count, 32, tr(L"%d of %d"), fittedCount, slots);
    // (no info mark in the phone's picture: a long press is the right click
    // there, and None in a slot's list does the same)
    const K::Head head = K::panelHead(g, px, x, y, w, K::Icon::Layers, tr(L"MODULES"),
                                      {.right = count, .info = slots > 0 && !phonePainting_, .hover = hoverMain_});
    modulesInfo_ = head.info;
    const float mid = y + scaleF(55);
    const float gap = scaleF(SLOT_GAP);
    const float slotW = (wide - 2 * gap) / 3.0f;
    for (int s = 0; s < 3; s++) {
        moduleFields[s] = Gdiplus::RectF(left + (slotW + gap) * (float)s, mid - scaleF(12), slotW, scaleF(24));
        const Gdiplus::RectF& field = moduleFields[s];
        if (slots == 0) continue;
        if (s >= slots) {
            strokeRoundRect(g, field, scaleF(R_CONTROL), K::boxInk());
            K::text(g, px, field.X + scaleF(10), mid + scaleF(4.5f), L"—", K::Style::Body, COL_TEXT_FAINT);
            continue;
        }
        const MiningModule* in = s < (int)loadout_.modules.size() ? loadout_.modules[(size_t)s] : nullptr;
        // Open, the field is where the filter is typed. Closed, it names
        // what the slot holds. A phone's picture has no caret: the letters
        // are typed at the PC, and an empty filter there still shows the fit.
        const std::wstring fitted = in ? toW(moduleShortName(*in)) : std::wstring(tr(L"None"));
        if (modulePicker_ == s && !phonePainting_) {
            K::field(g, px, field.X, field.Y, field.Width, moduleFilter_,
                     {.hint = tr(L"Type to filter"), .focus = true});
        } else {
            const bool typed = modulePicker_ == s && !moduleFilter_.empty();
            K::dropdown(g, px, field.X, mid, typed ? moduleFilter_ : fitted,
                        {.w = field.Width, .empty = !in && !typed, .open = modulePicker_ == s, .hover = hoverMain_});
        }
        loadoutHits_.push_back({field, 9, s});
    }
    if (slots == 0) {
        K::text(g, px, left, mid + scaleF(4), tr(L"No module slots on this laser head"), K::Style::Small,
                COL_TEXT_FAINT);
    }
    float base = y + scaleF(84);
    for (const std::wstring& line : warning) {
        K::text(g, px, left, base, line, K::Style::Small, COL_YELLOW);
        base += scaleF(NOTE_LINE);
    }
    return y + h;
}

void MinerGUI::drawLoadoutCard(Gdiplus::Graphics& g, int cw, int ch) {
    const float px = scaleF(1.0f);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font noteFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    loadoutHits_.clear();
    craftInfo_ = modulesInfo_ = Gdiplus::RectF();
    const float M = (float)scale(MARGIN);
    // A page under the window's header, not a sheet of glass: its ground and the panels on it
    Gdiplus::SolidBrush ground(COL_BG);
    g.FillRectangle(&ground, 0.0f, scaleF(52), (float)cw, (float)ch - scaleF(52));
    const Gdiplus::RectF card(M, scaleF(52), (float)cw - 2 * M, (float)ch - scaleF(104));   // the module list's room
    const float panelX = M - scaleF(6);
    const float panelW = (float)cw - 2 * M + scaleF(12);
    const float left = panelX + scaleF(K::PANEL_PAD);
    const float wide = panelW - 2 * scaleF(K::PANEL_PAD);

    const int slots = loadout_.laser ? loadout_.laser->slots : 0;
    if (modulePicker_ >= slots) {
        modulePicker_ = -1;
        moduleFilter_.clear();
    }
    Gdiplus::RectF laserField;
    std::vector<int> laserChoices;
    const bool laserListOpen = laserPickerOpen_;
    if (ship_) {
        for (int i = 0; i < MINING_LASER_COUNT; i++) {
            if (laserFits(MINING_LASERS[i], *ship_)) laserChoices.push_back(i);
        }
    }
    Gdiplus::RectF moduleFields[3];
    const float gap = scaleF(SLOT_GAP);
    float y = drawShipPanel(g, panelX, scaleF(LOADOUT_TOP), panelW) + gap;
    y = drawHeadPanel(g, panelX, y, panelW, laserField) + gap;
    // No head, no figures: the field above asks for one.
    if (loadout_.laser) y = drawStatsPanel(g, panelX, y, panelW) + gap;
    drawModulesPanel(g, panelX, y, panelW, moduleFields);

    // --- the gadget on the rock
    // The gadget is not fitted to the ship - it is stuck on the rock, and
    // it is picked in the rock view where the rock is. See drawRockAdvice.

    // What an info mark under the pointer keeps: no list open, or the list is in the way
    if (!laserListOpen && modulePicker_ < 0) {
        if (isHot(hoverMain_, craftInfo_)) {
            drawInfoCard(g, px, craftInfo_,
                         {tr(L"Second value shown on the item:"), tr(L"\"Laser Power: +0.00 % → +28.84 %\""),
                          tr(L"Leave at 0 for a stock laser head")},
                         (float)cw - M);
        } else if (isHot(hoverMain_, modulesInfo_)) {
            drawInfoCard(g, px, modulesInfo_, {tr(L"Right-click a slot to empty it")}, (float)cw - M);
        }
    }

    // The dropped list, last, so it lies over the stats and the modules.
    if (laserListOpen && !laserChoices.empty()) {
        const float rowH = scaleF(26);
        const float pad = scaleF(6);
        const float listH = rowH * (float)laserChoices.size() + 2 * pad;
        const Gdiplus::RectF list(laserField.X, laserField.GetBottom() + scaleF(4), laserField.Width, listH);
        mainscanDropList(g, list, scaleF(1.0f), nullptr);
        Gdiplus::StringFormat mid;
        mid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        mid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        mid.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        for (size_t n = 0; n < laserChoices.size(); n++) {
            const int i = laserChoices[n];
            const MiningLaser& l = MINING_LASERS[i];
            const Gdiplus::RectF row(list.X + pad, list.Y + pad + rowH * (float)n, list.Width - 2 * pad, rowH);
            const bool chosen = loadout_.laser == &l;
            if (chosen) selectionFrame(g, row, scaleF(R_CONTROL));
            else if (isHot(hoverMain_, row)) fillRoundRect(g, row, scaleF(R_CONTROL), COL_HOVER);
            const std::wstring stock = laserStock(l);
            Gdiplus::RectF stockW;
            g.MeasureString(stock.c_str(), -1, &noteFont, Gdiplus::PointF(0, 0), &stockW);
            const float stockX = row.GetRight() - scaleF(10) - stockW.Width;
            g.DrawString(toW(l.name).c_str(), -1, &rowFont,
                         Gdiplus::RectF(row.X + scaleF(10), row.Y,
                                        (std::max)(scaleF(40), stockX - row.X - scaleF(16)), row.Height),
                         &mid, chosen ? &accentBrush : &textBrush);
            g.DrawString(stock.c_str(), -1, &noteFont,
                         Gdiplus::RectF(stockX, row.Y, stockW.Width + scaleF(4), row.Height), &mid,
                         chosen ? &dimBrush : &faintBrush);
            loadoutHits_.push_back({row, 0, i});
        }
    }

    // The module list, over everything the card drew, including the laser
    // list. A row is a module's name and, beside it, what it does in the
    // words and order of the Gear page's i (moduleListWords), broken at its
    // parts where the row is too narrow - a row is as tall as its words.
    // The list runs down to the card's foot, a bar on the right for the
    // rest. What is typed in the field keeps the names and the words that
    // contain it. None is the way to empty the slot, and it stays while the
    // filter matches it.
    if (modulePicker_ >= 0 && modulePicker_ < 3 && modulePicker_ < slots) {
        std::wstring needle = moduleFilter_;
        for (wchar_t& c : needle) c = (wchar_t)::towlower(c);
        auto matches = [&](std::wstring text) {
            if (needle.empty()) return true;
            for (wchar_t& c : text) c = (wchar_t)::towlower(c);
            return text.find(needle) != std::wstring::npos;
        };
        const std::vector<int> order = modulesByName();
        std::vector<int> rows;
        if (matches(tr(L"None"))) rows.push_back(-1);
        for (int i : order) {
            if (matches(moduleSearchText(MINING_MODULES[i]))) rows.push_back(i);
        }
        const float rowH = scaleF(24);    // a row of one line
        const float pad = scaleF(6);
        const float gutter = scaleF(16);  // the bar's: kept, so the words break alike scrolled or not
        // The names in a column as wide as the widest of them, filtered or
        // not, so the words start in one place and keep their breaks
        float nameW = lineWidth(g, tr(L"None"), rowFont);
        for (int i : order) nameW = (std::max)(nameW, lineWidth(g, toW(moduleShortName(MINING_MODULES[i])), rowFont));
        const float wordsX = scaleF(10) + nameW + scaleF(10);
        const float wordsW = wide - 2 * pad - gutter - wordsX - scaleF(10);
        struct ListRow {
            int index;
            Fitted words;
            float h;
        };
        std::vector<ListRow> laid;
        float total = 0;
        for (int index : rows) {
            ListRow r{index, Fitted{}, rowH};
            if (index >= 0) {
                // (broken a little short of the room: the Linux build sets
                // 12.1 px at 12, and a line broken at its width would wrap
                // once more in Windows' wider letters)
                r.words = fitLines(g, moduleListWords(MINING_MODULES[index]), noteFont, wordsW - scaleF(4));
                r.h = std::round(rowH + r.words.more);
            }
            total += r.h;
            laid.push_back(std::move(r));
        }
        const float listY = moduleFields[modulePicker_].GetBottom() + scaleF(4);
        const float roomH = (std::max)(rowH * 2, card.GetBottom() - scaleF(14) - listY - 2 * pad);
        const bool noMatch = laid.empty();
        // The furthest it scrolls: the first row that has every row after it on screen
        int maxScroll = 0;
        {
            float tail = 0;
            for (int n = (int)laid.size() - 1; n >= 0; n--) {
                tail += laid[(size_t)n].h;
                if (tail > roomH) {
                    maxScroll = (std::min)(n + 1, (int)laid.size() - 1);
                    break;
                }
            }
        }
        const MiningModule* current =
            modulePicker_ < (int)loadout_.modules.size() ? loadout_.modules[(size_t)modulePicker_] : nullptr;
        // Opening a filled slot starts at the top, which hides a module past
        // the first rows. The least scroll that puts it on screen; one
        // already in those rows stays where the list starts.
        if (moduleListReveal_) {
            moduleListReveal_ = false;
            if (current && !noMatch) {
                for (int n = 0; n < (int)laid.size(); ++n) {
                    if (laid[(size_t)n].index < 0 || current != &MINING_MODULES[laid[(size_t)n].index]) continue;
                    float upTo = 0;
                    for (int k = 0; k <= n; k++) upTo += laid[(size_t)k].h;
                    int first = 0;
                    while (upTo > roomH && first < n) upTo -= laid[(size_t)first++].h;
                    moduleListScroll_ = first;
                    break;
                }
            }
        }
        if (moduleListScroll_ > maxScroll) moduleListScroll_ = maxScroll;
        if (moduleListScroll_ < 0) moduleListScroll_ = 0;
        moduleListMax_ = maxScroll;
        const bool scrolling = maxScroll > 0;
        // whole rows from there, as many as the room takes
        int visible = 0;
        float shownH = 0;
        for (size_t n = (size_t)moduleListScroll_; n < laid.size(); n++) {
            if (visible > 0 && shownH + laid[n].h > roomH) break;
            shownH += laid[n].h;
            visible++;
        }
        // (scrolled, the list keeps the room's height: it does not jump as
        // rows of two lines pass)
        const float innerH = noMatch ? rowH : scrolling ? (std::max)(shownH, roomH) : total;
        const Gdiplus::RectF list(left, listY, wide, innerH + 2 * pad);
        mainscanDropList(g, list, scaleF(1.0f), nullptr);
        if (noMatch) {
            Gdiplus::StringFormat mid;
            mid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            mid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            mid.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            const Gdiplus::RectF hit(list.X + pad, list.Y + pad, list.Width - 2 * pad, rowH);
            g.DrawString(tr(L"No match"), -1, &rowFont,
                         Gdiplus::RectF(hit.X + scaleF(10), hit.Y, hit.Width - scaleF(20), hit.Height), &mid,
                         &faintBrush);
            moduleScrollTrack_ = {};
            moduleScrollThumb_ = {};
        } else {
            // The name and the words' first line on one baseline, in the
            // middle of a row of one line; the words broken by fitLines, so
            // in a box without NoWrap and without trimming
            Gdiplus::RectF nameLine;
            g.MeasureString(tr(L"Ag"), -1, &rowFont, Gdiplus::PointF(0, 0), &nameLine);
            const float nameDrop = (rowH - nameLine.Height) / 2;
            Gdiplus::StringFormat lines;
            lines.SetTrimming(Gdiplus::StringTrimmingNone);
            float rowY = list.Y + pad;
            for (int n = 0; n < visible; n++) {
                const ListRow& r = laid[(size_t)moduleListScroll_ + (size_t)n];
                const Gdiplus::RectF hit(list.X + pad, rowY, list.Width - 2 * pad - (scrolling ? gutter : 0.0f), r.h);
                rowY += r.h;
                const bool none = r.index < 0;
                const MiningModule* m = none ? nullptr : &MINING_MODULES[r.index];
                const bool chosen = none ? current == nullptr : current == m;
                if (chosen) selectionFrame(g, hit, scaleF(R_CONTROL));
                else if (isHot(hoverMain_, hit)) fillRoundRect(g, hit, scaleF(R_CONTROL), COL_HOVER);
                const std::wstring name = none ? std::wstring(tr(L"None")) : toW(moduleShortName(*m));
                const float nameTop = std::round(hit.Y + nameDrop);
                g.DrawString(name.c_str(), -1, &rowFont,
                             Gdiplus::RectF(hit.X + scaleF(10), nameTop, nameW + scaleF(4), nameLine.Height + scaleF(2)),
                             &oneLine, chosen ? &accentBrush : (none ? &faintBrush : &textBrush));
                if (!r.words.text.empty()) {
                    const float wordsTop = std::round(nameTop + fontAscent(rowFont) - fontAscent(noteFont));
                    g.DrawString(r.words.text.c_str(), -1, &noteFont,
                                 Gdiplus::RectF(hit.X + wordsX, wordsTop, wordsW, hit.GetBottom() - wordsTop), &lines,
                                 chosen ? &dimBrush : &faintBrush);
                }
                loadoutHits_.push_back({hit, 11, r.index});
            }
            if (scrolling) {
                const float barW = scaleF(6);
                const float trackX = list.GetRight() - pad - barW;
                const float trackY = list.Y + pad;
                const float trackH = innerH;
                const float thumbH = (std::max)(scaleF(18), trackH * innerH / total);
                const float travel = (std::max)(0.0f, trackH - thumbH);
                const float at = travel * (float)moduleListScroll_ / (float)moduleListMax_;
                moduleScrollTrack_ = Gdiplus::RectF(trackX, trackY, barW, trackH);
                moduleScrollThumb_ = Gdiplus::RectF(trackX, trackY + at, barW, thumbH);
                fillRoundRect(g, moduleScrollTrack_, barW / 2, tint(COL_TEXT, 28));
                fillRoundRect(g, moduleScrollThumb_, barW / 2, tint(COL_TEXT, 140));
                // Wider than the bar, so the thumb can be taken without
                // hunting for six pixels. The thumb is tested before the track.
                const float hitW = gutter;
                const float hitX = list.GetRight() - pad - hitW;
                loadoutHits_.push_back(
                    {Gdiplus::RectF(hitX, moduleScrollThumb_.Y, hitW, moduleScrollThumb_.Height), 12, 0});
                loadoutHits_.push_back({Gdiplus::RectF(hitX, trackY, hitW, trackH), 13, 0});
            } else {
                moduleScrollTrack_ = {};
                moduleScrollThumb_ = {};
            }
        }
    } else {
        moduleListMax_ = 0;
        moduleScrollTrack_ = {};
        moduleScrollThumb_ = {};
    }
}

// The ship list, dropped under its field. Three entries and no scrolling -
// the table is short enough that a list is honest about how short it is.
// The place, picked by hand. Under each system, because that is how a player
// thinks about where they are, and in the order of the alphabet - looking
// for Hurston, one looks at H. Only places the ore tables have something to
// say about are listed - picking a landing zone would change nothing, and a
// list of everything would bury the ones that matter. Stanton's Lagrange
// points make its list 37 long: a system's list runs on in a column beside
// it where the window has no room for it.
void MinerGUI::drawPlacePicker(Gdiplus::Graphics& g, int cw, int ch) {
    placeHits_.clear();
    const auto& places = minablePlaces();

    // the systems, in the order they first appear, each one's places in the
    // order of the alphabet (whatever their case: "microTech" under M)
    std::vector<std::string> systems;
    for (const auto& pl : places) {
        if (std::find(systems.begin(), systems.end(), pl.system) == systems.end()) {
            systems.push_back(pl.system);
        }
    }
    const auto alphabetical = [](const std::string& a, const std::string& b) {
        return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) {
            return std::tolower(static_cast<unsigned char>(x)) < std::tolower(static_cast<unsigned char>(y));
        });
    };

    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float rowH = scaleF(PLACE_ROW);
    const float cardTop = placeField_.Width > 0 ? placeField_.GetBottom() + scaleF(6)
                                                : (float)scale(96);
    const float namesTop = scaleF(K::HEAD_H + 1 + FOLLOW_H + PLACE_LABEL);   // from the panel's top
    // As many rows as the window has room for under the panel's head - a
    // system with more runs on in a column beside it, the rows shared out
    // evenly between its columns
    const float roomFor = (float)ch - cardTop - (float)scale(20) - namesTop - scaleF(PLACE_FOOT);
    // ...and at least eight. A window shorter than the card's head (a high
    // zoom on a low screen) leaves room for less than none: cast straight to
    // size_t, that becomes the largest size_t, the column step 0, and the loop
    // below never ends.
    const size_t rows = roomFor > rowH ? static_cast<size_t>(roomFor / rowH) : 0;
    const size_t fits = (std::max)(static_cast<size_t>(8), rows);
    struct Column {
        std::string system;
        int count;                           // how many places its system has: the one under the system's name
        std::vector<const GamePlace*> rows;
    };
    std::vector<Column> columns;
    for (const auto& sys : systems) {
        std::vector<const GamePlace*> list;
        for (const auto& pl : places) {
            if (pl.system == sys) list.push_back(&pl);
        }
        std::stable_sort(list.begin(), list.end(),
                         [&](const GamePlace* a, const GamePlace* b) { return alphabetical(a->name, b->name); });
        const size_t parts = (list.size() + fits - 1) / fits;
        const size_t each = parts > 0 ? (list.size() + parts - 1) / parts : 0;
        for (size_t at = 0; each > 0 && at < list.size(); at += each) {
            Column column{sys, at == 0 ? (int)list.size() : 0, {}};
            column.rows.assign(list.begin() + at, list.begin() + (std::min)(list.size(), at + each));
            columns.push_back(std::move(column));
        }
    }
    size_t tallest = 0;
    for (const Column& column : columns) tallest = (std::max)(tallest, column.rows.size());
    const float h = namesTop + rowH * tallest + scaleF(PLACE_FOOT);
    const Gdiplus::RectF card(M, cardTop, (float)cw - 2 * M,
                              (std::min)(h, (float)ch - cardTop - (float)scale(20)));
    K::panel(g, px, card.X, card.Y, card.Width, card.Height);
    const float top = K::panelHead(g, px, card.X, card.Y, card.Width, K::Icon::Pin, tr(L"LOCATION")).content;
    const float left = card.X + scaleF(K::PANEL_PAD);
    const float right = card.GetRight() - scaleF(K::PANEL_PAD);

    // Back to the log. First, because it is the state the app should be in
    // nearly always - a hand-picked place that nobody clears is its own bug.
    const Gdiplus::RectF follow(card.X, top, card.Width, scaleF(FOLLOW_H));
    const bool live = placeOverride_.empty();
    if (live) {
        K::rowGround(g, px, follow.X, follow.Y, follow.Width, follow.Height);
    } else if (isHot(hoverMain_, follow)) {
        K::rowGround(g, px, follow.X, follow.Y, follow.Width, follow.Height, K::RowKind::Hovered);
    }
    const float wordEnd = K::text(g, px, left, top + scaleF(21),
                                  K::cut(g, px, tr(L"Follow game log"), K::Style::Strong, right - left - scaleF(48)),
                                  K::Style::Strong, live ? COL_ACCENT : COL_TEXT);
    placeInfo_ = K::infoMark(g, px, wordEnd + scaleF(14), top + scaleF(FOLLOW_H / 2),
                             isHot(hoverMain_, Gdiplus::RectF(wordEnd + scaleF(6), top + scaleF(8), scaleF(16),
                                                              scaleF(16)))
                                 ? COL_ACCENT
                                 : COL_TEXT_FAINT);
    if (live) K::icon(g, px, K::Icon::Check, right - scaleF(14), top + scaleF(9), COL_ACCENT);
    placeHits_.push_back({follow, std::string()});
    K::rowRule(g, px, card.X, follow.GetBottom(), card.Width);

    // the columns, each system's name and count over its first, a rule between
    // the systems - the amber is left for the place that is picked
    std::vector<float> widest;
    float spare = right - left;
    for (const Column& column : columns) {
        float wide = 0;
        for (const GamePlace* pl : column.rows) {
            wide = (std::max)(wide, K::textWidth(g, px, toW(pl->name), K::Style::Body));
        }
        widest.push_back(wide);
        spare -= wide;
    }
    const float share = spare / (float)(columns.empty() ? 1 : columns.size());
    const float namesY = card.Y + namesTop;
    float cx = left;
    for (size_t c = 0; c < columns.size(); c++) {
        const Column& column = columns[c];
        const float colW = widest[c] + share;
        if (column.count > 0) {
            K::groupLabel(g, px, cx, follow.GetBottom() + scaleF(19), toW(column.system), column.count);
            if (c > 0) {
                Gdiplus::SolidBrush rule(K::lineInk());
                const float from = follow.GetBottom() + scaleF(8);
                g.FillRectangle(&rule, std::floor(cx - scaleF(12)), from, (std::max)(1.0f, std::floor(px)),
                                card.GetBottom() - scaleF(10) - from);
            }
        }
        float cy = namesY;
        for (const GamePlace* pl : column.rows) {
            const Gdiplus::RectF row(cx - scaleF(8), cy, colW - scaleF(8), rowH);
            const bool chosen = (placeOverride_ == pl->name);
            if (chosen) {
                K::rowGround(g, px, row.X, row.Y, row.Width, row.Height);
            } else if (isHot(hoverMain_, row)) {
                K::rowGround(g, px, row.X, row.Y, row.Width, row.Height, K::RowKind::Hovered);
            }
            K::text(g, px, cx, cy + scaleF(15), toW(pl->name), K::Style::Body, chosen ? COL_ACCENT : COL_TEXT);
            placeHits_.push_back({row, pl->name});
            cy += rowH;
        }
        cx += colW;
    }
    if (!phonePainting_ && isHot(hoverMain_, placeInfo_)) {
        drawInfoCard(g, px, placeInfo_, {tr(L"Accurate unless the log cannot identify the location")}, (float)cw - M);
    }
}

void MinerGUI::pointAtInfoForShot(int which) {
    Gdiplus::RectF mark = which == 0 ? placeInfo_ : which == 1 ? craftInfo_ : modulesInfo_;
    for (const LoadoutHit& hit : loadoutHits_) {
        if (which == 3 && hit.kind == 9 && hit.value == 0) mark = hit.rect;
    }
    const LPARAM at = MAKELPARAM(railWidth() + (int)(mark.X + mark.Width / 2), (int)(mark.Y + mark.Height / 2));
    SendMessageW(hwnd_, WM_MOUSEMOVE, 0, at);
    if (which == 3) SendMessageW(hwnd_, WM_LBUTTONDOWN, 0, at);
}

void MinerGUI::setPlacePickerOpen(bool open) {
    if (placePickerOpen_ == open) return;
    if (open) closeOtherSheets(placePickerOpen_);
    if (open) toScanPage();
    placePickerOpen_ = open;
    layoutControls();   // the action row is four real windows - see there
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::choosePlace(const std::string& placeName) {
    placeOverride_ = placeName;
    if (onPlaceOverride_) onPlaceOverride_(placeName);
    setPlacePickerOpen(false);
    InvalidateRect(hwnd_, nullptr, TRUE);
}

// "MISC Prospector  ·  Helix I  ·  2× Rieger-C3": what a fit is under its
// name - the kind of ship, and what it flies.
static std::wstring fitSummary(const MiningShip& ship, const std::vector<MiningLoadout>& heads) {
    std::wstring out = toW(ship.name);
    const std::wstring carries = fitCarries(heads);
    if (!carries.empty()) out += L"  \u00B7  " + carries;
    return out;
}

// The player's ships, and under them a new one of each kind. A row picks
// its fit; "+ Prospector" adds another Prospector, picks it and opens its
// card with the title ready to be typed over.
void MinerGUI::drawShipPicker(Gdiplus::Graphics& g, int cw) {
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font noteFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font chipFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    shipHits_.clear();
    const float rowH = scaleF(38);
    const float addH = scaleF(62);
    const float inset = scaleF(5);
    const float h = rowH * (float)fits_.size() + addH + 2 * inset;
    // As wide as the field and the Loadout button beside it: a fit's line
    // says what it flies, and the three new ones need their room. Wider to
    // the left where a fit's line needs more, as far as the page's margin.
    const float right = loadoutButton_.Width > 0 ? loadoutButton_.GetRight() : shipField_.GetRight();
    float needed = right - shipField_.X;
    for (int i = 0; i < (int)fits_.size(); i++) {
        const ShipFit& f = fits_[i];
        const float words = (std::max)(lineWidth(g, toW(f.name), rowFont),
                                       lineWidth(g, fitSummary(*f.ship, i == fit_ ? heads_ : f.heads), noteFont));
        needed = (std::max)(needed, words + 2 * inset + scaleF(14) + scaleF(2));
    }
    // ...and the chips under the list, one per kind of ship
    {
        float chips = scaleF(4);
        for (int k = 0; k < MINING_SHIP_COUNT; k++) {
            const std::string name = MINING_SHIPS[k].name;
            const size_t space = name.find(' ');
            const std::wstring model = (fits_.empty() ? L"" : L"+ ") +
                                       toW(space == std::string::npos ? name : name.substr(space + 1));
            Gdiplus::RectF measured;
            g.MeasureString(model.c_str(), -1, &chipFont, Gdiplus::PointF(0, 0), &measured);
            chips += measured.Width + scaleF(14) + scaleF(6);
        }
        needed = (std::max)(needed, chips + 2 * inset);
    }
    const float leftmost = (float)scale(MARGIN);
    const float panelX = (std::max)(leftmost, (std::min)(shipField_.X, right - needed));
    Gdiplus::RectF panel(panelX, shipField_.GetBottom() + scaleF(6), right - panelX, h);
    mainscanDropList(g, panel, scaleF(1.0f), frost_);

    float y = panel.Y + inset;
    for (int i = 0; i < (int)fits_.size(); i++) {
        const ShipFit& f = fits_[i];
        Gdiplus::RectF row(panel.X + inset, y, panel.Width - 2 * inset, rowH);
        const bool chosen = (i == fit_);
        if (chosen) {
            selectionFrame(g, row, scaleF(R_CONTROL));
        } else if (isHot(hoverMain_, row)) {
            fillRoundRect(g, row, scaleF(R_CONTROL), COL_HOVER);
        }
        g.DrawString(toW(f.name).c_str(), -1, &rowFont,
                     Gdiplus::RectF(row.X + scaleF(7), y + scaleF(4), row.Width - scaleF(14), scaleF(17)), &oneLine,
                     chosen ? &accentBrush : &textBrush);
        // what it is and flies, so two of a kind can be told apart by more
        // than their names - the chosen one's heads live, as the card has them
        const std::wstring note = fitSummary(*f.ship, chosen ? heads_ : f.heads);
        g.DrawString(note.c_str(), -1, &noteFont,
                     Gdiplus::RectF(row.X + scaleF(7), y + scaleF(20), row.Width - scaleF(14), scaleF(15)), &oneLine,
                     chosen ? &dimBrush : &faintBrush);
        shipHits_.push_back({row, i});
        y += rowH;
    }

    // Another ship: one chip per kind, on a line of their own under the list
    const bool full = (int)fits_.size() >= MAX_FITS;
    if (!fits_.empty()) {
        Gdiplus::Pen rule(tint(COL_TEXT, 18), 1.0f);
        g.DrawLine(&rule, panel.X + scaleF(12), y + scaleF(2), panel.GetRight() - scaleF(12), y + scaleF(2));
    }
    g.DrawString(full ? tr(L"MAXIMUM 12 SHIPS") : (fits_.empty() ? tr(L"SELECT SHIP") : tr(L"ADD SHIP")), -1,
                 &labelFont, Gdiplus::PointF(panel.X + inset + scaleF(7), y + scaleF(10)), &faintBrush);
    float cx = panel.X + inset + scaleF(4);
    for (int k = 0; k < MINING_SHIP_COUNT; k++) {
        const std::string name = MINING_SHIPS[k].name;
        const size_t space = name.find(' ');
        // "+ Prospector" beside ships there are; just the ship when there is none
        const std::wstring model = (fits_.empty() ? L"" : L"+ ") +
                                   toW(space == std::string::npos ? name : name.substr(space + 1));
        Gdiplus::RectF measured;
        g.MeasureString(model.c_str(), -1, &chipFont, Gdiplus::PointF(0, 0), &measured);
        Gdiplus::RectF chip(cx, y + scaleF(29), measured.Width + scaleF(14), scaleF(24));
        if (full) {
            strokeRoundRect(g, chip, scaleF(R_CONTROL), COL_BORDER);
            Gdiplus::StringFormat centred;
            centred.SetAlignment(Gdiplus::StringAlignmentCenter);
            centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            g.DrawString(model.c_str(), -1, &chipFont, chip, &centred, &faintBrush);
        } else {
            drawButton(g, chip, model.c_str(), chipFont, ButtonKind::Secondary, isHot(hoverMain_, chip),
                       scaleF(R_CONTROL));
            shipHits_.push_back({chip, -1 - k});
        }
        cx = chip.GetRight() + scaleF(6);
    }
    (void)cw;
}

}  // namespace SCMiner
