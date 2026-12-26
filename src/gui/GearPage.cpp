// The Gear page: where to buy heads, modules and gadgets, nearest shop
// first, with the ship picker on top. Fitting is done in the Edit ship card.
#include "Cockpit.h"
#include "Lang.h"

namespace SCMiner {

namespace K = cockpit;

namespace {

// The page's places, px at 100 % (gear_shops_cockpit)
constexpr float SHIP_PANEL_H = 77.0f;
constexpr float SHIP_MID = 22.0f;      // the field's and Edit ship's middle under the head
constexpr float SHIP_FIELD_W = 244.0f;
constexpr float PART_GAP = 8.0f;       // ship panel, tabs, list panel
constexpr float TABS_H = 28.0f;        // today's tab row
constexpr float ROWS_TOP = K::HEAD_H + 2.0f + K::LABEL_ROW;   // head, its rule, the column labels
constexpr float ROW_TWO = 48.0f;       // a name's line and the shop line
constexpr float ROW_ONE = 30.0f;       // a name's line alone
constexpr float NAME_BASE = 20.0f, LINE_BASE = 39.0f;
constexpr float TABLE_TOP = 32.0f, TABLE_UNDER = 6.0f, TABLE_SIDE = 8.0f;   // an unfolded row's shops
constexpr float PANEL_FOOT = 4.0f;     // under the last row ...
constexpr float MARKED_FOOT = 10.0f;   // ...one with a ground of its own stays clear of the cut corner
constexpr float MARK_AT = 11.0f, MARK_UP = 4.5f;   // the i: from the name's end, over its baseline
constexpr float NAME_GAP = 8.0f;       // between a name and what follows it
constexpr float MARK_ROOM = MARK_AT + 6.0f;
// Power, Range and Slots: each column at least this wide, or its label and a gap
constexpr float RANGE_COLUMN = 50.0f, SLOTS_COLUMN = 44.0f, LABEL_GAP = 10.0f, PRICE_GAP = 14.0f;

}  // namespace

// ---- the Gear page --------------------------------------------------------
// A page of the main window, right of the rail (RailItem::Gear). At its head
// the ship as the scan page has it - the same field drops the same list of
// fits, Edit ship opens the same sheet.
// Under it the laser heads the ship takes, the modules and the gadgets, each
// with what the nearest shop asks and which shops are nearest, as UEX's
// community lists them (WhereToBuy.h).

void MinerGUI::showGearPage() {
    closeOtherSheets(gearPage_);   // the scan page's lists and cards go
    endPluginTyping(false);
    pluginPage_ = false;
    leaveCommunityPage();   // (one page at a time)
    leaveShopsPage();
    leaveWalletPage();
    if (!gearPage_) {
        // a fresh look: the list at its top, nothing unfolded
        gearScroll_ = 0.0f;
        gearOpen_.clear();
    }
    gearPage_ = true;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::putHeadLaser(const MiningLaser* laser) {
    if (!laser) return;
    // a different head: its module slots may be fewer, so anything that no
    // longer fits comes off rather than sitting in a loadout that cannot
    // exist - and the crafted figure stays with the laser it was typed for
    std::vector<std::pair<const MiningLaser*, float>> none;
    auto& kept = fit_ >= 0 && fit_ < (int)fits_.size() ? fits_[(size_t)fit_].crafted : none;
    putLaser(kept, loadout_, laser);
    // A slot left empty is a hole in the vector, and it belonged to the head
    // that was just replaced. Pack what is fitted, then drop what the new
    // head has no room for.
    loadout_.modules.erase(std::remove(loadout_.modules.begin(), loadout_.modules.end(), nullptr),
                           loadout_.modules.end());
    if (loadout_.laser && (int)loadout_.modules.size() > loadout_.laser->slots)
        loadout_.modules.resize(loadout_.laser->slots);
    modulePicker_ = -1;
    moduleFilter_.clear();
}

void MinerGUI::setSlotModule(int slot, const MiningModule* module) {
    if (!loadout_.laser || slot < 0 || slot >= loadout_.laser->slots || slot >= 3) return;
    if ((int)loadout_.modules.size() <= slot) loadout_.modules.resize((size_t)slot + 1, nullptr);
    loadout_.modules[(size_t)slot] = module;
    while (!loadout_.modules.empty() && loadout_.modules.back() == nullptr) loadout_.modules.pop_back();
}

void MinerGUI::pressShipPicker(float px, float py) {
    for (const auto& hit : shipHits_) {
        if (!hit.rect.Contains(px, py)) continue;
        if (hit.index >= 0) {
            pickFit(hit.index, true);
            setShipPickerOpen(false);
            return;
        }
        // A new one of that kind: chosen, and its card open with the title
        // marked, to be typed over or kept
        const int added = addFit(MINING_SHIPS[-1 - hit.index]);
        setShipPickerOpen(false);
        if (added >= 0) {
            pickFit(added, true);
            showLoadout(true);
            if (!phoneTapping_) startNameEditing();   // (the typing is the PC's)
        }
        return;
    }
    setShipPickerOpen(false);   // anywhere else closes it
}

void MinerGUI::drawGearPage(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font fieldFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush greenBrush(COL_GREEN);

    gearHits_.clear();
    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = cardX + K::PANEL_PAD * px, right = cardX + cardW - K::PANEL_PAD * px;
    const float radius = scaleF(R_CONTROL);

    // ---- the ship: its field and Edit ship. What it carries is changed in
    // Edit ship, not here; the lists below mark it in green
    const float top = (float)scale(LY_CONTEXT);
    K::panel(g, px, cardX, top, cardW, SHIP_PANEL_H * px);
    const float shipMid = K::panelHead(g, px, cardX, top, cardW, K::Icon::Ship, tr(L"SHIP")).content + SHIP_MID * px;
    const std::wstring shipName = ship_ ? fitTitle() : std::wstring(tr(L"Select ship"));
    shipField_ = K::dropdown(g, px, left, shipMid, shipName,
                             {.w = SHIP_FIELD_W * px, .empty = !ship_, .open = shipPickerOpen_, .hover = hoverMain_});
    loadoutButton_ = K::button(g, px, right, shipMid, tr(L"Edit ship"), {.off = !ship_, .hover = hoverMain_});

    // ---- the three lists: the laser heads the ship takes, the modules or
    // the gadgets, each with what the nearest shop asks
    struct Row {
        std::wstring name, effect;
        std::wstring power, range, slots;   // a head's figures
        std::string item;      // its name at UEX
        int index = -1;        // in its table
        bool fitted = false;   // on the ship: marked green
        bool open = false;     // its shops unfolded under it
        std::vector<ShopInOrder> shops;   // one per place, the nearest first
        float pitch = 0;
    };
    const int tab = std::clamp(gearTab_, 0, 2);
    const bool headsList = tab == 0;
    const float tabsY = top + (SHIP_PANEL_H + PART_GAP) * px;
    {
        std::vector<Segment> segs(3);
        segs[0].text = tr(L"Laser heads");
        segs[1].text = tr(L"Modules");
        segs[2].text = tr(L"Gadgets");
        segs[(size_t)tab].on = true;
        const std::vector<Gdiplus::RectF> places =
            drawSegmented(g, cardX, tabsY, TABS_H * px, segs, fieldFont, figureFont, scaleF(10), px, hoverMain_);
        for (size_t k = 0; k < places.size(); k++) gearHits_.push_back({places[k], 0, (int)k, std::string()});
    }
    // what the ship carries, on any of its heads: the one shown is
    // loadout_, the others as they were stored
    std::vector<const MiningLoadout*> carried;
    if (ship_) {
        for (size_t h = 0; h < heads_.size(); h++) carried.push_back((int)h == headShown_ ? &loadout_ : &heads_[h]);
    }
    std::vector<Row> rows;
    if (headsList) {
        // those the ship takes, as Edit ship lists them; without a ship all
        for (int i = 0; i < MINING_LASER_COUNT; i++) {
            const MiningLaser& l = MINING_LASERS[i];
            if (ship_ && !laserFits(l, *ship_)) continue;
            Row r;
            r.name = toW(l.name);
            r.item = l.name;
            r.index = i;
            r.power = std::to_wstring((int)std::lround(l.fracture));
            wchar_t metres[32];
            printInto(metres, 32, tr(L"%.0f m"), l.fullRange);
            r.range = metres;
            r.slots = std::to_wstring((int)l.slots);
            for (const MiningLoadout* on : carried) r.fitted |= on->laser == &l;
            rows.push_back(std::move(r));
        }
    } else if (tab == 1) {
        // the modules worth a row, as Edit ship lists them: one row each,
        // however many of it the ship carries - the row carries the count
        for (const int i : modulesByName()) {
            const MiningModule& m = MINING_MODULES[i];
            int howMany = 0;
            for (const MiningLoadout* on : carried) {
                for (const MiningModule* f : on->modules) howMany += f == &m ? 1 : 0;
            }
            Row r;
            r.name = toW(moduleShortName(m));
            if (howMany > 1) r.name += L" \u00D7" + std::to_wstring(howMany);
            r.effect = moduleEffect(m);
            r.item = m.name;
            r.index = i;
            r.fitted = howMany > 0;
            rows.push_back(std::move(r));
        }
    } else {
        // the gadgets: where to buy them, and nothing more - a gadget is not
        // fitted to the ship but stuck on the rock by hand, and which one is
        // on it is picked in the rock view
        for (int i = 0; i < MINING_GADGET_COUNT; i++) {
            const MiningGadget& gd = MINING_GADGETS[i];
            Row r;
            r.name = toW(gd.name);
            r.item = gd.name;
            r.index = i;
            rows.push_back(std::move(r));
        }
    }
    // a row's height: its name's line and, with the lists there, its shop
    // line. Unfolded, its shops go into a table under the name's line
    float priceW = 0;
    for (Row& r : rows) {
        if (gearShops_) r.shops = onePerPlace(nearestFirst(gearShops_->offersFor(r.item), whereSystem_, wherePlace_));
        r.open = !r.shops.empty() && r.item == gearOpen_;
        r.pitch = r.open ? (TABLE_TOP + TABLE_UNDER) * px + shopPanelHeight(r.shops.size())
                         : (gearShops_ ? ROW_TWO : ROW_ONE) * px;
        if (!r.shops.empty()) {
            priceW = (std::max)(priceW, K::textWidth(g, px, formatNumber((int)std::lround(r.shops.front().offer.price)),
                                                     K::Style::Number));
        }
    }
    // the columns of a head's figures, from the price leftwards
    const float slotsRight = right - (std::max)(SHOP_PRICE_COLUMN * px, priceW + PRICE_GAP * px);
    const auto labelW = [&](const wchar_t* word) {
        return K::textWidth(g, px, K::caps(word), K::Style::Label) + LABEL_GAP * px;
    };
    const float rangeRight = slotsRight - (std::max)(SLOTS_COLUMN * px, labelW(tr(L"Slots")));
    const float powerRight = rangeRight - (std::max)(RANGE_COLUMN * px, labelW(tr(L"Range")));

    // The panel as tall as its rows, as far as the window's foot; what does
    // not fit is scrolled to (WM_MOUSEWHEEL), held to the list's length here
    const float listTop = tabsY + (TABS_H + PART_GAP) * px;
    const bool status = !gearShops_;
    const float rowsTop = listTop + ROWS_TOP * px;
    float rowsH = status ? scaleF(26) : 0.0f;
    for (const Row& r : rows) rowsH += r.pitch;
    const bool marked = !rows.empty() && (rows.back().fitted || rows.back().open);
    const float natural = rowsTop + rowsH + (marked ? MARKED_FOOT : PANEL_FOOT) * px;
    const float listBottom = (std::max)(listTop + scaleF(80), (std::min)(natural, (float)ch - scaleF(12)));
    const float scrollMost = (std::max)(0.0f, natural - listBottom);
    gearScroll_ = std::clamp(gearScroll_, 0.0f, scrollMost);
    K::panel(g, px, cardX, listTop, cardW, listBottom - listTop);
    // the head: what the list holds - over the heads, the size of head the
    // ship takes - and where the figures come from
    {
        std::wstring title = tr(tab == 1 ? L"Modules" : tab == 2 ? L"Gadgets" : L"Laser heads");
        if (headsList && ship_) title = tr(L"SIZE ") + std::to_wstring((int)ship_->size);
        const K::Icon sign = tab == 1 ? K::Icon::Layers : tab == 2 ? K::Icon::Rock : K::Icon::Laser;
        const float labelsTop =
            K::panelHead(g, px, cardX, listTop, cardW, sign, title, {.sub = tr(L"UEX")}).content + px;
        std::vector<K::Column> columns = {{right, tr(L"aUEC"), K::Align::Right}};
        if (headsList) {
            columns.push_back({powerRight, tr(L"Power"), K::Align::Right});
            columns.push_back({rangeRight, tr(L"Range"), K::Align::Right});
            columns.push_back({slotsRight, tr(L"Slots"), K::Align::Right});
        }
        K::columnLabels(g, px, labelsTop, columns);
    }

    // The rows, clipped to the panel under its labels: hits only where a row
    // shows, and only there does it light up under the pointer
    const float viewTop = std::round(rowsTop - px);
    const Gdiplus::RectF view(cardX, viewTop, cardW, std::round(listBottom) - 1.0f - viewTop);
    const auto seen = [&](const Gdiplus::RectF& r) {
        return isHot(hoverMain_, r) && view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
    };
    const auto hit = [&](const Gdiplus::RectF& r, int kind, int value, const std::string& item) {
        const float y0 = (std::max)(r.Y, view.Y), y1 = (std::min)(r.GetBottom(), view.GetBottom());
        if (y1 - y0 >= 1.0f) gearHits_.push_back({Gdiplus::RectF(r.X, y0, r.Width, y1 - y0), kind, value, item});
    };
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(view);
    // the item whose i is under the pointer, and where its i is
    int infoFor = -1;
    Gdiplus::RectF infoIcon;
    float y = rowsTop - gearScroll_;
    if (status) {
        // the lists not there yet, or not to be had
        const std::wstring words =
            gearShopsNote_.empty() ? std::wstring(tr(L"Loading from UEX")) : tr(L"UEX unreachable: ") + shownW(gearShopsNote_);
        K::text(g, px, left, y + scaleF(16), K::cut(g, px, words, K::Style::Small, right - left), K::Style::Small,
                COL_TEXT_FAINT);
        y += scaleF(26);
    }
    for (size_t i = 0; i < rows.size(); i++) {
        const Row& r = rows[i];
        const float rowY = std::round(y);
        y += r.pitch;
        if (rowY + r.pitch < view.Y || rowY > view.GetBottom()) continue;
        if (i) K::rowRule(g, px, cardX, rowY - 1.0f, cardW);
        // The row's ground: green where the ship carries it. Unfolded, a
        // click on its name's line folds it, and under the pointer it is lit
        const Gdiplus::RectF own(cardX + 1.0f, rowY, cardW - 2.0f, r.open ? ROW_ONE * px : r.pitch - 1.0f);
        const bool rowLit = r.open && seen(own);
        if (r.fitted) {
            K::rowGround(g, px, cardX, rowY, cardW, r.open ? ROW_ONE * px : r.pitch, K::RowKind::Yours);
            if (rowLit) {
                Gdiplus::SolidBrush deeper(tint(COL_GREEN, 16));
                g.FillRectangle(&deeper, own);
            }
        } else if (rowLit) {
            K::rowGround(g, px, cardX, rowY, cardW, ROW_ONE * px, K::RowKind::Hovered);
        }
        // the nearest shop's price at the right, on the name's baseline, and a
        // head's figures in their columns as Edit ship prints them
        const float base = rowY + NAME_BASE * px;
        float nameEnd = right;
        if (!r.shops.empty()) nameEnd = drawShopPrice(g, r.shops.front().offer.price, right, base);
        if (headsList) {
            K::text(g, px, powerRight, base, r.power, K::Style::Count, COL_TEXT_DIM, K::Align::Right);
            K::text(g, px, rangeRight, base, r.range, K::Style::Count, COL_TEXT_DIM, K::Align::Right);
            K::text(g, px, slotsRight, base, r.slots, K::Style::Count, COL_TEXT_DIM, K::Align::Right);
            nameEnd = powerRight - K::textWidth(g, px, r.power, K::Style::Count);
        }
        // the name, and the i right behind it: under the pointer it lights,
        // and what the item is and does comes up over the list (drawn last)
        const float room = nameEnd - NAME_GAP * px - MARK_ROOM * px - left;
        const std::wstring name = K::cut(g, px, r.name, K::Style::Strong, room);
        const float end = K::text(g, px, left, base, name, K::Style::Strong, r.fitted ? COL_GREEN : COL_TEXT);
        const float cx = std::round(end + MARK_AT * px), cy = base - MARK_UP * px;
        const Gdiplus::RectF iconHit(cx - scaleF(10), cy - scaleF(10), scaleF(20), scaleF(20));
        const bool asked = seen(iconHit);
        const Gdiplus::RectF icon = K::infoMark(g, px, cx, cy, asked ? COL_ACCENT : COL_TEXT_FAINT);
        if (asked) {
            infoFor = r.index;
            infoIcon = icon;
        }
        hit(iconHit, 10, r.index, r.item);
        // a module's effect behind it
        if (!r.effect.empty()) {
            const float from = icon.GetRight() + NAME_GAP * px;
            const float effectRoom = nameEnd - NAME_GAP * px - from;
            if (effectRoom > scaleF(24)) {
                K::text(g, px, from, base, K::cut(g, px, r.effect, K::Style::Small, effectRoom), K::Style::Small,
                        r.fitted ? tint(COL_GREEN, 190) : COL_TEXT_DIM);
            }
        }
        // where it is sold: the nearest places, as many as the line holds - a
        // click unfolds every shop under the name's line
        if (r.open) {
            // Less in the table's foot folds it again, as a click on the row does
            const Gdiplus::RectF table(cardX + TABLE_SIDE * px, rowY + TABLE_TOP * px, cardW - 2 * TABLE_SIDE * px,
                                       shopPanelHeight(r.shops.size()));
            hit(drawShopPanel(g, r.shops, table, seen), 6, r.index, r.item);
            hit(own, 9, r.index, r.item);
        } else if (gearShops_) {
            const Gdiplus::RectF line = drawShopLine(g, r.shops, r.item, left, rowY + LINE_BASE * px, right - left, seen);
            if (!r.shops.empty()) hit(line, 5, r.index, r.item);
        }
    }
    g.Restore(unclipped);
    drawListFades(g, view, listBottom, gearScroll_ > 0.5f, gearScroll_ < scrollMost - 0.5f);
    // What the item under the pointer is and does, over the list, hanging
    // from its i - or above it where the window ends first: a head's own
    // figures and an active module's uses and how long each runs, in the
    // plain ink; what it helps with in green and what it costs in red, as
    // much as its item file gives (OptiMax's resistance -25 %, where the
    // game's text says -30); then the game's own words about it
    if (infoFor >= 0) {
        Gdiplus::Font effectFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        struct InfoLine {
            std::wstring label, value;
            int ink = 0;   // 0 a figure, 1 helps, 2 costs
        };
        std::vector<InfoLine> figures, effects;
        std::vector<GearEffect> listed;
        const char* blurb = "";
        if (tab == 0) {
            const MiningLaser& l = MINING_LASERS[infoFor];
            // its power from the least the throttle lets down to, to the
            // most - a range, as the game's own description gives it
            figures.push_back({tr(L"Laser power"), formatNumber((int)std::lround(l.fracture * l.throttleMin)) + L"\u2013" +
                                                   formatNumber((int)std::lround(l.fracture))});
            figures.push_back({tr(L"Extraction power"), formatNumber((int)std::lround(l.extraction))});
            wchar_t metres[32];
            printInto(metres, 32, tr(L"%.0f m"), l.fullRange);
            figures.push_back({tr(L"Optimal range"), metres});
            printInto(metres, 32, tr(L"%.0f m"), l.zeroRange);
            figures.push_back({tr(L"Maximum range"), metres});
            figures.push_back({tr(L"Module slots"), std::to_wstring((int)l.slots)});
            listed = laserEffects(l);
            blurb = l.blurb;
        } else if (tab == 1) {
            const MiningModule& m = MINING_MODULES[infoFor];
            if (m.active) {
                figures.push_back({tr(L"Uses"), std::to_wstring((int)m.uses)});
                figures.push_back({tr(L"Duration"), std::to_wstring((int)m.seconds) + tr(L" s")});
            }
            listed = moduleEffects(m);
            blurb = m.blurb;
        } else {
            const MiningGadget& gd = MINING_GADGETS[infoFor];
            listed = gadgetEffects(gd);
            blurb = gd.blurb;
        }
        for (const GearEffect& e : listed) {
            // a whole figure as such, a part where the file has one (Overrun's resistance -24.8)
            wchar_t v[32];
            std::swprintf(v, 32, e.by == std::round(e.by) ? L"%+.0f %%" : L"%+.1f %%", e.by);
            effects.push_back({shownW(e.what), v, e.helps ? 1 : 2});
        }
        const float pad = scaleF(12);
        const float popW = (std::min)(scaleF(340), cardW - scaleF(8));
        const float popX = std::round((std::max)(cardX + scaleF(4), (std::min)(left - scaleF(8), cardX + cardW - scaleF(4) - popW)));
        const float textX = popX + pad, textW = popW - 2 * pad;
        float labelW = 0, valueW = 0;
        for (const std::vector<InfoLine>* group : {&figures, &effects}) {
            for (const InfoLine& line : *group) {
                labelW = (std::max)(labelW, lineWidth(g, line.label, smallFont));
                valueW = (std::max)(valueW, lineWidth(g, line.value, effectFont));
            }
        }
        const float effectStep = scaleF(17);
        const float groupGap = figures.empty() || effects.empty() ? 0.0f : scaleF(6);
        const float linesH = effectStep * (float)(figures.size() + effects.size()) + groupGap;
        // (broken a little short of the box: the Linux build sets 12.1 px
        // at 12, and a line broken at its width would wrap once more in
        // Windows' wider letters)
        const Fitted words = fitLines(g, toW(blurb), smallFont, textW - scaleF(4));
        Gdiplus::RectF lineBox;
        g.MeasureString(tr(L"Ag"), -1, &smallFont, Gdiplus::PointF(0, 0), &lineBox);
        const float wordsGap = words.text.empty() ? 0.0f : scaleF(7);
        const float wordsH = words.text.empty() ? 0.0f : lineBox.Height + words.more;
        const float popH = std::round(scaleF(9) + linesH + wordsGap + wordsH + scaleF(8));
        float popY = infoIcon.GetBottom() + scaleF(6);
        if (popY + popH > (float)ch - scaleF(8)) popY = (std::max)(scaleF(8), infoIcon.Y - scaleF(6) - popH);
        const Gdiplus::RectF pop(popX, std::round(popY), popW, popH);
        dropShadow(g, pop, radius, scaleF(8));
        fillRoundRect(g, pop, radius, COL_CARD_HI);
        // each line on one baseline: its words, its figure at the right of a
        // column of its own
        Gdiplus::StringFormat rightTop;
        rightTop.SetAlignment(Gdiplus::StringAlignmentFar);
        rightTop.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        Gdiplus::SolidBrush redBrush(COL_RED);
        const float valueX = textX + labelW + scaleF(16);
        float baseline = pop.Y + scaleF(9) + scaleF(13);
        const auto drawLine = [&](const InfoLine& line) {
            g.DrawString(line.label.c_str(), -1, &smallFont,
                         Gdiplus::PointF(textX, std::round(baseline - fontAscent(smallFont))), &dimBrush);
            const float valueTop = std::round(baseline - fontAscent(effectFont));
            g.DrawString(line.value.c_str(), -1, &effectFont, Gdiplus::RectF(valueX, valueTop, valueW, scaleF(18)),
                         &rightTop, line.ink == 1 ? &greenBrush : line.ink == 2 ? &redBrush : &textBrush);
            baseline += effectStep;
        };
        for (const InfoLine& line : figures) drawLine(line);
        baseline += groupGap;
        for (const InfoLine& line : effects) drawLine(line);
        if (!words.text.empty()) {
            Gdiplus::StringFormat lines;   // broken by fitLines: in a box as wide as it was broken for
            lines.SetTrimming(Gdiplus::StringTrimmingNone);
            const float wordsY = pop.Y + scaleF(9) + linesH + wordsGap;
            g.DrawString(words.text.c_str(), -1, &smallFont, Gdiplus::RectF(textX, wordsY, textW, wordsH + scaleF(2)),
                         &lines, &faintBrush);
        }
    }
}

void MinerGUI::pressGear(HWND hwnd, float px, float py) {
    // the ship's list, while it is down, takes the click wherever it lands
    if (shipPickerOpen_) {
        pressShipPicker(px, py);
        return;
    }
    if (shipField_.Width > 0 && shipField_.Contains(px, py)) {
        setShipPickerOpen(true);
        return;
    }
    if (ship_ && loadoutButton_.Width > 0 && loadoutButton_.Contains(px, py)) {
        showLoadout(true);
        return;
    }
    for (const GearHit& one : gearHits_) {
        if (!one.rect.Contains(px, py)) continue;
        const GearHit hit = one;   // (the page is drawn anew under it)
        switch (hit.kind) {
            case 0:
                // another list, from its top
                if (hit.value != gearTab_) {
                    gearTab_ = hit.value;
                    gearScroll_ = 0.0f;
                    gearOpen_.clear();
                }
                break;
            case 5:
                gearOpen_ = gearOpen_ == hit.item ? std::string() : hit.item;
                break;
            case 10:
                return;   // a gadget's i: it answers the pointer, not a click
            case 6:
            case 9:
                gearOpen_.clear();
                break;
        }
        InvalidateRect(hwnd, nullptr, TRUE);
        return;
    }
}

void MinerGUI::gearStateForShot(int tab, const std::string& open) {
    gearTab_ = std::clamp(tab, 0, 2);
    gearOpen_ = open;
    gearScroll_ = 0.0f;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool MinerGUI::clickGearForShot(int kind, int value) {
    for (const GearHit& hit : gearHits_) {
        if (hit.kind != kind || hit.value != value) continue;
        const int x = (int)std::lround(hit.rect.X + hit.rect.Width / 2) + railWidth();
        const int y = (int)std::lround(hit.rect.Y + hit.rect.Height / 2);
        SendMessageW(hwnd_, WM_LBUTTONDOWN, 0, MAKELPARAM(x, y));
        SendMessageW(hwnd_, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
        return true;
    }
    return false;
}

bool MinerGUI::pointGearForShot(int kind, int value) {
    if (kind < 0) {
        hoverMain_ = {-1, -1};
        if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
        return true;
    }
    for (const GearHit& hit : gearHits_) {
        if (hit.kind != kind || hit.value != value) continue;
        // (the window's pixels: the page's, moved over by the rail)
        hoverMain_ = {(LONG)std::lround(hit.rect.X + hit.rect.Width / 2) + railWidth(),
                      (LONG)std::lround(hit.rect.Y + hit.rect.Height / 2)};
        InvalidateRect(hwnd_, nullptr, FALSE);
        return true;
    }
    return false;
}

std::string MinerGUI::gearHeadForShot() {
    std::string out = loadout_.laser ? std::string(loadout_.laser->name) : std::string("no laser head");
    for (const MiningModule* m : loadout_.modules) {
        if (m) out += std::string(" + ") + m->name;
    }
    return out;
}

}  // namespace SCMiner
