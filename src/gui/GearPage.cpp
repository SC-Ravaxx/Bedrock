// The Gear page: where to buy heads, modules and gadgets, nearest shop
// first, with the ship picker on top. Fitting is done in the Edit ship card.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

// ---- the Gear page --------------------------------------------------------
// A page of the main window, right of the rail (RailItem::Gear). At its head
// the ship as the scan page has it - the same field drops the same list of
// fits, Edit ship opens the same sheet - with its heads and a chip for each
// module slot of the one shown: a click picks the slot, an x empties it.
// Under it the laser heads the ship takes, the modules and the gadgets, each
// with what the nearest shop asks and which shops are nearest, as UEX's
// community lists them (WhereToBuy.h). Fit on a head does what a click on
// its row in Edit ship does; a module's Swap or Fit puts it into the slot
// picked; a gadget's Fit does what a click on it in Edit ship does.

void MinerGUI::showGearPage() {
    closeOtherSheets(gearPage_);   // the scan page's lists and cards go
    endPluginTyping(false);
    pluginPage_ = false;
    leaveCommunityPage();   // (one page at a time)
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

// The small i behind a gadget's name: a ring, and the letter drawn in it as
// shapes - a face would set it by its box, not its ink, off the middle
static void drawInfoMark(Gdiplus::Graphics& g, const Gdiplus::RectF& r, const Gdiplus::Color& ink) {
    const float s = r.Width / 12.0f;
    Gdiplus::Pen ring(ink, 1.1f * s);
    g.DrawEllipse(&ring, r.X + 0.55f * s, r.Y + 0.55f * s, r.Width - 1.1f * s, r.Height - 1.1f * s);
    Gdiplus::SolidBrush brush(ink);
    const float cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
    g.FillEllipse(&brush, cx - 0.85f * s, cy - 3.6f * s, 1.7f * s, 1.7f * s);
    g.FillRectangle(&brush, cx - 0.75f * s, cy - 1.0f * s, 1.5f * s, 4.4f * s);
}

void MinerGUI::drawGearPage(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font fieldFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font priceFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font shopFigureFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush greenBrush(COL_GREEN);
    Gdiplus::SolidBrush shopBrush(tint(COL_TEXT, 210));   // an unfolded shop: a step under the name's ink
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat middle;
    middle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    middle.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    middle.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat rightMiddle;
    rightMiddle.SetAlignment(Gdiplus::StringAlignmentFar);
    rightMiddle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightMiddle.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    gearHits_.clear();
    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = M + scaleF(6), right = (float)cw - M - scaleF(6), wide = right - left;
    const float radius = scaleF(R_CONTROL);

    // ---- the ship: its field and Edit ship. What it carries is changed in
    // Edit ship, not here; the lists below mark it in green
    const float top = (float)scale(LY_CONTEXT);
    const float fieldY = top + scaleF(26), fieldH = scaleF(28);
    const Gdiplus::RectF shipCard(cardX, top, cardW, fieldY + fieldH + scaleF(16) - top);
    mainscanCard(g, shipCard, px);

    g.DrawString(tr(L"SHIP"), -1, &labelFont, Gdiplus::PointF(left, top + scaleF(10)), &faintBrush);
    shipField_ = Gdiplus::RectF(left, fieldY, std::round(wide * 0.56f), fieldH);
    mainscanField(g, shipField_, px, isHot(hoverMain_, shipField_), shipPickerOpen_, false);
    const std::wstring shipName = ship_ ? fitTitle() : std::wstring(tr(L"Select ship"));
    g.DrawString(shipName.c_str(), -1, &fieldFont,
                 Gdiplus::RectF(left + scaleF(11), fieldY, shipField_.Width - scaleF(35), fieldH), &middle,
                 ship_ ? &textBrush : &faintBrush);
    // Edit ship, as on the scan page: an outline in the quiet ink while
    // there is no ship to edit
    const float buttonW = scaleF(70);
    loadoutButton_ = Gdiplus::RectF(right - buttonW, fieldY, buttonW, fieldH);
    if (ship_) {
        drawButton(g, loadoutButton_, tr(L"Edit ship"), fieldFont, ButtonKind::Secondary, isHot(hoverMain_, loadoutButton_),
                   radius);
    } else {
        strokeRoundRect(g, loadoutButton_, radius, COL_BORDER);
        g.DrawString(tr(L"Edit ship"), -1, &fieldFont, loadoutButton_, &centred, &faintBrush);
    }

    // ---- the list: the laser heads the ship takes, the modules or the
    // gadgets, each with what the nearest shop asks
    struct Row {
        std::wstring name, effect, stats;
        std::string item;      // its name at UEX
        int index = -1;        // in its table
        bool fitted = false;   // on the ship: framed green
        bool open = false;     // its shops unfolded under it
        std::vector<ShopInOrder> shops;   // one per place, the nearest first
        float pitch = 0;
    };
    const int tab = std::clamp(gearTab_, 0, 2);
    const bool headsList = tab == 0;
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
            wchar_t stats[96];
            printInto(stats, 96, l.slots == 1 ? tr(L"%.0f  ·  %.0f m  ·  %d slot") : tr(L"%.0f  ·  %.0f m  ·  %d slots"),
                          l.fracture, l.fullRange, l.slots);
            r.stats = stats;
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
    // a row's height: its name, its figures under a head's, its shop line.
    // Unfolded, the row keeps its own lines - ownH from where its frame
    // starts, 6 over its name - and its shops go into a panel of their own
    // under it: a line each (shopStep), Less in the panel's foot
    const float shopStep = scaleF(17);
    const float ownH = scaleF(headsList ? 56.0f : 40.0f);
    const float panelPad = scaleF(7), lessH = scaleF(16);
    const auto panelHeight = [&](const Row& r) {
        return panelPad + shopStep * (float)r.shops.size() + scaleF(6) + lessH + scaleF(9);
    };
    for (Row& r : rows) {
        if (gearShops_) r.shops = onePerPlace(nearestFirst(gearShops_->offersFor(r.item), whereSystem_, wherePlace_));
        r.open = !r.shops.empty() && r.item == gearOpen_;
        r.pitch = r.open ? ownH + panelHeight(r) + scaleF(14) : scaleF(headsList ? 66.0f : 49.0f);
    }

    // The card as tall as its rows, as far as the window's foot; what does
    // not fit is scrolled to (WM_MOUSEWHEEL), held to the list's length here
    const float listTop = shipCard.GetBottom() + scaleF(12);
    const bool status = !gearShops_;
    const float rowsTop = listTop + scaleF(50);
    float rowsH = status ? scaleF(26) : 0.0f;
    for (const Row& r : rows) rowsH += r.pitch;
    const float natural = rowsTop + rowsH + scaleF(2);
    const float listBottom = (std::max)(listTop + scaleF(80), (std::min)(natural, (float)ch - scaleF(12)));
    const float scrollMost = (std::max)(0.0f, natural - listBottom);
    gearScroll_ = std::clamp(gearScroll_, 0.0f, scrollMost);
    const Gdiplus::RectF listCard(cardX, listTop, cardW, listBottom - listTop);
    mainscanCard(g, listCard, px);

    // the three lists, and at the right where the figures come from - over
    // the heads with the size of head the ship takes
    {
        std::vector<Segment> segs(3);
        segs[0].text = tr(L"Laser heads");
        segs[1].text = tr(L"Modules");
        segs[2].text = tr(L"Gadgets");
        segs[(size_t)tab].on = true;
        const float segY = listTop + scaleF(12), segH = scaleF(28);
        const std::vector<Gdiplus::RectF> places =
            drawSegmented(g, left - scaleF(2), segY, segH, segs, fieldFont, figureFont, scaleF(10), px, hoverMain_);
        for (size_t k = 0; k < places.size(); k++) gearHits_.push_back({places[k], 0, (int)k, std::string()});
        std::wstring source = tr(L"UEX");
        if (headsList && ship_) source = tr(L"SIZE ") + std::to_wstring((int)ship_->size) + tr(L"  ·  UEX");
        g.DrawString(source.c_str(), -1, &labelFont, Gdiplus::RectF(left, segY, wide, segH), &rightMiddle, &faintBrush);
    }

    // The rows, clipped to the card under the tabs: hits only where a row
    // shows, and only there does it light up under the pointer
    const float viewTop = std::round(listTop + scaleF(44));
    const Gdiplus::RectF view(cardX, viewTop, cardW, std::round(listBottom) - viewTop);
    const auto seen = [&](const Gdiplus::RectF& r) {
        return isHot(hoverMain_, r) && view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
    };
    const auto hit = [&](const Gdiplus::RectF& r, int kind, int value, const std::string& item) {
        const float y0 = (std::max)(r.Y, view.Y), y1 = (std::min)(r.GetBottom(), view.GetBottom());
        if (y1 - y0 >= 1.0f) gearHits_.push_back({Gdiplus::RectF(r.X, y0, r.Width, y1 - y0), kind, value, item});
    };
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(view);
    // the gadget whose i is under the pointer, and where its i is
    int infoFor = -1;
    Gdiplus::RectF infoIcon;
    const float capMiddle = inkMiddle(tr(L"H"), markFamily(), Gdiplus::FontStyleRegular, scaleF(Type::STRONG));
    float y = rowsTop - gearScroll_;
    if (status) {
        // the lists not there yet, or not to be had
        const std::wstring words =
            gearShopsNote_.empty() ? std::wstring(tr(L"Loading from UEX")) : tr(L"UEX unreachable: ") + shownW(gearShopsNote_);
        g.DrawString(words.c_str(), -1, &smallFont, Gdiplus::RectF(left, y - scaleF(2), wide, scaleF(16)), &oneLine,
                     &faintBrush);
        y += scaleF(26);
    }
    for (const Row& r : rows) {
        const float rowY = y;
        y += r.pitch;
        if (rowY + r.pitch < view.Y || rowY - scaleF(6) > view.GetBottom()) continue;
        // The row's own lines and, round them alone, its frame: green where
        // the ship carries it. Unfolded, a click on them folds it, and
        // under the pointer they are framed
        const Gdiplus::RectF own(cardX + scaleF(6), rowY - scaleF(6), cardW - scaleF(12),
                                 r.open ? ownH : r.pitch - scaleF(6));
        const bool rowLit = r.open && seen(own);
        if (r.fitted) {
            if (rowLit) fillRoundRect(g, own, radius, tint(COL_GREEN, 16));
            selectionFrame(g, own, radius, COL_GREEN);
        } else if (rowLit) {
            strokeRoundRect(g, own, radius, COL_HOVER);
        }
        // the nearest shop's price at the right, on the name's baseline
        const float baseline = rowY + fontAscent(nameFont);
        const float priceRight = right;
        float nameEnd = priceRight;
        if (!r.shops.empty()) {
            const std::wstring price = formatNumber((int)std::lround(r.shops.front().offer.price));
            const float unitW = lineWidth(g, tr(L"aUEC"), smallFont), priceW = lineWidth(g, price, priceFont);
            const float unitX = priceRight - unitW, priceX = unitX - priceW;
            g.DrawString(price.c_str(), -1, &priceFont,
                         Gdiplus::PointF(priceX, std::round(baseline - fontAscent(priceFont))), &textBrush);
            g.DrawString(tr(L"aUEC"), -1, &smallFont, Gdiplus::PointF(unitX, std::round(baseline - fontAscent(smallFont))),
                         &dimBrush);
            nameEnd = priceX;
        }
        // the name, a module's effect behind it, a head's figures under it as
        // Edit ship prints them
        const float nameRoom = (std::max)(scaleF(40), nameEnd - scaleF(10) - left);
        g.DrawString(r.name.c_str(), -1, &nameFont, Gdiplus::RectF(left, rowY, nameRoom, scaleF(20)), &oneLine,
                     r.fitted ? &greenBrush : &textBrush);
        // the i, right behind the name, on its capitals' middle: under the
        // pointer it lights, and what the item is and does comes up over
        // the list (drawn last, below)
        const float nameW = lineWidth(g, r.name, nameFont);
        float effectX = left + nameW + scaleF(3);
        if (r.index >= 0) {
            const float d = scaleF(12);
            const float iconX = std::round(left + nameW + scaleF(2));
            if (iconX + d < left + nameRoom) {
                const Gdiplus::RectF icon(iconX, std::round(rowY + capMiddle - d / 2), d, d);
                const Gdiplus::RectF iconHit(icon.X - scaleF(4), icon.Y - scaleF(4), d + scaleF(8), d + scaleF(8));
                const bool asked = seen(iconHit);
                drawInfoMark(g, icon, asked ? COL_ACCENT : COL_TEXT_FAINT);
                if (asked) {
                    infoFor = r.index;
                    infoIcon = icon;
                }
                hit(iconHit, 10, r.index, r.item);
                effectX = icon.GetRight() + scaleF(5);
            }
        }
        if (!r.effect.empty()) {
            if (effectX < left + nameRoom - scaleF(24)) {
                Gdiplus::SolidBrush effectBrush(r.fitted ? tint(COL_GREEN, 190) : COL_TEXT_DIM);
                g.DrawString(r.effect.c_str(), -1, &smallFont,
                             Gdiplus::RectF(effectX, std::round(baseline - fontAscent(smallFont)), left + nameRoom - effectX,
                                            scaleF(16)),
                             &oneLine, &effectBrush);
            }
        }
        if (!r.stats.empty()) {
            g.DrawString(r.stats.c_str(), -1, &smallFont, Gdiplus::PointF(left, rowY + scaleF(19)), &dimBrush);
        }
        // where it is sold: the nearest places, as many as the line holds -
        // a click unfolds every shop under it
        const float lineY = rowY + scaleF(headsList ? 34.0f : 19.0f);
        const float lineRoom = right - left;
        if (gearShops_ && r.shops.empty()) {
            // none known: made, not bought, where the game has a blueprint
            // of it (Clearcut, Deluge, Overrun, the Golem's Pitman)
            g.DrawString(noShopWords(r.item), -1, &smallFont, Gdiplus::RectF(left, lineY, lineRoom, scaleF(16)), &oneLine,
                         &faintBrush);
        } else if (r.open) {
            // Unfolded: the shops in a panel of their own under the row, a
            // tone under the card - a line a shop, nearest first: the place,
            // its system after it where that is not the player's (a
            // gateway's name carries its own), how far, what it asks. Less
            // in the panel's foot folds it again, as a click on the row does
            const Gdiplus::RectF panel(left, rowY + ownH, wide, panelHeight(r));
            fillRoundRect(g, panel, radius, COL_BG);
            const float textX = panel.X + scaleF(12);
            const float figuresRight = panel.GetRight() - scaleF(14);
            float priceW = 0, awayW = 0;
            for (const ShopInOrder& s : r.shops) {
                priceW = (std::max)(priceW, lineWidth(g, formatNumber((int)std::lround(s.offer.price)), shopFigureFont));
                awayW = (std::max)(awayW, lineWidth(g, toW(gigametres(s.metres)), smallFont));
            }
            const float awayRight = figuresRight - priceW - scaleF(40);
            const float placeRight = (std::max)(textX + scaleF(60), awayRight - awayW - scaleF(12));
            float sy = panel.Y + panelPad;
            for (const ShopInOrder& s : r.shops) {
                const std::wstring place = toW(shopPlace(s.offer));
                const Gdiplus::RectF line(textX, sy, placeRight - textX, shopStep);
                g.DrawString(place.c_str(), -1, &smallFont, line, &middle, &shopBrush);
                if (!s.home && !s.offer.system.empty() && place.find(L'(') == std::wstring::npos) {
                    const float systemX = textX + lineWidth(g, place, smallFont);
                    if (systemX < placeRight - scaleF(24)) {
                        const std::wstring system = L"  \u00B7  " + toW(s.offer.system);
                        g.DrawString(system.c_str(), -1, &smallFont,
                                     Gdiplus::RectF(systemX, sy, placeRight - systemX, shopStep), &middle, &faintBrush);
                    }
                }
                const std::wstring away = toW(gigametres(s.metres));
                g.DrawString(away.c_str(), -1, &smallFont,
                             Gdiplus::RectF(placeRight, sy, awayRight - placeRight, shopStep), &rightMiddle, &dimBrush);
                const std::wstring price = formatNumber((int)std::lround(s.offer.price));
                g.DrawString(price.c_str(), -1, &shopFigureFont,
                             Gdiplus::RectF(awayRight, sy, figuresRight - awayRight, shopStep), &rightMiddle,
                             &shopBrush);
                sy += shopStep;
            }
            // Less, behind a small triangle pointing up (drawn: the text
            // faces have no glyph for it), with room above it; its click
            // reaches down to the panel's foot
            const Gdiplus::RectF less(textX, sy + scaleF(6), lineWidth(g, tr(L"LESS"), labelFont) + scaleF(14), lessH);
            const Gdiplus::RectF lessHit(panel.X, sy + scaleF(2), less.GetRight() + scaleF(10) - panel.X,
                                         panel.GetBottom() - sy - scaleF(2));
            Gdiplus::SolidBrush lessBrush(seen(lessHit) ? COL_TEXT : COL_TEXT_DIM);
            const float mid = less.Y + less.Height / 2;
            Gdiplus::GraphicsPath tip;
            tip.AddLine(textX + scaleF(1), mid + scaleF(2), textX + scaleF(7), mid + scaleF(2));
            tip.AddLine(textX + scaleF(7), mid + scaleF(2), textX + scaleF(4), mid - scaleF(2));
            tip.CloseFigure();
            g.FillPath(&lessBrush, &tip);
            g.DrawString(tr(L"LESS"), -1, &labelFont, Gdiplus::RectF(textX + scaleF(11), less.Y, less.Width, less.Height),
                         &middle, &lessBrush);
            hit(lessHit, 6, r.index, r.item);
        } else if (gearShops_) {
            const std::wstring line = toW(shopLine(
                r.shops, [&](const std::string& t) { return lineWidth(g, toW(t), smallFont) <= lineRoom; }));
            const Gdiplus::RectF place(left, lineY, (std::min)(lineRoom, lineWidth(g, line, smallFont) + scaleF(4)),
                                       scaleF(16));
            g.DrawString(line.c_str(), -1, &smallFont, Gdiplus::RectF(left, lineY, lineRoom, scaleF(16)), &oneLine,
                         seen(place) ? &dimBrush : &faintBrush);
            hit(place, 5, r.index, r.item);
        }
        // the unfolded row's own lines fold it
        if (r.open) hit(own, 9, r.index, r.item);
    }
    g.Restore(unclipped);
    // more above: the rows come in under the tabs out of the card, as they
    // go out at its foot - no row cut off by a hard edge
    if (gearScroll_ > 0.5f) {
        const float fadeH = (std::min)(scaleF(28), view.Height);
        const Gdiplus::RectF fade(cardX, view.Y, cardW, fadeH);
        Gdiplus::LinearGradientBrush shade(Gdiplus::RectF(fade.X, fade.Y - 2, fade.Width, fadeH + 3), COL_CARD,
                                           tint(COL_CARD, 0), Gdiplus::LinearGradientModeVertical);
        g.FillRectangle(&shade, fade);
    }
    // more below: the card's foot fades out over it
    if (gearScroll_ < scrollMost - 0.5f) {
        const float fadeH = (std::min)(scaleF(40), view.Height);
        const Gdiplus::RectF fade(cardX, listBottom - fadeH, cardW, fadeH);
        Gdiplus::LinearGradientBrush shade(Gdiplus::RectF(fade.X, fade.Y - 1, fade.Width, fadeH + 3), tint(COL_CARD, 0),
                                           COL_CARD, Gdiplus::LinearGradientModeVertical);
        Gdiplus::GraphicsPath shape;
        addRoundRect(shape, fade, scaleF(R_CARD));
        g.FillPath(&shade, &shape);
    }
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
