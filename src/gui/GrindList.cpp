// The grind planner's list of sets and missions (paintGrindList).
#include "Cockpit.h"
#include "Lang.h"

namespace SCMiner {

namespace K = cockpit;

// The list as a panel (missions_cockpit.png), px at 100 %: a row of two lines and their baselines; the facts' columns
// from the row's left, the figures' right ends from its right, and where the title line has to end
static constexpr float GRIND_ROW = 48.0f, GRIND_LINE_1 = 20.0f, GRIND_LINE_2 = 38.0f;
static constexpr float GRIND_RANKS_X = 156.0f, GRIND_OPEN_X = 380.0f, GRIND_FACT_GAP = 16.0f;
static constexpr float GRIND_TITLE_R = 300.0f, GRIND_MISSING_R = 234.0f, GRIND_REPEATS_R = 132.0f;
static constexpr float GRIND_BAR_W = 70.0f, GRIND_WHERE_W = 124.0f;

// Pyro is cut into four contract regions, and which one you stand in decides
// what a mission there can drop - each region has its own reward pool. The
// tables carry that in the system field, "Pyro: Bloom", "Pyro: Pyro I, Monox",
// so the part after the colon is the jurisdiction the contract wants you in.
// Stanton and Nyx name none: the whole system is one. "everywhere" is Pyro's
// own word for a contract that is not tied to a region, and that is no
// condition at all, so it reads as none here.
static std::string jurisdictionOf(const CraftSource& src) {
    const std::string where = src.system ? src.system : "";
    const size_t colon = where.find(": ");
    if (colon == std::string::npos) return "";
    const std::string region = where.substr(colon + 2);
    return region == "everywhere" ? std::string() : region;
}

// 12,600 - reputation, as the game writes it
static std::wstring grouped(long long v) {
    std::wstring digits = std::to_wstring(v < 0 ? -v : v);
    for (int at = (int)digits.size() - 3; at > 0; at -= 3) digits.insert((size_t)at, L",");
    return (v < 0 ? L"-" : L"") + digits;
}

// ...and the same, rounded the way "about" is meant: to tens below a
// thousand, to hundreds above. The figure is a floor worked out of the logs,
// and 12,600 says that better than 12,575.
static std::wstring roughly(long long v) {
    const long long step = v < 1000 ? 10 : 100;
    return grouped((v + step / 2) / step * step);
}

// "27 Mar" of a log stamp, "2026-03-27T16:52:00.000"
static std::wstring dayOf(const std::string& stamp) {
    static const wchar_t* const MONTHS[] = {TR_NOOP(L"Jan"), TR_NOOP(L"Feb"), TR_NOOP(L"Mar"), TR_NOOP(L"Apr"), TR_NOOP(L"May"), TR_NOOP(L"Jun"),
                                            TR_NOOP(L"Jul"), TR_NOOP(L"Aug"), TR_NOOP(L"Sep"), TR_NOOP(L"Oct"), TR_NOOP(L"Nov"), TR_NOOP(L"Dec")};
    if (stamp.size() < 10) return L"";
    const int m = std::atoi(stamp.substr(5, 2).c_str()), d = std::atoi(stamp.substr(8, 2).c_str());
    if (m < 1 || m > 12 || d < 1) return L"";
    return std::to_wstring(d) + L" " + tr(MONTHS[m - 1]);
}

MinerGUI::GrindWords MinerGUI::grindWords(int rungs, const std::wstring& low, const std::wstring& high, int open,
                                          bool later) {
    GrindWords words;
    if (rungs <= 1) {
        words.ranks = low;
    } else if (low.empty() || high.empty()) {
        words.ranks = std::to_wstring(rungs) + tr(L" missions");
    } else {
        // the ladder and how far it reaches - not a count of table rows, which means nothing to a player
        const bool one = standingRank(fromW(low).c_str()) == standingRank(fromW(high).c_str());
        words.ranks = one ? low : low + L" \u2192 " + high;
    }
    if (open < 0 || rungs <= 0) return words;
    words.locked = open == 0;
    if (rungs == 1) {
        words.available = open ? tr(L"Available") : later ? tr(L"Not available yet") : tr(L"No longer offered");
    } else if (open == rungs) {
        words.available = tr(L"All ") + std::to_wstring(rungs) + tr(L" available");
    } else if (open == 0) {
        words.available = later ? fill(tr(L"None of {0} available yet"), {std::to_wstring(rungs)})
                                : std::wstring(tr(L"None offered anymore"));
    } else {
        words.available = std::to_wstring(open) + tr(L" of ") + std::to_wstring(rungs) + tr(L" available");
    }
    return words;
}

std::wstring MinerGUI::alsoPaysWords(int sets) {
    return tr(L"also pays ") + std::to_wstring(sets) + (sets == 1 ? tr(L" more set") : tr(L" more sets"));
}

void MinerGUI::paintGrindList(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font chipFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::StringFormat centre;
    centre.SetAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetLineAlignment(Gdiplus::StringAlignmentCenter);

    const float M = (float)scale(MARGIN);
    const float right = (float)cw - M;
    // A row is a band from margin to margin that lights under the pointer
    // and opens into a card, so what is written in it keeps clear of the
    // band's edges. Everything else on the page keeps to the same inset -
    // the filter row, the column heads, the foot - which is also where the
    // title's own words start, so the page has one edge of text at the left
    // and one at the right, and only the bands and rules reach the margin.
    const float padX = scaleF(14);
    const float left = M + padX;
    const float edge = right - padX;
    const std::vector<GrindSet> sets = grindSets();
    const unsigned want = grindMask();

    {
        const int missing = CRAFT_BLUEPRINT_COUNT - ownedCount();
        int here = 0;
        for (const auto& set : sets) here += (set.inSystem > 0) ? 1 : 0;
        std::wstring sub = std::to_wstring(missing) + tr(L" recipes not in library  \u00B7  ");
        if (grindQuery_.empty() && grindGroup_ < 0 && grindFactions_.empty()) {
            if (grindOpenOnly_ && ranksKnown_) {
                sub += std::to_wstring((int)sets.size()) + tr(L" of ") + std::to_wstring((int)grindSets(false).size()) +
                       tr(L" reward sets have an available mission");
            } else {
                sub += std::to_wstring((int)sets.size()) + tr(L" reward sets still contain one");
            }
            if (here && here != (int)sets.size()) {
                sub += L", " + std::to_wstring(here) + tr(L" at your location");
            }
        } else {
            // the finder or FROM narrowed it: say so, against the whole
            const int all = (int)grindSets(false).size();
            sub += grindGroup_ >= 0 ? tr(L"One set, from a contract card  \u00B7  ")
                                    : std::to_wstring((int)sets.size()) + tr(L" of ") + std::to_wstring(all) +
                                          tr(L" sets match  \u00B7  ");
            sub += tr(L"Esc to clear");
        }
        paintMissionsHead(g, cw, sub);
    }

    // ---- the system chips ----
    {
        float fx = left;
        const float fy = (float)scale(62);
        const float chipH = scaleF(22);
        g.DrawString(tr(L"SYSTEM"), -1, &headFont, Gdiplus::PointF(fx, fy + scaleF(5)), &faintBrush);
        fx += scaleF(54);
        // Pills: the chosen one lit the way every chosen thing in the app
        // is, the others a raised surface with no frame round it
        auto chip = [&](const wchar_t* label, int value) {
            Gdiplus::RectF w;
            g.MeasureString(label, -1, &chipFont, Gdiplus::PointF(0, 0), &w);
            const Gdiplus::RectF box(fx, fy, w.Width + scaleF(20), chipH);
            const bool on = (grindSystem_ == value);
            const bool hot = isHot(hoverGrind_, box);
            if (on) {
                drawButton(g, box, label, chipFont, ButtonKind::Selected, hot, chipH / 2.0f);
            } else {
                fillRoundRect(g, box, chipH / 2.0f, hot ? COL_HOVER : COL_CARD_HI);
                g.DrawString(label, -1, &chipFont, box, &centre, hot ? &textBrush : &dimBrush);
            }
            grindHits_.push_back({box, 1, value});
            fx += box.Width + scaleF(6);
        };
        chip(tr(L"Current location"), 0);
        for (int i = 1; i <= 3; i++) chip(CRAFT_SYSTEM_NAMES[i], i);
        chip(tr(L"All locations"), 4);
        // ...and apart from them a switch of its own: only the sets with a
        // mission the game offers the player at their rank
        if (ranksKnown_) {
            fx += scaleF(10);
            const wchar_t* label = tr(L"Open to me");
            Gdiplus::RectF w;
            g.MeasureString(label, -1, &chipFont, Gdiplus::PointF(0, 0), &w);
            const Gdiplus::RectF box(fx, fy, w.Width + scaleF(20), chipH);
            const bool hot = isHot(hoverGrind_, box);
            if (grindOpenOnly_) {
                drawButton(g, box, label, chipFont, ButtonKind::Selected, hot, chipH / 2.0f);
            } else {
                fillRoundRect(g, box, chipH / 2.0f, hot ? COL_HOVER : COL_CARD_HI);
                g.DrawString(label, -1, &chipFont, box, &centre, hot ? &textBrush : &dimBrush);
            }
            grindHits_.push_back({box, 7, 0});
            fx += box.Width + scaleF(6);
        }

        // The finder, at the row's right. Words of a mission's name, a
        // blueprint's or an outfit's; the list keeps the sets that hold them all.
        // It is the way in from the game's side (a mission seen on the contract
        // board) and from the recipe's side, when the Blueprints window sends a
        // recipe's name over.
        {
            const float boxW = scaleF(250);
            const Gdiplus::RectF box(edge - boxW, fy, boxW, chipH);
            const float round = chipH / 2.0f;
            const bool hot = isHot(hoverGrind_, box);
            fillRoundRect(g, box, round, grindTyping_ ? COL_CARD_HI : (hot ? COL_HOVER : COL_CARD_HI));
            if (grindTyping_) {
                // a soft ring of amber outside the line: the keys are in here
                const float ring = scaleF(2);
                strokeRoundRect(g,
                                Gdiplus::RectF(box.X - ring, box.Y - ring, box.Width + 2 * ring,
                                               box.Height + 2 * ring),
                                round + ring, tint(COL_ACCENT, 46), ring);
                strokeRoundRect(g, box, round, tint(COL_ACCENT, 210));
            }
            // a lens at the left, so the box reads as a search before a word
            // is in it
            {
                Gdiplus::Pen lens(grindTyping_ ? COL_ACCENT : COL_TEXT_FAINT, scaleF(1.4f));
                lens.SetStartCap(Gdiplus::LineCapRound);
                lens.SetEndCap(Gdiplus::LineCapRound);
                const float r = scaleF(3.8f);
                const float lx = box.X + scaleF(14), ly = box.Y + chipH / 2.0f - scaleF(1);
                g.DrawEllipse(&lens, lx - r, ly - r, 2 * r, 2 * r);
                const float rim = r * 0.72f;   // where the handle leaves the glass, at 45 degrees
                g.DrawLine(&lens, lx + rim, ly + rim, lx + rim + scaleF(3), ly + rim + scaleF(3));
            }
            Gdiplus::StringFormat oneLine;
            oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            const Gdiplus::RectF typed(box.X + scaleF(24), box.Y, box.Width - scaleF(34), box.Height);
            const std::u32string& text = grindQuery_.text();
            const std::wstring shown = Chars::toWide(text);
            if (grindQuery_.empty() && !grindTyping_) {
                g.DrawString(tr(L"Search missions, outfits or blueprints"), -1, &subFont, typed, &oneLine, &faintBrush);
            } else {
                // what is marked (Ctrl+A, Shift with an arrow) behind the words
                if (grindTyping_ && grindQuery_.marked()) {
                    drawTypedMark(g, shown, wideAt(text, grindQuery_.markFrom()), wideAt(text, grindQuery_.markTo()),
                                  subFont, Gdiplus::PointF(typed.X, typed.Y), &oneLine, box.Y + scaleF(5),
                                  box.Height - scaleF(10), typed.GetRight());
                }
                g.DrawString(shown.c_str(), -1, &subFont, typed, &oneLine, &textBrush);
            }
            if (grindTyping_) {
                drawSearchCaret(g, shown, subFont, typed, oneLine, box, scaleF(1), wideAt(text, grindQuery_.caret()));
            }
            grindHits_.push_back({box, 4, 0});
        }
    }

    // ---- FROM: the outfits ----
    // The Blueprints window's control: "Any", or the outfits picked, their
    // chips in lines under the row while it is open, the outfit with the
    // most sets in the list first. One picked and since gone from the list
    // keeps its chip, or there would be no way back out of it.
    float rankTop = 0.0f;
    {
        const float fy = (float)scale(90);
        const float s = scaleF(1.0f);
        const float ctrlH = scaleF(26), chipH = scaleF(22), pad = scaleF(8);
        Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        g.DrawString(tr(L"FROM"), -1, &headFont, Gdiplus::PointF(left, fy + scaleF(7)), &faintBrush);
        std::vector<Segment> from(2);
        from[0].text = tr(L"Any");
        from[0].on = grindFactions_.empty();
        from[1].text = tr(L"Select faction");
        if (!grindFactions_.empty()) from[1].text += L"  \u00B7  " + std::to_wstring((int)grindFactions_.size());
        from[1].on = !grindFactions_.empty();
        from[1].open = grindFactionPick_;
        from[1].chevron = true;
        const std::vector<Gdiplus::RectF> places =
            drawSegmented(g, left + scaleF(54), fy, ctrlH, from, chipFont, figureFont, pad, s, hoverGrind_);
        grindHits_.push_back({places[0], 10, -1});
        grindHits_.push_back({places[1], 11, grindFactionPick_ ? 0 : 1});
        float bottom = fy + ctrlH;
        grindFactionHits_.clear();
        if (grindFactionPick_) {
            std::vector<std::pair<std::string, int>> outfits;   // and the sets of the list each feeds
            for (const auto& set : grindSets(true, false)) {
                std::vector<std::string> feeding;
                for (int i : poolGroups()[set.group]) {
                    const char* outfit = CRAFT_SOURCES[i].faction;
                    if (*outfit && std::find(feeding.begin(), feeding.end(), outfit) == feeding.end()) {
                        feeding.push_back(outfit);
                    }
                }
                for (const auto& outfit : feeding) {
                    auto at = std::find_if(outfits.begin(), outfits.end(),
                                           [&](const std::pair<std::string, int>& o) { return o.first == outfit; });
                    if (at == outfits.end()) outfits.push_back({outfit, 1});
                    else at->second++;
                }
            }
            std::stable_sort(outfits.begin(), outfits.end(),
                             [](const std::pair<std::string, int>& a, const std::pair<std::string, int>& b) {
                                 return a.second > b.second;
                             });
            for (const auto& picked : grindFactions_) {
                if (std::find_if(outfits.begin(), outfits.end(), [&](const std::pair<std::string, int>& o) {
                        return o.first == picked;
                    }) == outfits.end()) {
                    outfits.push_back({picked, 0});
                }
            }
            Gdiplus::StringFormat oneLine;
            oneLine.SetAlignment(Gdiplus::StringAlignmentCenter);
            oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            const float radius = (R_CONTROL - SEGMENT_INSET) * s;
            float px = left, py = bottom + scaleF(8);
            for (const auto& outfit : outfits) {
                const bool on = std::find(grindFactions_.begin(), grindFactions_.end(), outfit.first) !=
                                grindFactions_.end();
                const std::wstring text = toW(outfit.first);
                Gdiplus::RectF w;
                g.MeasureString(text.c_str(), -1, &chipFont, Gdiplus::PointF(0, 0), &w);
                const float pw = w.Width + 2.0f * pad;
                if (px > left && px + pw > edge) {
                    px = left;
                    py += chipH + scaleF(6);
                }
                const Gdiplus::RectF box(px, py, pw, chipH);
                fillRoundRect(g, box, radius, COL_CARD_HI);
                Gdiplus::SolidBrush ink(choiceFace(g, box, radius, on, isHot(hoverGrind_, box), false));
                g.DrawString(text.c_str(), -1, &chipFont, box, &oneLine, &ink);
                grindHits_.push_back({box, 10, (int)grindFactionHits_.size()});
                grindFactionHits_.push_back(outfit.first);
                px += pw + scaleF(4);
            }
            if (!outfits.empty()) bottom = py + chipH;
        }
        rankTop = std::floor(bottom + scaleF(8) + 0.5f);
    }

    // ---- the player's rank with the outfits of the list ----
    // Out of their own logs, one per outfit and ladder, in the order the
    // list names them. A click opens the ladder's ranks under the pill, to
    // set the one held (paintGrindRankMenu).
    bool rankMenuAnchored = false;
    {
        const float ry = rankTop;
        const float pillH = scaleF(20);
        g.DrawString(tr(L"YOUR RANK"), -1, &headFont, Gdiplus::PointF(left, ry + scaleF(4)), &faintBrush);
        float rx = left + scaleF(74);
        Gdiplus::StringFormat oneLine;
        oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        std::vector<std::pair<int, int>> shown;
        for (const auto& set : sets) {
            for (int r : set.rungs) {
                const CraftSource& s = CRAFT_SOURCES[r];
                if (s.repFaction < 0 || s.repLadder < 0) continue;
                const std::pair<int, int> key{s.repFaction, s.repLadder};
                if (std::find(shown.begin(), shown.end(), key) == shown.end()) shown.push_back(key);
            }
        }
        if (!ranksKnown_ || shown.empty()) {
            const wchar_t* why = !ranksKnown_ ? tr(L"From game logs - Not known yet")
                                              : tr(L"No listed mission requires a rank");
            g.DrawString(why, -1, &subFont, Gdiplus::RectF(rx, ry, edge - rx, pillH), &oneLine, &faintBrush);
        } else {
            size_t k = 0;
            for (; k < shown.size(); k++) {
                const Standing st = standingOn(shown[k].first, shown[k].second);
                const RepLadder& lad = REP_LADDERS[shown[k].second];
                const std::wstring who = toW(REP_FACTIONS[shown[k].first].name);
                const std::wstring rank = toW(REP_RANKS[lad.first + st.rank].name);
                Gdiplus::RectF ww, rw;
                g.MeasureString(who.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &ww);
                g.MeasureString(rank.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &rw);
                const float pw = ww.Width + rw.Width + scaleF(36);
                const float reserve = (k + 1 < shown.size()) ? scaleF(62) : 0.0f;
                if (rx + pw + reserve > edge) break;
                const Gdiplus::RectF pill(rx, ry, pw, pillH);
                const int key = (shown[k].first << 8) | shown[k].second;
                const bool menuOpen = grindRankMenu_ == key;
                const bool hot = isHot(hoverGrind_, pill);
                fillRoundRect(g, pill, pillH / 2.0f, (hot || menuOpen) ? COL_HOVER : COL_CARD);
                g.DrawString(who.c_str(), -1, &subFont, Gdiplus::RectF(pill.X + scaleF(9), ry, ww.Width + scaleF(2), pillH),
                             &oneLine, &dimBrush);
                g.DrawString(rank.c_str(), -1, &subFont,
                             Gdiplus::RectF(pill.X + scaleF(12) + ww.Width, ry, rw.Width + scaleF(2), pillH), &oneLine,
                             &textBrush);
                drawChevron(g, pill.GetRight() - scaleF(13), ry + pillH / 2.0f, scaleF(1), menuOpen,
                            (hot || menuOpen) ? COL_TEXT : COL_TEXT_DIM);
                grindHits_.push_back({pill, 9, key});
                if (menuOpen) {
                    grindRankAnchor_ = pill;
                    rankMenuAnchored = true;
                }
                rx += pw + scaleF(6);
            }
            if (k < shown.size()) {
                const std::wstring more = L"+" + std::to_wstring(shown.size() - k) + tr(L" more");
                g.DrawString(more.c_str(), -1, &subFont, Gdiplus::RectF(rx + scaleF(2), ry, edge - rx, pillH), &oneLine,
                             &faintBrush);
            }
        }
    }
    // a list whose pill is gone - the list narrowed past it, the ranks not
    // read yet - goes with it
    if (!rankMenuAnchored) grindRankMenu_ = -1;

    // ---- the list: one panel, a row a set, the open one's content under its head ----
    const float s = scaleF(1.0f);
    const float panelTop = rankTop + scaleF(30);
    const float inLeft = M + K::PANEL_PAD * s, inRight = right - K::PANEL_PAD * s;
    const float rowsTop = panelTop + (K::HEAD_H + 1 + K::LABEL_ROW) * s;
    const float rowStep = GRIND_ROW * s;
    const float footY = (float)ch - scaleF(30);
    const float rowsEnd = footY - scaleF(14);   // the panel's own 4 px and the room over the foot's rule
    grindScroll_ = std::clamp(grindScroll_, 0, (std::max)(0, (int)sets.size() - 1));
    const bool openShown = grindOpen_ >= grindScroll_ && grindOpen_ < (int)sets.size();
    const float detailsH = openShown ? drawGrindDetails(g, sets[(size_t)grindOpen_], inLeft, inRight, 0, false) : 0.0f;
    auto heightOf = [&](int i) { return i == grindOpen_ ? rowStep + detailsH : rowStep; };
    // a set just opened that would not fit under the rows above it comes up to the top
    if (grindBringOpen_ && openShown) {
        grindScroll_ = scrollShowing(grindScroll_, grindOpen_, rowStep, rowStep + detailsH, rowsEnd - rowsTop);
    }
    grindBringOpen_ = false;

    // the rows that fit whole; a first one too tall for the panel is cut at its end
    int drawn = 0;
    float rowsBottom = rowsTop;
    for (int i = grindScroll_; i < (int)sets.size() && (drawn == 0 || rowsBottom + heightOf(i) <= rowsEnd); i++, drawn++) {
        rowsBottom = (std::min)(rowsEnd, rowsBottom + heightOf(i));
    }

    std::wstring why;   // an empty list says why
    if (sets.empty()) {
        std::wstring outfits;
        for (const auto& outfit : grindFactions_) outfits += (outfits.empty() ? L"" : L", ") + toW(outfit);
        why = grindGroup_ >= 0 ? tr(L"All blueprints of this set are in your library")
              : !grindQuery_.empty()
                  ? tr(L"No missing blueprint matches \u201C") + Chars::toWide(grindQuery_.text()) +
                        tr(L"\u201D - Already in library, or no mission, "
                        L"blueprint or outfit with that name")
              : !grindFactions_.empty()
                  ? (grindOpenOnly_ && ranksKnown_ ? tr(L"No mission from ") + outfits + tr(L" is open to you")
                                                   : tr(L"Nothing left to earn from ") + outfits)
                  : tr(L"Nothing left to earn - Every reward set in the game files is in your library");
        why = fitLines(g, why, K::font(K::Style::Small, s), inRight - inLeft).text;
        rowsBottom = panelTop + (K::HEAD_H + 1 + 24 + 16 * (float)std::count(why.begin(), why.end(), L'\n')) * s;
    }

    const Gdiplus::RectF frame(M, panelTop, right - M, rowsBottom - panelTop + scaleF(sets.empty() ? 12.0f : 4.0f));
    K::panel(g, s, frame.X, frame.Y, frame.Width, frame.Height);
    const K::Head head = K::panelHead(g, s, frame.X, frame.Y, frame.Width, K::Icon::Document, tr(L"MISSION TO RUN"));
    Gdiplus::RectF mark;
    if (sets.empty()) {
        float base = head.content + 24 * s;
        for (size_t from = 0;; base += 16 * s) {
            const size_t at = why.find(L'\n', from);
            K::text(g, s, inLeft, base, why.substr(from, at == std::wstring::npos ? at : at - from), K::Style::Small,
                    COL_TEXT_DIM);
            if (at == std::wstring::npos) break;
            from = at + 1;
        }
    } else {
        K::columnLabels(g, s, head.content,
                        {{inRight - GRIND_MISSING_R * s, tr(L"STILL MISSING"), K::Align::Right},
                         {inRight - GRIND_REPEATS_R * s, tr(L"REPEATS"), K::Align::Right},
                         {inRight, tr(L"WHERE"), K::Align::Right}});
        // what the number does and does not know, behind a mark beside REPEATS
        mark = K::infoMark(g, s, inRight - (GRIND_REPEATS_R - 12) * s, head.content + 11.5f * s,
                           COL_TEXT_FAINT);
        grindHits_.push_back({mark, 12, 0});
    }

    float y = rowsTop;
    for (int i = grindScroll_; i < grindScroll_ + drawn; i++) {
        const GrindSet& set = sets[(size_t)i];
        const bool open = grindOpen_ == i;
        const float rowH = (std::min)(heightOf(i), rowsEnd - y);
        const Gdiplus::RectF band(M, y, right - M, rowH);
        if (i > grindScroll_) K::rowRule(g, s, frame.X, y, frame.Width);
        if (open) {
            // marked on its head, and the mark runs down what is open
            K::rowGround(g, s, frame.X, y, frame.Width, rowStep);
            g.FillRectangle(&accentBrush, frame.X, y + rowStep, scaleF(2), rowH - rowStep);
        } else if (isHot(hoverGrind_, band)) {
            K::rowGround(g, s, frame.X, y, frame.Width, rowStep, K::RowKind::Hovered);
        }
        drawGrindRow(g, set, inLeft, inRight, y, open);
        if (open) {
            g.SetClip(Gdiplus::RectF(0, 0, (float)cw, y + rowH));
            drawGrindDetails(g, set, inLeft, inRight, y + rowStep, true);
            g.ResetClip();
        }
        // (the row's own hit goes in after those of its contents: the first hit answers)
        grindHits_.push_back({band, 2, i});
        y += rowH;
    }
    if (!sets.empty()) closeListPanel(g, s, frame);

    // ---- the foot ----
    hairline(g, M, footY - scaleF(6), right);
    {
        Gdiplus::StringFormat rightAlign;
        rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
        std::wstring keys = tr(L"Click a row for missing blueprints  ·  Scroll "
                            L"with mouse wheel  ·  Esc: Close");
        if (drawn < (int)sets.size()) {
            keys = tr(L"Showing ") + std::to_wstring(grindScroll_ + 1) + L"–" +
                   std::to_wstring(grindScroll_ + drawn) + tr(L" of ") +
                   std::to_wstring((int)sets.size()) + L"  ·  " + keys;
        }
        g.DrawString(keys.c_str(), -1, &subFont,
                     Gdiplus::RectF(left, (float)ch - scaleF(18), edge - left, scaleF(16)), &rightAlign,
                     &faintBrush);
    }
    if (mark.Width > 0 && isHot(hoverGrind_, mark)) drawRepeatsNote(g, mark, inRight);
}

void MinerGUI::drawGrindRow(Gdiplus::Graphics& g, const GrindSet& set, float left, float right, float top, bool open) {
    const float s = scaleF(1.0f);
    const float line1 = top + GRIND_LINE_1 * s, line2 = top + GRIND_LINE_2 * s;
    const CraftSource& src = CRAFT_SOURCES[set.best];
    const Gdiplus::Color faint = COL_TEXT_FAINT;

    // The title line: the lead mission first, then the others in rank order as far as the line holds them, "+3" for
    // the rest, a chance payout's share and what else a run pays into. All of it ends before STILL MISSING's column.
    {
        std::vector<std::wstring> names{contractTitle(src)};
        for (size_t r = 0; r < set.rungs.size(); r++) {
            if ((int)r != set.lead) names.push_back(contractTitle(CRAFT_SOURCES[set.rungs[r]]));
        }
        const std::wstring payout = set.chance == 100 ? std::wstring() : std::to_wstring(set.chance) + tr(L" % payout");
        const std::wstring also = set.also.empty() ? std::wstring() : alsoPaysWords((int)set.also.size());
        const K::Chip count{.style = K::Style::Count};
        auto after = [&](size_t more) {   // what follows the names, `more` of them left out
            float w = more ? 8 * s + K::chipWidth(g, s, L"+" + std::to_wstring(more), count) : 0.0f;
            if (!payout.empty()) w += 8 * s + K::chipWidth(g, s, payout);
            if (!also.empty()) w += 12 * s + K::iconValueWidth(g, s, also);
            return w;
        };
        const float room = right - GRIND_TITLE_R * s - left;
        std::wstring head = names[0];
        size_t shown = 1;
        for (; shown < names.size(); shown++) {
            const std::wstring more = head + L"  \u00B7  " + names[shown];
            if (K::textWidth(g, s, more, K::Style::Strong) + after(names.size() - shown - 1) > room) break;
            head = more;
        }
        const size_t hidden = names.size() - shown;
        float x = K::text(g, s, left, line1, K::cut(g, s, head, K::Style::Strong, room - after(hidden)), K::Style::Strong,
                          open ? COL_ACCENT : COL_TEXT);
        if (hidden) x = K::chip(g, s, x + 8 * s, line1, L"+" + std::to_wstring(hidden), count).GetRight();
        if (!payout.empty()) x = K::chip(g, s, x + 8 * s, line1, payout).GetRight();
        if (!also.empty()) {
            K::iconValue(g, s, x + 12 * s, line1, K::Icon::Layers, also, COL_TEXT_DIM, K::Style::Small, &faint);
        }
    }

    // The facts: the outfit, how far up its ladder the set reaches and what is open of it, each in its column or a
    // gap behind the one before; the last is cut before the bar
    {
        // (a set can be fed only by contracts the files never name - see contractTitle)
        const std::wstring outfit = rawTitle(src.title) ? std::wstring(tr(L"Not named in game files")) : toW(src.faction);
        bool later = false;   // one of them asks for more than the player has yet
        for (int r : set.rungs) later = later || rungOpen(r) == -1;
        const bool ladder = set.rungs.size() > 1;
        const GrindWords words = grindWords((int)set.rungs.size(),
                                            toW(ladder ? CRAFT_SOURCES[set.rungs.front()].standing : src.standing),
                                            toW(ladder ? CRAFT_SOURCES[set.rungs.back()].standing : src.standing),
                                            set.open, later);
        const float stop = right - (GRIND_MISSING_R + GRIND_BAR_W + 6) * s;
        float end = left - GRIND_FACT_GAP * s;
        auto fact = [&](float column, K::Icon icon, const std::wstring& text) {
            if (text.empty()) return;
            const float x = (std::max)(left + column * s, end + GRIND_FACT_GAP * s);
            const float room = stop - x - K::iconValueWidth(g, s, L"");
            end = K::iconValue(g, s, x, line2, icon, K::cut(g, s, text, K::Style::Small, room), COL_TEXT_DIM,
                               K::Style::Small, &faint);
        };
        fact(0, K::Icon::Shield, outfit);
        fact(GRIND_RANKS_X, K::Icon::Rank, words.ranks);
        fact(GRIND_OPEN_X, words.locked ? K::Icon::Lock : K::Icon::Check, words.available);
    }

    // STILL MISSING, and under it how much of the set is in the library
    {
        const float x = right - GRIND_MISSING_R * s;
        const int whole = (std::max)(1, (std::max)(set.poolSize, set.poolCount));
        const float of = K::text(g, s, x, line1, tr(L"of ") + std::to_wstring(whole), K::Style::Small, COL_TEXT_DIM,
                                 K::Align::Right);
        K::text(g, s, of - 4 * s, line1, std::to_wstring(set.missing), K::Style::Number, COL_TEXT, K::Align::Right);
        K::segBar(g, s, x - GRIND_BAR_W * s, line2 - 6 * s, GRIND_BAR_W * s, (double)(whole - set.missing) / whole,
                  {.partial = true});
    }
    // REPEATS: the runs, and when - or where the log has this mission right now
    {
        const float x = right - GRIND_REPEATS_R * s;
        const float runs = K::text(g, s, x, line1, tr(L"runs"), K::Style::Small,
                                   set.inSystem ? COL_TEXT_DIM : COL_TEXT_FAINT, K::Align::Right);
        K::text(g, s, runs - 4 * s, line1, L"~" + std::to_wstring((int)(set.runs + 0.5)), K::Style::Number,
                set.inSystem ? COL_ACCENT : COL_TEXT_DIM, K::Align::Right);
        const std::wstring live = contractMoment(src);
        if (!live.empty() || set.respawn > 0) {
            const std::wstring again = !live.empty() ? live : tr(L"Again after ") + std::to_wstring(set.respawn) + tr(L" min");
            K::text(g, s, x, line2, again, K::Style::Small, live.empty() ? COL_TEXT_FAINT : COL_ACCENT, K::Align::Right);
        }
    }
    // WHERE: the systems, and under them the region the mission wants you standing in. Pyro's four are not a detail:
    // each has its own reward pool, so the same contract run in the wrong one fills a different set.
    {
        const float room = GRIND_WHERE_W * s;
        std::wstring where;
        for (int b = 0; b < 3; b++) {
            if (!(set.systems & (1u << b))) continue;
            if (!where.empty()) where += L", ";
            where += CRAFT_SYSTEM_NAMES[b + 1];
        }
        if (where.empty()) where = L"\u2014";
        K::text(g, s, right, line1, K::cut(g, s, where, K::Style::Body, room), K::Style::Body,
                set.inSystem ? COL_TEXT_DIM : COL_TEXT_FAINT, K::Align::Right);
        const std::string region = jurisdictionOf(src);
        if (!region.empty()) {
            K::text(g, s, right, line2, K::cut(g, s, tr(L"in ") + toW(region), K::Style::Small, room), K::Style::Small,
                    COL_ACCENT, K::Align::Right);
        }
    }
}

// The open row's content under its head at `top`, block by block, each a label and its lines. One routine measures and
// draws (`draw`), so the panel is as tall as what goes into it. Gives back its height.
float MinerGUI::drawGrindDetails(Gdiplus::Graphics& g, const GrindSet& set, float left, float right, float top,
                                 bool draw) {
    const float s = scaleF(1.0f);
    const float textW = right - left;
    const CraftSource& src = CRAFT_SOURCES[set.best];
    const unsigned want = grindMask();
    const Gdiplus::Font smallFont = K::font(K::Style::Small, s);
    const Gdiplus::Color faint = COL_TEXT_FAINT;
    float base = top - 8 * s;   // the last baseline drawn: a block's label stands 24 under it, the first 16 under top
    auto heading = [&](const wchar_t* word) {
        base += 24 * s;
        if (draw) K::groupLabel(g, s, left, base, word);
    };
    // the lines of a text broken to `room`, the first a `step` under the last baseline
    auto lines = [&](const std::wstring& text, float x, float room, float step, const Gdiplus::Color& colour) {
        const std::wstring broken = fitLines(g, text, smallFont, room).text;
        for (size_t from = 0;; step = 15 * s) {
            const size_t at = broken.find(L'\n', from);
            base += step;
            if (draw) {
                K::text(g, s, x, base, broken.substr(from, at == std::wstring::npos ? at : at - from), K::Style::Small,
                        colour);
            }
            if (at == std::wstring::npos) break;
            from = at + 1;
        }
    };

    // ---- what is still missing, a chip for each blueprint ----
    // lit, and first: a blueprint that holds every word typed - or every word no mission of the set holds, so
    // "foxwell cooler" lights the coolers
    std::vector<std::wstring> hits, stillMissing;
    const std::vector<std::wstring> words = searchWords(Chars::toWide(grindQuery_.text()));
    const std::vector<std::wstring> restWords =
        words.empty() ? words : findInSet(set.rungs, set.poolFirst, set.poolCount, words).rest;
    for (int k = 0; k < set.poolCount; k++) {
        const char* name = CRAFT_POOL_ITEMS[set.poolFirst + k];
        const std::vector<int>* named = blueprintsNamed(name);
        bool have = false;
        if (named) {
            for (int b : *named) have = have || isOwned(b);
        }
        if (have) continue;
        const std::wstring shown = toW(name);
        const std::wstring folded = foldForSearch(shown);
        const bool hit = !words.empty() &&
                         (hasEveryWord(folded, words) || (!restWords.empty() && hasEveryWord(folded, restWords)));
        (hit ? hits : stillMissing).push_back(shown);
    }
    if (!hits.empty() || !stillMissing.empty()) {
        heading(tr(L"STILL MISSING"));
        base += 21 * s;
        float x = left;
        auto one = [&](const std::wstring& name, bool hit) {
            const K::Chip how{.colour = hit ? COL_ACCENT : COL_TEXT_DIM,
                              .back = hit ? K::chosenFace() : COL_CARD_HI};
            const std::wstring shown = K::cut(g, s, name, K::Style::Small, textW - K::chipWidth(g, s, L"", how));
            const float w = K::chipWidth(g, s, shown, how);
            if (x > left && x + w > right) {
                x = left;
                base += 22 * s;
            }
            if (draw) K::chip(g, s, x, base, shown, how);
            x += w + 6 * s;
        };
        for (const auto& name : hits) one(name, true);
        for (const auto& name : stillMissing) one(name, false);
        base += s;   // (a chip reaches further down than a line of words)
    }

    // The player's place on the ladder of the mission that leads the row
    const int lf = src.repFaction, ll = src.repLadder;
    const bool onLadder = ranksKnown_ && lf >= 0 && ll >= 0 && ll < REP_LADDER_COUNT;
    const Standing mine = onLadder ? standingOn(lf, ll) : Standing{};

    // ---- by rank ----
    // Every rung on its own line, lowest standing first: the rank, then the mission behind what says whether the game
    // offers it: a lock where not yet, a ring where no more, a dot, the lead one amber. A set fed by one mission
    // has no ladder.
    if (set.rungs.size() > 1) {
        heading(tr(L"BY RANK"));
        float markX = left + 56 * s;
        for (int r : set.rungs) {
            markX = (std::max)(markX, left + K::textWidth(g, s, toW(CRAFT_SOURCES[r].standing), K::Style::Small) + 12 * s);
        }
        int firstLocked = -1, hereRung = -1;
        for (size_t r = 0; r < set.rungs.size(); r++) {
            const CraftSource& rung = CRAFT_SOURCES[set.rungs[r]];
            if (firstLocked < 0 && rungOpen(set.rungs[r]) == -1) firstLocked = (int)r;
            if (onLadder && rung.repFaction == lf && rung.repLadder == ll && rung.repRank == mine.rank) hereRung = (int)r;
        }
        float step = 18 * s;
        for (size_t r = 0; r < set.rungs.size(); r++, step = 16 * s) {
            const CraftSource& rung = CRAFT_SOURCES[set.rungs[r]];
            const bool lit = (int)r == set.lead;
            const int state = rungOpen(set.rungs[r]);
            base += step;
            if (!draw) continue;
            K::text(g, s, left, base, *rung.standing ? toW(rung.standing) : L"\u2014", K::Style::Small, COL_TEXT_DIM);
            const float cx = markX + 7 * s, cy = base - 4 * s;
            if (state == -1) {
                K::icon(g, s, K::Icon::Lock, markX, base - 11 * s, faint);
            } else if (state == -2) {
                Gdiplus::Pen ring(COL_TEXT_FAINT, 1.2f * s);
                g.DrawEllipse(&ring, cx - 2.6f * s, cy - 2.6f * s, 5.2f * s, 5.2f * s);
            } else if (lit) {
                Gdiplus::SolidBrush halo(tint(COL_ACCENT, 60)), dot(COL_ACCENT);
                g.FillEllipse(&halo, cx - 5 * s, cy - 5 * s, 10 * s, 10 * s);
                g.FillEllipse(&dot, cx - 3 * s, cy - 3 * s, 6 * s, 6 * s);
            } else {
                Gdiplus::SolidBrush dot(state == 1 ? COL_TEXT_DIM : COL_TEXT_FAINT);
                g.FillEllipse(&dot, cx - 2.25f * s, cy - 2.25f * s, 4.5f * s, 4.5f * s);
            }
            std::wstring name = contractTitle(rung);
            if (rung.intro) name += tr(L"  (intro)");
            const float nameX = markX + 19 * s;
            float x = K::text(g, s, nameX, base, K::cut(g, s, name, K::Style::Small, right - nameX), K::Style::Small,
                              lit ? COL_TEXT : COL_TEXT_DIM);
            // what the rung says for itself, and what the log has of its mission right now
            auto note = [&](const std::wstring& text, const Gdiplus::Color& colour) {
                if (text.empty() || x + 16 * s > right - 60 * s) return;
                x = K::text(g, s, x + 16 * s, base, K::cut(g, s, text, K::Style::Small, right - x - 16 * s),
                            K::Style::Small, colour);
            };
            if ((int)r == hereRung) {
                note(tr(L"Current location"), COL_ACCENT);
            } else if ((int)r == firstLocked) {
                const long long need = Reputation::rankMin(rung.repLadder, rung.repRank) -
                                       standingOn(rung.repFaction, rung.repLadder).reputation;
                note(tr(L"Approx. ") + roughly((std::max)(need, 0LL)) + L" " + toW(REP_LADDERS[rung.repLadder].name) +
                         tr(L" remaining"),
                     COL_TEXT_FAINT);
            } else if (state == -2) {
                note(tr(L"Offered up to ") + toW(REP_RANKS[REP_LADDERS[rung.repLadder].first + rung.repRankMax].name),
                     COL_TEXT_FAINT);
            }
            note(contractMoment(rung), COL_ACCENT);
        }
    }

    // ---- your rank ----
    // Where it leads and how far along - words at both ends, a bar between -, the ranks to pick from, the run that
    // gets there soonest, and what it all rests on
    if (onLadder) {
        const RepLadder& lad = REP_LADDERS[ll];
        const std::wstring unit = toW(lad.name);
        const std::wstring held = toW(REP_RANKS[lad.first + mine.rank].name);
        std::wstring rankFrom, rankAmount, rankNext, rankSource;
        float rankFrac = -1.0f;
        if (mine.rank >= lad.count - 1) {
            rankFrom = held + tr(L" - Highest rank");
            rankAmount = tr(L"Approx. ") + roughly(mine.reputation) + L" " + unit;
        } else {
            const long long low = REP_RANKS[lad.first + mine.rank].min;
            const long long high = REP_RANKS[lad.first + mine.rank + 1].min;
            rankFrom = held + L" \u2192 " + toW(REP_RANKS[lad.first + mine.rank + 1].name);
            rankAmount = tr(L"Approx. ") + roughly(mine.reputation) + tr(L" of ") + grouped(high) + L" " + unit;
            rankFrac = high > low ? (float)(mine.reputation - low) / (float)(high - low) : 0.0f;
            // the run of this set's that brings the next rank soonest
            int best = -1;
            for (int r : set.rungs) {
                const CraftSource& c = CRAFT_SOURCES[r];
                if (c.repFaction != lf || c.repLadder != ll || c.repGain <= 0 || rungOpen(r) != 1) continue;
                if (best < 0 || c.repGain > CRAFT_SOURCES[best].repGain) best = r;
            }
            if (best >= 0) {
                const long long gain = CRAFT_SOURCES[best].repGain;
                const long long runs = (std::max)(1LL, (high - mine.reputation + gain - 1) / gain);
                rankNext = fill(runs == 1 ? tr(L"Next rank in approx. 1 run of {1} (+{2} {3} each)")
                                          : tr(L"Next rank in approx. {0} runs of {1} (+{2} {3} each)"),
                                {std::to_wstring(runs), contractTitle(CRAFT_SOURCES[best]), grouped(gain), unit});
            }
        }
        const std::wstring version = toW(Reputation::versionName(ranksFrom_));
        const std::wstring counted = fill(ranksFrom_ == Reputation::LIVE_WIPE ? tr(L"since the {0} reset") : tr(L"in the {0} logs"),
                                          {version});
        const std::wstring since =
            mine.completions > 0 ? fill(tr(L", +{0} {1} since"), {grouped(mine.gained), unit}) : std::wstring();
        if (mine.anchorRank >= 0) {
            const std::wstring at = toW(REP_RANKS[lad.first + mine.anchorRank].name);
            rankSource = fill(tr(L"From your logs: {0} since {1} (you took a {0} mission){2}."),
                              {at, dayOf(mine.anchorStamp), since});
        } else if (mine.set) {
            const std::wstring at = toW(REP_RANKS[lad.first + Reputation::rankOf(ll, mine.reputation - mine.gained)].name);
            rankSource = fill(tr(L"You set {0} on {1}{2}."), {at, dayOf(mine.setStamp), since});
        } else if (mine.completions > 0) {
            rankSource = fill(mine.completions == 1 ? tr(L"From your logs: +{0} {1} from 1 mission {3}.")
                                                    : tr(L"From your logs: +{0} {1} from {2} missions {3}."),
                              {grouped(mine.gained), unit, std::to_wstring(mine.completions), counted});
        } else {
            rankSource = fill(tr(L"Your logs show nothing of this outfit {0}."), {counted});
        }
        rankSource += mine.set ? tr(L" Pick another rank above to change it.") : tr(L" Not right? Pick your rank above.");

        heading(tr(L"YOUR RANK"));
        base += 20 * s;
        if (draw) {
            const float from = K::text(g, s, left, base, rankFrom, K::Style::Small, COL_TEXT);
            const float amount = K::text(g, s, right, base, rankAmount, K::Style::Small, COL_TEXT_DIM, K::Align::Right);
            const float barX = (std::max)(left + 112 * s, from + 14 * s), barW = amount - 16 * s - barX;
            if (rankFrac >= 0.0f && barW > 60 * s) K::segBar(g, s, barX, base - 6 * s, barW, rankFrac);
        }

        // Every rank of the ladder to pick, the one held lit; a ladder wider than the panel goes on in a second
        // group. With a rank set by hand, a chip goes back to the logs.
        float mid = base + 20 * s, x = left;
        std::vector<std::wstring> group;
        for (int k = 0, start = 0; k < lad.count; k++) {
            group.push_back(toW(REP_RANKS[lad.first + k].name));
            std::vector<std::wstring> wider = group;
            if (k + 1 < lad.count) wider.push_back(toW(REP_RANKS[lad.first + k + 1].name));
            if (k + 1 < lad.count && K::segmentedWidth(g, s, wider) <= textW) continue;
            if (draw) {
                std::vector<int> on;
                if (mine.rank >= start && mine.rank <= k) on.push_back(mine.rank - start);
                const K::SegmentPlaces places = K::segmented(g, s, left, mid, group, {.on = on, .hover = hoverGrind_});
                for (size_t n = 0; n < places.segments.size(); n++) {
                    grindHits_.push_back({places.segments[n], 6, (lf << 16) | (ll << 8) | (start + (int)n)});
                }
            }
            x = left + K::segmentedWidth(g, s, group);
            group.clear();
            start = k + 1;
            if (start < lad.count) mid += 28 * s;
        }
        if (mine.set) {
            const std::wstring back = tr(L"Reset to game logs");
            const K::Chip how{.hover = hoverGrind_};
            if (x + 8 * s + K::chipWidth(g, s, back, how) > right) {
                mid += 28 * s;
                x = left - 8 * s;
            }
            if (draw) grindHits_.push_back({K::chip(g, s, x + 8 * s, mid + 4 * s, back, how), 8, (lf << 16) | (ll << 8)});
        }
        base = mid;
        float step = 24 * s;
        if (!rankNext.empty()) {
            lines(rankNext, left, textW, step, COL_TEXT_DIM);
            step = 15 * s;
        }
        lines(rankSource, left, textW, step, COL_TEXT_FAINT);
    }

    // ---- what else a run of these missions pays out of ----
    // A contract with more than one pool - the game's "Pool 2" - fills that set with the same run. Each entry: what of
    // it is still missing, then which of this set's missions feed it. A click opens that set.
    if (!set.also.empty()) {
        heading(tr(L"THE SAME RUNS ALSO PAY OUT OF"));
        float step = 17 * s;
        for (const auto& a : set.also) {
            const std::vector<int>& og = poolGroups()[a.group];
            const CraftSource& any = CRAFT_SOURCES[og.front()];
            int missing = 0, named = 0;
            std::wstring names;
            for (int k = 0; k < any.poolCount; k++) {
                const char* name = CRAFT_POOL_ITEMS[any.poolFirst + k];
                const std::vector<int>* bps = blueprintsNamed(name);
                bool have = false;
                if (bps) {
                    for (int b : *bps) have = have || isOwned(b);
                }
                if (have) continue;
                missing++;
                if (named < 4) {
                    if (!names.empty()) names += L"  \u00B7  ";
                    names += toW(name);
                    named++;
                }
            }
            if (missing > named) names += L"  \u00B7  +" + std::to_wstring(missing - named);
            const std::wstring head =
                missing ? std::to_wstring(missing) + tr(L" of ") + std::to_wstring(any.poolCount) + tr(L" missing: ") + names
                        : tr(L"All ") + std::to_wstring(any.poolCount) + tr(L" in library");
            std::wstring by = tr(L"from ");
            for (size_t k = 0; k < a.by.size(); k++) by += (k ? L", " : L"") + a.by[k];
            // the set opens under one of the missions that link the two: a row of that set with one of their names
            int via = og.front();
            for (int m : og) {
                if (std::find(a.by.begin(), a.by.end(), contractTitle(CRAFT_SOURCES[m])) != a.by.end()) {
                    via = m;
                    break;
                }
            }
            // (measured first: the ground under the pointer goes below the words)
            const float before = base;
            const bool drawing = draw;
            draw = false;
            lines(head, left, textW, step, faint);
            lines(by, left + 12 * s, textW - 12 * s, 15 * s, faint);
            draw = drawing;
            const Gdiplus::RectF link(left - 6 * s, before + step - 13 * s, textW + 12 * s, base - before - step + 18 * s);
            base = before;
            const bool hot = isHot(hoverGrind_, link);
            if (draw && hot) fillRoundRect(g, link, R_CONTROL * s, COL_CARD_HI);
            lines(head, left, textW, step, missing ? (hot ? COL_ACCENT_HI : COL_ACCENT) : COL_TEXT_DIM);
            lines(by, left + 12 * s, textW - 12 * s, 15 * s, COL_TEXT_FAINT);
            if (draw) grindHits_.push_back({link, 5, via});
            step = 17 * s;
        }
    }

    // ---- where this set can be earned ----
    // The places its missions run in, each once - a contract in two of Pyro's regions names both, so one in Terminus
    // alone adds nothing new. Only worth a block when it names more than the mission offered, whose own region is
    // already in WHERE - or WHERE has no room for that one.
    {
        auto placesOf = [](const std::string& region) {
            std::vector<std::wstring> out;
            size_t from = 0;
            while (from < region.size()) {
                const size_t comma = region.find(", ", from);
                const std::string name = region.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
                if (!name.empty()) out.push_back(toW(name));
                if (comma == std::string::npos) break;
                from = comma + 2;
            }
            return out;
        };
        std::vector<std::wstring> places;
        for (int m : poolGroups()[set.group]) {
            if (!(craftSystemsOf(CRAFT_SOURCES[m]) & want) || !grindFromHas(m)) continue;
            for (const std::wstring& place : placesOf(jurisdictionOf(CRAFT_SOURCES[m]))) {
                if (std::find(places.begin(), places.end(), place) == places.end()) places.push_back(place);
            }
        }
        const std::string own = jurisdictionOf(src);
        const bool cutInColumn =
            !own.empty() && K::textWidth(g, s, tr(L"in ") + toW(own), K::Style::Small) > GRIND_WHERE_W * s;
        if (places.size() > placesOf(own).size() || cutInColumn) {
            std::wstring whereLine;
            for (const auto& place : places) whereLine += (whereLine.empty() ? L"" : L", ") + place;
            heading(tr(L"YOU HAVE TO BE IN ONE OF"));
            lines(whereLine, left, textW, 19 * s, COL_TEXT_DIM);
        }
    }
    return base + 6 * s - top;
}

void MinerGUI::grindNoteForShot(bool on) {
    hoverGrind_ = {-1, -1};
    for (const GrindHit& hit : grindHits_) {
        if (on && hit.kind == 12) hoverGrind_ = {(LONG)(hit.rect.X + hit.rect.Width / 2), (LONG)(hit.rect.Y + hit.rect.Height / 2)};
    }
    if (grind_) InvalidateRect(grind_, nullptr, TRUE);
}

// The footnote behind REPEATS' info mark, as a card under it
void MinerGUI::drawRepeatsNote(Gdiplus::Graphics& g, const Gdiplus::RectF& mark, float right) {
    const float s = scaleF(1.0f);
    const std::wstring note = tr(L"Each payout awards a recipe not yet owned, so one run per blueprint. "
                                 L"Only Rayari's three sets pay out by chance, at 25 %.");
    const float w = 300 * s, pad = 10 * s, lineH = 16 * s;
    // (broken 4 px short: GDI+ must not break a measured line again)
    const std::wstring lines = fitLines(g, note, K::font(K::Style::Small, s), w - 2 * pad - 4 * s).text;
    const float h = 2 * pad + lineH * (float)(1 + std::count(lines.begin(), lines.end(), L'\n'));
    const Gdiplus::RectF card((std::min)(mark.X - w / 2, right - w), mark.GetBottom() + 4 * s, w, h);
    dropShadow(g, card, R_CONTROL * s, 10 * s);
    fillRoundRect(g, card, R_CONTROL * s, COL_CARD_HI);
    float base = card.Y + pad + 11 * s;
    for (size_t from = 0;; base += lineH) {
        const size_t at = lines.find(L'\n', from);
        K::text(g, s, card.X + pad, base, lines.substr(from, at == std::wstring::npos ? at : at - from), K::Style::Small,
                COL_TEXT);
        if (at == std::wstring::npos) break;
        from = at + 1;
    }
}

}  // namespace SCMiner
