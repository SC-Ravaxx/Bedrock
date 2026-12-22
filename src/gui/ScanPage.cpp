// The Scan page: the context card (place, ship, ores looked for), the
// signature card, the Aaron Halo card on the way, the results with their
// detail and location cards, and the list of ores looked for.
#include "GuiInternal.h"
#include "Lang.h"
#include "WholeFile.h"

namespace SCMiner {

void MinerGUI::updateResults(int signature, const std::vector<AnalysisResult>& results,
                             double confidence, bool outOfPlace) {
    resultsOutOfPlace_ = outOfPlace;
    currentSignature_ = signature;
    currentResults_ = results;
    currentConfidence_ = confidence;
    // A reading off the screen is proof the capture works, which retires the
    // borderless-window notice for this session. A typed number is not - it
    // says nothing about what the app can see, and confidence is below zero
    // for those.
    // ...and says the player has got where a route through the Aaron Halo
    // was taking them: its card has done its job
    if (signature > 0 && confidence >= 0) routeCardDone_ = true;
    if (signature > 0 && confidence >= 0 && !everRead_) {
        everRead_ = true;
        // The notice retiring moves everything below it up by extraTop(),
        // and the four nav buttons are real child windows - they do not
        // move because the painting changed.
        layoutControls();
    }
    bool stillListed = false;
    for (const auto& r : results) {
        if (r.name == selectedMineral_) { stillListed = true; break; }
    }
    if (!stillListed) selectedMineral_ = results.empty() ? "" : results.front().name;
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::setCurrentSystem(const std::string& system) {
    currentSystem_ = system;
    InvalidateRect(hwnd_, nullptr, TRUE);
}

// The scan page's first card, in the order a player settles things: where
// they are, what they fly and what is bolted to it, then the ores they are
// after. Each field drops its list as before.
void MinerGUI::drawContextCard(Gdiplus::Graphics& g, int cw) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font fieldFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush handBrush(COL_ACCENT);

    const float M = (float)scale(MARGIN);
    const float px = scaleF(1.0f);
    const float top = (float)scale(LY_CONTEXT) + extraTop();
    mainscanCard(g, Gdiplus::RectF(M - scaleF(6), top, (float)cw - 2 * M + scaleF(12), scaleF(CONTEXT_H)), px);
    const float left = M + scaleF(6);
    const float wide = (float)cw - 2 * M - scaleF(12);
    Gdiplus::StringFormat oneLine;
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    // The place and the ship side by side, the ship's button beside it
    const float fieldY = top + scaleF(26);
    const float h = scaleF(28);
    const float buttonW = scaleF(70);
    const float gap = scaleF(8);
    const float fieldsW = wide - gap - scaleF(6) - buttonW;
    const float placeW = std::round(fieldsW * 0.46f);
    const float shipX = left + placeW + gap;
    const float shipW = fieldsW - placeW;

    // --- where the app thinks the ship is, and the way to say otherwise.
    // The log is right nearly always and wrong in one way that matters: a
    // hop to something its map cannot name - a marker, a party member,
    // one's own parked ship - leaves the old place standing, and the ore
    // filter with it.
    g.DrawString(tr(L"LOCATION"), -1, &labelFont, Gdiplus::PointF(left, top + scaleF(10)), &faintBrush);
    placeField_ = Gdiplus::RectF(left, fieldY, placeW, h);
    mainscanField(g, placeField_, px, isHot(hoverMain_, placeField_), placePickerOpen_, !placeOverride_.empty());
    {
        const std::wstring placeText = placeOverride_.empty()
            ? (placeLine_.empty() ? std::wstring(tr(L"From game log")) : shownW(fromW(placeLine_)))
            : toW(placeOverride_);
        g.DrawString(placeText.c_str(), -1, &fieldFont, Gdiplus::RectF(left + scaleF(11), fieldY, placeW - scaleF(35), h),
                     &oneLine, !placeOverride_.empty() ? &handBrush : (placeLine_.empty() ? &faintBrush : &textBrush));
    }

    // --- the ship: the same field, and the same chevron
    g.DrawString(tr(L"SHIP"), -1, &labelFont, Gdiplus::PointF(shipX, top + scaleF(10)), &faintBrush);
    shipField_ = Gdiplus::RectF(shipX, fieldY, shipW, h);
    mainscanField(g, shipField_, px, isHot(hoverMain_, shipField_), shipPickerOpen_, false);
    // the fit by the name it goes by, and the head on it without the
    // " Mining Laser" every laser's name ends in - the field is narrow
    std::wstring shipLine = ship_ ? fitTitle() : std::wstring(tr(L"Select ship"));
    std::wstring headLine;   // the head, and what crafting adds to it
    if (ship_ && loadout_.laser) {
        headLine = laserShortName(*loadout_.laser);
        if (loadout_.craftedPower != 0.0f) {
            wchar_t craft[32];
            std::swprintf(craft, 32, L"  %+.2f %%", loadout_.craftedPower);
            headLine += craft;
        }
    }
    // ...beside the name where the field holds both; where it does not (a
    // long name, a crafted head, a narrow window), over the field at the
    // end of its label's line, so neither is cut
    const float shipRoom = shipW - scaleF(35);
    const bool headAbove = !headLine.empty() && lineWidth(g, shipLine + L"  ·  " + headLine, fieldFont) > shipRoom;
    if (!headLine.empty() && !headAbove) shipLine += L"  ·  " + headLine;
    g.DrawString(shipLine.c_str(), -1, &fieldFont, Gdiplus::RectF(shipX + scaleF(11), fieldY, shipW - scaleF(35), h),
                 &oneLine, ship_ ? &textBrush : &faintBrush);
    if (headAbove) {
        Gdiplus::Font headFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
        Gdiplus::StringFormat atRight;
        atRight.SetAlignment(Gdiplus::StringAlignmentFar);
        atRight.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        atRight.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        // (on the label's baseline: the head's line is a size larger)
        const float labelEnd = shipX + lineWidth(g, tr(L"SHIP"), labelFont) + scaleF(8);
        g.DrawString(headLine.c_str(), -1, &headFont,
                     Gdiplus::RectF(labelEnd, top + scaleF(9), shipX + shipW - labelEnd, scaleF(15)), &atRight,
                     &dimBrush);
    }

    // The button that opens the chosen ship's card: its name, heads, modules.
    // A new ship is added at the foot of the list and opens the same card.
    // With no ship yet there is nothing to open, so the button is drawn as an
    // outline in the quiet ink rather than one that can be pressed.
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    loadoutButton_ = Gdiplus::RectF(shipX + shipW + scaleF(6), fieldY, buttonW, h);
    if (ship_) {
        drawButton(g, loadoutButton_, tr(L"Edit ship"), buttonFont, ButtonKind::Secondary, isHot(hoverMain_, loadoutButton_),
                   scaleF(R_CONTROL));
    } else {
        strokeRoundRect(g, loadoutButton_, scaleF(R_CONTROL), COL_BORDER);
        Gdiplus::StringFormat centred;
        centred.SetAlignment(Gdiplus::StringAlignmentCenter);
        centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        g.DrawString(tr(L"Edit ship"), -1, &buttonFont, loadoutButton_, &centred, &faintBrush);
    }

    // --- what is being watched for
    g.DrawString(tr(L"TARGET ORES"), -1, &labelFont, Gdiplus::PointF(left, top + scaleF(64)), &faintBrush);
    drawLookingField(g, left, top + scaleF(80), wide);
}

// The ores being looked for, a chip each with the looked-for colour down its
// edge - and what a gathering order taken in the game wants, which blinks the
// same way for as long as the order runs - then a + that opens the list. The
// whole row opens it, as the field did.
void MinerGUI::drawLookingField(Gdiplus::Graphics& g, float x, float y, float w) {
    Gdiplus::Font chipFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush textBrush(COL_TEXT);

    const float h = scaleF(26), gap = scaleF(6), radius = scaleF(R_CONTROL);
    lookingField_ = Gdiplus::RectF(x, y, w, h);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    centred.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    // A gathering order first: it runs out, the ores stay, and its words are
    // the amounts - cut short they say nothing. The ores after it, as many
    // as there is room for.
    std::vector<std::wstring> words;
    if (const std::wstring order = orderWords(); !order.empty()) words.push_back(tr(L"Order: ") + order);
    for (const auto& o : lookingFor_) words.push_back(groupNameW(o));
    const auto widthOf = [&](const std::wstring& s, float room) {
        Gdiplus::RectF m;
        g.MeasureString(s.c_str(), -1, &chipFont, Gdiplus::PointF(0, 0), &m);
        return m.Width + room;
    };

    // As many as the row has room for before the +. The one left over is cut
    // short where a fair part of it fits; more than that are counted.
    const float plusW = scaleF(30);
    const float end = x + w - plusW - gap;
    struct Chip {
        Gdiplus::RectF rect;
        size_t word;
    };
    std::vector<Chip> chips;
    float cx = x;
    size_t next = 0;
    for (; next < words.size(); next++) {
        const float chipW = widthOf(words[next], scaleF(19));   // the bar, and air either side of the words
        if (cx + chipW > end) break;
        chips.push_back({Gdiplus::RectF(cx, y, chipW, h), next});
        cx += chipW + gap;
    }
    std::wstring more;
    Gdiplus::RectF moreRect;
    if (next + 1 == words.size() && end - cx >= scaleF(72)) {
        chips.push_back({Gdiplus::RectF(cx, y, end - cx, h), next});
        cx = end + gap;
    } else if (next < words.size()) {
        size_t hidden = words.size() - next;
        for (;;) {
            more = std::to_wstring(hidden) + tr(L" more");
            const float moreW = widthOf(more, scaleF(16));
            const float at = chips.empty() ? x : chips.back().rect.GetRight() + gap;
            if (at + moreW <= end || chips.empty()) {
                moreRect = Gdiplus::RectF(at, y, moreW, h);
                cx = at + moreW + gap;
                break;
            }
            chips.pop_back();
            hidden++;
        }
    }

    bool overChip = false;
    for (const Chip& c : chips) {
        const bool hot = isHot(hoverMain_, c.rect);
        overChip = overChip || hot;
        fillRoundRect(g, c.rect, radius, hot ? COL_HOVER : COL_CARD_HI);
        edgeBar(g, c.rect, radius, scaleF(3), COL_WANTED);
        g.DrawString(words[c.word].c_str(), -1, &chipFont,
                     Gdiplus::RectF(c.rect.X + scaleF(3), c.rect.Y, c.rect.Width - scaleF(3), c.rect.Height), &centred,
                     &textBrush);
    }
    if (moreRect.Width > 0) {
        const bool hot = isHot(hoverMain_, moreRect);
        overChip = overChip || hot;
        fillRoundRect(g, moreRect, radius, hot ? COL_HOVER : COL_CARD_HI);
        g.DrawString(more.c_str(), -1, &chipFont, moreRect, &centred, &dimBrush);
    }

    // The +: lit under the pointer anywhere on the row but a chip, as the
    // row is what opens the list, and amber while the list is down
    const Gdiplus::RectF plus(cx, y, plusW, h);
    const bool plusHot = !overChip && isHot(hoverMain_, lookingField_);
    fillRoundRect(g, plus, radius, plusHot && !lookingOpen_ ? COL_HOVER : COL_CARD_HI);
    if (lookingOpen_) strokeRoundRect(g, plus, radius, tint(COL_ACCENT, 200));
    {
        Gdiplus::Pen pen(lookingOpen_ ? COL_ACCENT : plusHot ? COL_TEXT : COL_TEXT_DIM, scaleF(1.6f));
        pen.SetStartCap(Gdiplus::LineCapRound);
        pen.SetEndCap(Gdiplus::LineCapRound);
        const float mx = plus.X + plus.Width / 2, my = plus.Y + plus.Height / 2, arm = scaleF(4.5f);
        g.DrawLine(&pen, mx - arm, my, mx + arm, my);
        g.DrawLine(&pen, mx, my - arm, mx, my + arm);
    }
    if (words.empty()) {
        Gdiplus::StringFormat oneLine;
        oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        const float wordsX = plus.GetRight() + scaleF(8);
        g.DrawString(tr(L"No target ores - Select the ores to highlight"), -1, &rowFont,
                     Gdiplus::RectF(wordsX, y, x + w - wordsX, h), &oneLine, &faintBrush);
    }
}

// ...and the list it drops: a line to type in, then every ore a scan can
// name, ticked or not, in two columns.
void MinerGUI::drawLookingPanel(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush textBrush(COL_TEXT);

    const float M = (float)scale(MARGIN);
    const float top = lookingField_.Y + lookingField_.Height + scaleF(6);
    const float bottom = (float)ch - scaleF(40);
    // How tall it has to be: the line to type in, the ores in two balanced
    // columns, and the line along the foot. Not the whole window: a panel
    // reaching to the bottom with its list in the top half looks like a list
    // that has been cut off.
    const float rowH0 = scaleF(24), headH = scaleF(20);
    std::string needle0;
    for (wchar_t c : lookingSearch_) needle0 += (char)::towlower(c);
    // the groups with something left in them after the typing
    std::vector<LookingGroup> groups;
    for (LookingGroup& group : lookingGroups()) {
        std::vector<std::string> kept;
        for (const auto& name : group.names) {
            std::string folded;
            for (char c : name) folded += (char)::tolower((unsigned char)c);
            if (needle0.empty() || folded.find(needle0) != std::string::npos) kept.push_back(name);
        }
        if (kept.empty()) continue;
        group.names = std::move(kept);
        groups.push_back(std::move(group));
    }
    float listH = groups.empty() ? rowH0 : 0;
    for (const auto& group : groups) listH += headH + (float)(((int)group.names.size() + 1) / 2) * rowH0;
    const bool typingLine = !phonePainting_ || !lookingSearch_.empty();   // (see below)
    const float wanted = scaleF(10) + (typingLine ? scaleF(26) + scaleF(8) : 0.0f) + listH + scaleF(34);
    Gdiplus::RectF panel(M, top, (float)cw - 2 * M,
                         (std::max)(scaleF(120), (std::min)(wanted, bottom - top)));
    mainscanDropList(g, panel, scaleF(1.0f), frost_);

    const float pad = scaleF(10);
    float y = panel.Y + pad;

    // What has been typed, and what it is for. The keys land here whatever
    // the pointer is doing, so the line wears the amber of a field in use
    // from the moment the list is open, and a lens says what it is for.
    // (A phone's picture has it only while there is something typed: the
    // typing is the PC's.)
    Gdiplus::StringFormat oneLine;
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    if (typingLine) {
        Gdiplus::RectF search(panel.X + pad, y, panel.Width - 2 * pad, scaleF(26));
        fillRoundRect(g, search, scaleF(R_CONTROL), COL_BG);
        strokeRoundRect(g, search, scaleF(R_CONTROL), tint(COL_ACCENT, 170));
        {
            Gdiplus::Pen lens(COL_TEXT_FAINT, scaleF(1.5f));
            lens.SetStartCap(Gdiplus::LineCapRound);
            lens.SetEndCap(Gdiplus::LineCapRound);
            const float cx = search.X + scaleF(14), cy = search.Y + search.Height / 2 - scaleF(1);
            g.DrawEllipse(&lens, cx - scaleF(4.5f), cy - scaleF(4.5f), scaleF(9), scaleF(9));
            g.DrawLine(&lens, cx + scaleF(3.4f), cy + scaleF(3.4f), cx + scaleF(6.5f), cy + scaleF(6.5f));
        }
        Gdiplus::RectF typed(search.X + scaleF(28), search.Y, search.Width - scaleF(36), search.Height);
        if (lookingSearch_.empty()) {
            g.DrawString(tr(L"Type to filter"), -1, &rowFont, typed, &oneLine, &faintBrush);
        } else {
            g.DrawString((lookingSearch_ + L"|").c_str(), -1, &rowFont, typed, &oneLine, &textBrush);
        }
        y += search.Height + scaleF(8);
    }

    // The ores themselves, by rarity as the Ore Finder has them: each group
    // under its name in its colour, two to a line, in the table's order
    const float rowH = rowH0;
    const float colW = (panel.Width - 2 * pad) / 2;
    const float listBottom = panel.Y + panel.Height - scaleF(34);
    bool anyShown = false;
    for (const auto& group : groups) {
        // a window too small for all of it: typing is how a long list is cut down
        if (y + headH + rowH > listBottom + 0.5f) break;
        Gdiplus::SolidBrush headBrush(group.colour);
        g.DrawString(group.heading.c_str(), -1, &smallFont, Gdiplus::PointF(panel.X + pad + scaleF(4), y + scaleF(5)),
                     &headBrush);
        y += headH;
        for (size_t i = 0; i < group.names.size(); i++) {
            const std::string& name = group.names[i];
            const int c = (int)(i % 2), r = (int)(i / 2);
            const Gdiplus::RectF row(panel.X + pad + c * colW, y + r * rowH, colW - scaleF(6), rowH);
            if (row.Y + rowH > listBottom + 0.5f) break;
            anyShown = true;
            const bool on = lookingForOre(name);
            if (isHot(hoverMain_, row)) fillRoundRect(g, row, scaleF(R_CONTROL), COL_HOVER);
            // a tick box, filled when the ore is being watched for
            Gdiplus::RectF box(row.X + scaleF(4), row.Y + rowH / 2 - scaleF(6), scaleF(12), scaleF(12));
            if (on) {
                fillRoundRect(g, box, scaleF(3), COL_WANTED);
                Gdiplus::Pen tick(inkOn(COL_WANTED), scaleF(1.8f));
                tick.SetStartCap(Gdiplus::LineCapRound);
                tick.SetEndCap(Gdiplus::LineCapRound);
                g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(6), box.X + scaleF(5), box.Y + scaleF(8.5f));
                g.DrawLine(&tick, box.X + scaleF(5), box.Y + scaleF(8.5f), box.X + scaleF(9.5f), box.Y + scaleF(3.5f));
            } else {
                // a hairline would vanish into the raised surface the list is on
                strokeRoundRect(g, box, scaleF(3), tint(COL_TEXT_FAINT, 170));
            }
            Gdiplus::RectF nameRect(row.X + scaleF(22), row.Y, row.Width - scaleF(26), rowH);
            Gdiplus::SolidBrush chip(getMineralColor(name));
            g.FillEllipse(&chip, nameRect.X, row.Y + rowH / 2 - scaleF(3), scaleF(6), scaleF(6));
            Gdiplus::RectF words(nameRect.X + scaleF(12), row.Y, nameRect.Width - scaleF(12), rowH);
            g.DrawString(toW(name).c_str(), -1, &rowFont, words, &oneLine, on ? &textBrush : &dimBrush);
            lookHits_.push_back({row, 0, name});
        }
        y += (float)(((int)group.names.size() + 1) / 2) * rowH;
    }
    if (!anyShown) {
        g.DrawString(tr(L"No matching ore"), -1, &rowFont,
                     Gdiplus::PointF(panel.X + pad, y + scaleF(4)), &faintBrush);
    }

    // ...and the way out, along the bottom (Esc is the PC's)
    const float footY = panel.Y + panel.Height - scaleF(26);
    g.DrawString(phonePainting_ ? tr(L"Click an ore to add it") : tr(L"Click an ore to add it  \u00B7  Esc to close"), -1,
                 &subFont, Gdiplus::PointF(panel.X + pad, footY + scaleF(4)), &faintBrush);
    if (!lookingFor_.empty()) {
        // red, like the ticks it throws away - and a neutral face would be
        // the list's own fill, which left a label floating on nothing
        Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::RectF clear(panel.X + panel.Width - pad - scaleF(76), footY, scaleF(76), scaleF(20));
        drawButton(g, clear, tr(L"Clear all"), buttonFont, ButtonKind::Danger, isHot(hoverMain_, clear),
                   scaleF(R_CONTROL));
        lookHits_.push_back({clear, 1, ""});
    }
}

void MinerGUI::drawSignatureCard(Gdiplus::Graphics& g, int cw) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font valueFont(&lightNumeralFamily(), scaleF(Type::HERO), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font hintFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);

    const float M = (float)scale(MARGIN);
    const float top = (float)scale(LY_SIGCARD) + belowContext();
    const float cardH = scaleF(76);
    Gdiplus::RectF card(M - scaleF(6), top, (float)cw - 2 * M + scaleF(12), cardH);
    mainscanCard(g, card, scaleF(1.0f));
    const float left = M + scaleF(6);

    // The one figure the window exists to show, big and light in the
    // accent, its first stroke under the label's first letter
    g.DrawString(tr(L"SCANNED SIGNATURE"), -1, &labelFont, Gdiplus::PointF(left, top + scaleF(10)), &faintBrush);
    if (currentSignature_ > 0) {
        std::wstring sigStr = formatNumber(currentSignature_);
        g.DrawString(sigStr.c_str(), -1, &valueFont, Gdiplus::PointF(left - scaleF(8), top + scaleF(26)), &accentBrush);
        // Where the number came from: a pill in the corner
        cornerPill(g, card, currentConfidence_ >= 0 ? tr(L"READ  ") + std::to_wstring((int)currentConfidence_) + L" %"
                                                   : std::wstring(tr(L"TYPED")),
                   COL_TEXT_DIM);
    } else {
        g.DrawString(L"\u2014", -1, &valueFont, Gdiplus::PointF(left - scaleF(8), top + scaleF(26)), &faintBrush);
        Gdiplus::RectF dashW;
        g.MeasureString(L"\u2014", -1, &valueFont, Gdiplus::PointF(0, 0), &dashW);
        g.DrawString(tr(L"AWAITING SCAN"), -1, &hintFont,
                     Gdiplus::PointF(left - scaleF(8) + dashW.Width, top + scaleF(44)), &faintBrush);
    }
}

// A word or two in a pill at a card's top right, on the label's line: how a
// signature was read, the ore a rock is
void MinerGUI::cornerPill(Gdiplus::Graphics& g, const Gdiplus::RectF& card, const std::wstring& words,
                          const Gdiplus::Color& ink) {
    Gdiplus::Font pillFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::RectF measured;
    g.MeasureString(words.c_str(), -1, &pillFont, Gdiplus::PointF(0, 0), &measured);
    const float pillW = measured.Width + scaleF(12);
    const Gdiplus::RectF pill(card.GetRight() - scaleF(12) - pillW, card.Y + scaleF(8), pillW, scaleF(20));
    fillRoundRect(g, pill, scaleF(6), COL_CARD_HI);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush brush(ink);
    g.DrawString(words.c_str(), -1, &pillFont, pill, &centred, &brush);
}

// ---- the Aaron Halo on the way --------------------------------------------

void MinerGUI::setRoute(const std::string& from, const std::string& to) {
    if (from == routeFrom_ && to == routeTo_) return;
    // A new destination is a new route: its card stands until a scan, and
    // the way in the Ore Finder plans follows it again
    if (to != routeTo_ && !to.empty()) {
        routeCardDone_ = false;
        haloFrom_.clear();
        haloTo_.clear();
    }
    routeFrom_ = from;
    routeTo_ = to;
    routePasses_.clear();
    NavPoint a, b;
    if (!from.empty() && !to.empty() && navPoint(from, "Stanton", a) && navPoint(to, "Stanton", b)) {
        routePasses_ = haloPasses(a, b);
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    if (planner_ && plannerVisible_) InvalidateRect(planner_, nullptr, FALSE);
}

const HaloPass* MinerGUI::routeCardPass() const {
    if (routeCardDone_ || rockInView_) return nullptr;
    return bestHaloPass(routePasses_);
}

int MinerGUI::haloCardShift() const {
    return routeCardPass() ? scale(HALO_CARD_H + 10) : 0;
}

// The band of the Aaron Halo the route plotted runs through, on a card
// between the place and the signature: where to leave quantum travel for it
void MinerGUI::drawHaloRouteCard(Gdiplus::Graphics& g, int cw) {
    const HaloPass* pass = routeCardPass();
    if (!pass) return;
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font wordFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font tailFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);

    const float M = (float)scale(MARGIN);
    const float top = (float)scale(LY_SIGCARD) + extraTop() - scanShift();
    const Gdiplus::RectF card(M - scaleF(6), top, (float)cw - 2 * M + scaleF(12), scaleF(HALO_CARD_H));
    mainscanCard(g, card, scaleF(1.0f));
    const float left = M + scaleF(6);

    // AARON HALO  ·  ARC-L1 -> CRU-L4
    const std::wstring label = tr(L"AARON HALO  \u00B7  ");
    std::wstring way = toW(routeFrom_) + L"  \u2192  " + toW(routeTo_);
    std::transform(way.begin(), way.end(), way.begin(), ::towupper);
    g.DrawString(label.c_str(), -1, &labelFont, Gdiplus::PointF(left, top + scaleF(10)), &faintBrush);
    g.DrawString(way.c_str(), -1, &labelFont,
                 Gdiplus::PointF(left + tailOffset(g, label, way, labelFont), top + scaleF(10)), &textBrush);

    // Exit at 14.3 Gm  band 5  ·  window 14.5 - 14.1, on one baseline (tops on whole
    // pixels: ClearType sets a smaller face 1 px higher from a broken one)
    const float baseline = top + scaleF(27) + fontAscent(figureFont);
    auto widthOf = [&](const std::wstring& t, const Gdiplus::Font& f) {
        Gdiplus::RectF w;
        g.MeasureString(t.c_str(), (INT)t.size(), &f, Gdiplus::PointF(0, 0), &w);
        return w.Width;
    };
    float x = left;
    const std::wstring lead = tr(L"Exit at");
    g.DrawString(lead.c_str(), -1, &wordFont, Gdiplus::PointF(x, std::round(baseline - fontAscent(wordFont))), &textBrush);
    x += widthOf(lead, wordFont) + scaleF(2);
    const std::wstring figure = toW(gigametres(pass->exitKm * 1000));
    g.DrawString(figure.c_str(), -1, &figureFont, Gdiplus::PointF(x, std::round(baseline - fontAscent(figureFont))), &accentBrush);
    x += widthOf(figure, figureFont) + scaleF(4);
    wchar_t tail[96];
    printInto(tail, 96, tr(L"band %d  \u00B7  window %.1f \u2013 %.1f"), pass->band, pass->enterKm / 1e6,
                  pass->leaveKm / 1e6);
    g.DrawString(tail, -1, &tailFont, Gdiplus::PointF(x, std::round(baseline - fontAscent(tailFont))), &dimBrush);
}

int MinerGUI::drawResults(Gdiplus::Graphics& g, int cw, int yPos) {
    Gdiplus::Font headerFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font infoFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font foldFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font pctFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font badgeFont(&textFamily(), scaleF(Type::MICRO), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font pillFont(&textFamily(), scaleF(Type::MICRO), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush textBrush(COL_TEXT);

    const float M = (float)scale(MARGIN);
    const float top = (float)yPos;
    const float left = M + scaleF(6);
    const float rowW = (float)cw - 2 * M - scaleF(12);
    const float rowH = scaleF(44), rowGap = scaleF(6), foldH = scaleF(22);
    resultHits_.clear();
    matchesFoldHit_ = Gdiplus::RectF();

    // The first five, as ever. Those the place rules out fold into one
    // line under the rest, which opens them - under itself, so the line
    // stays where it was clicked.
    std::vector<const AnalysisResult*> here, away;
    for (const auto& result : currentResults_) {
        if (here.size() + away.size() >= 5) break;
        const bool dimmed = !result.inSelectedSystem && !resultsOutOfPlace_;
        (dimmed ? away : here).push_back(&result);
    }
    struct Item {
        Gdiplus::RectF rect;
        const AnalysisResult* result;   // none: the line the others fold into
    };
    std::vector<Item> items;
    float y = top + scaleF(30);
    for (const AnalysisResult* r : here) {
        items.push_back({Gdiplus::RectF(left, y, rowW, rowH), r});
        y += rowH + rowGap;
    }
    if (!away.empty()) {
        if (!here.empty()) y -= scaleF(2);
        items.push_back({Gdiplus::RectF(left, y, rowW, foldH), nullptr});
        y += foldH + scaleF(4);
        if (matchesOpen_) {
            for (const AnalysisResult* r : away) {
                items.push_back({Gdiplus::RectF(left, y, rowW, rowH), r});
                y += rowH + rowGap;
            }
        }
    }
    const bool misread = currentResults_.empty() && currentSignature_ > MAX_VALID_SIGNATURE;
    float bottom = items.empty() ? top + scaleF(30) + (misread ? scaleF(44) : scaleF(16)) + scaleF(12)
                                 : items.back().rect.GetBottom() + scaleF(10);
    mainscanCard(g, Gdiplus::RectF(M - scaleF(6), top, (float)cw - 2 * M + scaleF(12), bottom - top), scaleF(1.0f));

    g.DrawString(tr(L"PROBABLE MATCHES"), -1, &headerFont, Gdiplus::PointF(left, top + scaleF(10)), &faintBrush);
    {
        Gdiplus::SolidBrush warnBrush(COL_YELLOW);
        Gdiplus::StringFormat rightAlign;
        rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
        const Gdiplus::RectF warnRect(left, top + scaleF(10), rowW, scaleF(14));
        if (resultsOutOfPlace_ && (!placeOre_.empty() || placeInSpace_)) {
            const std::wstring note = placeOre_.empty() ? std::wstring(tr(L"NO MATCH FOR THIS LOCATION"))
                                                        : tr(L"NO MATCH LISTED AT ") + upperWords(placeOre_);
            g.DrawString(note.c_str(), -1, &infoFont, warnRect, &rightAlign, &warnBrush);
        }
        // In-game values are always exact base x cluster - say when none fits
        else if (!currentResults_.empty() && currentResults_[0].difference >= 1.0) {
            g.DrawString(tr(L"NO EXACT MATCH - NEAREST VALUES SHOWN"), -1, &infoFont, warnRect, &rightAlign, &warnBrush);
        }
    }

    if (currentResults_.empty()) {
        if (misread) {
            Gdiplus::SolidBrush warnBrush(COL_YELLOW);
            Gdiplus::RectF r(left, top + scaleF(30), rowW, scaleF(44));
            const std::wstring above = tr(L"Signature not matching known values - Probable misread  \u00B7  "
                                       L"Check the scan region or scan again");
            g.DrawString(above.c_str(), -1, &infoFont, r, nullptr, &warnBrush);
        } else {
            // Live on: the signature went with its marker (ShownSignature.h)
            g.DrawString(liveModeActive_ ? tr(L"No signature in view - aim at a deposit")
                                         : tr(L"No scan yet - Switch Live on and aim at a deposit"),
                         -1, &infoFont, Gdiplus::PointF(left, top + scaleF(30)), &dimBrush);
        }
        return (int)std::lround(bottom) + scale(10);
    }

    // Why the folded rows are out - the place, the system or open space -
    // each said once on the line they fold into; a row opened under it
    // says its own only where they differ
    std::wstring why;
    bool oneWhy = true;
    for (const AnalysisResult* r : away) {
        const std::wstring one = outOfScopeWords(*r);
        if (why.find(one) != std::wstring::npos) continue;
        oneWhy = why.empty();
        why += (why.empty() ? L"" : L"  \u00B7  ") + one;
    }
    const float radius = scaleF(R_CONTROL);
    for (const Item& item : items) {
        if (!item.result) {
            // The line they fold into: how many, and why
            const Gdiplus::RectF& line = item.rect;
            const std::wstring words = std::to_wstring(away.size()) + tr(L" more, ") + why;
            const bool hot = isHot(hoverMain_, line);
            Gdiplus::SolidBrush foldBrush(hot ? COL_TEXT : COL_TEXT_DIM);
            Gdiplus::StringFormat oneLine;
            oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            g.DrawString(words.c_str(), -1, &foldFont, Gdiplus::RectF(line.X, line.Y, line.Width - scaleF(20), line.Height),
                         &oneLine, &foldBrush);
            Gdiplus::RectF wordsW;
            g.MeasureString(words.c_str(), -1, &foldFont, Gdiplus::PointF(0, 0), &wordsW);
            const float chevronX = (std::min)(line.X + wordsW.Width + scaleF(6), line.GetRight() - scaleF(8));
            chevron(g, chevronX, line.Y + line.Height / 2, scaleF(3.5f), scaleF(1.4f), hot ? COL_TEXT : COL_TEXT_DIM,
                    matchesOpen_);
            matchesFoldHit_ = line;
            continue;
        }
        const AnalysisResult& result = *item.result;
        const Gdiplus::RectF& row = item.rect;
        const float ry = row.Y;
        const bool dimmed = !result.inSelectedSystem && !resultsOutOfPlace_;
        const bool best = item.result == &currentResults_.front() && !dimmed;
        const bool chosen = (result.name == selectedMineral_);

        // Each match a surface a step up from the card, without a frame; one
        // the place rules out lies lower, its words faint
        const bool hot = isHot(hoverMain_, row);
        fillRoundRect(g, row, radius,
                      dimmed ? (hot ? COL_CARD_HI : tint(COL_CARD_HI, 110)) : (hot ? COL_HOVER : COL_CARD_HI));
        resultHits_.push_back({row, result.name});

        // An ore the shopping list wants beats red over whatever the row is
        // otherwise, so it catches the eye of someone looking at the game
        // rather than at this window; the best match is washed in green, a
        // bar of it down its edge; the picked row (whose places are listed
        // below) is the chosen one, in amber
        bool onList = false, forOrder = false;
        const bool wanted = !dimmed && blinkFor(result, &onList, &forOrder);
        if (wanted) {
            if (pulseOn_) fillRoundRect(g, row, radius, tint(COL_WANTED, 58));
            edgeBar(g, row, radius, scaleF(3), pulseOn_ ? COL_WANTED : tint(COL_WANTED, 170));
        } else if (best) {
            markedSurface(g, row, radius, scaleF(1.0f), COL_GREEN);
        } else if (chosen) {
            selectionFrame(g, row, radius);
        }

        // Probability, right-aligned; rows outside the system carry none -
        // and on the best match its rarity in a pill before it. Both stand on
        // the row's middle by their letters (inkMiddle): placed by its line's
        // box, the figure stood 5 px above the pill.
        float rightWords = row.GetRight() - scaleF(14);
        const float middle = ry + rowH / 2;
        if (!dimmed) {
            std::wstringstream pct;
            pct << std::fixed << std::setprecision(1) << result.probability << L" %";
            const std::wstring figure = pct.str();
            Gdiplus::StringFormat rightAlign;
            rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
            const float top = middle - inkMiddle(figure, numeralFamily(), Gdiplus::FontStyleBold, scaleF(Type::NUMBER));
            Gdiplus::RectF pctRect(row.X, top, row.Width - scaleF(14), scaleF(24));
            Gdiplus::SolidBrush pctBrush(best ? COL_GREEN : COL_TEXT);
            g.DrawString(figure.c_str(), -1, &pctFont, pctRect, &rightAlign, &pctBrush);
            Gdiplus::RectF pctW;
            g.MeasureString(figure.c_str(), -1, &pctFont, Gdiplus::PointF(0, 0), &pctW);
            rightWords -= pctW.Width;
        }
        const bool rarityPill =
            best && result.category == SignalCategory::ShipMining && result.rarity != Rarity::None;
        if (rarityPill) {
            std::wstring rarityText = shownW(rarityName(result.rarity));
            std::transform(rarityText.begin(), rarityText.end(), rarityText.begin(), ::towupper);
            Gdiplus::RectF measured;
            g.MeasureString(rarityText.c_str(), -1, &pillFont, Gdiplus::PointF(0, 0), &measured);
            const float pillW = measured.Width + scaleF(10);
            const Gdiplus::RectF pill(rightWords - scaleF(6) - pillW, middle - scaleF(9), pillW, scaleF(18));
            fillRoundRect(g, pill, scaleF(6), tint(getRarityColor(result.rarity), 34));
            Gdiplus::StringFormat centered;
            centered.SetAlignment(Gdiplus::StringAlignmentCenter);
            Gdiplus::SolidBrush pillBrush(getRarityColor(result.rarity));
            const float wordTop = middle - inkMiddle(rarityText, textFamily(), Gdiplus::FontStyleBold, scaleF(Type::MICRO));
            g.DrawString(rarityText.c_str(), -1, &pillFont,
                         Gdiplus::RectF(pill.X, wordTop, pill.Width, pill.GetBottom() - wordTop), &centered, &pillBrush);
            rightWords = pill.X;
        }

        // Name and cluster size
        const float textX = row.X + scaleF(14);
        std::wstring label = groupNameW(result.name);
        if (result.clusterSize > 1) label += L"  \u00D7" + std::to_wstring(result.clusterSize);
        Gdiplus::SolidBrush nameBrush(dimmed ? COL_TEXT_FAINT : COL_TEXT);
        g.DrawString(label.c_str(), -1, &nameFont, Gdiplus::PointF(textX, ry + scaleF(5)), &nameBrush);

        // ...and WHY it blinks, in words, beside the name: the blink says
        // "look here", the mark says what for. It does not blink itself -
        // a flashing word is a word nobody reads.
        if (wanted) {
            Gdiplus::RectF nameW;
            g.MeasureString(label.c_str(), -1, &nameFont, Gdiplus::PointF(0, 0), &nameW);
            const float markX = textX + nameW.Width + scaleF(6);
            // Which of the three it is: a recipe wants it, an order taken in
            // the game does, or it was picked by hand in "I'm looking for"
            const wchar_t* markText = onList ? tr(L"ON YOUR LIST") : forOrder ? tr(L"YOUR ORDER") : tr(L"TARGET");
            Gdiplus::RectF markW;
            g.MeasureString(markText, -1, &badgeFont, Gdiplus::PointF(0, 0), &markW);
            const float markWidth = markW.Width + scaleF(10);
            // only where it does not run into what stands at the right
            if (markX + markWidth < rightWords - scaleF(8)) {
                Gdiplus::RectF mark(markX, ry + scaleF(8), markWidth, scaleF(13));
                fillRoundRect(g, mark, mark.Height / 2, COL_WANTED);
                Gdiplus::SolidBrush ink(inkOn(COL_WANTED));
                Gdiplus::StringFormat centreMark;
                centreMark.SetAlignment(Gdiplus::StringAlignmentCenter);
                centreMark.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                g.DrawString(markText, -1, &badgeFont, mark, &centreMark, &ink);
            }
        }

        // Second line: value, exactness, rarity in its colour (the best
        // match has its pill), system note
        std::wstringstream info;
        info << formatNumber(result.expectedSignature);
        info << (result.difference < 1.0 ? tr(L"  \u00B7  exact") : tr(L"  \u00B7  \u0394") + std::to_wstring((int)result.difference));
        if (dimmed && !oneWhy) info << L"  \u00B7  " << outOfScopeNote(result);
        Gdiplus::SolidBrush infoBrush(dimmed ? COL_TEXT_FAINT : COL_TEXT_DIM);
        g.DrawString(info.str().c_str(), -1, &infoFont, Gdiplus::PointF(textX, ry + scaleF(24)), &infoBrush);
        if (!rarityPill && result.category == SignalCategory::ShipMining && result.rarity != Rarity::None) {
            Gdiplus::RectF measured;
            g.MeasureString(info.str().c_str(), -1, &infoFont, Gdiplus::PointF(0, 0), &measured);
            Gdiplus::Color rc = getRarityColor(result.rarity);
            if (dimmed) rc = Gdiplus::Color(110, rc.GetR(), rc.GetG(), rc.GetB());
            Gdiplus::SolidBrush rarityBrush(rc);
            std::wstring rarity = L"  \u00B7  " + shownW(rarityName(result.rarity));
            g.DrawString(rarity.c_str(), -1, &infoFont,
                         Gdiplus::PointF(textX + measured.Width - scaleF(4), ry + scaleF(24)), &rarityBrush);
        }
    }

    return (int)std::lround(bottom) + scale(10);
}

int MinerGUI::drawDetailCard(Gdiplus::Graphics& g, int cw, int yPos) {
    if (currentResults_.empty()) return yPos;

    const AnalysisResult& top = currentResults_[0];

    Gdiplus::Font headerFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font cellFont(&numeralFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font cellSubFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font infoFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);

    const float M = (float)scale(MARGIN);
    const float cardH = scaleF(100);
    Gdiplus::RectF card(M - scaleF(6), (float)yPos, (float)cw - 2 * M + scaleF(12), cardH);
    mainscanCard(g, card, scaleF(1.0f));
    const float left = M + scaleF(6);

    // What the card is and what it is about, on one label
    std::wstring heading = tr(L"CLUSTER CHART  \u00B7  ") + toW(top.name);
    std::transform(heading.begin(), heading.end(), heading.begin(), ::towupper);
    {
        Gdiplus::StringFormat oneLine;
        oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        g.DrawString(heading.c_str(), -1, &headerFont,
                     Gdiplus::RectF(left, (float)yPos + scaleF(10), card.GetRight() - scaleF(12) - left, scaleF(14)),
                     &oneLine, &faintBrush);
    }

    // One chip per node count this family can show, the matched one lit.
    // Ground deposits skip 2..5, so the list comes from the family itself.
    std::vector<int> sizes;
    if (top.category == SignalCategory::ShipMining) {
        for (int n = 1; n <= maxClusterSize(top.rarity); n++) sizes.push_back(n);
    } else {
        for (const auto& sp : SPECIAL_SIGNATURES) {
            if (sp.name == top.name) { sizes = clusterSizesFor(sp); break; }
        }
    }
    if (sizes.empty()) sizes.push_back(top.clusterSize);
    if (sizes.size() > 8) {
        size_t matchIdx = 0;
        for (size_t i = 0; i < sizes.size(); i++) {
            if (sizes[i] == top.clusterSize) { matchIdx = i; break; }
        }
        const size_t start = std::clamp<size_t>(matchIdx >= 3 ? matchIdx - 3 : 0, 0, sizes.size() - 8);
        sizes = std::vector<int>(sizes.begin() + start, sizes.begin() + start + 8);
    }
    const int chipCount = static_cast<int>(sizes.size());

    const float chipY = (float)yPos + scaleF(30);
    const float chipH = scaleF(36);
    const float gap = scaleF(6);
    const float availW = card.Width - 2 * (left - card.X);
    const float chipW = (std::min)(scaleF(66), (availW - gap * (chipCount - 1)) / chipCount);

    Gdiplus::StringFormat centered;
    centered.SetAlignment(Gdiplus::StringAlignmentCenter);

    for (int i = 0; i < chipCount; i++) {
        const int n = sizes[i];
        const float x = left + i * (chipW + gap);
        const bool matched = (n == top.clusterSize);
        // the matched one is the chosen one; the rest are raised, unframed
        Gdiplus::RectF chip(x, chipY, chipW, chipH);
        fillRoundRect(g, chip, scaleF(R_CONTROL), COL_CARD_HI);
        if (matched) selectionFrame(g, chip, scaleF(R_CONTROL));

        std::wstring nLabel = L"\u00D7" + std::to_wstring(n);
        Gdiplus::RectF nRect(x, chipY + scaleF(4), chipW, scaleF(16));
        g.DrawString(nLabel.c_str(), -1, &cellFont, nRect, &centered, matched ? &accentBrush : &dimBrush);

        std::wstring vLabel = formatNumber(top.baseSignature * n);
        Gdiplus::RectF vRect(x, chipY + scaleF(20), chipW, scaleF(12));
        g.DrawString(vLabel.c_str(), -1, &cellSubFont, vRect, &centered, matched ? &textBrush : &faintBrush);
    }

    // Availability line
    std::wstring avail;
    if (top.category == SignalCategory::ShipMining) {
        avail = tr(L"Found in: ");
        // The ship ore in the reading: the name itself, or - "Stileron + ROC
        // Deposit x7" - the first part of it that is one. Looking up the whole
        // name of a combined reading finds nothing and leaves "Found in:" empty.
        const MineralSignature* mineral = nullptr;
        anyPart(top.name, [&](const std::string& part) {
            for (const auto& m : MINERAL_SIGNATURES) {
                if (m.name == part) { mineral = &m; return true; }
            }
            return false;
        });
        if (!mineral) avail.clear();
        if (mineral) {
            bool first = true;
            const std::pair<uint8_t, const wchar_t*> systems[] = {
                {SYS_STANTON, L"Stanton"}, {SYS_PYRO, L"Pyro"}, {SYS_NYX, L"Nyx"}};
            for (const auto& [mask, sysName] : systems) {
                if (mineral->systems & mask) {
                    if (!first) avail += L"  \u00B7  ";
                    avail += sysName;
                    first = false;
                }
            }
        }
    } else {
        const std::vector<std::string>* pool = nullptr;
        if (top.category == SignalCategory::ROCMining)      pool = &ROC_MINERALS;
        else if (top.category == SignalCategory::FPSMining) pool = &FPS_MINERALS;
        if (pool) {
            avail = tr(L"Size only - Possible: ");
            for (size_t i = 0; i < pool->size(); i++) {
                if (i) avail += L", ";
                avail += toW((*pool)[i]);
            }
        } else {
            avail = tr(L"Salvage panels, any system");
        }
    }
    if (top.unusualCluster) avail = tr(L"\u26A0 Unusual field size  \u00B7  ") + avail;
    g.DrawString(avail.c_str(), -1, &infoFont, Gdiplus::PointF(left, (float)yPos + cardH - scaleF(22)), &dimBrush);

    return yPos + (int)cardH + scale(10);
}

int MinerGUI::drawLocationCard(Gdiplus::Graphics& g, int cw, int yPos, int ch) {
    if (selectedMineral_.empty() || currentResults_.empty()) return yPos;
    const AnalysisResult* picked = nullptr;
    for (const auto& r : currentResults_) {
        if (r.name == selectedMineral_) { picked = &r; break; }
    }
    if (!picked || picked->category == SignalCategory::Salvage) return yPos;

    MiningFamily family = MiningFamily::Ship;
    bool byFamily = false;
    if (picked->category == SignalCategory::ROCMining) { family = MiningFamily::ROC; byFamily = true; }
    else if (picked->category == SignalCategory::FPSMining) { family = MiningFamily::FPS; byFamily = true; }

    // A pair row is named "Silicon x4 + Riccite"; the card follows its first
    // ore. The sign is UTF-8 (0xC3 0x97); its first byte is enough to cut on.
    std::string oreName = picked->name;
    if (picked->combination) {
        const size_t cut = oreName.find_first_of(" \xC3");
        if (cut != std::string::npos) oreName = oreName.substr(0, cut);
    }
    std::vector<OreLocation> rows = byFamily ? bestOfFamily(family) : locationsFor(oreName, family);
    auto inSystem = [&](const OreLocation& o) {
        return _stricmp(o.system, currentSystem_.c_str()) == 0;
    };
    std::stable_partition(rows.begin(), rows.end(), inSystem);

    Gdiplus::Font headerFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font pctFont(&numeralFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush textBrush(COL_TEXT);

    const float M = (float)scale(MARGIN);
    const float rowH = scaleF(30);   // a row's surface, its words on one line
    const float rowGap = scaleF(4);
    const float headH = scaleF(30);
    const float moreH = scaleF(16);  // the "+N more" under the rows
    const float footerTop = (float)ch - scaleF(40);
    const float avail = footerTop - (float)yPos - scaleF(16);
    int maxRows = (int)((avail - headH - scaleF(10) + rowGap) / (rowH + rowGap));
    if (maxRows > 12) maxRows = 12;
    if (maxRows < 2) return yPos;
    const float cardX = M - scaleF(6);
    const float cardW = (float)cw - 2 * M + scaleF(12);
    const float left = M + scaleF(6);
    const float rowW = cardW - 2 * (left - cardX);

    // Each row's words, on one line beside the figure when they fit and on
    // two when they do not - the small words then under the name, as in the
    // Ore Finder, and last among them the suit a hot or cold place asks for.
    struct PlaceWords { std::wstring name, sub, suit; bool twoLines = false; };
    std::vector<PlaceWords> words;
    const float lineH = scaleF(12);   // the second line
    {
        Gdiplus::RectF pctW;
        g.MeasureString(L"100.0 %", -1, &pctFont, Gdiplus::PointF(0, 0), &pctW);
        const float room = rowW - scaleF(16) - pctW.Width - scaleF(8);
        for (const OreLocation& row : rows) {
            PlaceWords w;
            w.name = toW(row.location);
            if (byFamily) w.name += L"  ·  " + toW(row.mineral);
            w.sub = toW(row.kind);
            if (row.note[0]) w.sub += L"  ·  " + toW(row.note);
            if (!inSystem(row)) w.sub += L"  ·  " + toW(row.system);
            w.suit = suitWordsAt(row.location).row;
            if (!w.suit.empty()) w.sub += L"  \u00B7  ";
            Gdiplus::RectF nameW, subW;
            g.MeasureString(w.name.c_str(), -1, &rowFont, Gdiplus::PointF(0, 0), &nameW);
            g.MeasureString((w.sub + w.suit).c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &subW);
            w.twoLines = nameW.Width + subW.Width > room;
            words.push_back(std::move(w));
        }
    }
    // As many rows as there is room for, with the "+N more" under them
    // where some are left over
    int shown = 0;
    float rowsH = 0;   // the rows, each with the gap after it
    for (const PlaceWords& w : words) {
        const float h = rowH + (w.twoLines ? lineH : 0.0f) + rowGap;
        const bool moreAfter = (int)rows.size() > shown + 1;
        if (shown == maxRows || headH + rowsH + h - rowGap + scaleF(10) + (moreAfter ? moreH : 0.0f) > avail) break;
        rowsH += h;
        shown++;
    }
    const bool overflow = (int)rows.size() > shown;
    const float cardH =
        headH + (rows.empty() || shown == 0 ? rowH : rowsH - rowGap) + scaleF(10) + (overflow ? moreH : 0.0f);

    Gdiplus::RectF card(cardX, (float)yPos, cardW, cardH);
    mainscanCard(g, card, scaleF(1.0f));

    // What the card is and what it is about, on one label - the way the
    // cluster chart above names itself
    std::wstring title = byFamily
        ? (family == MiningFamily::ROC ? std::wstring(tr(L"WHERE TO FIND  \u00B7  ROC DEPOSITS, LIKELIEST MINERAL"))
                                       : std::wstring(tr(L"WHERE TO FIND  \u00B7  HAND MINABLES, LIKELIEST MINERAL")))
        : tr(L"WHERE TO FIND  \u00B7  ") + toW(picked->name);
    std::transform(title.begin(), title.end(), title.begin(), ::towupper);
    {
        Gdiplus::StringFormat oneLine;
        oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        g.DrawString(title.c_str(), -1, &headerFont, Gdiplus::RectF(left, (float)yPos + scaleF(10), rowW, scaleF(14)),
                     &oneLine, &faintBrush);
    }
    {
        // The hint sits at the right end of the same line, and a mix
        // ("HEPHAESTANITE + HARVESTABLE/SALVAGE x9") is a title long enough
        // to run into it. Then the hint goes; the title is the information.
        const wchar_t* hintText = tr(L"Click a match  \u00B7  Share of deposits with it as main ore");
        Gdiplus::RectF titleW, hintW;
        g.MeasureString(title.c_str(), -1, &headerFont, Gdiplus::PointF(0, 0), &titleW);
        g.MeasureString(hintText, -1, &subFont, Gdiplus::PointF(0, 0), &hintW);
        if (titleW.Width + scaleF(16) + hintW.Width <= rowW) {
            Gdiplus::StringFormat rightAlign;
            rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
            Gdiplus::RectF hint(left, (float)yPos + scaleF(11), rowW, scaleF(14));
            g.DrawString(hintText, -1, &subFont, hint, &rightAlign, &faintBrush);
        }
    }

    float y = (float)yPos + headH;
    if (rows.empty()) {
        g.DrawString(tr(L"No known location in game data"), -1, &subFont,
                     Gdiplus::PointF(left, y + scaleF(4)), &dimBrush);
        return yPos + (int)cardH + scale(10);
    }

    Gdiplus::StringFormat trimmed;   // a second line longer than the row itself, still
    trimmed.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    trimmed.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    for (int i = 0; i < shown; i++) {
        const OreLocation& row = rows[i];
        const PlaceWords& w = words[i];
        const bool dimmed = !inSystem(row);
        const float thisH = rowH + (w.twoLines ? lineH : 0.0f);

        // A plain row - a surface only under the pointer - and the chance
        // as a thin bar along its foot, in the ore's colour, in a groove the
        // row's width: a chance of 2 % is then a short piece of something
        // long, and reads as small
        const Gdiplus::RectF surface(left, y, rowW, thisH);
        const bool hot = isHot(hoverMain_, surface);
        if (hot) fillRoundRect(g, surface, scaleF(R_CONTROL), COL_CARD_HI);
        const Gdiplus::Color bar = getMineralColor(byFamily ? std::string(row.mineral) : oreName);
        const Gdiplus::RectF groove(left + scaleF(10), y + thisH - scaleF(7), rowW - scaleF(20), scaleF(3));
        fillRoundRect(g, groove, groove.Height / 2, hot ? COL_CARD : COL_CARD_HI);
        if (shareKnown(row)) {   // (a rock on loose rock has no share: the groove stays empty)
            const float fillW = (std::max)(groove.Width * (float)(row.chance / 100.0), groove.Height);
            fillRoundRect(g, Gdiplus::RectF(groove.X, groove.Y, (std::min)(fillW, groove.Width), groove.Height),
                          groove.Height / 2, tint(bar, dimmed ? 90 : 220));
        }

        Gdiplus::SolidBrush* nameBrush = dimmed ? &faintBrush : &textBrush;
        const float textX = left + scaleF(8);
        g.DrawString(w.name.c_str(), -1, &rowFont, Gdiplus::PointF(textX, y + scaleF(4)), nameBrush);
        Gdiplus::PointF subAt(textX, y + scaleF(20));
        if (w.twoLines) {
            // (a box taller than the line it adds: the descenders of
            // "lagrange" hang below it, and the groove lies lower still)
            g.DrawString(w.sub.c_str(), -1, &subFont,
                         Gdiplus::RectF(subAt.X, subAt.Y, rowW - scaleF(16), scaleF(15)), &trimmed,
                         dimmed ? &faintBrush : &dimBrush);
        } else {
            Gdiplus::RectF measured;
            g.MeasureString(w.name.c_str(), -1, &rowFont, Gdiplus::PointF(0, 0), &measured);
            subAt = Gdiplus::PointF(textX + measured.Width, y + scaleF(7));
            g.DrawString(w.sub.c_str(), -1, &subFont, subAt, dimmed ? &faintBrush : &dimBrush);
        }
        if (!w.suit.empty()) {
            // in the Caution colour, faded as the row is in another system
            Gdiplus::SolidBrush cautionBrush(dimmed ? tint(COL_YELLOW, 150) : COL_YELLOW);
            const float sx = subAt.X + tailOffset(g, w.sub, w.suit, subFont);
            const float end = textX + rowW - scaleF(16);
            if (!w.twoLines) {
                g.DrawString(w.suit.c_str(), -1, &subFont, Gdiplus::PointF(sx, subAt.Y), &cautionBrush);
            } else if (sx < end) {
                g.DrawString(w.suit.c_str(), -1, &subFont, Gdiplus::RectF(sx, subAt.Y, end - sx, scaleF(15)), &trimmed,
                             &cautionBrush);
            }
        }

        if (shareKnown(row)) {
            std::wstringstream pct;
            pct << std::fixed << std::setprecision(1) << row.chance << L" %";
            Gdiplus::StringFormat rightAlign;
            rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
            Gdiplus::RectF pctRect(left, y + scaleF(7), rowW - scaleF(8), scaleF(16));
            g.DrawString(pct.str().c_str(), -1, &pctFont, pctRect, &rightAlign, nameBrush);
        }

        y += thisH + rowGap;
    }
    if (overflow) {
        std::wstring more = L"+" + std::to_wstring((int)rows.size() - shown) + tr(L" more");
        Gdiplus::StringFormat rightAlign;
        rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
        Gdiplus::RectF r(left, y + scaleF(1), rowW - scaleF(8), scaleF(12));
        g.DrawString(more.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
    }
    return yPos + (int)cardH + scale(10);
}

std::vector<std::string> MinerGUI::detectableOres() {
    std::vector<std::string> names;
    for (const auto& m : MINERAL_SIGNATURES) names.push_back(m.name);
    for (const auto& f : SPECIAL_SIGNATURES) names.push_back(f.name);
    std::sort(names.begin(), names.end());
    return names;
}

// The ores to watch for as the panel shows them: by rarity, the way the Ore
// Finder lists them - Legendary first, each group in the table's order - and
// then what is not a ship ore at all.
std::vector<MinerGUI::LookingGroup> MinerGUI::lookingGroups() {
    std::vector<LookingGroup> out;
    const Rarity order[5] = {Rarity::Legendary, Rarity::Epic, Rarity::Rare, Rarity::Uncommon, Rarity::Common};
    for (Rarity rarity : order) {
        LookingGroup group;
        group.heading = shownW(rarityName(rarity));
        std::transform(group.heading.begin(), group.heading.end(), group.heading.begin(), ::towupper);
        group.colour = getRarityColor(rarity);
        for (const auto& m : MINERAL_SIGNATURES) {
            if (m.rarity == rarity) group.names.push_back(m.name);
        }
        if (!group.names.empty()) out.push_back(std::move(group));
    }
    // ROC deposits and hand minables are the Ore Finder's GROUND; salvage is
    // the third thing a scan names that is not a ship's ore
    LookingGroup other;
    other.heading = tr(L"GROUND AND SALVAGE");
    other.colour = COL_TEXT_FAINT;
    for (const auto& f : SPECIAL_SIGNATURES) other.names.push_back(f.name);
    if (!other.names.empty()) out.push_back(std::move(other));
    return out;
}

std::string MinerGUI::watchName(const std::string& shown) {
    if (shown == "ROC deposits") return "ROC Deposit";
    if (shown == "Hand minables") return "FPS Minable";
    return shown;
}

bool MinerGUI::lookingForOre(const std::string& mineral) const {
    for (const auto& o : lookingFor_) {
        if (_stricmp(o.c_str(), mineral.c_str()) == 0) return true;
    }
    return false;
}

void MinerGUI::toggleLookingFor(const std::string& mineral) {
    for (size_t i = 0; i < lookingFor_.size(); i++) {
        if (_stricmp(lookingFor_[i].c_str(), mineral.c_str()) == 0) {
            lookingFor_.erase(lookingFor_.begin() + i);
            saveLookingFor();
            return;
        }
    }
    lookingFor_.push_back(mineral);
    saveLookingFor();
}

void MinerGUI::loadLookingFor() {
    lookingFor_.clear();
    std::ifstream in(AppPaths::file(LOOKING_FILE));
    if (!in.is_open()) return;
    const std::vector<std::string> known = detectableOres();
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        for (const auto& k : known) {
            if (_stricmp(k.c_str(), line.c_str()) == 0) {
                if (!lookingForOre(k)) lookingFor_.push_back(k);
                break;
            }
        }
    }
}

void MinerGUI::saveLookingFor() {
    std::ostringstream out;
    out << "# Bedrock: the ores you are looking for. A match blinks red when\n";
    out << "# one of them is what the marker says. One name per line; delete\n";
    out << "# the file to clear the lot, or edit it by hand if you would rather.\n";
    for (const auto& o : lookingFor_) out << o << "\n";
    if (!WholeFile::write(AppPaths::file(LOOKING_FILE), WholeFile::textMode(out.str()))) {
        std::cerr << "[GUI] could not save " << LOOKING_FILE << std::endl;
    }
}

void MinerGUI::setLookingOpen(bool open) {
    if (lookingOpen_ == open) return;
    if (open) closeOtherSheets(lookingOpen_);
    if (open) toScanPage();   // the scan page's list
    lookingOpen_ = open;
    lookingSearch_.clear();
    // A card drawn by the parent cannot cover a child window, so the action
    // row steps aside while the panel is down - the same trade the keys
    // card makes. The header's own buttons stay: they sit above the panel.
    layoutControls();
    if (open) SetFocus(hwnd_);   // ...so that typing narrows the list
    InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::setPlace(const std::string& line, const std::string& oreLocation, bool inSpace) {
    const std::wstring text = toW(line), ore = toW(oreLocation);
    if (text == placeLine_ && ore == placeOre_ && inSpace == placeInSpace_) return;
    placeLine_ = text;
    placeOre_ = ore;
    placeInSpace_ = inSpace;
    InvalidateRect(hwnd_, nullptr, TRUE);
}

std::wstring MinerGUI::outOfScopeNote(const AnalysisResult& result) const {
    // A ground deposit in open space is out of scope for a reason of its
    // own, and the row should say that reason rather than "not in NYX"
    const bool ground = anyPart(result.name, [](const std::string& n) {
        return n == "ROC Deposit" || n == "FPS Minable";
    });
    if (placeInSpace_ && ground) return tr(L"NOT IN OPEN SPACE");
    return placeOre_.empty() ? tr(L"NOT IN ") + upperWords(toW(currentSystem_)) : tr(L"NOT AT ") + upperWords(placeOre_);
}

std::wstring MinerGUI::outOfScopeWords(const AnalysisResult& result) const {
    const bool ground = anyPart(result.name, [](const std::string& n) {
        return n == "ROC Deposit" || n == "FPS Minable";
    });
    if (placeInSpace_ && ground) return tr(L"not in open space");
    if (!placeOre_.empty()) return tr(L"not at ") + placeOre_;
    // the system as the tables name it, whatever case the log had it in
    std::wstring system = toW(currentSystem_);
    for (size_t i = 0; i < system.size(); i++) {
        system[i] = i == 0 ? (wchar_t)std::towupper(system[i]) : (wchar_t)std::towlower(system[i]);
    }
    return tr(L"not in ") + system;
}

}  // namespace SCMiner
