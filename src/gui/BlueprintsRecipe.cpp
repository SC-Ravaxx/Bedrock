// One recipe in the Blueprints window: the contract card, its slots with a
// quality slider each and what they move, and the quality info card.
#include "Cockpit.h"
#include "Lang.h"

namespace SCMiner {

namespace K = cockpit;

namespace {

// The recipe page, px at 100 %, read off the approved sheet (blueprint_entwurf, column B)
constexpr float RECIPE_TOP = 120.0f;    // the RESULT panel, under the head and the presets
constexpr float RESULT_H = 68.0f;       // ...with one row of values
constexpr float RESULT_ROW = 30.0f;     // ...and each further row
constexpr float RESULT_GAP = 24.0f;     // between RESULT, the slots and DROPPED BY
constexpr float SLOT_H = 122.0f;        // a slot that moves one value
constexpr float VALUE_STEP = 28.0f;     // each further value
constexpr float SLIDER_MID = 82.0f;     // the slider's middle in a slot of one value
constexpr float SLOT_GAP = 12.0f;
constexpr float DROP_ABOVE = 3.0f;      // DROPPED BY: over its first row ...
constexpr float DROP_BELOW = 10.0f;     // ...and under its last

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

// Better green, worse red; as stock, or neither way round, dim
Gdiplus::Color changeColour(const ValueChange& change) {
    if (change.stock() || change.better > 1) return COL_TEXT_DIM;
    return change.improves() ? COL_GREEN : COL_RED;
}

// Every value the recipe's first `slots` move, at the qualities chosen
std::map<int, ValueChange> craftTotals(const CraftBlueprint& bp, const int* quality, int slots) {
    std::map<int, ValueChange> totals;
    for (int s = 0; s < slots; s++) {
        const CraftSlot& slot = CRAFT_SLOTS[bp.first + s];
        const int qMin = (std::max)(1, (int)slot.minQuality);
        for (int k = 0; k < slot.effCount; k++) {
            const CraftEffect& e = CRAFT_EFFECTS[slot.effFirst + k];
            if (e.stat < 0 || !effectMovesStat(e)) continue;
            totals[e.stat].add(e, std::clamp(quality[s], qMin, (std::max)(qMin + 1, (int)CRAFT_QUALITY_MAX)));
        }
    }
    return totals;
}

// Where each value stands in RESULT: {left, row} from the panel's content.
// Each keeps the room of the widest figure, so nothing moves while a slider
// is dragged
std::vector<std::pair<float, int>> resultPlaces(Gdiplus::Graphics& g, float px, const std::vector<int>& stats,
                                                float room) {
    std::vector<std::pair<float, int>> places;
    float at = 0.0f;
    int row = 0;
    for (int stat : stats) {
        const float wide = K::keyValueWidth(g, px, L"+00.00 %", toW(CRAFT_STAT_NAMES[stat]));
        if (at > 0.0f && at + wide > room) {
            at = 0.0f;
            row++;
        }
        places.push_back({at, row});
        at += wide + 32.0f * px;
    }
    return places;
}

// What the whole thing comes out at. Gives back the panel's height
float drawCraftResult(Gdiplus::Graphics& g, float px, float x, float y, float w,
                      const std::map<int, ValueChange>& totals) {
    std::vector<int> stats;
    for (const auto& [stat, change] : totals) stats.push_back(stat);
    const auto places = resultPlaces(g, px, stats, w - 32.0f * px);
    const float high = (RESULT_H + (float)places.back().second * RESULT_ROW) * px;
    K::panel(g, px, x, y, w, high);
    K::panelHead(g, px, x, y, w, K::Icon::Check, tr(L"RESULT"));
    for (size_t i = 0; i < stats.size(); i++) {
        const ValueChange& change = totals.at(stats[i]);
        const std::wstring off = change.stock() ? std::wstring(tr(L"Stock")) : offStockText(change);
        K::keyValue(g, px, x + 16.0f * px + places[i].first,
                    y + (55.0f + (float)places[i].second * RESULT_ROW) * px, off, toW(CRAFT_STAT_NAMES[stats[i]]),
                    changeColour(change));
    }
    return high;
}

// The line under the name: the type, what the bench calls it as chips, how
// long it takes and how it is come by
void drawCraftTypeLine(Gdiplus::Graphics& g, float px, float x, float base, float right, const CraftBlueprint& bp) {
    float at = K::text(g, px, x, base, toW(CRAFT_TYPES[bp.type]), K::Style::Small, COL_TEXT_DIM) + 10.0f * px;
    std::vector<std::wstring> chips;
    if (bp.size >= 0) {
        chips.push_back(MinerGUI::craftWords(tr(L"  \u00B7  Size ")) + L" " + std::to_wstring(bp.size));
    }
    if (bp.grade) {
        chips.push_back(MinerGUI::craftWords(tr(L"  \u00B7  Grade ")) + L" " + std::wstring(1, (wchar_t)bp.grade));
    }
    if (bp.itemClass >= 0) chips.push_back(toW(CRAFT_CLASSES[bp.itemClass]));
    if (bp.maker && bp.maker[0]) chips.push_back(toW(bp.maker));
    for (const std::wstring& word : chips) at = K::chip(g, px, at, base, word).GetRight() + 6.0f * px;
    at += 10.0f * px;

    std::wstring time;
    if (bp.seconds >= 3600) time = std::to_wstring(bp.seconds / 3600) + tr(L" h ") +
                                   std::to_wstring((bp.seconds % 3600) / 60) + tr(L" min");
    else if (bp.seconds >= 60) time = std::to_wstring(bp.seconds / 60) + tr(L" min");
    else time = std::to_wstring(bp.seconds) + tr(L" s");
    at = K::iconValue(g, px, at, base, K::Icon::Hourglass, time) + 16.0f * px;

    std::wstring how;
    K::Icon mark = K::Icon::Document;
    Gdiplus::Color ink = COL_TEXT_DIM;
    if (bp.knownFromStart) {
        how = MinerGUI::craftWords(tr(L"  \u00B7  Known from start"));
        mark = K::Icon::Check;
        ink = COL_GREEN;
    } else if (bp.missions) {
        how = bp.missions == 1 ? std::wstring(tr(L"1 contract"))
                               : fill(tr(L"{0} contracts"), {std::to_wstring(bp.missions)});
    } else {
        how = MinerGUI::craftWords(tr(L"  \u00B7  No known contract reward"));
    }
    how = K::cut(g, px, how, K::Style::Small, right - at - 19.0f * px);
    K::iconValue(g, px, at, base, mark, how, ink);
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
    const float px = scaleF(1.0f);

    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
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
    craftHint_.clear();

    // Back
    {
        const Gdiplus::RectF back = K::button(g, px, M + scaleF(72), scaleF(24), tr(L"\u2039  Back"),
                                              {.w = scaleF(72), .hover = hoverCraft_});
        craftHits_.push_back({back, 4, 0});
    }

    // Where the buttons on the right begin: the name stops short of them
    float headRight = (float)cw - M;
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
    const Gdiplus::RectF qualityAnchor = drawCraftName(g, headRight);
    drawCraftTypeLine(g, px, M + scaleF(88), scaleF(61), (float)cw - M, bp);
    drawCraftPresets(g, M, scaleF(90));

    // ---- what the whole thing comes out at, then the slots that make it
    float y = scaleF(RECIPE_TOP);
    const std::map<int, ValueChange> totals =
        craftTotals(bp, craftQuality_, (std::min)((int)bp.count, CRAFT_MAX_SLOTS));
    if (!totals.empty()) {
        y += drawCraftResult(g, px, M, y, (float)cw - 2 * M, totals) + scaleF(RESULT_GAP);
    }
    for (int s = 0; s < bp.count && s < CRAFT_MAX_SLOTS; s++) {
        const float high = scaleF(craftSlotHeight((int)CRAFT_SLOTS[bp.first + s].effCount));
        if (y + high > (float)ch - scaleF(40)) break;
        drawCraftSlot(g, s, M, y, (float)cw - 2 * M);
        y += high + scaleF(SLOT_GAP);
    }
    if (bp.srcCount) drawCraftDropped(g, M, y - scaleF(SLOT_GAP) + scaleF(RESULT_GAP), (float)cw - 2 * M, ch);

    // The contract card lies over the recipe, so it is drawn last
    if (!craftCardApart_ && craftSourceOpen_ >= 0 && craftSourceOpen_ < bp.srcCount) {
        paintContractCard(g, cw, ch, CRAFT_SOURCES[bp.srcFirst + craftSourceOpen_]);
    }

    const float fy = (float)ch - scaleF(24);
    hairline(g, M, fy - scaleF(10), (float)cw - M);
    g.DrawString(tr(L"Esc: Back"), -1, &subFont, Gdiplus::PointF(M, fy), &faintBrush);
    Gdiplus::RectF fr(M, fy, (float)cw - 2 * M, scaleF(16));
    std::wstring src = tr(L"Game data  \u00B7  ") + toW(CRAFT_DATA_VERSION);
    g.DrawString(src.c_str(), -1, &subFont, fr, &rightAlign, &faintBrush);

    // what the pointer asks about, then the quality's calculation over all
    if (!craftHint_.empty() && craftSourceOpen_ < 0 && !craftQualityInfo_) {
        drawCraftHintCard(g, craftHintAt_, craftHint_, cw, ch);
    }
    if (craftQualityInfo_ && qualityAnchor.Width > 0) paintQualityInfo(g, cw, qualityAnchor);
}

// The name, and after it the quality the item comes out at (CraftQuality.h):
// a ring with its grade, the number, and the i that unfolds how it is worked
// out. A name too long for all of it ends in an ellipsis.
Gdiplus::RectF MinerGUI::drawCraftName(Gdiplus::Graphics& g, float headRight) {
    const CraftBlueprint& bp = CRAFT_BLUEPRINTS[craftOpen_];
    const float px = scaleF(1.0f), M = (float)scale(MARGIN);
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    const float titleEm = scaleF(Type::TITLE), x0 = M + scaleF(84);
    // How far a text's letters run: GDI+ measures a line 3 % wider than it
    // draws it, plus a sixth of an em on each side
    const auto advance = [&](const std::wstring& s) {
        Gdiplus::RectF box;
        g.MeasureString(s.c_str(), -1, &markFont, Gdiplus::PointF(0, 0), &box);
        return std::max(0.0f, (box.Width - titleEm / 3.0f) / 1.03f);
    };
    const int avg = craftAverageQuality(bp, craftQuality_, CRAFT_MAX_SLOTS);
    const std::wstring number = avg >= 0 ? std::to_wstring(avg) : std::wstring(), unit = tr(L"QUALITY");
    const float ringR = scaleF(18), between = scaleF(12), infoS = scaleF(24), infoGap = scaleF(8);
    const float figures = avg >= 0 ? K::keyValueWidth(g, px, number, unit) : 0.0f;
    const float badge = avg >= 0 ? between + 2 * ringR + between + figures + infoGap + infoS : 0.0f;
    const auto inkRight = [&](const std::wstring& s) { return x0 + titleEm / 6.0f + advance(s); };
    const float nameLimit = headRight - scaleF(12) - badge;
    std::wstring name = toW(bp.name);
    if (inkRight(name) > nameLimit) {
        while (name.size() > 1 && inkRight(name + L"\u2026") > nameLimit) name.pop_back();
        while (name.size() > 1 && name.back() == L' ') name.pop_back();
        name += L"\u2026";
    }
    g.DrawString(name.c_str(), -1, &markFont, Gdiplus::PointF(x0, (float)scale(9)), &textBrush);
    if (avg < 0) return Gdiplus::RectF();

    const float cx = std::round(inkRight(name) + between + ringR), cy = scaleF(25);
    K::ring(g, px, cx, cy, avg / 1000.0, std::wstring(1, (wchar_t)craftQualityGrade(avg)));
    const float after = K::keyValue(g, px, cx + ringR + between, scaleF(34), number, unit);
    const Gdiplus::RectF info(after + infoGap, cy - infoS / 2, infoS, infoS);
    const Gdiplus::RectF anchor(cx - ringR, cy - ringR, info.GetRight() - (cx - ringR), 2 * ringR);
    // Drawn as strokes: as a glyph the i sits a pixel off the middle
    const bool lit = craftQualityInfo_ || isHot(hoverCraft_, anchor);
    Gdiplus::SolidBrush face(tint(COL_ACCENT, lit ? 62 : 34));
    Gdiplus::SolidBrush accent(COL_ACCENT);
    g.FillEllipse(&face, info);
    const float ix = info.X + infoS / 2.0f, iy = info.Y + infoS / 2.0f, dot = scaleF(1.5f);
    g.FillEllipse(&accent, ix - dot, iy - scaleF(5.5f) - dot, 2 * dot, 2 * dot);
    Gdiplus::Pen stem(COL_ACCENT, scaleF(2.2f));
    g.DrawLine(&stem, ix, iy - scaleF(2.0f), ix, iy + scaleF(6.0f));
    craftHits_.push_back({anchor, 37, 0});
    return anchor;
}

// "QUALITY", the four presets the bench offers, and Free or Snap
void MinerGUI::drawCraftPresets(Gdiplus::Graphics& g, float x, float mid) {
    const float px = scaleF(1.0f);
    K::text(g, px, x, std::round(mid + 3.5f * px), K::caps(tr(L"QUALITY")), K::Style::Label, COL_TEXT_FAINT);
    const wchar_t* labels[4] = {tr(L"Min"), tr(L"Base"), L"50 %", tr(L"Max")};
    float left = x + scaleF(64);
    for (int i = 0; i < 4; i++) {
        const Gdiplus::RectF b = K::button(g, px, left + scaleF(58), mid, labels[i],
                                           {.w = scaleF(58), .hover = hoverCraft_});
        craftHits_.push_back({b, 5, i});
        left += scaleF(62);
    }
    // Free or snapped. A mined rock carries one of eight quality values per
    // material, so a free slider shows numbers no rock in the game has
    const K::SegmentPlaces modes = K::segmented(g, px, left + scaleF(14), mid, {tr(L"Free"), tr(L"Snap")},
                                                {.on = {craftSnap_ ? 1 : 0}, .hover = hoverCraft_});
    for (int i = 0; i < (int)modes.segments.size(); i++) craftHits_.push_back({modes.segments[(size_t)i], 11, i});
}

// A slot's panel: its height by the number of values the slot moves
float MinerGUI::craftSlotHeight(int values) {
    return SLOT_H + (float)((std::max)(1, values) - 1) * VALUE_STEP;
}

// One slot: the material and where it is mined, what it does to the item,
// and its quality slider with the comb of mined qualities
void MinerGUI::drawCraftSlot(Gdiplus::Graphics& g, int s, float x, float y, float w) {
    const CraftBlueprint& bp = CRAFT_BLUEPRINTS[craftOpen_];
    const CraftSlot& slot = CRAFT_SLOTS[bp.first + s];
    const CraftMaterial& mat = CRAFT_MATERIALS[slot.material];
    const float px = scaleF(1.0f);
    const float inner = x + w - scaleF(16);

    K::panel(g, px, x, y, w, scaleF(craftSlotHeight((int)slot.effCount)));
    std::wstringstream amount;
    if (slot.scu > 0) amount << std::fixed << std::setprecision(slot.scu < 1.0f ? 2 : 1) << slot.scu << tr(L" SCU");
    else amount << L"\u00D7" << slot.units;
    if (slot.minQuality > 1) amount << tr(L"   Min quality ") << slot.minQuality;
    K::panelHead(g, px, x, y, w, K::Icon::Cube,
                 slot.slot >= 0 ? toW(CRAFT_SLOT_NAMES[slot.slot]) : std::wstring(tr(L"Slot")),
                 {.right = amount.str()});

    // The material, underlined because it can be clicked: where do I get it
    const float base = y + scaleF(50);
    const Gdiplus::Color own = getMineralColor(mat.name);
    Gdiplus::SolidBrush dot(own);
    g.FillEllipse(&dot, x + scaleF(16), base - scaleF(9), scaleF(9), scaleF(9));
    const std::wstring name = toW(mat.name);
    const float nameX = x + scaleF(31);
    const Gdiplus::RectF matHit(x + scaleF(12), base - scaleF(16),
                                nameX - x - scaleF(8) + K::textWidth(g, px, name, K::Style::Strong), scaleF(24));
    const bool matHot = isHot(hoverCraft_, matHit);
    const float nameEnd = K::text(g, px, nameX, base, name, K::Style::Strong, matHot ? COL_ACCENT : COL_TEXT);
    Gdiplus::Pen underline(Gdiplus::Color(120, own.GetR(), own.GetG(), own.GetB()), 1.0f);
    g.DrawLine(&underline, nameX, base + scaleF(3), nameEnd, base + scaleF(3));
    craftHits_.push_back({matHit, 3, slot.material});
    if (matHot) askCraftHint(matHit, tr(L"Mining locations"));

    // ---- what that does to the item: a line for every value the slot moves
    const int qMin = (std::max)(1, (int)slot.minQuality);
    const int qMax = (std::max)(qMin + 1, (int)CRAFT_QUALITY_MAX);
    const int quality = std::clamp(craftQuality_[s], qMin, qMax);
    craftQuality_[s] = quality;
    bool moves = (slot.effCount == 0);
    float valuesLeft = inner;   // where the widest of them starts
    for (int k = 0; k < (std::max)(1, (int)slot.effCount); k++) {
        const float line = base + (float)k * scaleF(VALUE_STEP);
        if (slot.effCount == 0) {
            const std::wstring why = tr(L"No stat on this slot - Material and amount only");
            valuesLeft = K::text(g, px, inner, line, why, K::Style::Small, COL_TEXT_FAINT, K::Align::Right);
            continue;
        }
        const CraftEffect& eff = CRAFT_EFFECTS[slot.effFirst + k];
        if (eff.stat < 0) continue;
        const std::wstring stat = toW(CRAFT_STAT_NAMES[eff.stat]);
        float left;
        if (!effectMovesStat(eff)) {
            // Named, but flat: showing a factor here would be a lie
            const std::wstring why = effectLeftEmpty(eff)    ? tr(L"Quality effect not defined in game files")
                                     : effectDataBroken(eff) ? tr(L"Game data out of range")
                                                             : tr(L"Any quality accepted");
            left = K::text(g, px, inner, line, why, K::Style::Small, COL_TEXT_FAINT, K::Align::Right);
            left = K::text(g, px, left - scaleF(10), line, K::caps(stat), K::Style::Unit, COL_TEXT_DIM,
                           K::Align::Right);
        } else {
            moves = true;
            ValueChange change;
            change.add(eff, quality);
            const std::wstring off = change.stock() ? std::wstring(tr(L"Stock")) : offStockText(change);
            left = K::keyValue(g, px, inner, line, off, stat, changeColour(change), K::Align::Right);
        }
        valuesLeft = (std::min)(valuesLeft, left);
    }

    drawCraftPlaces(g, mat, (std::max)(x + scaleF(154), nameEnd + scaleF(20)), base, valuesLeft - scaleF(16), s);

    // ---- the slider, under the last of the values
    const float mid = y + scaleF(craftSlotHeight((int)slot.effCount) - (SLOT_H - SLIDER_MID));
    K::text(g, px, x + scaleF(16), std::round(mid + 3.5f * px), K::caps(tr(L"QUALITY")), K::Style::Label,
            COL_TEXT_FAINT);
    const float trackX = x + scaleF(94), trackW = w - scaleF(208);
    const auto along = [&](int q) { return trackX + trackW * float(q - qMin) / float(qMax - qMin); };
    // The stock mark at 500 sits below the track, clear of the knob, and is
    // its own click target: a free slider can hardly be dragged onto it
    if (qMin <= CRAFT_QUALITY_BASE) {
        const float bx = along(CRAFT_QUALITY_BASE);
        const bool atBase = quality == CRAFT_QUALITY_BASE;
        Gdiplus::SolidBrush mark(atBase ? COL_ACCENT : COL_TEXT_FAINT);
        g.FillRectangle(&mark, bx, mid + scaleF(8), scaleF(1), scaleF(7));
        K::text(g, px, bx, mid + scaleF(25), L"500", K::Style::Count, atBase ? COL_TEXT_DIM : COL_TEXT_FAINT,
                K::Align::Centre);
        craftHits_.push_back({Gdiplus::RectF(bx - scaleF(13), mid + scaleF(8), scaleF(28), scaleF(20)), 15,
                              s * 2000 + CRAFT_QUALITY_BASE});
    }
    // qualityFromX reads the track 8 px in from either end of this hit
    const Gdiplus::RectF sliderHit(trackX - scaleF(8), mid - scaleF(10), trackW + scaleF(16), scaleF(20));
    const K::SliderPlaces placed =
        K::slider(g, px, trackX, mid, trackW, double(quality - qMin) / double(qMax - qMin),
                  {.held = craftDrag_ == s, .hover = isHot(hoverCraft_, sliderHit)});
    // a slot that moves nothing: its slider stands back
    if (!moves) {
        Gdiplus::SolidBrush veil(tint(K::panelFace(), 140));
        g.FillRectangle(&veil, placed.track);
    }
    // The comb of the eight qualities this material is really mined at, above
    // the track, and every tooth a click target
    if (mat.bands[0]) {
        for (int i = 0; i < 8; i++) {
            if (!mat.bands[i] || (int)mat.bands[i] < qMin) continue;
            const float bx = along(mat.bands[i]);
            // lit only where the knob really stands: materialBand() names the
            // band a quality falls INTO, whose tooth is its far edge
            const bool on = quality == (int)mat.bands[i];
            Gdiplus::SolidBrush tooth(on ? COL_ACCENT : tint(COL_TEXT, craftSnap_ ? 190 : 85));
            g.FillRectangle(&tooth, bx - scaleF(1), mid - scaleF(on ? 19 : 16), scaleF(2), scaleF(on ? 12 : 9));
            const Gdiplus::RectF hit(bx - scaleF(8), mid - scaleF(20), scaleF(17), scaleF(19));
            craftHits_.push_back({hit, 15, s * 2000 + (int)mat.bands[i]});
            if (isHot(hoverCraft_, hit)) askCraftHint(hit, tr(L"Drag, click a comb tooth or use the arrow keys"));
        }
    }
    craftHits_.push_back({sliderHit, 2, s});

    // ...which of the eight bands that is, the way the bench names it, and
    // the quality itself
    const float figure = std::round(mid + 5.5f * px);
    const int band = materialBand(mat, quality);
    if (band) {
        K::text(g, px, inner - scaleF(60), figure, tr(L"B") + std::to_wstring(band), K::Style::Count,
                COL_TEXT_FAINT, K::Align::Right);
    }
    K::text(g, px, inner, figure, std::to_wstring(quality), K::Style::Number,
            moves ? COL_ACCENT : tint(COL_ACCENT, 150), K::Align::Right);
}

// Where the material comes out of the ground: the best place, and how many
// more stand behind it (the pointer brings them up)
void MinerGUI::drawCraftPlaces(Gdiplus::Graphics& g, const CraftMaterial& mat, float x, float base, float end, int s) {
    const float px = scaleF(1.0f);
    // Ship mining first, then the ROC, then hand mining: the gems are ROC ore
    std::vector<OreLocation> places = locationsFor(mat.locationName, MiningFamily::Ship);
    if (places.empty()) places = locationsFor(mat.locationName, MiningFamily::ROC);
    if (places.empty()) places = locationsFor(mat.locationName, MiningFamily::FPS);
    const auto said = [](const OreLocation& place) {
        std::wstringstream one;
        one << toW(place.location);
        if (shareKnown(place)) {   // (a rock on loose rock has no share)
            one << L" " << std::fixed << std::setprecision(0) << place.chance << L" %";
        }
        return one.str();
    };
    if (places.empty()) {
        K::iconValue(g, px, x, base, K::Icon::Pin, tr(L"No location data"));
        return;
    }
    const std::wstring more =
        places.size() > 1 ? L"+" + std::to_wstring((int)places.size() - 1) + tr(L" more") : std::wstring();
    const float moreW = more.empty() ? 0.0f : scaleF(16) + K::textWidth(g, px, more, K::Style::Small);
    // The first place keeps its share; its note gives way before it does
    const std::wstring first = said(places[0]);
    float at = K::iconValue(g, px, x, base, K::Icon::Pin,
                            K::cut(g, px, first, K::Style::Small, end - moreW - x - scaleF(19)));
    const std::wstring note = toW(places[0].note);
    if (!note.empty()) {
        const std::wstring shown = K::cut(g, px, note, K::Style::Small, end - moreW - at - scaleF(5));
        if (!shown.empty()) at = K::text(g, px, at + scaleF(5), base, shown, K::Style::Small, COL_TEXT_FAINT);
    }
    if (more.empty()) return;
    const Gdiplus::RectF hit(at + scaleF(10), base - scaleF(15), moreW, scaleF(22));
    const bool hot = isHot(hoverCraft_, hit);
    K::text(g, px, at + scaleF(16), base, more, K::Style::Small, hot ? COL_TEXT : COL_TEXT_FAINT);
    craftHits_.push_back({hit, 38, s});
    if (!hot) return;
    // every place with its share and note, two or three to a line when there
    // are too many for one column
    const size_t per = places.size() > 32 ? 3 : places.size() > 16 ? 2 : 1;
    std::wstring all;
    for (size_t i = 0; i < places.size(); i++) {
        if (i) all += i % per ? L"    \u00B7    " : L"\n";
        all += said(places[i]);
        if (places[i].note[0]) all += L"  " + toW(places[i].note);
    }
    askCraftHint(hit, all);
}

// The contracts that hand this blueprint out, grouped by employer. No
// ranking: the game hands out a blueprint you do not own yet, so one
// contract is not "likelier" than another
void MinerGUI::drawCraftDropped(Gdiplus::Graphics& g, float x, float top, float w, int ch) {
    const CraftBlueprint& bp = CRAFT_BLUEPRINTS[craftOpen_];
    const float px = scaleF(1.0f), rowH = scaleF(24), moreH = scaleF(18);
    const float headH = std::round(K::HEAD_H * px) + 1.0f, around = scaleF(DROP_ABOVE + DROP_BELOW);
    const float limit = (float)ch - scaleF(40);
    int room = (int)((limit - top - headH - around) / rowH);
    if (room < 1) return;
    std::vector<int> waiting;   // the rows the system filter leaves, from the scroll on
    int filtered = 0;
    if (craftSourceScroll_ > bp.srcCount - 1) craftSourceScroll_ = bp.srcCount - 1;
    if (craftSourceScroll_ < 0) craftSourceScroll_ = 0;
    for (int i = 0; i < bp.srcCount; i++) {
        if (!craftSourceSystem_.empty() &&
            std::string(CRAFT_SOURCES[bp.srcFirst + i].system).find(craftSourceSystem_) == std::string::npos) {
            continue;
        }
        filtered++;
        if (i >= craftSourceScroll_) waiting.push_back(i);
    }
    const bool more = craftSourceScroll_ > 0 || filtered > room;
    if (more) room = (std::max)(1, (int)((limit - top - headH - around - moreH) / rowH));
    const int shown = (std::min)(room, (int)waiting.size());
    const float high = headH + (float)shown * rowH + (more ? moreH : 0.0f) + around;
    K::panel(g, px, x, top, w, high);

    const std::wstring count = std::to_wstring(bp.srcCount);
    const std::wstring right = bp.employers > 1 ? fill(tr(L"{0} contracts from {1} outfits"),
                                                       {count, std::to_wstring(bp.employers)})
                               : bp.srcCount == 1 ? std::wstring(tr(L"1 contract"))
                                                  : fill(tr(L"{0} contracts"), {count});
    const K::Head head = K::panelHead(g, px, x, top, w, K::Icon::Document, tr(L"DROPPED BY"), {.right = right});

    // Which systems this blueprint can be earned in - offered only when
    // there is something to choose between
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
        systemHits_.assign(1, "");
        std::vector<std::wstring> words{tr(L"all")};
        int on = 0;
        for (const std::string& name : systems) {
            if (craftSourceSystem_ == name) on = (int)words.size();
            words.push_back(toW(name));
            systemHits_.push_back(name);
        }
        const K::SegmentPlaces pills = K::segmented(g, px, head.room.X, top + scaleF(16.5f), words,
                                                    {.on = {on}, .hover = hoverCraft_});
        for (int i = 0; i < (int)pills.segments.size(); i++) {
            craftHits_.push_back({pills.segments[(size_t)i], 13, i});
        }
    }
    // The way over to the planner: it opens on this recipe's name. In the
    // row where there is one contract, else in the head beside the count
    const std::wstring link = tr(L"Find in Grind Planner \u203A");
    const float linkW = K::textWidth(g, px, link, K::Style::Small);
    const bool inRow = bp.srcCount == 1;
    auto drawLink = [&](float xr, float base) {
        const Gdiplus::RectF at(xr - linkW, base - scaleF(12), linkW, scaleF(16));
        K::text(g, px, xr, base, link, K::Style::Small, isHot(hoverCraft_, at) ? COL_ACCENT_HI : COL_ACCENT,
                K::Align::Right);
        craftHits_.push_back({at, 35, craftOpen_});
    };
    if (!inRow) drawLink(head.room.GetRight(), top + scaleF(21));

    float ry = head.content + scaleF(DROP_ABOVE);
    int last = craftSourceScroll_;
    for (int n = 0; n < shown; n++) {
        const int i = waiting[(size_t)n];
        const CraftSource& src = CRAFT_SOURCES[bp.srcFirst + i];
        last = i;
        const bool openRow = craftSourceOpen_ == i;
        const Gdiplus::RectF row(x, ry, w, rowH);
        const bool hot = isHot(hoverCraft_, row);
        if (openRow || hot) {
            K::rowGround(g, px, x, ry, w, rowH, openRow ? K::RowKind::Selected : K::RowKind::Hovered);
        }
        const float base = ry + scaleF(16);
        float end = x + w - scaleF(16);
        if (inRow) {
            drawLink(end, base);
            end -= linkW + scaleF(16);
        }
        // Only a figure the game actually rolls: the contract's own chance
        // (rare) and how many blueprints share its pool
        std::wstring note;
        const bool rare = src.chance && src.chance < 100;
        if (rare) note = std::to_wstring(src.chance) + tr(L" % chance");
        else if (src.poolSize > 1) note = tr(L"1 of ") + std::to_wstring(src.poolSize);
        const float noteW = note.empty() ? 0.0f : K::textWidth(g, px, note, K::Style::Small) + scaleF(10);
        const float left = x + scaleF(16);
        float at = K::text(g, px, left, base, K::cut(g, px, contractTitle(src), K::Style::Strong, end - noteW - left),
                           K::Style::Strong, openRow ? COL_ACCENT : COL_TEXT);
        // who, where and for whom: as many as fit before the figure
        float gap = scaleF(10);
        for (const char* fact : {src.faction, src.system, src.type, src.standing}) {
            if (!fact[0]) continue;
            const std::wstring word = toW(fact);
            if (at + gap + K::chipWidth(g, px, word) + noteW > end) break;
            at = K::chip(g, px, at + gap, base, word).GetRight();
            gap = scaleF(6);
        }
        if (!note.empty()) {
            K::text(g, px, at + scaleF(10), base, note, K::Style::Small, rare ? COL_ACCENT : COL_TEXT_FAINT);
        }
        craftHits_.push_back({row, 12, i});
        if (hot && craftSourceOpen_ < 0) askCraftHint(row, tr(L"Contract card"));
        ry += rowH;
    }
    if (more) {
        const std::wstring text = tr(L"Showing ") + std::to_wstring(craftSourceScroll_ + 1) + L"\u2013" +
                                  std::to_wstring(last + 1) + tr(L" of ") + count +
                                  tr(L"  \u00B7  Scroll with mouse wheel");
        K::text(g, px, x + w - scaleF(16), ry + scaleF(13), text, K::Style::Small, COL_TEXT_FAINT, K::Align::Right);
    }
}

// Whether a recipe's RESULT and slots all fit the window at its full height:
// a slot that does not is left out
bool MinerGUI::craftRecipeFits(Gdiplus::Graphics& g, int blueprint) {
    return craftRecipeBottom(g, blueprint) <= (float)(CRAFTING_HEIGHT - 40);
}

// Where a recipe's last slot ends, in px at 100 %
float MinerGUI::craftRecipeBottom(Gdiplus::Graphics& g, int blueprint) {
    const CraftBlueprint& bp = CRAFT_BLUEPRINTS[blueprint];
    const int low[CRAFT_MAX_SLOTS] = {};
    std::vector<int> stats;
    for (const auto& [stat, change] : craftTotals(bp, low, (std::min)((int)bp.count, CRAFT_MAX_SLOTS))) {
        stats.push_back(stat);
    }
    float y = RECIPE_TOP;
    if (!stats.empty()) {
        const auto places = resultPlaces(g, 1.0f, stats, (float)(CRAFTING_WIDTH - 2 * MARGIN) - 32.0f);
        y += RESULT_H + (float)places.back().second * RESULT_ROW + RESULT_GAP;
    }
    for (int s = 0; s < bp.count && s < CRAFT_MAX_SLOTS; s++) {
        y += craftSlotHeight((int)CRAFT_SLOTS[bp.first + s].effCount) + (s ? SLOT_GAP : 0.0f);
    }
    return y;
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
    struct Row { std::wstring slot, material, quality, count, values, ranges; bool counts; };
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
            // one line a value, and beside it what it runs over and stands at
            if (!r.values.empty()) {
                r.values += L"\n";
                r.ranges += L"\n";
            }
            r.values += toW(CRAFT_STAT_NAMES[e.stat]) + L" " + countText(counts[s].share[e.stat]);
            std::wostringstream range;
            range << tr(L"Q ") << e.qMin << L"\u2013" << e.qMax << L"  \u00B7  " << endsText(e) << tr(L"  \u00B7  base ")
                  << CRAFT_QUALITY_BASE;
            if (!e.stepCount) {
                range << L"  \u00B7  \u00D7" << std::fixed << std::setprecision(3) << effectFactor(e, craftQuality_[s]);
            }
            r.ranges += range.str();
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
    const float pad = scaleF(16), colGap = scaleF(12);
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
    const std::wstring heads[6] = {tr(L"SLOT"),   tr(L"MATERIAL"), tr(L"QUALITY"),
                                   tr(L"WEIGHT"), tr(L"VALUES"),   tr(L"RANGE")};
    float colW[5] = {width(heads[0], labelFont), width(heads[1], labelFont), width(heads[2], labelFont),
                     width(heads[3], labelFont), width(heads[4], labelFont)};
    for (const Row& r : rows) {
        colW[0] = (std::max)(colW[0], width(r.slot, slotFont));
        colW[1] = (std::max)(colW[1], width(r.material, textFont));
        colW[2] = (std::max)(colW[2], width(r.quality, numFont));
        colW[3] = (std::max)(colW[3], width(r.count, numFont));
        colW[4] = (std::max)(colW[4], width(r.values, textFont));
    }
    float colX[6];
    colX[0] = M + pad;
    for (int c = 1; c < 6; c++) colX[c] = colX[c - 1] + colW[c - 1] + colGap;
    const float rangesW = M + boxW - colX[5];

    // the height first, then the drawing on the same steps
    const float titleH = scaleF(16), lineH = scaleF(17), headH = scaleF(18), rowH = scaleF(24);
    const float paraGap = scaleF(7);
    const float textH = lineH + whyFit.more + paraGap + lineH + howFit.more;
    float h = pad + titleH + scaleF(4) + textH + scaleF(12) + headH;
    const float valueH = scaleF(17);
    const auto more = [&](const Row& r) {
        return (float)std::count(r.values.begin(), r.values.end(), L'\n') * valueH;
    };
    for (const Row& r : rows) h += rowH + more(r);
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
    for (int c = 0; c < 6; c++) {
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
        g.DrawString(r.values.c_str(), -1, &textFont,
                     Gdiplus::RectF(colX[4], textTop, colW[4] + scaleF(8), rowH + more(r)), &wrapped,
                     r.counts ? &dimBrush : &faintBrush);
        g.DrawString(r.ranges.c_str(), -1, &smallFont,
                     Gdiplus::RectF(colX[5], textTop + scaleF(1), rangesW, rowH + more(r)), &wrapped, &faintBrush);
        y += rowH + more(r);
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
