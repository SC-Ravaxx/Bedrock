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

void MinerGUI::drawLoadoutCard(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font titleFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font noteFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font closeFont(&textFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::SolidBrush yellowBrush(COL_YELLOW);
    Gdiplus::StringFormat right;
    right.SetAlignment(Gdiplus::StringAlignmentFar);
    right.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    loadoutHits_.clear();
    const float M = (float)scale(MARGIN);
    Gdiplus::RectF card(M, scaleF(52), (float)cw - 2 * M, (float)ch - scaleF(104));
    glassSheet(g, card, scaleF(R_CARD), scaleF(18));

    const float left = card.X + scaleF(22);
    const float wide = card.Width - scaleF(44);
    float y = card.Y + scaleF(14);

    // the way out, top right: quiet until the pointer is on it
    Gdiplus::RectF close(card.GetRight() - scaleF(36), y - scaleF(3), scaleF(26), scaleF(26));
    drawButton(g, close, L"×", closeFont, ButtonKind::Ghost, isHot(hoverMain_, close), scaleF(13));
    loadoutHits_.push_back({close, 4, 0});
    // ...and beside it the way to be rid of this ship. Twice: the first
    // press only asks, and anything else pressed in between forgets it.
    Gdiplus::Font removeFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const wchar_t* removeText = removeArmed_ ? tr(L"Click again to remove") : tr(L"Remove");
    Gdiplus::RectF removeW;
    g.MeasureString(removeText, -1, &removeFont, Gdiplus::PointF(0, 0), &removeW);
    Gdiplus::RectF removeRect(close.X - scaleF(8) - removeW.Width - scaleF(14), y - scaleF(2),
                              removeW.Width + scaleF(14), scaleF(24));
    if (fit_ >= 0) {
        drawButton(g, removeRect, removeText, removeFont, removeArmed_ ? ButtonKind::Danger : ButtonKind::Ghost,
                   isHot(hoverMain_, removeRect), scaleF(R_CONTROL));
        loadoutHits_.push_back({removeRect, 7, 0});
    }

    // The title is the ship's own name, the player's to choose - a click
    // on it and it is typed over where it stands. The kind of ship beside it,
    // where the name does not say; under it, where it does not fit beside it
    // whole (chosen without the hover's words, so nothing moves under the
    // pointer).
    const Gdiplus::RectF titleField(left - scaleF(8), y - scaleF(6), removeRect.X - scaleF(10) - (left - scaleF(8)),
                                    scaleF(32));
    const bool titleHot = fit_ >= 0 && isHot(hoverMain_, titleField);
    const std::wstring title = fit_ >= 0 ? fitTitle() : std::wstring(tr(L"Edit ship"));
    const float titleRoom = titleField.GetRight() - left - scaleF(8);
    float titleShown = 0;
    {
        Gdiplus::RectF titleW;
        g.MeasureString(title.c_str(), -1, &titleFont, Gdiplus::PointF(0, 0), &titleW);
        titleShown = (std::min)(titleW.Width, titleRoom);
    }
    const float after = left + titleShown + scaleF(6);
    std::wstring kind;
    if (ship_ && title != toW(ship_->name)) kind = toW(ship_->name);
    const bool kindBelow = !kind.empty() && lineWidth(g, kind, rowFont) > titleField.GetRight() - scaleF(8) - after;
    Gdiplus::StringFormat titleLine;
    titleLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    titleLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    // The name's capitals in the field's middle, where Remove and the x
    // stand too - placed by their ink, not by the face's line (inkMiddle);
    // what stands beside it on its baseline
    const float titleMiddle = titleField.Y + titleField.Height / 2;
    const float titleTop =
        std::round(titleMiddle - inkMiddle(tr(L"H"), markFamily(), Gdiplus::FontStyleRegular, scaleF(Type::TITLE)));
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
        const float textX = left - scaleF(1);
        const float pad = lineLead(titleFont);
        // (as the line is drawn, where the caret stands after it)
        const float typedW =
            typedCaretX(g, nameEntry_, nameEntry_.size(), titleFont, Gdiplus::PointF(textX, titleTop), &typedLine) -
            (textX + pad);
        const float barH = std::round(scaleF(22));
        const float barY = std::round(titleMiddle - barH / 2);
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
        if (kindBelow) {
            g.DrawString(kind.c_str(), -1, &rowFont, Gdiplus::RectF(left - scaleF(1), y + scaleF(29), titleRoom, scaleF(18)),
                         &titleLine, &faintBrush);
        }
    } else {
        if (titleHot) fillRoundRect(g, titleField, scaleF(R_CONTROL), COL_HOVER);
        // (a box as tall as the line: the descenders of "Prospector" hang
        // below the 26 px the name itself takes)
        g.DrawString(title.c_str(), -1, &titleFont, Gdiplus::RectF(left - scaleF(1), titleTop, titleRoom, scaleF(31)),
                     &titleLine, &textBrush);
        std::wstring beside = kindBelow ? std::wstring() : kind;
        if (titleHot) beside += beside.empty() ? tr(L"Click to rename") : tr(L"  ·  Click to rename");
        if (!beside.empty() && after < titleField.GetRight() - scaleF(20)) {
            g.DrawString(beside.c_str(), -1, &rowFont,
                         Gdiplus::RectF(after, besideTop, titleField.GetRight() - scaleF(8) - after, scaleF(16)),
                         &titleLine, &faintBrush);
        }
        if (kindBelow) {
            g.DrawString(kind.c_str(), -1, &rowFont, Gdiplus::RectF(left - scaleF(1), y + scaleF(29), titleRoom, scaleF(18)),
                         &titleLine, &faintBrush);
        }
    }
    if (fit_ >= 0) loadoutHits_.push_back({titleField, 6, 0});
    y += scaleF(34) + (kindBelow ? scaleF(18) : 0.0f);

    // --- which head, when the ship flies more than one
    // A segmented row: each head a raised tile, the one being edited
    // washed in amber with its place in amber.
    if (heads_.size() > 1) {
        const float tabW = (wide - scaleF(8) * (heads_.size() - 1)) / heads_.size();
        float tx = left;
        for (size_t i = 0; i < heads_.size(); i++) {
            Gdiplus::RectF tab(tx, y, tabW, scaleF(38));
            const bool here = ((int)i == headShown_);
            if (here) {
                fillRoundRect(g, tab, scaleF(R_CONTROL), COL_CARD_HI);
                selectionFrame(g, tab, scaleF(R_CONTROL));
            } else {
                fillRoundRect(g, tab, scaleF(R_CONTROL), isHot(hoverMain_, tab) ? COL_HOVER : COL_CARD_HI);
            }
            const MiningLaser* l = heads_[i].laser;
            // The same names the rock view uses. It says to hold the LEFT arm at 61 %,
            // so this is where the player says which laser the left arm carries - the
            // two have to agree or neither means anything.
            g.DrawString(headPlace((int)i).c_str(), -1, &labelFont,
                         Gdiplus::PointF(tx + scaleF(12), y + scaleF(6)),
                         here ? &accentBrush : &dimBrush);
            if (l) {
                g.DrawString(laserShortName(*l).c_str(), -1, &noteFont,
                             Gdiplus::RectF(tx + scaleF(12), y + scaleF(21), tabW - scaleF(22),
                                            scaleF(14)),
                             &oneLine, here ? &textBrush : &faintBrush);
            }
            loadoutHits_.push_back({tab, 5, (int)i});
            tx += tabW + scaleF(8);
        }
        y += scaleF(48);
    }

    // --- the head
    // A field, not a standing list: six heads open took the room the stats
    // need. The list drops under the field, drawn last so it lies over the
    // card, and a click anywhere else puts it away - in the phone's picture
    // as well, where a tap on the field opens it as a module field's does.
    // (power with its thousands mark, as the stats below and the rock view write it)
    auto laserStock = [](const MiningLaser& l) {
        wchar_t stats[96];
        printInto(stats, 96, l.slots == 1 ? tr(L"%ls  ·  %.0f m  ·  %d slot") : tr(L"%ls  ·  %.0f m  ·  %d slots"),
                      formatNumber((int)std::lround(l.fracture)).c_str(), l.fullRange, l.slots);
        return std::wstring(stats);
    };
    Gdiplus::RectF laserField;
    std::vector<int> laserChoices;
    const bool laserListOpen = laserPickerOpen_;
    g.DrawString(tr(L"LASER HEAD"), -1, &labelFont, Gdiplus::PointF(left, y), &faintBrush);
    // A one-seat ship shows what it carries on its mining HUD, and what is
    // read there is this fit's from then on (setSeenLoadout) - said here, or
    // a head picked on this card would seem not to stick
    if (ship_ && ship_->heads == 1) {
        g.DrawString(tr(L"Laser head and modules read from the mining HUD in flight"),
                     -1, &noteFont, Gdiplus::RectF(left, y + scaleF(1), wide, scaleF(14)), &right, &faintBrush);
    }
    y += scaleF(17);
    if (ship_) {
        for (int i = 0; i < MINING_LASER_COUNT; i++) {
            if (laserFits(MINING_LASERS[i], *ship_)) laserChoices.push_back(i);
        }
        laserField = Gdiplus::RectF(left, y, wide, scaleF(26));
        const bool fieldHot = isHot(hoverMain_, laserField);
        mainscanField(g, laserField, scaleF(1.0f), fieldHot, laserListOpen, false);
        Gdiplus::StringFormat mid;
        mid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        mid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        mid.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        const float chevronRoom = scaleF(32);
        if (loadout_.laser) {
            const std::wstring stock = laserStock(*loadout_.laser);
            Gdiplus::RectF stockW;
            g.MeasureString(stock.c_str(), -1, &noteFont, Gdiplus::PointF(0, 0), &stockW);
            const float stockX = laserField.GetRight() - chevronRoom - stockW.Width;
            g.DrawString(toW(loadout_.laser->name).c_str(), -1, &rowFont,
                         Gdiplus::RectF(laserField.X + scaleF(12), laserField.Y,
                                        (std::max)(scaleF(40), stockX - laserField.X - scaleF(20)), laserField.Height),
                         &mid, &textBrush);
            g.DrawString(stock.c_str(), -1, &noteFont,
                         Gdiplus::RectF(stockX, laserField.Y, stockW.Width + scaleF(4), laserField.Height), &mid,
                         &dimBrush);
        } else {
            g.DrawString(tr(L"Select a laser head"), -1, &rowFont,
                         Gdiplus::RectF(laserField.X + scaleF(12), laserField.Y, laserField.Width - chevronRoom,
                                        laserField.Height),
                         &mid, &faintBrush);
        }
        loadoutHits_.push_back({laserField, 8, 0});
        y += laserField.Height + scaleF(8);
    }

    // --- what a crafted head prints on itself
    // Per head, not per ship: three heads on a MOLE are three separate
    // items, and a crafted one among stock ones is the normal case.
    if (heads_.size() > 1) {
        const std::wstring craftLabel = tr(L"CRAFTED BONUS  ·  ") + headPlace(headShown_);
        g.DrawString(craftLabel.c_str(), -1, &labelFont, Gdiplus::PointF(left, y), &faintBrush);
    } else {
        g.DrawString(tr(L"CRAFTED BONUS"), -1, &labelFont, Gdiplus::PointF(left, y), &faintBrush);
    }
    y += scaleF(17);
    if (phonePainting_) {
        // A phone's picture has the figure, not the field: it is typed at
        // the PC, and the words on how to read it off the item go with it
        std::wstring shown = craftedEntry_.empty() ? std::wstring(L"0") : toW(craftedEntry_);
        shown += L" %";
        g.DrawString(shown.c_str(), -1, &rowFont, Gdiplus::PointF(left - scaleF(1), y + scaleF(1)),
                     craftedEntry_.empty() ? &faintBrush : &textBrush);
        y += scaleF(30);
    } else {
        Gdiplus::RectF field(left, y, scaleF(110), scaleF(26));
        const bool fieldHot = isHot(hoverMain_, field);
        fillRoundRect(g, field, scaleF(R_CONTROL), fieldHot && !craftedEditing_ ? COL_HOVER : COL_CARD_HI);
        strokeRoundRect(g, field, scaleF(R_CONTROL),
                        craftedEditing_ ? tint(COL_ACCENT, 220) : (fieldHot ? tint(COL_TEXT, 40) : COL_BORDER));
        std::wstring shown = toW(craftedEntry_);
        if (craftedEditing_) shown += L"|";
        else if (craftedEntry_.empty()) shown = L"0";
        shown += L" %";
        g.DrawString(shown.c_str(), -1, &rowFont,
                     Gdiplus::PointF(field.X + scaleF(12), y + scaleF(5)),
                     craftedEntry_.empty() && !craftedEditing_ ? &faintBrush : &textBrush);
        loadoutHits_.push_back({field, 3, 0});
        // beside the field, on as many lines as the card's width leaves it:
        // the words, and the line off the item whole on a line of its own -
        // GDI+ broke it after "+0.00" at 110 %
        {
            const Gdiplus::RectF room(left + scaleF(122), y + scaleF(1), wide - scaleF(122), scaleF(60));
            const Fitted words = fitLines(g, tr(L"Second value shown on the item:"), noteFont, room.Width);
            const Fitted value = fitLines(g, tr(L"\"Laser Power: +0.00 % → +28.84 %\""), noteFont, room.Width);
            const std::wstring second = words.text + L"\n" + value.text;
            Gdiplus::StringFormat lines;   // broken here: no trimming, the breaks kept
            lines.SetTrimming(Gdiplus::StringTrimmingNone);
            Gdiplus::RectF used;
            g.MeasureString(second.c_str(), -1, &noteFont, Gdiplus::RectF(0, 0, 100000.0f, 100000.0f), &lines, &used);
            g.DrawString(second.c_str(), -1, &noteFont, Gdiplus::RectF(room.X, room.Y, room.Width, used.Height + scaleF(2)),
                         &lines, &dimBrush);
            const float leaveY = room.Y + used.Height;
            g.DrawString(tr(L"Leave at 0 for a stock laser head"), -1, &noteFont, Gdiplus::PointF(room.X, leaveY),
                         &faintBrush);
            y = (std::max)(y + scaleF(38), leaveY + scaleF(23));
        }
    }

    // --- what the head puts out. Two rows of the same five figures: the
    // laser on its own, then that laser once the modules and the craft have
    // had their say. Both come from outputOf, so the card and the rock
    // cannot disagree, and a stock head with nothing fitted prints the same
    // number twice. Power is the fracture figure. The other four are the
    // change from a stock 100, the way instability already was: 90 reads
    // as -10 %.
    // No head, no figures: the field above asks for one.
    if (loadout_.laser) {
        if (heads_.size() > 1) {
            const std::wstring statsLabel = tr(L"LASER STATS  ·  ") + headPlace(headShown_);
            g.DrawString(statsLabel.c_str(), -1, &labelFont, Gdiplus::PointF(left, y), &faintBrush);
        } else {
            g.DrawString(tr(L"LASER STATS"), -1, &labelFont, Gdiplus::PointF(left, y), &faintBrush);
        }
        y += scaleF(17);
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
        Gdiplus::Font statFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const float tagW = scaleF(48);
        const float colW = (wide - tagW) / 5.0f;
        // (the rock card's words; the overlay alone has RES and INST, for room)
        static const wchar_t* const names[5] = {TR_NOOP(L"POWER"), TR_NOOP(L"WINDOW"), TR_NOOP(L"RATE"), TR_NOOP(L"RESISTANCE"), TR_NOOP(L"INSTABILITY")};
        for (int i = 0; i < 5; i++) {
            g.DrawString(tr(names[i]), -1, &labelFont,
                         Gdiplus::PointF(left + tagW + colW * (float)i, y), &faintBrush);
        }
        auto drawRow = [&](const wchar_t* tag, const std::array<std::wstring, 5>& figures,
                           const Gdiplus::SolidBrush& ink) {
            y += scaleF(16);
            g.DrawString(tag, -1, &labelFont, Gdiplus::PointF(left, y + scaleF(3)), &faintBrush);
            for (int i = 0; i < 5; i++) {
                g.DrawString(figures[(size_t)i].c_str(), -1, &statFont,
                             Gdiplus::PointF(left + tagW + colW * (float)i, y), &ink);
            }
        };
        drawRow(tr(L"BASE"), baseFigures, dimBrush);
        drawRow(tr(L"FINAL"), finalFigures, textBrush);
        y += scaleF(24);
        // FINAL counts an active module as running, as the rock view does,
        // and says for how long in its words, under its figures
        std::wstring runs = shownW(whileRuns(countedModules(loadout_)));   // " while Surge runs, 15 s"
        while (!runs.empty() && runs[0] == L' ') runs.erase(0, 1);
        if (!runs.empty()) {
            runs[0] = (wchar_t)::towupper(runs[0]);
            g.DrawString(runs.c_str(), -1, &noteFont, Gdiplus::PointF(left + tagW, y - scaleF(4)), &faintBrush);
            y += scaleF(16);
        }
        y += scaleF(6);
    }

    // --- one field per slot. Three always, in a row: a head with fewer
    // leaves the spare fields where they are and dead, so the row does not
    // change shape as the laser changes. The open field's list is drawn
    // last, over the card.
    const int slots = loadout_.laser ? loadout_.laser->slots : 0;
    if (modulePicker_ >= slots) {
        modulePicker_ = -1;
        moduleFilter_.clear();
    }
    int fittedCount = 0;
    for (const MiningModule* m : loadout_.modules)
        if (m) fittedCount++;
    g.DrawString(tr(L"MODULES"), -1, &labelFont, Gdiplus::PointF(left, y), &faintBrush);
    {
        Gdiplus::RectF labelW;
        g.MeasureString(tr(L"MODULES"), -1, &labelFont, Gdiplus::PointF(0, 0), &labelW);
        if (slots > 0) {
            wchar_t count[32];
            printInto(count, 32, tr(L"%d of %d"), fittedCount, slots);
            g.DrawString(count, -1, &labelFont, Gdiplus::PointF(left + labelW.Width + scaleF(4), y), &dimBrush);
        }
    }
    // (not in the phone's picture: a long press is the right click there,
    // and None in a slot's list does the same)
    if (slots == 0 || !phonePainting_) {
        g.DrawString(slots == 0 ? tr(L"No module slots on this laser head") : tr(L"Right-click a slot to empty it"), -1,
                     &noteFont, Gdiplus::RectF(left, y + scaleF(1), wide, scaleF(14)), &right, &faintBrush);
    }
    y += scaleF(17);
    const float moduleGap = scaleF(8);
    const float moduleW = (wide - 2 * moduleGap) / 3.0f;
    const float moduleH = scaleF(26);
    Gdiplus::RectF moduleFields[3];
    Gdiplus::StringFormat moduleLine;
    moduleLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    moduleLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    moduleLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    for (int s = 0; s < 3; s++) {
        moduleFields[s] = Gdiplus::RectF(left + (moduleW + moduleGap) * (float)s, y, moduleW, moduleH);
        const Gdiplus::RectF& field = moduleFields[s];
        const bool enabled = s < slots;
        const MiningModule* in = s < (int)loadout_.modules.size() ? loadout_.modules[(size_t)s] : nullptr;
        if (!enabled) {
            fillRoundRect(g, field, scaleF(R_CONTROL), COL_CARD);
            strokeRoundRect(g, field, scaleF(R_CONTROL), COL_BORDER);
            g.DrawString(L"—", -1, &rowFont,
                         Gdiplus::RectF(field.X + scaleF(12), field.Y, field.Width - scaleF(20), field.Height),
                         &moduleLine, &faintBrush);
            continue;
        }
        const bool open = modulePicker_ == s;
        mainscanField(g, field, scaleF(1.0f), isHot(hoverMain_, field), open, false);
        const std::wstring fitted = in ? toW(moduleShortName(*in)) : std::wstring(tr(L"None"));
        const Gdiplus::RectF textBox(field.X + scaleF(12), field.Y, field.Width - scaleF(40), field.Height);
        // Open, the field is where the filter is typed. Closed, it names
        // what the slot holds. A phone's picture has no caret: the letters
        // are typed at the PC, and an empty filter there still shows the fit.
        if (open && !phonePainting_) {
            Gdiplus::StringFormat typedLine;
            typedLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            typedLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap |
                                     Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
            typedLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            const float pad = lineLead(rowFont);
            float typedW = 0;
            if (!moduleFilter_.empty()) {
                g.DrawString(moduleFilter_.c_str(), -1, &rowFont, textBox, &typedLine, &textBrush);
                // (as the line is drawn, where the caret stands after it)
                typedW = typedCaretX(g, moduleFilter_, moduleFilter_.size(), rowFont, Gdiplus::PointF(textBox.X, textBox.Y),
                                     &typedLine) -
                         (textBox.X + pad);
            }
            // A bar, not a "|": the glyph hangs below the line into the frame.
            const float barH = std::round(scaleF(14));
            const float barY = std::round(field.Y + field.Height / 2 - barH / 2);
            float caretX = textBox.X + typedW + (moduleFilter_.empty() ? 0.0f : scaleF(2));
            const float caretMax = textBox.GetRight() - scaleF(2);
            if (caretX > caretMax) caretX = caretMax;
            caretX = std::round(caretX);
            g.FillRectangle(&textBrush,
                            Gdiplus::RectF(caretX, barY, (std::max)(1.0f, std::round(scaleF(1.5f))), barH));
            if (moduleFilter_.empty()) {
                g.DrawString(tr(L"Type to filter"), -1, &rowFont,
                             Gdiplus::RectF(caretX + scaleF(5), field.Y, textBox.Width - scaleF(8), field.Height),
                             &moduleLine, &faintBrush);
            }
        } else if (open && !moduleFilter_.empty()) {
            g.DrawString(moduleFilter_.c_str(), -1, &rowFont, textBox, &moduleLine, &textBrush);
        } else {
            g.DrawString(fitted.c_str(), -1, &rowFont, textBox, &moduleLine, in ? &textBrush : &faintBrush);
        }
        loadoutHits_.push_back({field, 9, s});
    }
    y += moduleH + scaleF(8);
    // Of the active modules that cut each other off, only one runs at a
    // time - a second Stampede replaces the first, a Brandt fired after
    // it ends it - so of those one counts here, and the card says which.
    // Surge is the exception and counts every time (see countedModules).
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
            std::wstring line = names + tr(L" cannot run at the same time. Activating one cancels the other, so only ") +
                                (counted ? toW(moduleShortName(*counted)) : tr(L"one")) +
                                tr(L" is counted. Surge is the exception and stacks.");
            Gdiplus::RectF room;
            g.MeasureString(line.c_str(), -1, &noteFont, Gdiplus::RectF(0, 0, wide, scaleF(200)), &room);
            g.DrawString(line.c_str(), -1, &noteFont, Gdiplus::RectF(left, y, wide, room.Height + scaleF(2)), nullptr,
                         &yellowBrush);
            y += room.Height + scaleF(4);
        }
    }

    // --- the gadget on the rock
    // The gadget is not fitted to the ship - it is stuck on the rock, and
    // it is picked in the rock view where the rock is. See drawRockAdvice.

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
    const float colW = (right - left) / (float)(columns.empty() ? 1 : columns.size());
    const float namesY = card.Y + namesTop;
    for (size_t c = 0; c < columns.size(); c++) {
        const Column& column = columns[c];
        const float cx = left + colW * (float)c;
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
            K::text(g, px, cx, cy + scaleF(15), K::cut(g, px, toW(pl->name), K::Style::Body, colW - scaleF(12)),
                    K::Style::Body, chosen ? COL_ACCENT : COL_TEXT);
            placeHits_.push_back({row, pl->name});
            cy += rowH;
        }
    }
    if (!phonePainting_ && isHot(hoverMain_, placeInfo_)) {
        drawInfoCard(g, px, placeInfo_, {tr(L"Accurate unless the log cannot identify the location")}, (float)cw - M);
    }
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
