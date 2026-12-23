// The Missions window (the grind window, see GrindPlanner.cpp): its head on
// both tabs, and the Database tab - every mission of the game files, with or
// without blueprints (MissionBook.h). The Grind Planner tab is GrindList.cpp.
#include "GuiInternal.h"
#include "Lang.h"
#include "MissionBook.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace SCMiner {

namespace {

// 12,600 - as the game writes reputation
std::wstring groupedNumber(long long v) {
    std::wstring digits = std::to_wstring(v < 0 ? -v : v);
    for (int at = (int)digits.size() - 3; at > 0; at -= 3) digits.insert((size_t)at, L",");
    return (v < 0 ? L"-" : L"") + digits;
}

// "300", or "100–300" where a mission's contracts differ
std::wstring spanText(long long low, long long high) {
    return groupedNumber(low) + (high != low ? L"\u2013" + groupedNumber(high) : std::wstring());
}

// "+300", "+100–300"
std::wstring gainText(long long low, long long high) { return L"+" + spanText(low, high); }

// "Blocked 30 min", "Blocked 15–30 min"
std::wstring blockedText(const MissionBook::Span& minutes) {
    return tr(L"Blocked ") + spanText(minutes.low, minutes.high) + tr(L" min");
}

// A ladder by the game's name for it - or, where the game has no words for
// it ("ShipCombat_HeadHunters"), by its own name in words: Ship Combat
std::wstring ladderWord(int ladder) {
    if (ladder < 0 || ladder >= REP_LADDER_COUNT) return L"";
    const std::string name = REP_LADDERS[ladder].name;
    const size_t cut = name.find('_');
    if (cut == std::string::npos) return toW(name);
    std::wstring out;
    for (size_t i = 0; i < cut; i++) {
        const char c = name[i];
        if (i > 0 && c >= 'A' && c <= 'Z') out += L' ';
        out += (wchar_t)c;
    }
    return out;
}

// "300 Standing, 50 Affinity" - what one run of a contract adds, ladder by ladder
std::wstring awardsText(int contract) {
    std::wstring out;
    const RepContract& c = REP_CONTRACTS[contract];
    for (int k = c.awardFirst; k < c.awardFirst + c.awardCount; k++) {
        const RepAward& a = REP_AWARDS[k];
        if (a.amount <= 0 || a.ladder < 0 || a.ladder >= REP_LADDER_COUNT) continue;
        if (!out.empty()) out += L", ";
        out += groupedNumber(a.amount) + L" " + ladderWord(a.ladder);
    }
    return out;
}

}  // namespace

void MinerGUI::showMissions(int tab) {
    missionsTab_ = std::clamp(tab, 0, 1);
    grindTyping_ = false;
    dbTyping_ = false;
    if (!grindVisible_) {
        toggleGrind();
    } else if (grind_) {
        SetForegroundWindow(grind_);
        InvalidateRect(grind_, nullptr, TRUE);
    }
}

void MinerGUI::missionsDbForShot(const std::wstring& query, const std::string& openTitle) {
    showMissions(0);
    dbQuery_.set(Chars::fromWide(query));
    dbScroll_ = 0;
    dbOpen_ = -1;
    if (!openTitle.empty()) {
        const auto& book = MissionBook::all();
        for (size_t i = 0; i < book.size(); i++) {
            if (book[i].title.rfind(openTitle, 0) == 0) {
                dbOpen_ = (int)i;
                dbBringOpen_ = true;
                break;
            }
        }
    }
    if (grind_) InvalidateRect(grind_, nullptr, TRUE);
}

void MinerGUI::paintMissionsHead(Gdiplus::Graphics& g, int cw, const std::wstring& sub) {
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font tabFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY + 1), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    const float M = (float)scale(MARGIN);
    const float edge = (float)cw - M - scaleF(14);

    g.FillRectangle(&accentBrush, M, (float)scale(18), scaleF(8), scaleF(8));
    g.DrawString(tr(L"Missions"), -1, &markFont, Gdiplus::PointF(M + scaleF(14), (float)scale(8)), &textBrush);
    g.DrawString(sub.c_str(), -1, &subFont, Gdiplus::PointF(M + scaleF(15), (float)scale(36)), &dimBrush);

    // The tabs, at the right of the title's row - where the Blueprints
    // window keeps its buttons - so the title stands clear of them
    std::vector<Segment> tabs(2);
    tabs[0].text = tr(L"Database");
    tabs[1].text = tr(L"Grind Planner");
    tabs[(size_t)std::clamp(missionsTab_, 0, 1)].on = true;
    const float s = scaleF(1.0f), tabH = scaleF(28), pad = scaleF(10);
    const float tabX = edge - segmentedWidth(g, tabs, tabFont, figureFont, pad, s);
    const float tabY = (float)scale(10);
    const std::vector<Gdiplus::RectF> places =
        drawSegmented(g, tabX, tabY, tabH, tabs, tabFont, figureFont, pad, s, hoverGrind_);
    for (size_t k = 0; k < places.size(); k++) grindHits_.push_back({places[k], 20, (int)k});

    // Where the log puts the player, said plainly - the planner's default is
    // "here", and a player has to be able to see what it thinks "here" is.
    // The log's own words, not a system name worked out from them: if the
    // window has the place wrong, the line it went by is what shows it. In a
    // pill left of the tabs, with a dot that is green while the log has a
    // fix on the player and grey while it has none; a long line from the log
    // is cut rather than running into the title.
    {
        std::wstring where = tr(L"No system in log - Showing all");
        if (!placeLine_.empty()) where = tr(L"Location: ") + shownW(fromW(placeLine_));
        else if (systemIAmIn()) where = std::wstring(tr(L"Location: ")) + CRAFT_SYSTEM_NAMES[systemIAmIn()];
        const bool fixed = !placeLine_.empty() || systemIAmIn();
        Gdiplus::RectF w, title;
        g.MeasureString(where.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &w);
        g.MeasureString(tr(L"Missions"), -1, &markFont, Gdiplus::PointF(0, 0), &title);
        const float pillH = scaleF(22);
        const float pillRight = tabX - scaleF(10);
        const float room = pillRight - (M + scaleF(14) + title.Width + scaleF(16));
        const float pillW = (std::min)((std::min)(w.Width + scaleF(32), scaleF(420)), room);
        if (pillW > scaleF(60)) {
            const Gdiplus::RectF pill(pillRight - pillW, tabY + (tabH - pillH) / 2.0f, pillW, pillH);
            fillRoundRect(g, pill, pillH / 2.0f, COL_CARD);
            const float dotX = pill.X + scaleF(13), dotY = pill.Y + pillH / 2.0f;
            const Gdiplus::Color dot = fixed ? COL_GREEN : COL_TEXT_FAINT;
            Gdiplus::SolidBrush halo(tint(dot, 44));
            g.FillEllipse(&halo, dotX - scaleF(5), dotY - scaleF(5), scaleF(10), scaleF(10));
            Gdiplus::SolidBrush core(dot);
            g.FillEllipse(&core, dotX - scaleF(3), dotY - scaleF(3), scaleF(6), scaleF(6));
            Gdiplus::StringFormat cut;
            cut.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            cut.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            cut.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            g.DrawString(where.c_str(), -1, &subFont,
                         Gdiplus::RectF(pill.X + scaleF(21), pill.Y, pill.Width - scaleF(29), pillH), &cut,
                         fixed ? &dimBrush : &faintBrush);
        }
    }
}

void MinerGUI::paintMissionsDb(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font valueFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font unitFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font chipFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::SolidBrush redBrush(COL_RED);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
    Gdiplus::StringFormat rightCut;
    rightCut.SetAlignment(Gdiplus::StringAlignmentFar);
    rightCut.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    rightCut.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
    Gdiplus::StringFormat leftCut;
    leftCut.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    leftCut.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat centre;
    centre.SetAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetLineAlignment(Gdiplus::StringAlignmentCenter);

    const float M = (float)scale(MARGIN);
    const float right = (float)cw - M;
    const float padX = scaleF(14);
    const float left = M + padX;
    const float edge = right - padX;
    const std::vector<MissionEntry>& book = MissionBook::all();

    // ---- the list, as the filters have it ----
    MissionBook::Filter filter;
    const int here = systemIAmIn();
    filter.systems = dbSystem_ == 4 ? 7u : dbSystem_ == 0 ? (here ? 1u << (here - 1) : 7u) : 1u << (dbSystem_ - 1);
    filter.contractors = dbFactions_;
    filter.type = dbType_;
    filter.legal = dbLegal_;
    filter.query = fromW(Chars::toWide(dbQuery_.text()));
    std::vector<int> list = MissionBook::pick(filter);
    // "Open to me": a mission one of whose contracts the game offers the
    // player at their rank with its outfit (or that asks for none)
    auto offered = [&](int c) {
        const RepContract& r = REP_CONTRACTS[c];
        if (r.faction < 0 || r.ladder < 0 || r.rank < 0) return true;
        const Standing st = standingOn(r.faction, r.ladder);
        return st.rank >= r.rank && (r.rankMax < 0 || st.rank <= r.rankMax);
    };
    if (dbOpenOnly_ && ranksKnown_) {
        list.erase(std::remove_if(list.begin(), list.end(),
                                  [&](int i) {
                                      for (int c : book[(size_t)i].contracts) {
                                          if (offered(c)) return false;
                                      }
                                      return true;
                                  }),
                   list.end());
    }
    const int count = (int)list.size();

    // ---- the head ----
    {
        // as the planner says it: "12 of 848 missions match  ·  Esc to clear"
        const std::wstring all = groupedNumber((long long)book.size());
        const bool cleared = !dbQuery_.empty() || !dbFactions_.empty() || !dbType_.empty() || dbLegal_ != 0;
        const bool narrowed = cleared || dbSystem_ != 4 || (dbOpenOnly_ && ranksKnown_);
        std::wstring sub = narrowed ? groupedNumber(count) + tr(L" of ") + all + tr(L" missions match") : all + tr(L" missions");
        if (cleared) sub += tr(L"  \u00B7  Esc to clear");
        paintMissionsHead(g, cw, sub);
    }

    // ---- SYSTEM, "Open to me" and the finder ----
    {
        float fx = left;
        const float fy = (float)scale(62);
        const float chipH = scaleF(22);
        g.DrawString(tr(L"SYSTEM"), -1, &headFont, Gdiplus::PointF(fx, fy + scaleF(5)), &faintBrush);
        fx += scaleF(54);
        auto chip = [&](const wchar_t* label, bool on, int kind, int value) {
            Gdiplus::RectF w;
            g.MeasureString(label, -1, &chipFont, Gdiplus::PointF(0, 0), &w);
            const Gdiplus::RectF box(fx, fy, w.Width + scaleF(20), chipH);
            const bool hot = isHot(hoverGrind_, box);
            if (on) {
                drawButton(g, box, label, chipFont, ButtonKind::Selected, hot, chipH / 2.0f);
            } else {
                fillRoundRect(g, box, chipH / 2.0f, hot ? COL_HOVER : COL_CARD_HI);
                g.DrawString(label, -1, &chipFont, box, &centre, hot ? &textBrush : &dimBrush);
            }
            grindHits_.push_back({box, kind, value});
            fx += box.Width + scaleF(6);
        };
        chip(tr(L"Current location"), dbSystem_ == 0, 21, 0);
        for (int i = 1; i <= 3; i++) chip(CRAFT_SYSTEM_NAMES[i], dbSystem_ == i, 21, i);
        chip(tr(L"All locations"), dbSystem_ == 4, 21, 4);
        if (ranksKnown_) {
            fx += scaleF(10);
            chip(tr(L"Open to me"), dbOpenOnly_, 22, 0);
        }
        // the finder, at the row's right: words of a mission's name, an
        // outfit's, a tab's or a place's, each anywhere (MissionBook::pick)
        const float boxW = scaleF(250);
        const Gdiplus::RectF box(edge - boxW, fy, boxW, chipH);
        const float round = chipH / 2.0f;
        const bool hot = isHot(hoverGrind_, box);
        fillRoundRect(g, box, round, dbTyping_ ? COL_CARD_HI : (hot ? COL_HOVER : COL_CARD_HI));
        if (dbTyping_) {
            const float ring = scaleF(2);
            strokeRoundRect(g, Gdiplus::RectF(box.X - ring, box.Y - ring, box.Width + 2 * ring, box.Height + 2 * ring),
                            round + ring, tint(COL_ACCENT, 46), ring);
            strokeRoundRect(g, box, round, tint(COL_ACCENT, 210));
        }
        {
            Gdiplus::Pen lens(dbTyping_ ? COL_ACCENT : COL_TEXT_FAINT, scaleF(1.4f));
            lens.SetStartCap(Gdiplus::LineCapRound);
            lens.SetEndCap(Gdiplus::LineCapRound);
            const float r = scaleF(3.8f);
            const float lx = box.X + scaleF(14), ly = box.Y + chipH / 2.0f - scaleF(1);
            g.DrawEllipse(&lens, lx - r, ly - r, 2 * r, 2 * r);
            const float rim = r * 0.72f;
            g.DrawLine(&lens, lx + rim, ly + rim, lx + rim + scaleF(3), ly + rim + scaleF(3));
        }
        Gdiplus::StringFormat oneLine;
        oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        const Gdiplus::RectF typed(box.X + scaleF(24), box.Y, box.Width - scaleF(34), box.Height);
        const std::u32string& text = dbQuery_.text();
        const std::wstring shown = Chars::toWide(text);
        if (dbQuery_.empty() && !dbTyping_) {
            g.DrawString(tr(L"Search missions, outfits or places"), -1, &subFont, typed, &oneLine, &faintBrush);
        } else {
            // what is marked (Ctrl+A, Shift with an arrow) behind the words
            if (dbTyping_ && dbQuery_.marked()) {
                drawTypedMark(g, shown, wideAt(text, dbQuery_.markFrom()), wideAt(text, dbQuery_.markTo()), subFont,
                              Gdiplus::PointF(typed.X, typed.Y), &oneLine, box.Y + scaleF(5), box.Height - scaleF(10),
                              typed.GetRight());
            }
            g.DrawString(shown.c_str(), -1, &subFont, typed, &oneLine, &textBrush);
        }
        if (dbTyping_) {
            drawSearchCaret(g, shown, subFont, typed, oneLine, box, scaleF(1), wideAt(text, dbQuery_.caret()));
        }
        grindHits_.push_back({box, 23, 0});
    }

    // ---- FROM, TYPE and LEGAL ----
    // FROM as in the planner: "Any", or the outfits picked, their chips under
    // the row while it is open. TYPE the same with the contract manager's
    // tabs, one at a time. LEGAL the manager's own switch.
    float bottom = 0.0f;
    {
        const float fy = (float)scale(90);
        const float s = scaleF(1.0f);
        const float ctrlH = scaleF(26), chipH = scaleF(22), pad = scaleF(8);
        float x = left;
        auto label = [&](const wchar_t* text) {
            g.DrawString(text, -1, &headFont, Gdiplus::PointF(x, fy + scaleF(7)), &faintBrush);
            x += lineWidth(g, text, headFont) + scaleF(12);
        };
        label(tr(L"FROM"));
        x = (std::max)(x, left + scaleF(54));
        std::vector<Segment> from(2);
        from[0].text = tr(L"Any");
        from[0].on = dbFactions_.empty();
        from[1].text = tr(L"Select faction");
        if (!dbFactions_.empty()) from[1].text += L"  \u00B7  " + std::to_wstring((int)dbFactions_.size());
        from[1].on = !dbFactions_.empty();
        from[1].open = dbFactionPick_;
        from[1].chevron = true;
        std::vector<Gdiplus::RectF> places = drawSegmented(g, x, fy, ctrlH, from, chipFont, figureFont, pad, s, hoverGrind_);
        grindHits_.push_back({places[0], 24, -1});
        grindHits_.push_back({places[1], 25, dbFactionPick_ ? 0 : 1});
        x = places[1].GetRight() + scaleF(2) + scaleF(14);
        label(tr(L"TYPE"));
        std::vector<Segment> type(2);
        type[0].text = tr(L"Any");
        type[0].on = dbType_.empty();
        type[1].text = dbType_.empty() ? std::wstring(tr(L"Select type")) : toW(dbType_);
        type[1].on = !dbType_.empty();
        type[1].open = dbTypePick_;
        type[1].chevron = true;
        places = drawSegmented(g, x, fy, ctrlH, type, chipFont, figureFont, pad, s, hoverGrind_);
        grindHits_.push_back({places[0], 26, -1});
        grindHits_.push_back({places[1], 27, dbTypePick_ ? 0 : 1});
        x = places[1].GetRight() + scaleF(2) + scaleF(14);
        label(tr(L"LEGAL"));
        std::vector<Segment> legal(3);
        legal[0].text = tr(L"Any");
        legal[1].text = tr(L"Verified");
        legal[2].text = tr(L"Unverified");
        legal[(size_t)std::clamp(dbLegal_, 0, 2)].on = true;
        places = drawSegmented(g, x, fy, ctrlH, legal, chipFont, figureFont, pad, s, hoverGrind_);
        for (size_t k = 0; k < places.size(); k++) grindHits_.push_back({places[k], 28, (int)k});
        bottom = fy + ctrlH;

        // the chips of whichever list is open: the outfits (most missions
        // first, more than one at a time) or the tabs (one)
        dbFactionHits_.clear();
        dbTypeHits_.clear();
        if (dbFactionPick_ || dbTypePick_) {
            std::vector<std::string> names = dbFactionPick_ ? MissionBook::contractors() : MissionBook::types();
            const std::vector<std::string> held = dbFactionPick_ ? dbFactions_ : std::vector<std::string>{dbType_};
            for (const auto& picked : held) {
                if (!picked.empty() && std::find(names.begin(), names.end(), picked) == names.end()) names.push_back(picked);
            }
            Gdiplus::StringFormat inChip;
            inChip.SetAlignment(Gdiplus::StringAlignmentCenter);
            inChip.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            inChip.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            const float radius = (R_CONTROL - SEGMENT_INSET) * s;
            float px = left, py = bottom + scaleF(8);
            for (const auto& name : names) {
                const bool on = std::find(held.begin(), held.end(), name) != held.end();
                const std::wstring text = toW(name);
                const float pw = lineWidth(g, text, chipFont) + 2.0f * pad;
                if (px > left && px + pw > edge) {
                    px = left;
                    py += chipH + scaleF(6);
                }
                const Gdiplus::RectF box(px, py, pw, chipH);
                fillRoundRect(g, box, radius, COL_CARD_HI);
                Gdiplus::SolidBrush ink(choiceFace(g, box, radius, on, isHot(hoverGrind_, box), false));
                g.DrawString(text.c_str(), -1, &chipFont, box, &inChip, &ink);
                if (dbFactionPick_) {
                    grindHits_.push_back({box, 24, (int)dbFactionHits_.size()});
                    dbFactionHits_.push_back(name);
                } else {
                    grindHits_.push_back({box, 26, (int)dbTypeHits_.size()});
                    dbTypeHits_.push_back(name);
                }
                px += pw + scaleF(4);
            }
            if (!names.empty()) bottom = py + chipH;
        }
    }

    // ---- column heads ----
    // The right-hand columns, each right-aligned but RANK: the rank a
    // mission asks for at the least, what one run adds, the blueprints it can
    // pay out and where it runs
    const float top = std::floor(bottom + scaleF(14) + 0.5f);
    const float whereW = scaleF(150);
    const float bpRight = edge - scaleF(160);
    const float gainRight = edge - scaleF(270);
    const float rankX = edge - scaleF(470);
    hairline(g, M, top + scaleF(16), right);
    g.DrawString(tr(L"MISSION"), -1, &headFont, Gdiplus::PointF(left, top), &faintBrush);
    g.DrawString(tr(L"RANK"), -1, &headFont, Gdiplus::PointF(rankX, top), &faintBrush);
    g.DrawString(tr(L"STANDING"), -1, &headFont, Gdiplus::RectF(gainRight - scaleF(120), top, scaleF(120), scaleF(14)),
                 &rightAlign, &faintBrush);
    g.DrawString(tr(L"BLUEPRINTS"), -1, &headFont, Gdiplus::RectF(bpRight - scaleF(120), top, scaleF(120), scaleF(14)),
                 &rightAlign, &faintBrush);
    g.DrawString(tr(L"WHERE"), -1, &headFont, Gdiplus::RectF(edge - whereW, top, whereW, scaleF(14)), &rightAlign,
                 &faintBrush);

    const float nameAsc = grindAscent(g, nameFont), subAsc = grindAscent(g, subFont);
    const float numAsc = grindAscent(g, numFont), unitAsc = grindAscent(g, unitFont);
    const float valueAsc = grindAscent(g, valueFont);
    // a figure and what it counts, as the planner sets them: the figure
    // bold, the words after it smaller and quieter, both on the baseline
    auto figure = [&](const std::wstring& big, const std::wstring& unit, float rx, float base) {
        Gdiplus::RectF bw, sw;
        g.MeasureString(big.c_str(), -1, &numFont, Gdiplus::PointF(0, 0), &bw);
        g.MeasureString(unit.c_str(), -1, &unitFont, Gdiplus::PointF(0, 0), &sw);
        if (!unit.empty()) g.DrawString(unit.c_str(), -1, &unitFont, Gdiplus::PointF(rx - sw.Width, base - unitAsc), &dimBrush);
        const float uw = unit.empty() ? 0.0f : sw.Width - scaleF(1);
        g.DrawString(big.c_str(), -1, &numFont, Gdiplus::PointF(rx - uw - bw.Width, base - numAsc), &textBrush);
    };

    const float footY = (float)ch - scaleF(30);
    float y = top + scaleF(26);
    if (list.empty()) {
        const std::wstring why = !dbQuery_.empty() ? fill(tr(L"No mission matches \u201C{0}\u201D"), {Chars::toWide(dbQuery_.text())})
                                                   : std::wstring(tr(L"No mission with these filters"));
        g.DrawString(why.c_str(), -1, &subFont, Gdiplus::RectF(left, y, edge - left, scaleF(40)), nullptr, &dimBrush);
    }
    dbScroll_ = std::clamp(dbScroll_, 0, (std::max)(0, count - 1));

    // The open row's card: the facts the Blueprints window's contract card
    // gives, for any contract, at the left; its career under them; the
    // briefing at the right. One routine lays the left side out twice, to
    // measure and to draw.
    const float valueX = left + scaleF(150);
    const float leftEnd = left + scaleF(440);
    const float briefX = left + scaleF(470);
    const float briefW = edge - briefX;
    auto cardLeft = [&](const MissionEntry& e, int self, float y0, bool draw) -> float {
        const MissionFacts& f = MISSION_FACTS[e.lowest];
        float cy = y0;
        if (f.score > 0) {
            if (draw) {
                g.DrawString(tr(L"DIFFICULTY"), -1, &headFont, Gdiplus::PointF(left, cy + scaleF(2)), &faintBrush);
                const float segW = scaleF(13), segH = scaleF(5), segGap = scaleF(4);
                const float by = cy + scaleF(6);
                for (int k = 0; k < 7; k++) {
                    const Gdiplus::RectF seg(valueX + k * (segW + segGap), by, segW, segH);
                    fillRoundRect(g, seg, segH / 2.0f, COL_CARD_HI);
                    const float part = std::clamp(f.score / 10.0f - (float)k, 0.0f, 1.0f);
                    if (part > 0.0f) {
                        fillRoundRect(g, Gdiplus::RectF(seg.X, seg.Y, (std::max)(segH, seg.Width * part), segH), segH / 2.0f,
                                      COL_ACCENT);
                    }
                }
                std::wstringstream score;
                score << std::fixed << std::setprecision(1) << (f.score / 10.0);
                const float sx = valueX + 7 * (segW + segGap) - segGap + scaleF(12);
                g.DrawString(score.str().c_str(), -1, &nameFont, Gdiplus::PointF(sx, cy), &textBrush);
                g.DrawString(tr(L"of 7"), -1, &valueFont,
                             Gdiplus::PointF(sx + lineWidth(g, score.str() + L" ", nameFont), cy + scaleF(1)), &dimBrush);
            }
            cy += scaleF(20);
            if (*f.riskText) {
                if (draw) g.DrawString(toW(f.riskText).c_str(), -1, &subFont, Gdiplus::PointF(valueX, cy), &dimBrush);
                cy += scaleF(18);
            }
            cy += scaleF(4);
            if (draw) hairline(g, left, cy, leftEnd);
            cy += scaleF(12);
        }
        auto row = [&](const wchar_t* label, const std::wstring& value, const Gdiplus::Brush* ink) {
            if (draw) {
                g.DrawString(label, -1, &headFont, Gdiplus::PointF(left, cy + scaleF(2)), &faintBrush);
                g.DrawString(value.c_str(), -1, &valueFont, Gdiplus::PointF(valueX, cy), ink);
            }
            cy += scaleF(21);
        };
        if (f.ships) row(tr(L"ENEMY SHIPS"), tr(L"Up to ") + std::to_wstring(f.ships) + tr(L" at a time"), &textBrush);
        row(tr(L"PAYOUT"), tr(L"Computed in game from difficulty and distance"), &textBrush);
        const std::wstring awards = awardsText(e.lowest);
        if (!awards.empty()) row(tr(L"REPUTATION"), awards + tr(L" on completion"), &textBrush);
        if (e.recipes > 0) {
            // the recipes, and the way to them: the planner, on this mission
            const std::wstring count = std::to_wstring(e.recipes) + (e.recipes == 1 ? tr(L" recipe") : tr(L" recipes"));
            if (draw) {
                g.DrawString(tr(L"BLUEPRINTS"), -1, &headFont, Gdiplus::PointF(left, cy + scaleF(2)), &faintBrush);
                g.DrawString(count.c_str(), -1, &valueFont, Gdiplus::PointF(valueX, cy), &textBrush);
                const float lx = valueX + lineWidth(g, count, valueFont) + scaleF(8);
                const std::wstring link = tr(L"Show in Grind Planner");
                const Gdiplus::RectF hit(lx - scaleF(4), cy - scaleF(2), lineWidth(g, link, valueFont) + scaleF(8),
                                         scaleF(19));
                const bool hot = isHot(hoverGrind_, hit);
                if (hot) fillRoundRect(g, hit, scaleF(R_CONTROL) / 2.0f, COL_HOVER);
                Gdiplus::SolidBrush linkInk(hot ? COL_ACCENT_HI : COL_ACCENT);
                g.DrawString(link.c_str(), -1, &valueFont, Gdiplus::PointF(lx, cy), &linkInk);
                grindHits_.push_back({hit, 30, self});
            }
            cy += scaleF(21);
        } else {
            row(tr(L"BLUEPRINTS"), tr(L"None"), &dimBrush);
        }
        // what blocks the player afterwards: for all of the mission's contracts
        const MissionBook::Terms terms = MissionBook::termsOf(e);
        if (terms.cooldown.high) row(tr(L"AFTER COMPLETION"), blockedText(terms.cooldown), &textBrush);
        if (f.respawn) {
            std::wstring back = std::to_wstring(f.respawn) + tr(L" min after it ends");
            if (f.respawnVar) back += L"  (\u00B1" + std::to_wstring(f.respawnVar) + L")";
            row(tr(L"OFFERED AGAIN"), back, &textBrush);
        }
        if (terms.abandon.high) row(tr(L"AFTER ABANDONING"), blockedText(terms.abandon), &textBrush);
        if (terms.onceOnly) row(tr(L"REPEATABLE"), tr(L"No - Once only"), &redBrush);
        // The career it is a rung of: the contracts its handler offers, by
        // rank - what came before it and what it leads to
        const std::vector<int> rungs = MissionBook::career(e.lowest);
        if (rungs.size() > 1) {
            cy += scaleF(8);
            if (draw) g.DrawString(tr(L"BY RANK"), -1, &headFont, Gdiplus::PointF(left, cy + scaleF(2)), &faintBrush);
            cy += scaleF(19);
            const size_t most = 8;
            for (size_t k = 0; k < rungs.size() && k < most; k++) {
                const int c = rungs[k];
                const bool mine = REP_CONTRACTS[c].title == e.title;
                if (draw) {
                    const std::wstring rank = toW(MissionBook::rankName(c));
                    g.DrawString(rank.empty() ? tr(L"Any rank") : rank.c_str(), -1, &valueFont,
                                 Gdiplus::RectF(left - scaleF(20), cy, scaleF(142), scaleF(16)), &rightCut,
                                 mine ? &textBrush : &faintBrush);
                    const float dx = left + scaleF(131), dy = cy + valueAsc - scaleF(4);
                    if (mine) {
                        Gdiplus::SolidBrush halo(tint(COL_ACCENT, 64));
                        g.FillEllipse(&halo, dx - scaleF(6.5f), dy - scaleF(6.5f), scaleF(13), scaleF(13));
                        g.FillEllipse(&accentBrush, dx - scaleF(4.5f), dy - scaleF(4.5f), scaleF(9), scaleF(9));
                    } else {
                        g.FillEllipse(&dimBrush, dx - scaleF(2.5f), dy - scaleF(2.5f), scaleF(5), scaleF(5));
                    }
                    std::wstring title = fillSlots(toW(REP_CONTRACTS[c].title));
                    for (const auto& other : book) {
                        if (other.title == REP_CONTRACTS[c].title && other.contractor == MISSION_FACTS[c].contractor) {
                            if (other.recipes > 0) {
                                title += L"  \u00B7  " + std::to_wstring(other.recipes) +
                                         (other.recipes == 1 ? tr(L" recipe") : tr(L" recipes"));
                            }
                            break;
                        }
                    }
                    g.DrawString(title.c_str(), -1, &valueFont,
                                 Gdiplus::RectF(left + scaleF(143), cy, leftEnd - left - scaleF(143), scaleF(16)), &leftCut,
                                 mine ? &textBrush : &dimBrush);
                }
                cy += scaleF(16);
            }
            if (rungs.size() > most) {
                if (draw) {
                    const std::wstring more = L"+" + std::to_wstring(rungs.size() - most) + tr(L" more");
                    g.DrawString(more.c_str(), -1, &subFont, Gdiplus::PointF(left + scaleF(143), cy), &faintBrush);
                }
                cy += scaleF(16);
            }
        }
        return cy;
    };

    // The open row's card, laid out once - the same lines measure it and
    // draw it. The briefing is broken by fitLines (at GDI+'s widths, so the
    // Linux build breaks where Windows does) and drawn a line at a time.
    const int openAt = dbOpen_ < 0 ? -1 : (int)(std::find(list.begin(), list.end(), dbOpen_) - list.begin());
    const bool openShown = openAt >= 0 && openAt < count;
    std::vector<std::wstring> briefLines;
    Gdiplus::RectF agBox;
    g.MeasureString(tr(L"Ag"), -1, &valueFont, Gdiplus::PointF(0, 0), &agBox);
    const float briefLineH = agBox.Height;
    float openBody = 0.0f;   // the card under the open row's head: the taller of its two sides
    if (openShown) {
        const MissionEntry& e = book[(size_t)dbOpen_];
        const MissionFacts& f = MISSION_FACTS[e.lowest];
        if (f.briefing > 0 && f.briefing < MISSION_BRIEFING_COUNT) {
            const std::wstring text = fillSlots(toW(MISSION_BRIEFINGS[f.briefing]));
            for (size_t from = 0;;) {
                const size_t at = text.find(L'\n', from);
                const std::wstring para = text.substr(from, at == std::wstring::npos ? std::wstring::npos : at - from);
                if (para.empty()) {
                    briefLines.push_back(L"");
                } else {
                    const std::wstring lines = fitLines(g, para, valueFont, briefW).text;
                    for (size_t l = 0;;) {
                        const size_t nl = lines.find(L'\n', l);
                        briefLines.push_back(lines.substr(l, nl == std::wstring::npos ? std::wstring::npos : nl - l));
                        if (nl == std::wstring::npos) break;
                        l = nl + 1;
                    }
                }
                if (at == std::wstring::npos) break;
                from = at + 1;
            }
            while (!briefLines.empty() && briefLines.back().empty()) briefLines.pop_back();
        }
        const float briefH = briefLines.empty() ? 0.0f : scaleF(20) + (float)briefLines.size() * briefLineH;
        openBody = (std::max)(cardLeft(e, dbOpen_, 0.0f, false), briefH);
    }
    // A row just opened that would not fit under the rows above it comes up
    // to the top; one taller than the list is cut at the rule over the foot.
    // Scrolled afterwards, the list goes where the wheel takes it.
    const float listEnd = footY - scaleF(12);
    const float openHead = std::floor(nameAsc + 0.5f) + scaleF(16) + scaleF(18) + scaleF(4);   // band top to card top
    if (dbBringOpen_ && openShown && openAt > dbScroll_) {
        const float openTop = y - scaleF(4) + (float)(openAt - dbScroll_) * (scaleF(40) + scaleF(4));
        if (openTop + openHead + openBody + scaleF(14) > listEnd) dbScroll_ = openAt;
    }
    dbBringOpen_ = false;

    int drawn = 0;
    for (int k = dbScroll_; k < count; k++) {
        const int idx = list[(size_t)k];
        const MissionEntry& e = book[(size_t)idx];
        const bool open = dbOpen_ == idx;
        const float headBase = std::floor(y + nameAsc + 0.5f);
        const float subBase = headBase + scaleF(16);
        const float cardTop = subBase + scaleF(18);
        // the band begins above the row's head and must end clear of the
        // rule over the foot
        const float bandTop = y - scaleF(4);
        const float rowH = open ? (cardTop - bandTop) + openBody + scaleF(14) : scaleF(40);
        if (bandTop + (open ? scaleF(40) : rowH) > listEnd) break;
        const Gdiplus::RectF band(M, bandTop, right - M, (std::min)(rowH, listEnd - bandTop));
        if (open) {
            dropShadow(g, band, scaleF(R_CARD), scaleF(10));
            fillRoundRect(g, band, scaleF(R_CARD), COL_CARD);
            cardLight(g, band, scaleF(R_CARD), scaleF(44));
            const float glowH = (std::min)(band.Height, scaleF(64));
            Gdiplus::LinearGradientBrush glow(Gdiplus::RectF(band.X, band.Y, band.Width, glowH + scaleF(2)),
                                              tint(COL_TEXT, 12), tint(COL_TEXT, 0), Gdiplus::LinearGradientModeVertical);
            Gdiplus::GraphicsPath glowPath;
            addRoundRect(glowPath, Gdiplus::RectF(band.X, band.Y, band.Width, glowH), scaleF(R_CARD));
            g.FillPath(&glow, &glowPath);
            strokeRoundRect(g, band, scaleF(R_CARD), tint(COL_ACCENT, 150));
        } else if (isHot(hoverGrind_, band)) {
            fillRoundRect(g, band, scaleF(R_CONTROL), COL_CARD);
        }

        // the head: the title cut at RANK, and under it the outfit, the tab
        // and, for an unlawful one, the game's own word for it
        const std::wstring title = fillSlots(toW(e.title));
        g.DrawString(title.c_str(), -1, &nameFont,
                     Gdiplus::RectF(left, headBase - nameAsc, rankX - scaleF(12) - left, scaleF(20)), &leftCut,
                     open ? &accentBrush : &textBrush);
        {
            std::wstring note = toW(e.contractor);
            if (!e.type.empty()) note += (note.empty() ? L"" : L"  \u00B7  ") + toW(e.type);
            float nx = left;
            if (!note.empty()) {
                g.DrawString(note.c_str(), -1, &subFont, Gdiplus::PointF(nx, subBase - subAsc), &dimBrush);
                nx += lineWidth(g, note, subFont);
            }
            if (e.legal & 2) {
                const std::wstring word = e.legal == 3 ? tr(L"Partly unverified") : tr(L"Unverified");
                g.DrawString(((nx > left ? L"  \u00B7  " : L"") + word).c_str(), -1, &subFont,
                             Gdiplus::PointF(nx, subBase - subAsc), &redBrush);
            }
        }
        // RANK
        {
            const std::wstring rank = toW(MissionBook::rankName(e.lowest));
            g.DrawString(rank.empty() ? tr(L"Any") : rank.c_str(), -1, &valueFont,
                         Gdiplus::RectF(rankX, headBase - valueAsc, gainRight - scaleF(58) - rankX, scaleF(18)), &leftCut,
                         rank.empty() ? &dimBrush : &textBrush);
        }
        // STANDING: what one run adds on its ladder, other ladders under it
        if (e.gainLadder >= 0) {
            figure(gainText(e.gainLow, e.gainHigh), L"", gainRight, headBase + scaleF(1));
            std::wstring more;
            const std::wstring ladder = ladderWord(e.gainLadder);
            if (ladder != L"Standing") more = ladder;
            for (const auto& o : e.others) {
                if (o.ladder < 0 || o.ladder >= REP_LADDER_COUNT || o.high <= 0) continue;
                if (!more.empty()) more += L"  \u00B7  ";
                more += gainText(o.low, o.high) + L" " + ladderWord(o.ladder);
            }
            if (!more.empty()) {
                g.DrawString(more.c_str(), -1, &subFont,
                             Gdiplus::RectF(gainRight - scaleF(160), subBase - subAsc, scaleF(160), scaleF(16)), &rightCut,
                             &faintBrush);
            }
        }
        // BLUEPRINTS
        if (e.recipes > 0) {
            figure(std::to_wstring(e.recipes), e.recipes == 1 ? tr(L" recipe") : tr(L" recipes"), bpRight, headBase + scaleF(1));
        } else {
            g.DrawString(tr(L"None"), -1, &valueFont, Gdiplus::RectF(bpRight - scaleF(80), headBase - valueAsc, scaleF(80), scaleF(18)),
                         &rightAlign, &faintBrush);
        }
        // WHERE: the systems, and Pyro's regions under them
        if (!e.where.empty()) {
            g.DrawString(toW(e.where).c_str(), -1, &valueFont,
                         Gdiplus::RectF(edge - whereW, headBase - valueAsc, whereW, scaleF(18)), &rightCut, &dimBrush);
        }
        if (!e.regions.empty()) {
            g.DrawString((tr(L"in ") + toW(e.regions)).c_str(), -1, &subFont,
                         Gdiplus::RectF(edge - whereW, subBase - subAsc, whereW, scaleF(16)), &rightCut, &accentBrush);
        }

        if (open) {
            // (a card taller than the list is cut at the rule over the foot)
            g.SetClip(Gdiplus::RectF(0, 0, (float)cw, listEnd));
            cardLeft(e, idx, cardTop, true);
            if (!briefLines.empty()) {
                g.DrawString(tr(L"BRIEFING"), -1, &headFont, Gdiplus::PointF(briefX, cardTop + scaleF(2)), &faintBrush);
                // as many lines as the card holds; the last of a cut one ends in "..."
                const float firstY = cardTop + scaleF(20);
                const int room = (int)std::floor((band.GetBottom() - scaleF(8) - firstY) / briefLineH);
                const int shown = (std::min)((int)briefLines.size(), (std::max)(0, room));
                Gdiplus::StringFormat plain;
                plain.SetTrimming(Gdiplus::StringTrimmingNone);
                for (int l = 0; l < shown; l++) {
                    const bool last = l == shown - 1 && shown < (int)briefLines.size();
                    const std::wstring line = last ? briefLines[(size_t)l] + L" \u2026" : briefLines[(size_t)l];
                    g.DrawString(line.c_str(), -1, &valueFont,
                                 Gdiplus::RectF(briefX, firstY + (float)l * briefLineH, briefW + scaleF(12), briefLineH + scaleF(2)),
                                 last ? &leftCut : &plain, &dimBrush);
                }
            }
            g.ResetClip();
        }
        grindHits_.push_back({band, 29, idx});
        y += rowH + scaleF(4);
        drawn++;
    }

    // ---- the foot ----
    hairline(g, M, footY - scaleF(6), right);
    {
        std::wstring keys = tr(L"Click a row for its briefing  \u00B7  Scroll with mouse wheel  \u00B7  Esc: Close");
        if (drawn < count) {
            keys = tr(L"Showing ") + std::to_wstring(dbScroll_ + 1) + L"\u2013" + std::to_wstring(dbScroll_ + drawn) + tr(L" of ") +
                   std::to_wstring(count) + L"  \u00B7  " + keys;
        }
        g.DrawString(keys.c_str(), -1, &subFont, Gdiplus::RectF(left, (float)ch - scaleF(18), edge - left, scaleF(16)),
                     &rightAlign, &faintBrush);
    }
}

bool MinerGUI::missionsDbClick(const GrindHit& hit) {
    auto fresh = [&]() {
        dbScroll_ = 0;
        dbOpen_ = -1;
    };
    switch (hit.kind) {
        case 20:   // a tab
            missionsTab_ = std::clamp(hit.value, 0, 1);
            grindTyping_ = false;
            dbTyping_ = false;
            return true;
        case 21:
            dbSystem_ = hit.value;
            fresh();
            return true;
        case 22:
            dbOpenOnly_ = !dbOpenOnly_;
            fresh();
            return true;
        case 23:
            dbTyping_ = true;
            return true;
        case 24:   // FROM's "Any", or an outfit's chip - each its own switch
            if (hit.value < 0) {
                if (!dbFactions_.empty()) fresh();
                dbFactions_.clear();
            } else if (hit.value < (int)dbFactionHits_.size()) {
                const std::string outfit = dbFactionHits_[(size_t)hit.value];
                auto at = std::find(dbFactions_.begin(), dbFactions_.end(), outfit);
                if (at == dbFactions_.end()) dbFactions_.push_back(outfit);
                else dbFactions_.erase(at);
                fresh();
            }
            return true;
        case 25:
            dbFactionPick_ = hit.value == 1;
            if (dbFactionPick_) dbTypePick_ = false;
            return true;
        case 26:   // TYPE's "Any", or a tab picked - one at a time
            if (hit.value < 0) {
                if (!dbType_.empty()) fresh();
                dbType_.clear();
            } else if (hit.value < (int)dbTypeHits_.size()) {
                const std::string type = dbTypeHits_[(size_t)hit.value];
                dbType_ = dbType_ == type ? std::string() : type;
                dbTypePick_ = false;
                fresh();
            }
            return true;
        case 27:
            dbTypePick_ = hit.value == 1;
            if (dbTypePick_) dbFactionPick_ = false;
            return true;
        case 28:
            dbLegal_ = std::clamp(hit.value, 0, 2);
            fresh();
            return true;
        case 29:
            dbOpen_ = dbOpen_ == hit.value ? -1 : hit.value;
            dbBringOpen_ = dbOpen_ >= 0;
            return true;
        case 30:   // the planner, on this mission's name
            if (hit.value >= 0 && hit.value < (int)MissionBook::all().size()) {
                openGrindFor(fillSlots(toW(MissionBook::all()[(size_t)hit.value].title)));
            }
            return true;
        default:
            return false;
    }
}

bool MinerGUI::missionsDbKey(WPARAM key) {
    if (dbTyping_) {
        // Esc empties the finder first and hands the keys back second.
        if (key == VK_ESCAPE) {
            if (!dbQuery_.empty()) {
                dbQuery_.set({});
                dbScroll_ = 0;
                dbOpen_ = -1;
            } else {
                dbTyping_ = false;
            }
            return true;
        }
        // the finder's own keys: the caret, Ctrl+A and what is marked,
        // Backspace and Delete, the clipboard, undo
        const FieldKey done = fieldKey(dbQuery_, key, grind_);
        if (done == FieldKey::Edited) {
            // the list is another list now: from the top, nothing unfolded
            dbScroll_ = 0;
            dbOpen_ = -1;
        }
        if (done != FieldKey::Other) return true;
    }
    switch (key) {
        case VK_ESCAPE:
            // the lists open first, then the finder, then FROM, TYPE and
            // LEGAL, then the open row - and only then the window
            if (dbFactionPick_ || dbTypePick_) {
                dbFactionPick_ = dbTypePick_ = false;
                return true;
            }
            if (!dbQuery_.empty()) {
                dbQuery_.set({});
                dbScroll_ = 0;
                dbOpen_ = -1;
                return true;
            }
            if (!dbFactions_.empty() || !dbType_.empty() || dbLegal_ != 0) {
                dbFactions_.clear();
                dbType_.clear();
                dbLegal_ = 0;
                dbScroll_ = 0;
                dbOpen_ = -1;
                return true;
            }
            if (dbOpen_ >= 0) {
                dbOpen_ = -1;
                return true;
            }
            return false;
        case VK_DOWN:
        case VK_UP:
            dbScroll_ = (std::max)(0, dbScroll_ + (key == VK_DOWN ? 1 : -1));
            return true;
        case VK_HOME:
            dbScroll_ = 0;
            return true;
        default:
            return false;
    }
}

}  // namespace SCMiner
