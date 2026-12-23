// One recipe in the Blueprints window: the contract card, its slots with a
// quality slider each and what they move, and the quality info card.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

namespace {

// What the chosen qualities make of one value: the factors of the slots that
// move it multiplied or, for one that goes by whole points (a power plant's
// Power Pips), their points added up
struct ValueChange {
    double factor = 1.0;
    int points = 0;
    bool byPoints = false;
    int better = 2;   // CraftEffect's: 0 higher, 1 lower, 2 neither

    void add(const CraftEffect& e, int quality) {
        factor *= effectFactor(e, quality);
        points += effectPoints(e, quality);
        byPoints = e.stepCount > 0;
        better = e.better;
    }
    // Above stock or below it, in points or percent
    double offStock() const { return byPoints ? points : (factor - 1.0) * 100.0; }
    bool stock() const { return std::abs(offStock()) < 0.005; }
    // Better, not bigger: recoil and quantum fuel burn count down as better
    bool improves() const { return better == 0 ? offStock() > 0 : better == 1 && offStock() < 0; }
};

// "Integrity   x1.050" - and the name alone for a value that goes by points,
// which offStockText says whole
std::wstring namedChange(int stat, const ValueChange& change, const wchar_t* gap) {
    std::wstringstream line;
    line << toW(CRAFT_STAT_NAMES[stat]);
    if (!change.byPoints) line << gap << L"\u00D7" << std::fixed << std::setprecision(3) << change.factor;
    return line.str();
}

// "+5.00 %", "-1"
std::wstring offStockText(const ValueChange& change) {
    std::wstringstream text;
    text << std::showpos;
    if (change.byPoints) text << change.points;
    else text << std::fixed << std::setprecision(2) << change.offStock() << L" %";
    return text.str();
}

// What a value runs from and to over its quality range
std::wstring endsText(const CraftEffect& e) {
    std::wstringstream ends;
    if (e.stepCount) ends << std::showpos << effectPoints(e, e.qMin) << L" \u2013 " << effectPoints(e, e.qMax);
    else ends << L"\u00D7" << std::fixed << std::setprecision(2) << e.atMin << L"\u2013\u00D7" << e.atMax;
    return ends.str();
}

}  // namespace

// ---- one recipe: its slots, a quality slider each, and what they move ----
// The contract, laid over the recipe: what it demands, what it blocks, and
// what else the same reward pool can hand you. Everything here is from the
// game files; the payout is not, because the game computes it at hand-in.
void MinerGUI::paintContractCard(Gdiplus::Graphics& g, int cw, int ch, const CraftSource& src) {
    // Everything the card offers is pushed from here on; the click handler
    // looks at these alone while the card is open, so nothing lying under it
    // can be clicked through it
    craftCardHitsFrom_ = craftHits_.size();
    Gdiplus::Font titleFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font scoreFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::SolidBrush redBrush(COL_RED);
    // Every far-aligned string on the card is one line. Allowed to wrap, a
    // link in a rectangle exactly its own width breaks at the space before
    // its chevron and the chevron falls out of the box.
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
    rightAlign.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    // what is behind is frosted by the caller before this is drawn

    const float M = (float)scale(MARGIN);
    // How tall the card wants to be: the same steps the drawing below takes,
    // added up first. A guess leaves a short contract with half an empty
    // window, or cuts a long briefing off.
    const float innerW = (float)cw - 2 * M - scaleF(36);
    // The pool's blueprints are pills, and how many rows of them a pool
    // takes is asked by the sum and by the drawing alike
    const float chipH = scaleF(20), chipPad = scaleF(9), chipGap = scaleF(6);
    const float chipStep = scaleF(24), poolEnd = scaleF(30), poolHead = scaleF(20);
    auto chipRows = [&](int first, int count) {
        int rows = 1;
        float px = 0;
        for (int i = 0; i < count && first + i < CRAFT_POOL_ITEM_COUNT; i++) {
            const std::wstring name = toW(CRAFT_POOL_ITEMS[first + i]);
            if (name.empty()) continue;
            Gdiplus::RectF w;
            g.MeasureString(name.c_str(), -1, &smallFont, Gdiplus::PointF(0, 0), &w);
            const float wide = w.Width + 2 * chipPad;
            if (px > 0 && px + wide > innerW) {
                px = 0;
                rows++;
            }
            px += wide + chipGap;
        }
        return rows;
    };
    Gdiplus::StringFormat wrap;
    wrap.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
    const std::wstring title = contractTitle(src);
    float titleH = 0;
    {
        Gdiplus::RectF used;
        g.MeasureString(title.c_str(), -1, &titleFont, Gdiplus::RectF(0, 0, innerW, scaleF(46)), &wrap, &used);
        titleH = (std::min)(used.Height, scaleF(46));
    }
    // The title's height as it wraps, not the two lines it might take;
    // the twelve under the first hairline are counted too
    float wanted = scaleF(16) + titleH + scaleF(4) + scaleF(26) + scaleF(12);
    if (src.score) wanted += scaleF(22) + (src.riskText[0] ? scaleF(18) : 0) + scaleF(4) + scaleF(12);
    int lines = 2;   // payout and blueprint chance are on every card
    if (src.reputation[0]) lines++;
    if (src.ships) lines++;
    if (src.cooldownMax) lines++;
    if (src.respawn) lines++;
    if (src.onceOnly) lines++;
    wanted += lines * scaleF(21) + scaleF(6);
    const int pools = src.poolCount ? 1 + src.otherCount : 0;
    if (pools) {
        // every pool the contract pays out of, not just the first:
        // uncounted rows would take the briefing's place
        wanted += scaleF(12) + scaleF(18);
        const float head = pools > 1 ? poolHead : 0.0f;
        wanted += head + (chipRows(src.poolFirst, src.poolCount) - 1) * chipStep + poolEnd;
        for (int k = 0; k < src.otherCount; k++) {
            const CraftPoolRun& run = CRAFT_OTHER_POOLS[src.otherFirst + k];
            wanted += head + (chipRows(run.first, run.count) - 1) * chipStep + poolEnd;
        }
    }
    if (src.briefing[0]) {
        // Measured through the RectF overload, because that is the one
        // DrawString uses. The SizeF overload returns the same paragraph
        // 177 px tall where it draws 240, and the card would cut off the
        // last third of a long briefing.
        Gdiplus::StringFormat wrapProbe;
        wrapProbe.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
        Gdiplus::RectF used;
        g.MeasureString(fillSlots(toW(src.briefing)).c_str(), -1, &textFont,
                        Gdiplus::RectF(0, 0, innerW, (float)ch), &wrapProbe, &used);
        wanted += scaleF(12) + scaleF(18) + used.Height + scaleF(8);
    }
    wanted += scaleF(26);   // the way out, on a line of its own
    const float maxH = (float)ch - (float)scale(140);
    Gdiplus::RectF card(M, (float)scale(70), (float)cw - 2 * M, (std::min)(wanted, maxH));
    glassSheet(g, card, scaleF(R_CARD), scaleF(18));
    const float left = card.X + scaleF(18);
    const float right = card.GetRight() - scaleF(18);
    float y = card.Y + scaleF(16);

    // ---- who and where ----
    g.DrawString(title.c_str(), -1, &titleFont, Gdiplus::RectF(left, y, right - left, scaleF(46)), &wrap, &textBrush);
    y += titleH + scaleF(4);
    {
        // Who, where and at what standing is the card's byline, not a value:
        // it is written quietly, and the amber on the card is left to the
        // difficulty and the way to the planner
        std::wstring line = toW(src.faction);
        if (src.system[0]) line += (line.empty() ? L"" : L"  \u00B7  ") + toW(src.system);
        if (src.standing[0]) line += (line.empty() ? L"" : L"  \u00B7  ") + toW(src.standing);
        g.DrawString(line.c_str(), -1, &textFont, Gdiplus::PointF(left, y), &dimBrush);
        if (src.illegal) {
            // a tag in red, so it is seen before anything else on the card
            Gdiplus::RectF w;
            g.MeasureString(tr(L"ILLEGAL"), -1, &labelFont, Gdiplus::PointF(0, 0), &w);
            Gdiplus::RectF tag(right - w.Width - scaleF(16), y - scaleF(1), w.Width + scaleF(16), scaleF(18));
            fillRoundRect(g, tag, tag.Height / 2.0f, tint(COL_RED, 36));
            g.DrawString(tr(L"ILLEGAL"), -1, &labelFont, tag, &centred, &redBrush);
        }
        y += scaleF(26);
    }
    hairline(g, left, y, right);
    y += scaleF(12);

    // ---- how hard it is, as ONE figure ----
    // The game rates a contract on four axes and then names the weights that
    // turn them into a single number (0.34 skill, 0.33 focus, 0.22 risk, 0.11
    // knowledge for the general profile). The four raw axes say very little
    // on their own; this is the game's own arithmetic on them.
    if (src.score) {
        g.DrawString(tr(L"DIFFICULTY"), -1, &labelFont, Gdiplus::PointF(left, y + scaleF(2)), &faintBrush);
        const float bx = left + scaleF(150);
        const int tenths = src.score;                  // 1.0 to 7.0, in tenths
        // seven segments of one meter, the last lit one filled as far as
        // the tenths go
        const float segW = scaleF(14), segH = scaleF(6), segGap = scaleF(3);
        for (int i = 0; i < 7; i++) {
            const int filled = (std::min)(10, (std::max)(0, tenths - i * 10));
            Gdiplus::RectF seg(bx + i * (segW + segGap), y + scaleF(6), segW, segH);
            fillRoundRect(g, seg, segH / 2.0f, tint(COL_TEXT, 34));
            if (filled) {
                Gdiplus::RectF part(seg.X, seg.Y, segW * filled / 10.0f, segH);
                fillRoundRect(g, part, (std::min)(segH, part.Width) / 2.0f, COL_ACCENT);
            }
        }
        // the figure in the semibold face and the scale after it quietly,
        // both at one size so they share a baseline whatever the fonts are
        std::wstringstream score;
        score << std::fixed << std::setprecision(1) << (tenths / 10.0);
        const float sx = bx + 7 * (segW + segGap) - segGap + scaleF(12);
        g.DrawString(score.str().c_str(), -1, &scoreFont, Gdiplus::PointF(sx, y + scaleF(1)), &textBrush);
        Gdiplus::RectF w;
        g.MeasureString(score.str().c_str(), -1, &scoreFont, Gdiplus::PointF(0, 0), &w);
        g.DrawString(tr(L"of 7"), -1, &textFont, Gdiplus::PointF(sx + w.Width, y + scaleF(1)), &dimBrush);
        y += scaleF(22);
        if (src.riskText[0]) {
            // What the rating means in the game's own words, which beats a bare number
            g.DrawString(toW(src.riskText).c_str(), -1, &smallFont,
                         Gdiplus::PointF(bx, y), &dimBrush);
            y += scaleF(18);
        }
        y += scaleF(4);
        hairline(g, left, y, right);
        y += scaleF(12);
    }

    // ---- the run itself ----
    auto row = [&](const wchar_t* label, const std::wstring& value, bool warn = false) {
        g.DrawString(label, -1, &labelFont, Gdiplus::PointF(left, y + scaleF(2)), &faintBrush);
        g.DrawString(value.c_str(), -1, &textFont, Gdiplus::PointF(left + scaleF(150), y),
                     warn ? &redBrush : &textBrush);
        y += scaleF(21);
    };
    // (No time limit shown: it is in the files, but it does not currently
    // decide anything in the game.)
    // What comes at you, where the files say so: the spawn tags name no ship,
    // so the count is all that can honestly be given.
    if (src.ships) {
        row(tr(L"ENEMY SHIPS"), tr(L"Up to ") + std::to_wstring(src.ships) + tr(L" at a time"));
    }
    row(tr(L"PAYOUT"), tr(L"Computed in game from difficulty and distance"), false);
    if (src.reputation[0]) {
        // By scope, as the contract awards it: "100–200 Standing, 50
        // Affinity" - a range where the contracts behind the row differ
        row(tr(L"REPUTATION"), toW(src.reputation) + tr(L" on completion"));
    }
    if (src.chance && src.chance < 100) {
        row(tr(L"BLUEPRINT CHANCE"), std::to_wstring(src.chance) + tr(L" % on completion"));
    } else {
        row(tr(L"BLUEPRINT CHANCE"), tr(L"Always, while not owned"));
    }
    if (src.cooldownMax) row(tr(L"AFTER COMPLETION"), blockedText(src.cooldown, src.cooldownMax));
    // The wait a player actually sees after a run: the contract comes off
    // the board and is generated again this many minutes after it ends,
    // give or take the variation. The personal block above is "0" on most
    // handlers, so for most contracts this line IS the cooldown.
    if (src.respawn) {
        std::wstring back = std::to_wstring(src.respawn) + tr(L" min after it ends");
        if (src.respawnVar) back += L"  (\u00B1" + std::to_wstring(src.respawnVar) + L")";
        row(tr(L"OFFERED AGAIN"), back);
    }
    if (src.onceOnly) row(tr(L"REPEATABLE"), tr(L"No - Once only"), true);
    y += scaleF(6);

    // ---- what else the same pool holds - and the contract's other pools ----
    // A contract can pay out of more than one pool: Foxwell's Orange "Protect
    // ... and Escort Employees" in Nyx out of one of coolers and one of
    // repeaters, and its briefing in the game says so ("Pool 1", "Pool 2").
    // All of them are shown, not only the pool the recipe is in.
    if (pools) {
        hairline(g, left, y, right);
        y += scaleF(12);
        std::wstring head = pools > 1 ? tr(L"THIS CONTRACT PAYS OUT OF ") + std::to_wstring(pools) + tr(L" POOLS")
                                      : std::wstring(tr(L"THE SAME POOL ALSO HOLDS"));
        g.DrawString(head.c_str(), -1, &labelFont, Gdiplus::PointF(left, y), &faintBrush);
        // ...and the way to it in the planner: what of it is still missing,
        // which missions feed it, rank by rank
        {
            const std::wstring link = tr(L"Show set in Grind Planner \u203A");
            Gdiplus::RectF w;
            g.MeasureString(link.c_str(), -1, &smallFont, Gdiplus::PointF(0, 0), &w);
            const Gdiplus::RectF at(right - w.Width, y - scaleF(1), w.Width, scaleF(16));
            g.DrawString(link.c_str(), -1, &smallFont, at, &rightAlign, &accentBrush);
            craftHits_.push_back({at, 36, (int)(&src - CRAFT_SOURCES)});
        }
        y += scaleF(18);
        // The recipe the card was opened from is lit among them, so it is
        // plain which of the pools is the one it sits in
        const std::wstring self =
            (craftOpen_ >= 0 && craftOpen_ < CRAFT_BLUEPRINT_COUNT) ? toW(CRAFT_BLUEPRINTS[craftOpen_].name) : L"";
        // one pool's blueprints as pills, wrapped to the card - the same
        // steps chipRows counts
        auto chips = [&](int first, int count) {
            float px = left;
            for (int i = 0; i < count && first + i < CRAFT_POOL_ITEM_COUNT; i++) {
                const std::wstring name = toW(CRAFT_POOL_ITEMS[first + i]);
                if (name.empty()) continue;
                Gdiplus::RectF w;
                g.MeasureString(name.c_str(), -1, &smallFont, Gdiplus::PointF(0, 0), &w);
                const float wide = w.Width + 2 * chipPad;
                if (px > left && px + wide > right) {
                    px = left;
                    y += chipStep;
                }
                Gdiplus::RectF chip(px, y, wide, chipH);
                const bool mine = (name == self);
                if (mine) selectionFrame(g, chip, chipH / 2.0f);
                else fillRoundRect(g, chip, chipH / 2.0f, tint(COL_TEXT, 16));
                g.DrawString(name.c_str(), -1, &smallFont, chip, &centred, mine ? &accentBrush : &dimBrush);
                px += wide + chipGap;
            }
            y += poolEnd;
        };
        if (pools == 1) {
            chips(src.poolFirst, src.poolCount);
        } else {
            // as the game's own briefing lays them out, the pool this recipe
            // is in first
            auto poolLabel = [&](int n, const wchar_t* aside) {
                const std::wstring name = tr(L"POOL ") + std::to_wstring(n);
                g.DrawString(name.c_str(), -1, &labelFont, Gdiplus::PointF(left, y + scaleF(3)), &dimBrush);
                if (aside) {
                    Gdiplus::RectF w;
                    g.MeasureString(name.c_str(), -1, &labelFont, Gdiplus::PointF(0, 0), &w);
                    g.DrawString(aside, -1, &smallFont, Gdiplus::PointF(left + w.Width + scaleF(4), y + scaleF(2)),
                                 &faintBrush);
                }
                y += poolHead;
            };
            poolLabel(1, tr(L"\u00B7  Contains this blueprint"));
            chips(src.poolFirst, src.poolCount);
            for (int k = 0; k < src.otherCount; k++) {
                const CraftPoolRun& run = CRAFT_OTHER_POOLS[src.otherFirst + k];
                poolLabel(k + 2, nullptr);
                chips(run.first, run.count);
            }
        }
    }

    // ---- the briefing ----
    if (src.briefing[0]) {
        hairline(g, left, y, right);
        y += scaleF(12);
        g.DrawString(tr(L"BRIEFING"), -1, &labelFont, Gdiplus::PointF(left, y), &faintBrush);
        y += scaleF(18);
        Gdiplus::RectF box(left, y, right - left, card.GetBottom() - y - scaleF(34));
        if (box.Height > scaleF(12)) {
            g.DrawString(fillSlots(toW(src.briefing)).c_str(), -1, &textFont, box, &wrap, &dimBrush);
        }
    }

    // ---- how to get rid of it ----
    {
        Gdiplus::RectF r(left, card.GetBottom() - scaleF(22), right - left, scaleF(16));
        g.DrawString(tr(L"Click anywhere or press Esc to close"), -1, &smallFont, r, &rightAlign, &faintBrush);
    }
    // A click anywhere closes it
    craftHits_.push_back({Gdiplus::RectF(0, 0, (float)cw, (float)ch), 14, 0});
}

// The line under an owned recipe's buttons. A contract that pays it out paid
// nothing: it had none left, so it is owned - concluded, not read, and said
// so. Seen in the fabrication kiosk's list: the game's own word. One every
// player has from the start has no date.
std::wstring MinerGUI::ownedSinceWords(const std::wstring& stamp) {
    if (stamp == L"(start)") return tr(L"Known from start  \u00B7  Click to untick");
    const bool byHand = stamp.find(L"by hand") != std::wstring::npos;
    const bool assumed = stamp.find(L"(assumed)") != std::wstring::npos;
    const bool kiosk = stamp.find(L"(kiosk)") != std::wstring::npos;
    return (byHand    ? tr(L"Ticked manually ")
            : kiosk   ? tr(L"Seen at the fabricator ")
            : assumed ? tr(L"Assumed - Contract paid none on ")
                      : tr(L"Since ")) +
           stamp.substr(0, 10) + tr(L"  \u00B7  Click to untick");
}

void MinerGUI::paintCraftingDetail(Gdiplus::Graphics& g, int cw, int ch) {
    const CraftBlueprint& bp = CRAFT_BLUEPRINTS[craftOpen_];

    // One recipe fills a whole window, so nothing here has to be squinted at.
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font tinyFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font placeFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font slotFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font statFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font bigNumFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font chipFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::SolidBrush greenBrush(COL_GREEN);
    Gdiplus::SolidBrush redBrush(COL_RED);
    // One line each, every far-aligned string here: allowed to wrap, the
    // planner link in a rectangle exactly its own width breaks at the space
    // before its chevron and loses the chevron
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
    rightAlign.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat centered;
    centered.SetAlignment(Gdiplus::StringAlignmentCenter);
    centered.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centered.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat middleLeft;
    middleLeft.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    middleLeft.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const float M = (float)scale(MARGIN);
    const float radius = scaleF(R_CONTROL);

    // Back
    {
        Gdiplus::RectF back(M, (float)scale(12), scaleF(72), scaleF(26));
        drawButton(g, back, tr(L"\u2039  Back"), buttonFont, ButtonKind::Secondary, isHot(hoverCraft_, back), radius);
        craftHits_.push_back({back, 4, 0});
    }

    // Where the buttons on the right begin: the name stops short of them
    float headRight = (float)cw - M;
    // ...and where the quality stands, for its calculation unfolded under it
    Gdiplus::RectF qualityAnchor;
    // Owned or not, top right - and a click flips it, for what the log
    // never saw (a blueprint bought, traded, or received before the logs).
    // It carries the tick box the list does, so the two read as one switch.
    {
        const bool have = isOwned(craftOpen_);
        const std::wstring text = have ? tr(L"In your library") : tr(L"Mark as owned");
        Gdiplus::RectF w;
        g.MeasureString(text.c_str(), -1, &buttonFont, Gdiplus::PointF(0, 0), &w);
        const float boxS = scaleF(11), pad = scaleF(10);
        const float bw = pad + boxS + scaleF(7) + w.Width + pad;
        Gdiplus::RectF b((float)cw - M - bw, (float)scale(14), bw, scaleF(24));
        const bool hot = isHot(hoverCraft_, b);
        // A quiet button either way: the amber on this line is the list's,
        // and the filled tick is what says "owned", as it does in the list
        drawButton(g, b, L"", buttonFont, ButtonKind::Secondary, hot, radius);
        Gdiplus::RectF box(b.X + pad, b.Y + (b.Height - boxS) / 2.0f, boxS, boxS);
        if (have) {
            fillRoundRect(g, box, scaleF(2), COL_ACCENT);
            Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.8f));
            g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(5.5f), box.X + scaleF(4.5f), box.Y + scaleF(8));
            g.DrawLine(&tick, box.X + scaleF(4.5f), box.Y + scaleF(8), box.X + scaleF(8.5f), box.Y + scaleF(3));
        } else {
            strokeRoundRect(g, box, scaleF(2), hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
        }
        Gdiplus::SolidBrush ink(hot ? COL_TEXT : tint(COL_TEXT, 215));
        g.DrawString(text.c_str(), -1, &buttonFont,
                     Gdiplus::RectF(box.GetRight() + scaleF(7), b.Y, w.Width + pad, b.Height), &middleLeft, &ink);
        craftHits_.push_back({b, 17, craftOpen_});
        // ...and how many of it you mean to build, on the same line: this is
        // where the sliders are, so it is where the decision gets made - and
        // so it is the one amber button on the page
        {
            const int n = cartCountOf(craftOpen_);
            const std::wstring label = n ? (tr(L"On the list  \u00D7") + std::to_wstring(n))
                                         : std::wstring(tr(L"Add to list"));
            Gdiplus::RectF lw;
            g.MeasureString(label.c_str(), -1, &buttonFont, Gdiplus::PointF(0, 0), &lw);
            const float bw = lw.Width + scaleF(n ? 12 : 24);
            const float step = scaleF(24), gap = scaleF(5);
            // With nothing on the list the label IS the button. Once there is
            // a number it becomes what it says - a number - with a minus and
            // a plus of its own: a button reading "On the list x2" that
            // quietly makes it three is not what anyone expects of it. The
            // three are one stepper, the minus and the plus its two ends.
            const float wide = n ? (step + gap + bw + gap + step + gap + step) : bw;
            float bx = b.X - wide - scaleF(8);
            headRight = bx;
            if (n) {
                Gdiplus::RectF minus(bx, (float)scale(14), step, step);
                Gdiplus::RectF plus(bx + step + gap + bw + gap, (float)scale(14), step, step);
                Gdiplus::RectF whole(minus.X, minus.Y, plus.GetRight() - minus.X, step);
                selectionFrame(g, whole, radius);
                for (const Gdiplus::RectF& end : {minus, plus}) {
                    if (isHot(hoverCraft_, end)) {
                        Gdiplus::RectF lit(end.X + scaleF(2), end.Y + scaleF(2), end.Width - scaleF(4),
                                           end.Height - scaleF(4));
                        fillRoundRect(g, lit, radius - scaleF(2), tint(COL_ACCENT, 44));
                    }
                }
                // the minus and the plus drawn as strokes: as glyphs they come
                // out a size apart and a pixel off the middle of their ends
                {
                    Gdiplus::Pen sign(COL_ACCENT, scaleF(1.6f));
                    const float arm = scaleF(4.5f);
                    const float my = minus.Y + step / 2.0f;
                    const float mx = minus.X + step / 2.0f, pxc = plus.X + step / 2.0f;
                    g.DrawLine(&sign, mx - arm, my, mx + arm, my);
                    g.DrawLine(&sign, pxc - arm, my, pxc + arm, my);
                    g.DrawLine(&sign, pxc, my - arm, pxc, my + arm);
                }
                g.DrawString(label.c_str(), -1, &buttonFont,
                             Gdiplus::RectF(minus.GetRight() + gap, minus.Y, bw, step), &centered, &accentBrush);
                craftHits_.push_back({minus, 20, craftOpen_});
                craftHits_.push_back({plus, 21, craftOpen_});
                bx = plus.GetRight() + gap;
                // The same trolley the filter bar and every row carry -
                // three places, one mark, and the one with words on it
                // teaches the two without
                Gdiplus::RectF open(bx, (float)scale(14), step, step);
                const bool openHot = isHot(hoverCraft_, open);
                drawButton(g, open, L"", buttonFont, ButtonKind::Secondary, openHot, radius);
                drawTrolley(g, Gdiplus::RectF(open.X + scaleF(4), open.Y + scaleF(4),
                                              step - scaleF(8), step - scaleF(8)),
                            openHot ? COL_TEXT : COL_TEXT_DIM);
                craftHits_.push_back({open, 22, 0});
            } else {
                Gdiplus::RectF add(bx, (float)scale(14), bw, step);
                drawButton(g, add, label.c_str(), buttonFont, ButtonKind::Primary, isHot(hoverCraft_, add), radius);
                craftHits_.push_back({add, 21, craftOpen_});
            }
        }
        if (have) {
            const std::wstring when = ownedSinceWords(toW(owned_[craftOpen_]));
            Gdiplus::RectF r(M, b.GetBottom() + scaleF(3), (float)cw - 2 * M, scaleF(14));
            g.DrawString(when.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
        }
    }
    // The name, and beside it the quality the item comes out at
    // (CraftQuality.h), as a number and a grade, and an i that unfolds how
    // it is worked out (paintQualityInfo). A name too long for all of it
    // ends in an ellipsis rather than under the buttons.
    {
        // How far a text's letters run: GDI+ measures a line 3 % wider than
        // it draws it, plus a sixth of an em on each side
        const auto advance = [&](const std::wstring& s, const Gdiplus::Font& font, float em) {
            Gdiplus::RectF box;
            g.MeasureString(s.c_str(), -1, &font, Gdiplus::PointF(0, 0), &box);
            return std::max(0.0f, (box.Width - em / 3.0f) / 1.03f);
        };
        const float x0 = M + scaleF(84);
        const float titleEm = scaleF(Type::TITLE), wordEm = scaleF(Type::MICRO), valueEm = scaleF(Type::NUMBER);
        const int avg = craftAverageQuality(bp, craftQuality_, CRAFT_MAX_SLOTS);
        const std::wstring word = tr(L"QUALITY");
        // the number from 0 to 1000, then its grade from S to F
        const std::wstring value =
            avg >= 0 ? std::to_wstring(avg) + L" \u00B7 " + (wchar_t)craftQualityGrade(avg) : std::wstring();
        Gdiplus::Font wordFont(&textFamily(), wordEm, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        const float pad = scaleF(8), between = scaleF(6), pillGap = scaleF(12);
        const float infoS = scaleF(24), infoGap = scaleF(6);
        const float wordW = advance(word, wordFont, wordEm), valueW = advance(value, bigNumFont, valueEm);
        const float pillW = avg >= 0 ? pad + wordW + between + valueW + pad : 0.0f;
        const auto inkRight = [&](const std::wstring& s) { return x0 + titleEm / 6.0f + advance(s, markFont, titleEm); };
        const float nameLimit = headRight - scaleF(12) - (avg >= 0 ? pillGap + pillW + infoGap + infoS : 0.0f);
        std::wstring name = toW(bp.name);
        if (inkRight(name) > nameLimit) {
            while (name.size() > 1 && inkRight(name + L"\u2026") > nameLimit) name.pop_back();
            while (name.size() > 1 && name.back() == L' ') name.pop_back();
            name += L"\u2026";
        }
        g.DrawString(name.c_str(), -1, &markFont, Gdiplus::PointF(x0, (float)scale(9)), &textBrush);
        if (avg >= 0) {
            // on the middle of the name's capitals, each text by its letters
            const float middle = (float)scale(9) + inkMiddle(tr(L"H"), markFamily(), Gdiplus::FontStyleRegular, titleEm);
            const Gdiplus::RectF pill(inkRight(name) + pillGap, middle - scaleF(12), pillW, scaleF(24));
            const Gdiplus::RectF info(pill.GetRight() + infoGap, pill.Y, infoS, infoS);
            qualityAnchor = Gdiplus::RectF(pill.X, pill.Y, info.GetRight() - pill.X, pill.Height);
            fillRoundRect(g, pill, radius, tint(COL_ACCENT, 34));
            // The figure stands in the middle of the pill by its letters and
            // the word on the figure's baseline: put in the middle as well,
            // its smaller capitals sat two pixels above that line. Both tops
            // on whole pixels - from a fractional top ClearType puts the
            // smaller face's baseline a pixel higher at 125 %.
            const float baseline = std::round(
                middle - inkMiddle(value, numeralFamily(), Gdiplus::FontStyleBold, valueEm) + fontAscent(bigNumFont));
            g.DrawString(word.c_str(), -1, &wordFont,
                         Gdiplus::PointF(pill.X + pad - wordEm / 6.0f, std::round(baseline - fontAscent(wordFont))),
                         &accentBrush);
            g.DrawString(value.c_str(), -1, &bigNumFont,
                         Gdiplus::PointF(pill.X + pad + wordW + between - valueEm / 6.0f,
                                         std::round(baseline - fontAscent(bigNumFont))),
                         &accentBrush);
            // ...and the i that unfolds the calculation - a click on the pill
            // does the same. Drawn as strokes: as a glyph it sits a pixel off
            // the middle of its circle.
            const bool lit = craftQualityInfo_ || isHot(hoverCraft_, qualityAnchor);
            Gdiplus::SolidBrush infoFace(tint(COL_ACCENT, lit ? 62 : 34));
            g.FillEllipse(&infoFace, info);
            const float cx = info.X + infoS / 2.0f, cy = info.Y + infoS / 2.0f, dot = scaleF(1.5f);
            g.FillEllipse(&accentBrush, cx - dot, cy - scaleF(5.5f) - dot, 2 * dot, 2 * dot);
            Gdiplus::Pen stem(COL_ACCENT, scaleF(2.2f));
            g.DrawLine(&stem, cx, cy - scaleF(2.0f), cx, cy + scaleF(6.0f));
            craftHits_.push_back({qualityAnchor, 37, 0});
        }
    }
    {
        std::wstring sub = toW(CRAFT_TYPES[bp.type]);
        if (bp.size >= 0) sub += tr(L"  \u00B7  Size ") + std::to_wstring(bp.size);
        if (bp.grade) { sub += tr(L"  \u00B7  Grade "); sub += (wchar_t)bp.grade; }
        if (bp.itemClass >= 0) sub += L"  \u00B7  " + toW(CRAFT_CLASSES[bp.itemClass]);
        if (bp.maker && bp.maker[0]) sub += L"  \u00B7  " + toW(bp.maker);
        sub += L"  \u00B7  ";
        if (bp.seconds >= 3600) sub += std::to_wstring(bp.seconds / 3600) + tr(L" h ") +
                                       std::to_wstring((bp.seconds % 3600) / 60) + tr(L" min");
        else if (bp.seconds >= 60) sub += std::to_wstring(bp.seconds / 60) + tr(L" min");
        else sub += std::to_wstring(bp.seconds) + tr(L" s");
        sub += tr(L" to craft");
        if (bp.knownFromStart) sub += tr(L"  \u00B7  Known from start");
        else if (bp.missions) {
            sub += L"  \u00B7  ";
            sub += bp.missions == 1 ? std::wstring(tr(L"Reward from 1 contract"))
                                    : fill(tr(L"Reward from {0} contracts"), {std::to_wstring(bp.missions)});
        } else {
            sub += tr(L"  \u00B7  No known contract reward");
        }
        g.DrawString(sub.c_str(), -1, &subFont, Gdiplus::PointF(M + scaleF(86), (float)scale(38)), &dimBrush);
    }

    // Presets, the four the bench itself offers
    float py = (float)scale(62);
    g.DrawString(tr(L"QUALITY"), -1, &tinyFont, Gdiplus::PointF(M, py + scaleF(7)), &faintBrush);
    {
        const wchar_t* labels[4] = {tr(L"Min"), tr(L"Base"), L"50 %", tr(L"Max")};
        float px = M + scaleF(64);
        for (int i = 0; i < 4; i++) {
            Gdiplus::RectF b(px, py, scaleF(58), scaleF(26));
            drawButton(g, b, labels[i], buttonFont, ButtonKind::Secondary, isHot(hoverCraft_, b), radius);
            craftHits_.push_back({b, 5, i});
            px += scaleF(62);
        }
        // Free or snapped. A mined rock carries one of eight quality values
        // per material - Iron's fourth is 710, Titanium's is 784 - so a free
        // slider shows numbers no rock in the game actually has. One switch
        // with two positions, so it reads apart from the four presets that
        // only set the sliders once.
        px += scaleF(14);
        Gdiplus::RectF track(px, py, scaleF(112), scaleF(26));
        fillRoundRect(g, track, radius, COL_CARD);
        strokeRoundRect(g, track, radius, COL_BORDER);
        const wchar_t* modes[2] = {tr(L"Free"), tr(L"Snap")};
        for (int i = 0; i < 2; i++) {
            const bool on = (craftSnap_ == (i == 1));
            Gdiplus::RectF b(px, py, scaleF(i == 0 ? 52 : 56), scaleF(26));
            const bool hot = isHot(hoverCraft_, b);
            // the halves meet in the middle of the track, whatever the hit
            // rectangles leave between them
            Gdiplus::RectF face(i == 0 ? track.X + scaleF(3) : track.X + track.Width / 2.0f,
                                track.Y + scaleF(3), track.Width / 2.0f - scaleF(3), track.Height - scaleF(6));
            if (on) {
                drawButton(g, face, modes[i], buttonFont, ButtonKind::Selected, hot, radius - scaleF(2));
            } else {
                if (hot) fillRoundRect(g, face, radius - scaleF(2), COL_HOVER);
                g.DrawString(modes[i], -1, &buttonFont, face, &centered, hot ? &textBrush : &faintBrush);
            }
            craftHits_.push_back({b, 11, i});
            px += scaleF(i == 0 ? 56 : 60);
        }
    }

    hairline(g, M, py + scaleF(34), (float)cw - M);

    // ---- the slots ----
    float y = py + scaleF(50);
    // Four slots is the most any recipe has and the window is 900 tall, so a
    // card can afford to be readable rather than dense. A slot that moves
    // more than one value - 1,263 of them do - gets a line for each, and the
    // card grows with them rather than hiding the rest.
    const float statLineH = scaleF(20);
    std::map<int, ValueChange> totals;   // stat -> what all the slots make of it
    const auto changeBrush = [&](const ValueChange& change) -> const Gdiplus::Brush* {
        if (change.stock() || change.better > 1) return &dimBrush;
        return change.improves() ? &greenBrush : &redBrush;
    };

    for (int s = 0; s < bp.count && s < CRAFT_MAX_SLOTS; s++) {
        const CraftSlot& slot = CRAFT_SLOTS[bp.first + s];
        const int lines = (std::max)(1, (int)slot.effCount);

        // Where this material comes out of the ground. Looked up HERE and
        // not where the chips are drawn, because the chips decide how tall
        // the card has to be: a place nobody can fly to - "Lagrange A" is
        // two stations, "Aaron Halo" is every base in it - carries the real
        // names on a second line, and that chip is 11 px taller.
        const CraftMaterial& mat = CRAFT_MATERIALS[slot.material];
        std::vector<OreLocation> places = locationsFor(mat.locationName, MiningFamily::Ship);
        if (places.empty()) places = locationsFor(mat.locationName, MiningFamily::ROC);
        if (places.empty()) places = locationsFor(mat.locationName, MiningFamily::FPS);
        // All chips in a row share a height, or the line of them jumps about
        bool anyBehind = false;
        for (size_t i = 0; i < places.size() && i < 3; i++) {
            if (places[i].note[0]) anyBehind = true;
        }
        const float chipH = anyBehind ? scaleF(34) : scaleF(23);

        // ...and that taller chip can reach into the comb of quality bands
        // above the slider; the chips are drawn last, so it would cover the
        // teeth. The slider and everything under it step down by however far
        // the chips come, so the card grows instead of the two sharing a row.
        const float chipBottom = scaleF(64) + chipH;      // from the card's top
        const float combTop = scaleF(104) - scaleF(16);   // where the teeth start
        const float drop = (std::max)(0.0f, chipBottom + scaleF(4) - combTop);

        const float slotH = scaleF(166) + drop + (lines - 1) * statLineH;
        if (y + slotH > (float)ch - scaleF(76)) break;

        Gdiplus::RectF card(M, y, (float)cw - 2 * M, slotH - scaleF(12));
        fillRoundRect(g, card, scaleF(R_CARD), COL_CARD);
        cardLight(g, card, scaleF(R_CARD), scaleF(44));
        cardEdge(g, card, scaleF(R_CARD));
        const float left = M + scaleF(14);
        const float right = (float)cw - M - scaleF(14);

        // Slot name, and the material in its own colour - clickable, because
        // "where do I get that" is the next question. The name is the card's
        // title and stays white: the amber on a card is its quality, and an
        // amber heading over every amber slider says nothing the slider does not.
        if (slot.slot >= 0) {
            g.DrawString(toW(CRAFT_SLOT_NAMES[slot.slot]).c_str(), -1, &slotFont,
                         Gdiplus::PointF(left, y + scaleF(8)), &textBrush);
        } else {
            g.DrawString(tr(L"Slot"), -1, &slotFont, Gdiplus::PointF(left, y + scaleF(8)), &textBrush);
        }

        const std::wstring matName = toW(mat.name);
        Gdiplus::Color matColor = getMineralColor(mat.name);
        Gdiplus::SolidBrush matBrush(matColor);
        const float my = y + scaleF(36);
        g.FillEllipse(&matBrush, left + scaleF(1), my + scaleF(6), scaleF(9), scaleF(9));
        g.DrawString(matName.c_str(), -1, &rowFont, Gdiplus::PointF(left + scaleF(16), my), &textBrush);
        Gdiplus::RectF nameW;
        g.MeasureString(matName.c_str(), -1, &rowFont, Gdiplus::PointF(0, 0), &nameW);
        // The underline says it can be clicked
        Gdiplus::Pen matPen(Gdiplus::Color(120, matColor.GetR(), matColor.GetG(), matColor.GetB()), 1.0f);
        g.DrawLine(&matPen, left + scaleF(16), my + scaleF(20), left + scaleF(16) + nameW.Width, my + scaleF(20));
        Gdiplus::RectF matHit(left + scaleF(12), my - scaleF(2), nameW.Width + scaleF(12), scaleF(24));
        craftHits_.push_back({matHit, 3, slot.material});

        std::wstringstream amount;
        if (slot.scu > 0) amount << std::fixed << std::setprecision(slot.scu < 1.0f ? 2 : 1) << slot.scu << tr(L" SCU");
        else amount << L"\u00D7" << slot.units;
        if (slot.minQuality > 1) amount << tr(L"   Min quality ") << slot.minQuality;
        Gdiplus::RectF amountRect(left, my, right - left, scaleF(20));
        g.DrawString(amount.str().c_str(), -1, &rowFont, amountRect, &rightAlign, &dimBrush);

        // The slider
        const float sy = y + scaleF(104) + drop;
        const float trackX = left + scaleF(80);
        const float trackW = right - trackX - scaleF(100);
        g.DrawString(tr(L"QUALITY"), -1, &tinyFont, Gdiplus::PointF(left, sy - scaleF(5)), &faintBrush);

        const int qMin = (std::max)(1, (int)slot.minQuality);
        const int qMax = (std::max)(qMin + 1, (int)CRAFT_QUALITY_MAX);
        int quality = std::clamp(craftQuality_[s], qMin, qMax);
        craftQuality_[s] = quality;
        const float t = float(quality - qMin) / float(qMax - qMin);

        // The slider is live if ANY of the values it moves actually moves
        bool moves = (slot.effCount == 0);
        for (int k = 0; k < slot.effCount; k++) {
            if (effectMovesStat(CRAFT_EFFECTS[slot.effFirst + k])) moves = true;
        }
        Gdiplus::RectF track(trackX, sy, trackW, scaleF(6));
        fillRoundRect(g, track, scaleF(3), COL_CARD_HI);
        if (t > 0.001f) {
            Gdiplus::RectF filled(trackX, sy, trackW * t, scaleF(6));
            fillRoundRect(g, filled, scaleF(3), moves ? COL_ACCENT : tint(COL_ACCENT, 90));
        }
        // The stock mark at 500 sits below the track, clear of the knob, and
        // is its own click target: 500 is the one number a free slider could
        // never be dragged onto by hand.
        if (qMin <= CRAFT_QUALITY_BASE) {
            const float bx = trackX + trackW * float(CRAFT_QUALITY_BASE - qMin) / float(qMax - qMin);
            const bool atBase = (quality == CRAFT_QUALITY_BASE);
            Gdiplus::SolidBrush mark(atBase ? COL_ACCENT : COL_TEXT_FAINT);
            g.FillRectangle(&mark, bx, sy + scaleF(9), scaleF(1), scaleF(7));
            g.DrawString(L"500", -1, &tinyFont, Gdiplus::PointF(bx - scaleF(11), sy + scaleF(15)),
                         atBase ? &dimBrush : &faintBrush);
            craftHits_.push_back({Gdiplus::RectF(bx - scaleF(13), sy + scaleF(8), scaleF(28), scaleF(21)),
                                  15, s * 2000 + CRAFT_QUALITY_BASE});
        }

        Gdiplus::RectF sliderHit(trackX - scaleF(10), sy - scaleF(5), trackW + scaleF(20), scaleF(25));

        // A ring, not a disc: whatever is behind the knob stays readable.
        // Under the pointer, or in the hand, it lights up round the edge.
        const float hx = trackX + trackW * t;
        if (craftDrag_ == s || isHot(hoverCraft_, sliderHit)) {
            Gdiplus::SolidBrush glow(tint(moves ? COL_ACCENT : COL_TEXT_DIM, 60));
            g.FillEllipse(&glow, hx - scaleF(12), sy - scaleF(9), scaleF(24), scaleF(24));
        }
        Gdiplus::SolidBrush knobFill(COL_BG);
        Gdiplus::Pen knobRing(moves ? COL_ACCENT : COL_TEXT_DIM, scaleF(3));
        g.FillEllipse(&knobFill, hx - scaleF(7), sy - scaleF(4), scaleF(14), scaleF(14));
        g.DrawEllipse(&knobRing, hx - scaleF(7), sy - scaleF(4), scaleF(14), scaleF(14));

        // The comb of the eight qualities this material is really mined at,
        // drawn above the track so the knob can never hide it - and every
        // tooth is a click target, because aiming a drag at a band is work.
        if (mat.bands[0]) {
            for (int i = 0; i < 8; i++) {
                if (!mat.bands[i] || (int)mat.bands[i] < qMin) continue;
                const float bx2 = trackX + trackW * float(mat.bands[i] - qMin) / float(qMax - qMin);
                // lit only where the knob really stands: materialBand() names
                // the band a quality falls INTO, whose tooth is its far edge
                const bool on = (quality == (int)mat.bands[i]);
                Gdiplus::SolidBrush step(on ? COL_ACCENT : tint(COL_TEXT, craftSnap_ ? 190 : 85));
                g.FillRectangle(&step, bx2 - scaleF(1), sy - scaleF(on ? 16 : 13),
                                scaleF(2), scaleF(on ? 12 : 9));
                craftHits_.push_back({Gdiplus::RectF(bx2 - scaleF(8), sy - scaleF(17), scaleF(17), scaleF(19)),
                                      15, s * 2000 + (int)mat.bands[i]});
            }
        }

        craftHits_.push_back({sliderHit, 2, s});

        std::wstring qText = std::to_wstring(quality);
        // ...and which of the eight bands that is, the way the bench names it
        // ...beside the number, not under it: the percentage lives below
        const int band = materialBand(mat, quality);
        if (band) {
            std::wstring bandText = tr(L"B") + std::to_wstring(band);
            Gdiplus::RectF bandRect(trackX, sy - scaleF(5), trackW + scaleF(96) - scaleF(56), scaleF(18));
            g.DrawString(bandText.c_str(), -1, &tinyFont, bandRect, &rightAlign, &faintBrush);
        }
        Gdiplus::RectF qRect(trackX, sy - scaleF(12), trackW + scaleF(96), scaleF(28));
        Gdiplus::SolidBrush mutedNum(tint(COL_ACCENT, 150));
        g.DrawString(qText.c_str(), -1, &bigNumFont, qRect, &rightAlign, moves ? &accentBrush : &mutedNum);

        // What that does to the item - every value the slot moves, one line
        // each.
        if (slot.effCount == 0) {
            g.DrawString(tr(L"No stat on this slot - Material and amount only"), -1, &subFont,
                         Gdiplus::PointF(left, y + scaleF(128) + drop), &faintBrush);
        }
        for (int k = 0; k < slot.effCount; k++) {
            const CraftEffect& eff = CRAFT_EFFECTS[slot.effFirst + k];
            const float ly = y + scaleF(128) + drop + k * statLineH;
            if (eff.stat < 0) continue;
            if (!effectMovesStat(eff)) {
                // Named, but flat: showing a factor here would be a lie
                std::wstring line = toW(CRAFT_STAT_NAMES[eff.stat]);
                g.DrawString(line.c_str(), -1, &statFont, Gdiplus::PointF(left, ly), &dimBrush);
                Gdiplus::RectF flatRect(left, ly + scaleF(1), right - left, scaleF(18));
                g.DrawString(effectLeftEmpty(eff)
                                 ? tr(L"Quality effect not defined in game files")
                                 : effectDataBroken(eff)
                                       ? tr(L"Game data out of range")
                                       : tr(L"Any quality accepted"),
                             -1, &subFont, flatRect, &rightAlign, &faintBrush);
                continue;
            }
            ValueChange change;
            change.add(eff, quality);
            totals[eff.stat].add(eff, quality);
            g.DrawString(namedChange(eff.stat, change, L"   ").c_str(), -1, &statFont, Gdiplus::PointF(left, ly),
                         &textBrush);
            const std::wstring off = change.stock() ? std::wstring(tr(L"Stock")) : offStockText(change);
            Gdiplus::RectF pctRect(left, ly - scaleF(2), right - left, scaleF(20));
            g.DrawString(off.c_str(), -1, &numFont, pctRect, &rightAlign, changeBrush(change));

            // The curve behind the number, on the first line only - it is the
            // same quality range for every value the slot moves
            if (k == 0) {
                std::wstringstream range;
                range << tr(L"Q ") << eff.qMin << L"\u2013" << eff.qMax << L"  \u00B7  " << endsText(eff)
                      << tr(L"  \u00B7  base ") << CRAFT_QUALITY_BASE;
                Gdiplus::RectF rangeRect(left, ly + scaleF(1), right - left - scaleF(86), scaleF(18));
                g.DrawString(range.str().c_str(), -1, &subFont, rangeRect, &rightAlign, &faintBrush);
            }
        }

        // Where that material comes out of the ground, best two places, so a
        // trip can be planned without leaving the recipe
        {
            // Ship mining first, then the ROC, then hand mining: the gems
            // (Beradom, Feynmaline, Glacosite) are ROC ore. The lookup happens
            // at the top of the loop, see `places`
            const float wy = y + scaleF(66);
            // Say what the numbers are: two bare place names and a percentage
            // do not tell that this is where the ore comes out of the ground.
            g.DrawString(tr(L"MINE IT AT"), -1, &tinyFont, Gdiplus::PointF(left, wy + scaleF(4)), &faintBrush);
            float wx = left + scaleF(80);
            if (places.empty()) {
                g.DrawString(tr(L"No location data"), -1, &placeFont,
                             Gdiplus::PointF(wx, wy + scaleF(1)), &dimBrush);
            }
            // Some of these names are not places you can fly to. "Lagrange D"
            // is three of them, "Aaron Halo" is every mining base in it. The
            // table carries the real names, so the chip says them underneath
            // rather than leaving a name nobody can set a course for - see
            // chipH at the top of the loop.
            size_t drawn = 0;
            for (size_t i = 0; i < places.size() && i < 3; i++) {
                std::wstringstream one;
                one << toW(places[i].location);
                if (shareKnown(places[i])) {   // (a rock on loose rock has no share)
                    one << L"   " << std::fixed << std::setprecision(0) << places[i].chance << L" %";
                }
                const std::wstring t = one.str();
                const std::wstring behind = toW(places[i].note);
                Gdiplus::RectF w, bw;
                g.MeasureString(t.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &w);
                if (!behind.empty()) {
                    g.MeasureString(behind.c_str(), -1, &tinyFont, Gdiplus::PointF(0, 0), &bw);
                }
                const float wide = (std::max)(w.Width, bw.Width);
                // A chip that would run off the card is not drawn at all -
                // "+n more" says so instead
                if (drawn && wx + wide > right) break;
                // Each place on its own chip, so the row reads as a list of
                // places and not as a run-on of words
                Gdiplus::RectF chip(wx - scaleF(7), wy - scaleF(2), wide + scaleF(14), chipH);
                fillRoundRect(g, chip, scaleF(R_CONTROL), COL_CARD_HI);
                g.DrawString(t.c_str(), -1, &placeFont, Gdiplus::PointF(wx, wy + scaleF(1)), &dimBrush);
                if (!behind.empty()) {
                    g.DrawString(behind.c_str(), -1, &tinyFont,
                                 Gdiplus::PointF(wx, wy + scaleF(18)), &faintBrush);
                }
                wx += wide + scaleF(22);
                drawn++;
            }
            if (places.size() > drawn) {
                std::wstring more = L"+" + std::to_wstring((int)(places.size() - drawn)) + tr(L" more");
                g.DrawString(more.c_str(), -1, &subFont, Gdiplus::PointF(wx, wy + scaleF(2)), &faintBrush);
            }
        }

        y += slotH;
    }

    // ---- who hands it over ----
    // The count alone ("26 contracts") tells nobody where to go. These are
    // the contracts the game data ties to this blueprint, likeliest first.
    if (bp.srcCount && y + scaleF(58) < (float)ch - scaleF(76)) {
        // The rows, their figures and the link over them keep to the slot
        // cards' inner edges, so the page has one left edge for content and
        // one right edge for figures; only the hover band runs margin to margin
        const float rowLeft = M + scaleF(14), rowRight = (float)cw - M - scaleF(14);
        hairline(g, M, y + scaleF(2), (float)cw - M);
        g.DrawString(tr(L"DROPPED BY"), -1, &tinyFont, Gdiplus::PointF(M, y + scaleF(13)), &faintBrush);
        {
            // Every contract that lists it, grouped by employer. No ranking:
            // the game hands out a blueprint you do not own yet, so one
            // contract is not "likelier" than another - the choice is yours.
            const std::wstring count = std::to_wstring(bp.srcCount);
            std::wstring head = bp.employers > 1 ? fill(tr(L"{0} contracts from {1} outfits"),
                                                        {count, std::to_wstring(bp.employers)})
                                : bp.srcCount == 1 ? std::wstring(tr(L"1 contract"))
                                                   : fill(tr(L"{0} contracts"), {count});
            // ...and beside the count, the way over to the planner: it opens
            // on this recipe's name and keeps only the sets that hand it out.
            // The count is drawn as one line with the link so the two sit on one
            // baseline; the link's own width is what can be clicked.
            const std::wstring link = tr(L"Find in Grind Planner \u203A");
            // The link is drawn first, against the right edge, and the count
            // ends where it begins: one string drawn over the other lands a few
            // pixels off wherever measuring and drawing disagree about a width,
            // and the two words run into each other.
            Gdiplus::RectF r(M, y + scaleF(13), (float)cw - 2 * M, scaleF(16));
            {
                Gdiplus::RectF linkW;
                g.MeasureString(link.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &linkW);
                const Gdiplus::RectF at(rowRight - linkW.Width, r.Y, linkW.Width, r.Height);
                g.DrawString(link.c_str(), -1, &subFont, at, &rightAlign, &accentBrush);
                craftHits_.push_back({at, 35, craftOpen_});
                const std::wstring lead = head + L"  \u00B7";
                const Gdiplus::RectF before(M, r.Y, at.X - M - scaleF(4), r.Height);
                g.DrawString(lead.c_str(), -1, &subFont, before, &rightAlign, &faintBrush);
            }

            // Which systems this blueprint can be earned in - offered only
            // when there is something to choose between
            std::vector<std::string> systems;
            for (int i = 0; i < bp.srcCount; i++) {
                const std::string where = CRAFT_SOURCES[bp.srcFirst + i].system;
                for (const char* name : {"Stanton", "Pyro", "Nyx"}) {
                    if (where.find(name) != std::string::npos &&
                        std::find(systems.begin(), systems.end(), name) == systems.end()) {
                        systems.push_back(name);
                    }
                }
            }
            if (systems.size() > 1) {
                std::sort(systems.begin(), systems.end());
                float fx = M + scaleF(96);
                // Pills: the one in force is lit, the rest are a quiet
                // surface with no line round them
                auto chip = [&](const std::wstring& label, const std::string& value, float width) {
                    const bool on = (craftSourceSystem_ == value);
                    Gdiplus::RectF box(fx, y + scaleF(9), width, scaleF(19));
                    const bool hot = isHot(hoverCraft_, box);
                    if (on) {
                        drawButton(g, box, label.c_str(), chipFont, ButtonKind::Selected, hot, box.Height / 2.0f);
                    } else {
                        fillRoundRect(g, box, box.Height / 2.0f, hot ? COL_HOVER : COL_CARD_HI);
                        g.DrawString(label.c_str(), -1, &chipFont, box, &centered, hot ? &textBrush : &dimBrush);
                    }
                    craftHits_.push_back({box, 13, (int)systemHits_.size()});
                    systemHits_.push_back(value);
                    fx += width + scaleF(4);
                };
                systemHits_.clear();
                chip(tr(L"all"), "", scaleF(34));
                for (const auto& sys : systems) chip(toW(sys), sys, scaleF(56));
            }
        }
        float sy2 = y + scaleF(32);
        if (craftSourceScroll_ > bp.srcCount - 1) craftSourceScroll_ = bp.srcCount - 1;
        if (craftSourceScroll_ < 0) craftSourceScroll_ = 0;
        // The rows end above the result when there is one, or a long contract
        // list draws through the result's line and figures. With a result
        // below, the "showing" note takes the last row's place instead, and
        // only when there is more to see.
        const float rowStep = scaleF(20);
        const bool result = !totals.empty();
        float listBottom = result ? (float)ch - scaleF(95) : (float)ch - scaleF(76);
        int waiting = 0;
        for (int i = craftSourceScroll_; i < bp.srcCount; i++) {
            if (craftSourceSystem_.empty() ||
                std::string(CRAFT_SOURCES[bp.srcFirst + i].system).find(craftSourceSystem_) != std::string::npos) {
                waiting++;
            }
        }
        const int room = (std::max)(0, (int)((listBottom - sy2) / rowStep));
        const bool more = craftSourceScroll_ > 0 || waiting > room;
        if (more && result) listBottom -= rowStep;
        int lastShown = craftSourceScroll_;
        for (int i = craftSourceScroll_; i < bp.srcCount; i++) {
            if (sy2 + rowStep > listBottom) break;
            const CraftSource& src = CRAFT_SOURCES[bp.srcFirst + i];
            if (!craftSourceSystem_.empty() &&
                std::string(src.system).find(craftSourceSystem_) == std::string::npos) {
                continue;
            }
            lastShown = i;
            const bool openRow = (craftSourceOpen_ == i);
            Gdiplus::RectF band(M, sy2 - scaleF(2), (float)cw - 2 * M, rowStep);
            if (openRow) selectionFrame(g, band, radius);
            else if (isHot(hoverCraft_, band)) fillRoundRect(g, band, radius, COL_CARD_HI);
            craftHits_.push_back({band, 12, i});
            g.DrawString(contractTitle(src).c_str(), -1, &rowFont, Gdiplus::PointF(rowLeft, sy2),
                         openRow ? &accentBrush : &textBrush);
            Gdiplus::RectF measured;
            g.MeasureString(contractTitle(src).c_str(), -1, &rowFont, Gdiplus::PointF(0, 0), &measured);
            // Only a figure the game actually rolls. Every reward pool in
            // this build is evenly weighted and hands out something you do
            // not own yet, so a per-blueprint percentage would be made up;
            // what is real is the contract's own chance (rare) and how many
            // blueprints share its pool.
            float noteEnd = rowRight;
            {
                std::wstring note;
                if (src.chance && src.chance < 100) {
                    note = std::to_wstring(src.chance) + tr(L" % chance");
                } else if (src.poolSize > 1) {
                    note = tr(L"1 of ") + std::to_wstring(src.poolSize);
                }
                if (!note.empty()) {
                    Gdiplus::SolidBrush* brush = (src.chance && src.chance < 100)
                                                     ? &accentBrush : &faintBrush;
                    Gdiplus::RectF r(rowLeft, sy2 + scaleF(3), rowRight - rowLeft, scaleF(18));
                    g.DrawString(note.c_str(), -1, &subFont, r, &rightAlign, brush);
                    Gdiplus::RectF nw;
                    g.MeasureString(note.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &nw);
                    noteEnd = rowRight - nw.Width - scaleF(12);
                }
            }
            // ...and who, where and for whom, stopped short of that figure
            // rather than run under it
            std::wstring note;
            if (src.faction[0]) note += toW(src.faction);
            if (src.system[0]) note += (note.empty() ? L"" : L"  \u00B7  ") + toW(src.system);
            if (src.type[0]) note += (note.empty() ? L"" : L"  \u00B7  ") + toW(src.type);
            if (src.standing[0]) note += (note.empty() ? L"" : L"  \u00B7  ") + toW(src.standing);
            const float noteX = rowLeft + scaleF(8) + measured.Width;
            if (noteEnd - noteX > scaleF(24)) {
                Gdiplus::StringFormat oneLine;
                oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
                g.DrawString(note.c_str(), -1, &subFont,
                             Gdiplus::RectF(noteX, sy2 + scaleF(3), noteEnd - noteX, scaleF(16)), &oneLine, &dimBrush);
            }
            sy2 += rowStep;
            // The clicked row is lit and the card over the recipe holds the lot;
            // unfolding it in place would draw the briefing over the rows below.
        }
        if (more) {
            std::wstring text = tr(L"Showing ") + std::to_wstring(craftSourceScroll_ + 1) + L"\u2013" +
                                std::to_wstring(lastShown + 1) + tr(L" of ") +
                                std::to_wstring(bp.srcCount) + tr(L"  \u00B7  Scroll with mouse wheel");
            Gdiplus::RectF r(rowLeft, result ? sy2 + scaleF(2) : (float)ch - scaleF(72), rowRight - rowLeft,
                             scaleF(14));
            g.DrawString(text.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
        }
    }

    // ---- what the whole thing comes out at ----
    if (!totals.empty()) {
        // Room for two lines: a recipe can reach four or five different
        // values, and on one line the last of them runs off the right-hand
        // edge of the window.
        const float rowH = scaleF(19);
        const float ty = (float)ch - scaleF(68) - rowH;
        hairline(g, M, ty - scaleF(8), (float)cw - M);
        g.DrawString(tr(L"RESULT"), -1, &tinyFont, Gdiplus::PointF(M, ty + scaleF(1)), &faintBrush);
        const float tLeft = M + scaleF(64);
        const float tRight = (float)cw - M;
        float tx = tLeft;
        float tyRow = ty;
        // (the item's quality as one number stands beside its name)
        for (const auto& [stat, change] : totals) {
            const std::wstring line = namedChange(stat, change, L" ");
            Gdiplus::RectF w;
            g.MeasureString(line.c_str(), -1, &statFont, Gdiplus::PointF(0, 0), &w);
            if (tx > tLeft && tx + w.Width + scaleF(70) > tRight) {
                tx = tLeft;
                tyRow += rowH;
            }
            g.DrawString(line.c_str(), -1, &statFont, Gdiplus::PointF(tx, tyRow - scaleF(3)), &textBrush);
            const std::wstring off = change.stock() ? std::wstring(tr(L"  stock")) : L"  " + offStockText(change);
            g.DrawString(off.c_str(), -1, &statFont, Gdiplus::PointF(tx + w.Width, tyRow - scaleF(3)),
                         changeBrush(change));
            Gdiplus::RectF pw;
            g.MeasureString(off.c_str(), -1, &statFont, Gdiplus::PointF(0, 0), &pw);
            tx += w.Width + pw.Width + scaleF(24);
        }
    }

    // The contract card lies over the recipe, so it is drawn last
    if (!craftCardApart_ && craftSourceOpen_ >= 0 && craftSourceOpen_ < bp.srcCount) {
        paintContractCard(g, cw, ch, CRAFT_SOURCES[bp.srcFirst + craftSourceOpen_]);
    }

    const float fy = (float)ch - scaleF(24);
    hairline(g, M, fy - scaleF(10), (float)cw - M);
    g.DrawString(tr(L"Quality: Drag, click a comb tooth or use the arrow keys  \u00B7  Material "
                 L"\u2192 Mining locations  \u00B7  Contract \u2192 Contract card  \u00B7  Esc: Back"),
                 -1, &subFont, Gdiplus::PointF(M, fy), &faintBrush);
    Gdiplus::RectF fr(M, fy, (float)cw - 2 * M, scaleF(16));
    std::wstring src = tr(L"Game data  \u00B7  ") + toW(CRAFT_DATA_VERSION);
    g.DrawString(src.c_str(), -1, &subFont, fr, &rightAlign, &faintBrush);

    // The quality's calculation lies over everything, so it is drawn last
    if (craftQualityInfo_ && qualityAnchor.Width > 0) paintQualityInfo(g, cw, qualityAnchor);
}

// How the quality beside the name is worked out, for the recipe as its
// sliders stand: what each slot counts and for which of its values, the sum,
// and where the grades begin. It lies over the recipe under the pill; any
// click closes it, as Esc does.
void MinerGUI::paintQualityInfo(Gdiplus::Graphics& g, int cw, const Gdiplus::RectF& anchor) {
    if (craftOpen_ < 0) return;
    const CraftBlueprint& bp = CRAFT_BLUEPRINTS[craftOpen_];
    CraftSlotCount counts[CRAFT_MAX_SLOTS];
    if (bp.count > CRAFT_MAX_SLOTS || !craftSlotCounts(bp, counts)) return;
    const int avg = craftAverageQuality(bp, craftQuality_, CRAFT_MAX_SLOTS);
    if (avg < 0) return;

    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font slotFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    // lines broken by fitLines: drawn in a box without NoWrap and trimming
    Gdiplus::StringFormat wrapped;

    // a count as it reads: whole where it is whole, else to a tenth
    const auto countText = [](double v) {
        std::wostringstream s;
        if (std::abs(v - std::round(v)) < 0.05) s << std::lround(v);
        else s << std::fixed << std::setprecision(1) << v;
        return s.str();
    };
    const auto width = [&](const std::wstring& s, const Gdiplus::Font& font) {
        Gdiplus::RectF w;
        g.MeasureString(s.c_str(), -1, &font, Gdiplus::PointF(0, 0), &w);
        return w.Width;
    };

    // One row per slot: what it is, its quality, what it counts and for what
    struct Row { std::wstring slot, material, quality, count, values; bool counts; };
    std::vector<Row> rows;
    std::wstring sum;   // "965 x 3 + 958 x 3 + ...", the slots that count
    double total = 0.0;
    for (int s = 0; s < bp.count; s++) {
        const CraftSlot& slot = CRAFT_SLOTS[bp.first + s];
        Row r;
        r.slot = slot.slot >= 0 ? toW(CRAFT_SLOT_NAMES[slot.slot]) : tr(L"Slot ") + std::to_wstring(s + 1);
        r.material = toW(CRAFT_MATERIALS[slot.material].name);
        r.quality = std::to_wstring(craftQuality_[s]);
        r.count = countText(counts[s].total);
        r.counts = counts[s].total > 0;
        // its values in the order the game lists them, each once
        bool listed[CRAFT_STAT_COUNT] = {};
        for (int k = 0; k < slot.effCount; k++) {
            const CraftEffect& e = CRAFT_EFFECTS[slot.effFirst + k];
            if (!effectMovesStat(e) || listed[e.stat]) continue;
            listed[e.stat] = true;
            if (!r.values.empty()) r.values += L"  \u00B7  ";
            r.values += toW(CRAFT_STAT_NAMES[e.stat]) + L" " + countText(counts[s].share[e.stat]);
        }
        if (r.values.empty()) r.values = tr(L"Moves nothing");
        if (r.counts) {
            if (!sum.empty()) sum += L" + ";
            sum += r.quality + L" \u00D7 " + r.count;
            total += counts[s].total;
        }
        rows.push_back(r);
    }

    const float M = (float)scale(MARGIN);
    const float pad = scaleF(16), colGap = scaleF(20);
    const float boxW = (float)cw - 2 * M, innerW = boxW - 2 * pad;
    const std::wstring title = tr(L"HOW THE QUALITY IS CALCULATED");
    // Why a value weighs what it does, in the game's terms, then the numbers
    const std::wstring why = tr(L"The values an item is made for weigh more than the others. On armor, damage "
                             L"mitigation weighs more than temperature insulation. On a weapon, damage and fire "
                             L"rate weigh more than recoil. On a ship component, what it is fitted for weighs more "
                             L"than its Integrity: strength on a shield, speed and fuel consumption on a quantum "
                             L"drive.");
    const std::wstring how = tr(L"Main values weigh 3, secondary values 2, all others 1. If several slots move the "
                             L"same value, they share its weight by how much each one moves it. The quality is the "
                             L"average of the slots' qualities, each slot counted by its weight.");
    const Fitted whyFit = fitLines(g, why, textFont, innerW);
    const Fitted howFit = fitLines(g, how, textFont, innerW);
    // the columns, as wide as their widest entry
    const std::wstring heads[5] = {tr(L"SLOT"), tr(L"MATERIAL"), tr(L"QUALITY"), tr(L"WEIGHT"), tr(L"VALUES")};
    float colW[4] = {width(heads[0], labelFont), width(heads[1], labelFont), width(heads[2], labelFont),
                     width(heads[3], labelFont)};
    for (const Row& r : rows) {
        colW[0] = (std::max)(colW[0], width(r.slot, slotFont));
        colW[1] = (std::max)(colW[1], width(r.material, textFont));
        colW[2] = (std::max)(colW[2], width(r.quality, numFont));
        colW[3] = (std::max)(colW[3], width(r.count, numFont));
    }
    float colX[5];
    colX[0] = M + pad;
    for (int c = 1; c < 5; c++) colX[c] = colX[c - 1] + colW[c - 1] + colGap;
    const float valuesW = (std::max)(scaleF(80), M + boxW - pad - colX[4]);
    std::vector<Fitted> valueFits;
    for (const Row& r : rows) valueFits.push_back(fitLines(g, r.values, textFont, valuesW));

    // the height first, then the drawing on the same steps
    const float titleH = scaleF(16), lineH = scaleF(17), headH = scaleF(18), rowH = scaleF(24);
    const float paraGap = scaleF(7);
    const float textH = lineH + whyFit.more + paraGap + lineH + howFit.more;
    float h = pad + titleH + scaleF(4) + textH + scaleF(12) + headH;
    for (const Fitted& v : valueFits) h += rowH + v.more;
    h += scaleF(10) + scaleF(12) + rowH + lineH + pad;
    // under the pill, and below the line under the name
    const Gdiplus::RectF box(M, (std::max)(anchor.GetBottom() + scaleF(8), (float)scale(58)), boxW, h);
    dropShadow(g, box, scaleF(R_CARD), scaleF(12));
    fillRoundRect(g, box, scaleF(R_CARD), COL_CARD_HI);

    float y = box.Y + pad;
    g.DrawString(title.c_str(), -1, &labelFont, Gdiplus::PointF(colX[0], y), &faintBrush);
    y += titleH + scaleF(4);
    g.DrawString(whyFit.text.c_str(), -1, &textFont,
                 Gdiplus::RectF(colX[0], y, innerW + scaleF(4), lineH + whyFit.more + scaleF(4)), &wrapped,
                 &dimBrush);
    y += lineH + whyFit.more + paraGap;
    g.DrawString(howFit.text.c_str(), -1, &textFont,
                 Gdiplus::RectF(colX[0], y, innerW + scaleF(4), lineH + howFit.more + scaleF(4)), &wrapped,
                 &dimBrush);
    y += lineH + howFit.more + scaleF(12);
    for (int c = 0; c < 5; c++) {
        g.DrawString(heads[c].c_str(), -1, &labelFont, Gdiplus::PointF(colX[c], y), &faintBrush);
    }
    y += headH;
    for (size_t i = 0; i < rows.size(); i++) {
        const Row& r = rows[i];
        // one baseline for the row's three faces, each top on a whole pixel
        const float base = std::round(y + scaleF(3) + fontAscent(slotFont));
        const float slotTop = std::round(base - fontAscent(slotFont));
        const float textTop = std::round(base - fontAscent(textFont));
        const float numTop = std::round(base - fontAscent(numFont));
        g.DrawString(r.slot.c_str(), -1, &slotFont, Gdiplus::PointF(colX[0], slotTop), &textBrush);
        g.DrawString(r.material.c_str(), -1, &textFont, Gdiplus::PointF(colX[1], textTop), &dimBrush);
        g.DrawString(r.quality.c_str(), -1, &numFont, Gdiplus::PointF(colX[2], numTop),
                     r.counts ? &textBrush : &faintBrush);
        g.DrawString(r.count.c_str(), -1, &numFont, Gdiplus::PointF(colX[3], numTop),
                     r.counts ? &accentBrush : &faintBrush);
        g.DrawString(valueFits[i].text.c_str(), -1, &textFont,
                     Gdiplus::RectF(colX[4], textTop, valuesW + scaleF(4),
                                    rowH + valueFits[i].more),
                     &wrapped, r.counts ? &dimBrush : &faintBrush);
        y += rowH + valueFits[i].more;
    }
    y += scaleF(10);
    hairline(g, colX[0], y, M + boxW - pad);
    y += scaleF(12);
    {
        // the sum, and what it comes to
        const std::wstring left = L"(" + sum + L") / " + countText(total) + L" =";
        const std::wstring result = std::to_wstring(avg) + L" \u00B7 " + (wchar_t)craftQualityGrade(avg);
        const float base = std::round(y + scaleF(3) + fontAscent(numFont));
        g.DrawString(left.c_str(), -1, &textFont, Gdiplus::PointF(colX[0], std::round(base - fontAscent(textFont))),
                     &dimBrush);
        // where the "=" ends: a measured line runs 3 % and a third of an em
        // wider than its letters
        const float em = scaleF(Type::BODY);
        const float leftEnd = colX[0] + em / 6.0f + (width(left, textFont) - em / 3.0f) / 1.03f;
        g.DrawString(result.c_str(), -1, &numFont,
                     Gdiplus::PointF(leftEnd + scaleF(5) - em / 6.0f, std::round(base - fontAscent(numFont))),
                     &accentBrush);
    }
    y += rowH;
    {
        // where the grades begin, the one reached in amber
        const wchar_t* bands[7] = {tr(L"S from 950"), tr(L"A from 900"), tr(L"B from 800"), tr(L"C from 700"),
                                   tr(L"D from 600"), tr(L"E from 400"), tr(L"F below 400")};
        const wchar_t grade = (wchar_t)craftQualityGrade(avg);
        float gx = colX[0];
        for (int i = 0; i < 7; i++) {
            if (i) {
                g.DrawString(L"\u00B7", -1, &smallFont, Gdiplus::PointF(gx + scaleF(3), y), &faintBrush);
                gx += width(L"\u00B7", smallFont) + scaleF(6);
            }
            g.DrawString(bands[i], -1, &smallFont, Gdiplus::PointF(gx, y), bands[i][0] == grade ? &accentBrush : &faintBrush);
            gx += width(bands[i], smallFont);
        }
    }
}

// Within `reach` of a mark, the mark. The ends and 500 are the numbers
// people aim for and a one-pixel target is not aimable; the nearest wins,
// so the two cannot fight over a quality between them.
int MinerGUI::magnetQuality(int quality, int qMin, int qMax, int reach) {
    const int marks[3] = {qMin, CRAFT_QUALITY_BASE, qMax};
    int nearest = quality, best = reach + 1;
    for (int m : marks) {
        if (m < qMin || m > qMax) continue;
        const int away = std::abs(quality - m);
        if (away <= reach && away < best) { best = away; nearest = m; }
    }
    return nearest;
}

// Five at a time, twenty-five with shift - and a step never crosses a
// mark, it stops on it, so 500 is reachable from 498; the press after
// carries on past.
int MinerGUI::stepQuality(int quality, int qMin, int qMax, bool up, bool big) {
    const int next = quality + (up ? 1 : -1) * (big ? 25 : 5);
    const int marks[3] = {qMin, CRAFT_QUALITY_BASE, qMax};
    int landing = next;
    for (int mk : marks) {
        if (mk < qMin || mk > qMax) continue;
        if (up ? (quality < mk && mk < landing) : (quality > mk && mk > landing)) landing = mk;
    }
    return std::clamp(landing, qMin, qMax);
}

}  // namespace SCMiner
