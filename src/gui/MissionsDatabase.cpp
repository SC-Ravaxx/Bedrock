// The Missions window (the grind window, see GrindPlanner.cpp): its head on
// both tabs, and the Database tab - every mission of the game files, with or
// without blueprints (MissionBook.h). The Grind Planner tab is GrindList.cpp.
#include "Cockpit.h"
#include "Lang.h"
#include "MissionBook.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace SCMiner {

namespace K = cockpit;

namespace {

// The list as a panel (missions_cockpit.png), px at 100 %: a row of two lines and their baselines, the columns of the
// second line from the row's left, and the others from its right
constexpr float DB_ROW = 42.0f, DB_LINE_1 = 19.0f, DB_LINE_2 = 36.0f;
constexpr float DB_TYPE_X = 182.0f, DB_LIGHT_X = 280.0f, DB_FACT_GAP = 16.0f;
constexpr float DB_RANK_R = 466.0f, DB_GAIN_R = 270.0f, DB_BLUEPRINTS_R = 160.0f, DB_WHERE_W = 150.0f;

// 12,600 - as the game writes reputation
std::wstring groupedNumber(long long v) {
    std::wstring digits = std::to_wstring(v < 0 ? -v : v);
    for (int at = (int)digits.size() - 3; at > 0; at -= 3) digits.insert((size_t)at, L",");
    return (v < 0 ? L"-" : L"") + digits;
}

// "+300", or "+100–300" where a mission's contracts differ
std::wstring gainText(long long low, long long high) { return L"+" + spanText(low, high); }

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

// A mission's two lines from `top`: its name, rank, standing, recipes and places, and under them the outfit, the tab,
// the game's word for an unlawful one, the other ladders and Pyro's regions. `left` and `right` are the columns' ends.
void drawDbRow(Gdiplus::Graphics& g, float s, const MissionEntry& e, float left, float right, float top, bool open) {
    const float line1 = top + DB_LINE_1 * s, line2 = top + DB_LINE_2 * s;
    const float rankX = right - DB_RANK_R * s, gainRight = right - DB_GAIN_R * s;
    const float bpRight = right - DB_BLUEPRINTS_R * s, whereW = DB_WHERE_W * s;
    const Gdiplus::Color faint = COL_TEXT_FAINT;

    K::text(g, s, left, line1, K::cut(g, s, fillSlots(toW(e.title)), K::Style::Strong, rankX - 24 * s - left),
            K::Style::Strong, open ? COL_ACCENT : COL_TEXT);
    // each part in its column, or a gap behind the one before where that runs long
    float end = left;
    auto next = [&](float column) { return (std::max)(left + column * s, end + DB_FACT_GAP * s); };
    if (!e.contractor.empty()) {
        end = K::iconValue(g, s, left, line2, K::Icon::Shield, toW(e.contractor), COL_TEXT_DIM, K::Style::Small, &faint);
    }
    if (!e.type.empty()) {
        end = K::iconValue(g, s, next(DB_TYPE_X), line2, K::Icon::Tag, toW(e.type), COL_TEXT_DIM, K::Style::Small, &faint);
    }
    if (e.legal & 2) {
        end = K::stateLight(g, s, next(DB_LIGHT_X), line2, e.legal == 3 ? tr(L"Partly unverified") : tr(L"Unverified"),
                            COL_RED, K::Align::Left);
    }

    const std::wstring rank = toW(MissionBook::rankName(e.lowest));
    K::text(g, s, rankX, line1,
            K::cut(g, s, rank.empty() ? std::wstring(tr(L"Any")) : rank, K::Style::Body, gainRight - 58 * s - rankX),
            K::Style::Body, rank.empty() ? COL_TEXT_DIM : COL_TEXT);
    // STANDING: what one run adds on its ladder, other ladders under it
    if (e.gainLadder >= 0) {
        K::text(g, s, gainRight, line1, gainText(e.gainLow, e.gainHigh), K::Style::Number, COL_TEXT, K::Align::Right);
        std::wstring more;
        const std::wstring ladder = ladderWord(e.gainLadder);
        if (ladder != L"Standing") more = ladder;
        for (const auto& o : e.others) {
            if (o.ladder < 0 || o.ladder >= REP_LADDER_COUNT || o.high <= 0) continue;
            if (!more.empty()) more += L"  \u00B7  ";
            more += gainText(o.low, o.high) + L" " + ladderWord(o.ladder);
        }
        const float room = gainRight - (std::max)(gainRight - 160 * s, end + DB_FACT_GAP * s);
        K::text(g, s, gainRight, line2, K::cut(g, s, more, K::Style::Small, room), K::Style::Small, COL_TEXT_FAINT,
                K::Align::Right);
    }
    if (e.recipes > 0) {
        std::wstring unit = e.recipes == 1 ? tr(L" recipe") : tr(L" recipes");
        unit.erase(0, unit.find_first_not_of(L' '));   // the kit sets the unit's gap itself
        K::keyValue(g, s, bpRight, line1, std::to_wstring(e.recipes), unit, COL_TEXT, K::Align::Right, K::Style::Number);
    } else {
        K::text(g, s, bpRight, line1, tr(L"None"), K::Style::Body, COL_TEXT_FAINT, K::Align::Right);
    }
    // WHERE: the systems, and Pyro's regions under them
    K::text(g, s, right, line1, K::cut(g, s, toW(e.where), K::Style::Body, whereW), K::Style::Body, COL_TEXT_DIM,
            K::Align::Right);
    if (!e.regions.empty()) {
        K::text(g, s, right, line2, K::cut(g, s, tr(L"in ") + toW(e.regions), K::Style::Small, whereW), K::Style::Small,
                COL_ACCENT, K::Align::Right);
    }
}

}  // namespace

void MinerGUI::closeListPanel(Gdiplus::Graphics& g, float s, const Gdiplus::RectF& r) {
    const float cut = K::PANEL_CUT * s;
    Gdiplus::GraphicsPath corner;   // what a row's ground painted past the cut
    corner.StartFigure();
    corner.AddLine(r.GetRight() - cut, r.GetBottom(), r.GetRight(), r.GetBottom());
    corner.AddLine(r.GetRight(), r.GetBottom(), r.GetRight(), r.GetBottom() - cut);
    corner.CloseFigure();
    Gdiplus::SolidBrush page(COL_BG);
    g.FillPath(&page, &corner);
    K::panel(g, s, r.X, r.Y, r.Width, r.Height, Gdiplus::Color(0, 0, 0, 0));
}

int MinerGUI::scrollShowing(int scroll, int open, float step, float openHeight, float room) {
    return open > scroll && (float)(open - scroll) * step + openHeight > room ? open : scroll;
}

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
    Gdiplus::Font chipFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::SolidBrush redBrush(COL_RED);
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

    // ---- the list: one panel, the column labels under its head ----
    const float s = scaleF(1.0f);
    const float panelTop = std::floor(bottom + scaleF(10) + 0.5f);
    const float inLeft = M + K::PANEL_PAD * s, inRight = right - K::PANEL_PAD * s;
    const float rowsTop = panelTop + (K::HEAD_H + 1 + K::LABEL_ROW) * s;
    const float rowStep = DB_ROW * s;
    const float valueAsc = grindAscent(g, valueFont);

    const float footY = (float)ch - scaleF(30);
    dbScroll_ = std::clamp(dbScroll_, 0, (std::max)(0, count - 1));

    // The open row's card: the facts the Blueprints window's contract card
    // gives, for any contract, at the left; its career under them; the
    // briefing at the right. One routine lays the left side out twice, to
    // measure and to draw.
    const float valueX = inLeft + scaleF(150);
    const float leftEnd = inLeft + scaleF(440);
    const float briefX = inLeft + scaleF(470);
    const float briefW = inRight - briefX;
    auto cardLeft = [&](const MissionEntry& e, int self, float y0, bool draw) -> float {
        const MissionFacts& f = MISSION_FACTS[e.lowest];
        float cy = y0;
        if (f.score > 0) {
            if (draw) {
                K::groupLabel(g, s, inLeft, cy + scaleF(12), tr(L"DIFFICULTY"));
                // seven parts of 13 px, as many as the game's scale has
                const float barW = scaleF(7 * 13 + 6 * 4);
                K::segBar(g, s, valueX, cy + scaleF(6), barW, f.score / 70.0,
                          {.h = 5, .parts = 7, .gap = 4, .partial = true});
                std::wstringstream score;
                score << std::fixed << std::setprecision(1) << (f.score / 10.0);
                const float sx = valueX + barW + scaleF(12);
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
            if (draw) K::rowRule(g, s, inLeft, cy, leftEnd - inLeft);
            cy += scaleF(12);
        }
        auto row = [&](const wchar_t* label, const std::wstring& value, const Gdiplus::Brush* ink) {
            if (draw) {
                K::groupLabel(g, s, inLeft, cy + scaleF(12), label);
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
                K::groupLabel(g, s, inLeft, cy + scaleF(12), tr(L"BLUEPRINTS"));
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
        if (terms.cooldown.high) row(tr(L"AFTER COMPLETION"), blockedText(terms.cooldown.low, terms.cooldown.high), &textBrush);
        if (f.respawn) {
            std::wstring back = std::to_wstring(f.respawn) + tr(L" min after it ends");
            if (f.respawnVar) back += L"  (\u00B1" + std::to_wstring(f.respawnVar) + L")";
            row(tr(L"OFFERED AGAIN"), back, &textBrush);
        }
        if (terms.abandon.high) row(tr(L"AFTER ABANDONING"), blockedText(terms.abandon.low, terms.abandon.high), &textBrush);
        if (terms.onceOnly) row(tr(L"REPEATABLE"), tr(L"No - Once only"), &redBrush);
        // The career it is a rung of: the contracts its handler offers, by
        // rank - what came before it and what it leads to
        const std::vector<int> rungs = MissionBook::career(e.lowest);
        if (rungs.size() > 1) {
            cy += scaleF(8);
            if (draw) K::groupLabel(g, s, inLeft, cy + scaleF(12), tr(L"BY RANK"));
            cy += scaleF(19);
            const size_t most = 8;
            for (size_t k = 0; k < rungs.size() && k < most; k++) {
                const int c = rungs[k];
                const bool mine = REP_CONTRACTS[c].title == e.title;
                if (draw) {
                    const std::wstring rank = toW(MissionBook::rankName(c));
                    g.DrawString(rank.empty() ? tr(L"Any rank") : rank.c_str(), -1, &valueFont,
                                 Gdiplus::RectF(inLeft - scaleF(20), cy, scaleF(142), scaleF(16)), &rightCut,
                                 mine ? &textBrush : &faintBrush);
                    const float dx = inLeft + scaleF(131), dy = cy + valueAsc - scaleF(4);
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
                                 Gdiplus::RectF(inLeft + scaleF(143), cy, leftEnd - inLeft - scaleF(143), scaleF(16)), &leftCut,
                                 mine ? &textBrush : &dimBrush);
                }
                cy += scaleF(16);
            }
            if (rungs.size() > most) {
                if (draw) {
                    const std::wstring more = L"+" + std::to_wstring(rungs.size() - most) + tr(L" more");
                    g.DrawString(more.c_str(), -1, &subFont, Gdiplus::PointF(inLeft + scaleF(143), cy), &faintBrush);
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
    // to the top; one taller than the list is cut at the panel's end.
    // Scrolled afterwards, the list goes where the wheel takes it.
    const float listEnd = footY - scaleF(12);
    const float rowsEnd = listEnd - scaleF(4);        // ...and under the last row the panel's own 4 px
    const float cardIn = (DB_ROW + 8) * s;            // row top to the open row's card
    const float openH = cardIn + openBody + scaleF(10);
    if (dbBringOpen_ && openShown) dbScroll_ = scrollShowing(dbScroll_, openAt, rowStep, openH, rowsEnd - rowsTop);
    dbBringOpen_ = false;

    // how many rows the panel holds and how far down they reach: an open one
    // needs room for its head only
    int drawn = 0;
    float rowsBottom = rowsTop;
    for (int k = dbScroll_; k < count && rowsBottom + rowStep <= rowsEnd; k++, drawn++) {
        rowsBottom += k == openAt ? (std::min)(openH, rowsEnd - rowsBottom) : rowStep;
    }

    const Gdiplus::RectF frame(M, panelTop, right - M,
                               list.empty() ? (K::HEAD_H + 1 + 40) * s : rowsBottom - panelTop + scaleF(4));
    K::panel(g, s, frame.X, frame.Y, frame.Width, frame.Height);
    const K::Head head = K::panelHead(g, s, frame.X, frame.Y, frame.Width, K::Icon::Document, tr(L"MISSION"));
    if (list.empty()) {
        const std::wstring why = !dbQuery_.empty() ? fill(tr(L"No mission matches \u201C{0}\u201D"), {Chars::toWide(dbQuery_.text())})
                                                   : std::wstring(tr(L"No mission with these filters"));
        K::text(g, s, inLeft, head.content + scaleF(25), K::cut(g, s, why, K::Style::Small, inRight - inLeft),
                K::Style::Small, COL_TEXT_DIM);
    } else {
        K::columnLabels(g, s, head.content,
                        {{inRight - DB_RANK_R * s, tr(L"RANK")},
                         {inRight - DB_GAIN_R * s, tr(L"STANDING"), K::Align::Right},
                         {inRight - DB_BLUEPRINTS_R * s, tr(L"BLUEPRINTS"), K::Align::Right},
                         {inRight, tr(L"WHERE"), K::Align::Right}});
    }

    float y = rowsTop;
    for (int k = dbScroll_; k < dbScroll_ + drawn; k++) {
        const int idx = list[(size_t)k];
        const bool open = dbOpen_ == idx;
        const float rowH = open ? (std::min)(openH, rowsEnd - y) : rowStep;
        const Gdiplus::RectF band(M, y, right - M, rowH);
        if (k > dbScroll_) K::rowRule(g, s, frame.X, y, frame.Width);
        if (open) {
            // marked on its head, and the mark runs down the card
            K::rowGround(g, s, frame.X, y, frame.Width, rowStep);
            if (rowH > rowStep) g.FillRectangle(&accentBrush, frame.X, y + rowStep, scaleF(2), rowH - rowStep);
        } else if (isHot(hoverGrind_, band)) {
            K::rowGround(g, s, frame.X, y, frame.Width, rowStep, K::RowKind::Hovered);
        }
        drawDbRow(g, s, book[(size_t)idx], inLeft, inRight, y, open);

        if (open) {
            const float cardTop = y + cardIn;
            // (a card taller than the list is cut at the panel's end)
            g.SetClip(Gdiplus::RectF(0, 0, (float)cw, y + rowH));
            cardLeft(book[(size_t)idx], idx, cardTop, true);
            if (!briefLines.empty()) {
                K::groupLabel(g, s, briefX, cardTop + scaleF(12), tr(L"BRIEFING"));
                // as many lines as the card holds; the last of a cut one ends in "..."
                const float firstY = cardTop + scaleF(20);
                const int room = (int)std::floor((y + rowH - scaleF(4) - firstY) / briefLineH);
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
        y += rowH;
    }
    if (!list.empty()) closeListPanel(g, s, frame);

    // ---- the foot ----
    hairline(g, M, footY - scaleF(6), right);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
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
