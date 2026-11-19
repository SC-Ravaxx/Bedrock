// The grind planner's list of sets and missions (paintGrindList).
#include "GuiInternal.h"

namespace SCMiner {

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
    static const wchar_t* const MONTHS[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                            L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    if (stamp.size() < 10) return L"";
    const int m = std::atoi(stamp.substr(5, 2).c_str()), d = std::atoi(stamp.substr(8, 2).c_str());
    if (m < 1 || m > 12 || d < 1) return L"";
    return std::to_wstring(d) + L" " + MONTHS[m - 1];
}

void MinerGUI::paintGrindList(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font bodyFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    // the "of 14" and the "runs" after a figure: a size down and quieter,
    // so the figure itself is what the eye lands on
    Gdiplus::Font unitFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font chipFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::SolidBrush accentHiBrush(COL_ACCENT_HI);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
    // ...and the same, for a place name that runs past its column: cut with
    // a full stop rather than in the middle of a word, so "Terminus" going
    // missing looks like the trim it is
    Gdiplus::StringFormat rightEllipsis;
    rightEllipsis.SetAlignment(Gdiplus::StringAlignmentFar);
    rightEllipsis.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    rightEllipsis.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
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

    g.FillRectangle(&accentBrush, M, (float)scale(18), scaleF(8), scaleF(8));
    g.DrawString(L"Grind Planner", -1, &markFont, Gdiplus::PointF(M + scaleF(14), (float)scale(8)),
                 &textBrush);
    {
        const int missing = CRAFT_BLUEPRINT_COUNT - ownedCount();
        int here = 0;
        for (const auto& set : sets) here += (set.inSystem > 0) ? 1 : 0;
        std::wstring sub = std::to_wstring(missing) + L" recipes not in library  \u00B7  ";
        if (grindQuery_.empty() && grindGroup_ < 0 && grindFactions_.empty()) {
            if (grindOpenOnly_ && ranksKnown_) {
                sub += std::to_wstring((int)sets.size()) + L" of " + std::to_wstring((int)grindSets(false).size()) +
                       L" reward sets have an available mission";
            } else {
                sub += std::to_wstring((int)sets.size()) + L" reward sets still contain one";
            }
            if (here && here != (int)sets.size()) {
                sub += L", " + std::to_wstring(here) + L" at your location";
            }
        } else {
            // the finder or FROM narrowed it: say so, against the whole
            const int all = (int)grindSets(false).size();
            sub += grindGroup_ >= 0 ? L"One set, from a contract card  \u00B7  "
                                    : std::to_wstring((int)sets.size()) + L" of " + std::to_wstring(all) +
                                          L" sets match  \u00B7  ";
            sub += L"Esc to clear";
        }
        g.DrawString(sub.c_str(), -1, &subFont, Gdiplus::PointF(M + scaleF(15), (float)scale(36)),
                     &dimBrush);
    }
    // Where the log puts the player, said plainly - the window's default is
    // "here", and a player has to be able to see what it thinks "here" is
    {
        // The log's own words, not a system name worked out from them: if the
        // planner has the place wrong, the line it went by is what shows it
        std::wstring where = L"No system in log - Showing all";
        if (!placeLine_.empty()) where = L"Location: " + placeLine_;
        else if (systemIAmIn()) {
            where = std::wstring(L"Location: ") + CRAFT_SYSTEM_NAMES[systemIAmIn()];
        }
        // In a pill level with the title, with a dot that is green while the
        // log has a fix on the player and grey while it has none. Held to
        // the part of the row the title leaves free: a long line from the
        // log is cut rather than running into the line under the title.
        const bool fixed = !placeLine_.empty() || systemIAmIn();
        Gdiplus::RectF w;
        g.MeasureString(where.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &w);
        const float pillH = scaleF(22);
        const float pillW = (std::min)(w.Width + scaleF(32), scaleF(420));
        const Gdiplus::RectF pill(edge - pillW, scaleF(11), pillW, pillH);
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

    // ---- the system chips ----
    {
        float fx = left;
        const float fy = (float)scale(62);
        const float chipH = scaleF(22);
        g.DrawString(L"SYSTEM", -1, &headFont, Gdiplus::PointF(fx, fy + scaleF(5)), &faintBrush);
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
        chip(L"Current location", 0);
        for (int i = 1; i <= 3; i++) chip(CRAFT_SYSTEM_NAMES[i], i);
        chip(L"All locations", 4);
        // ...and apart from them a switch of its own: only the sets with a
        // mission the game offers the player at their rank
        if (ranksKnown_) {
            fx += scaleF(10);
            const wchar_t* label = L"Open to me";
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

        // The finder, at the row's right. Any part of a mission's name, a
        // blueprint's or an outfit's; the list keeps the sets it is true of.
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
            if (grindQuery_.empty() && !grindTyping_) {
                g.DrawString(L"Search missions, outfits or blueprints", -1, &subFont, typed, &oneLine, &faintBrush);
            } else {
                g.DrawString(grindQuery_.c_str(), -1, &subFont, typed, &oneLine, &textBrush);
            }
            if (grindTyping_) {
                // The caret, where the words end - measured with the spaces
                // at the end in, or a space typed would not move it
                float end = typed.X + scaleF(2);
                if (!grindQuery_.empty()) {
                    Gdiplus::StringFormat measure;
                    measure.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap |
                                           Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
                    Gdiplus::RectF w;
                    g.MeasureString(grindQuery_.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, 4000, chipH),
                                    &measure, &w);
                    end = (std::min)(typed.X + w.Width, typed.GetRight());
                }
                Gdiplus::Pen caret(COL_ACCENT, scaleF(1.2f));
                g.DrawLine(&caret, end, box.Y + scaleF(5), end, box.GetBottom() - scaleF(5));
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
        g.DrawString(L"FROM", -1, &headFont, Gdiplus::PointF(left, fy + scaleF(7)), &faintBrush);
        std::vector<Segment> from(2);
        from[0].text = L"Any";
        from[0].on = grindFactions_.empty();
        from[1].text = L"Select faction";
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
        g.DrawString(L"YOUR RANK", -1, &headFont, Gdiplus::PointF(left, ry + scaleF(4)), &faintBrush);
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
            const wchar_t* why = !ranksKnown_ ? L"From game logs - Not known yet"
                                              : L"No listed mission requires a rank";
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
                const std::wstring more = L"+" + std::to_wstring(shown.size() - k) + L" more";
                g.DrawString(more.c_str(), -1, &subFont, Gdiplus::RectF(rx + scaleF(2), ry, edge - rx, pillH), &oneLine,
                             &faintBrush);
            }
        }
    }
    // a list whose pill is gone - the list narrowed past it, the ranks not
    // read yet - goes with it
    if (!rankMenuAnchored) grindRankMenu_ = -1;

    // ---- column heads ----
    const float top = rankTop + (float)scale(34);
    // The right-hand columns. WHERE is the widest of them because it holds
    // place names - "Pyro IV, Pyro V, Terminus" is one region, not three.
    const float whereW = scaleF(176);
    const float runsX = edge - whereW - scaleF(8);
    const float missX = runsX - scaleF(120);
    hairline(g, M, top + scaleF(16), right);
    g.DrawString(L"MISSION TO RUN", -1, &headFont, Gdiplus::PointF(left, top), &faintBrush);
    g.DrawString(L"STILL MISSING", -1, &headFont,
                 Gdiplus::RectF(missX - scaleF(100), top, scaleF(100), scaleF(14)), &rightAlign,
                 &faintBrush);
    g.DrawString(L"REPEATS", -1, &headFont,
                 Gdiplus::RectF(runsX - scaleF(100), top, scaleF(100), scaleF(14)), &rightAlign,
                 &faintBrush);
    g.DrawString(L"WHERE", -1, &headFont,
                 Gdiplus::RectF(edge - whereW, top, whereW, scaleF(14)), &rightAlign, &faintBrush);

    // A row's head is one line of words in three faces and four sizes - the
    // name, the figures, the systems - and its second line another, so each
    // is set on a baseline (see grindAscent) rather than from a top
    const float nameAsc = grindAscent(g, nameFont), subAsc = grindAscent(g, subFont);
    const float numAsc = grindAscent(g, numFont), unitAsc = grindAscent(g, unitFont);
    // A figure and what it counts, set as one: the figure bold, the words
    // after it a size smaller and a shade quieter, both standing on the
    // row's baseline and ending at the column's right edge
    auto figure = [&](const std::wstring& big, const std::wstring& unit, float rx, float base,
                      const Gdiplus::Brush* bigInk, const Gdiplus::Brush* smallInk) {
        Gdiplus::RectF bw, sw;
        g.MeasureString(big.c_str(), -1, &numFont, Gdiplus::PointF(0, 0), &bw);
        g.MeasureString(unit.c_str(), -1, &unitFont, Gdiplus::PointF(0, 0), &sw);
        g.DrawString(unit.c_str(), -1, &unitFont, Gdiplus::PointF(rx - sw.Width, base - unitAsc), smallInk);
        g.DrawString(big.c_str(), -1, &numFont, Gdiplus::PointF(rx - sw.Width + scaleF(1) - bw.Width, base - numAsc),
                     bigInk);
    };

    const float footY = (float)ch - scaleF(46);
    float y = top + scaleF(26);
    if (sets.empty()) {
        std::wstring outfits;
        for (const auto& outfit : grindFactions_) outfits += (outfits.empty() ? L"" : L", ") + toW(outfit);
        const std::wstring why =
            grindGroup_ >= 0 ? L"All blueprints of this set are in your library"
            : !grindQuery_.empty()
                ? L"No missing blueprint matches \u201C" + grindQuery_ +
                      L"\u201D - Already in library, or no mission, "
                      L"blueprint or outfit with that name"
            : !grindFactions_.empty()
                ? (grindOpenOnly_ && ranksKnown_ ? L"No mission from " + outfits + L" is open to you"
                                                 : L"Nothing left to earn from " + outfits)
                : L"Nothing left to earn - Every reward set in the game files is in your library";
        g.DrawString(why.c_str(), -1, &bodyFont,
                     Gdiplus::RectF(left, y, edge - left, scaleF(40)), nullptr, &dimBrush);
    }
    grindScroll_ = std::clamp(grindScroll_, 0, (std::max)(0, (int)sets.size() - 1));
    const float textW = edge - left;
    // What is still missing, as a tag for each blueprint: those the finder
    // named first and lit, the rest after them. Somebody who typed
    // "woodland" is looking for the woodland pieces in that list, not for
    // the list. One routine lays them out twice, to measure and to draw, so
    // the two cannot disagree about where a line breaks.
    const float tagH = scaleF(17), tagGap = scaleF(3);
    Gdiplus::StringFormat tagFormat;
    tagFormat.SetAlignment(Gdiplus::StringAlignmentCenter);
    tagFormat.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    tagFormat.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    tagFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    auto tags = [&](const std::vector<std::wstring>& lit, const std::vector<std::wstring>& rest, float x0,
                    float y0, bool draw) {
        float x = x0, ty = y0;
        auto one = [&](const std::wstring& name, bool hit) {
            Gdiplus::RectF w;
            g.MeasureString(name.c_str(), -1, &bodyFont, Gdiplus::PointF(0, 0), &w);
            const float tw = (std::min)(w.Width + scaleF(14), textW);
            if (x > x0 && x + tw > x0 + textW) {
                x = x0;
                ty += tagH + tagGap;
            }
            if (draw) {
                const Gdiplus::RectF tag(x, ty, tw, tagH);
                // pills, like the same blueprints on a contract's card
                fillRoundRect(g, tag, tagH / 2.0f, hit ? tint(COL_ACCENT, 36) : COL_CARD_HI);
                g.DrawString(name.c_str(), -1, &bodyFont, tag, &tagFormat, hit ? &accentBrush : &dimBrush);
            }
            x += tw + tagGap;
        };
        for (const auto& name : lit) one(name, true);
        for (const auto& name : rest) one(name, false);
        return (lit.empty() && rest.empty()) ? 0.0f : ty + tagH - y0;
    };
    int drawn = 0;
    for (int i = grindScroll_; i < (int)sets.size(); i++) {
        const GrindSet& set = sets[i];
        const CraftSource& src = CRAFT_SOURCES[set.best];
        const bool open = (grindOpen_ == i);

        std::vector<std::wstring> hits, stillMissing;
        std::wstring whereLine;
        if (open) {
            const std::wstring needle = foldForSearch(grindQuery_);
            for (int k = 0; k < set.poolCount; k++) {
                const char* name = CRAFT_POOL_ITEMS[set.poolFirst + k];
                const std::vector<int>* named = blueprintsNamed(name);
                bool have = false;
                if (named) {
                    for (int b : *named) have = have || isOwned(b);
                }
                if (have) continue;
                const std::wstring shown = toW(name);
                const bool hit = !needle.empty() && foldForSearch(shown).find(needle) != std::wstring::npos;
                (hit ? hits : stillMissing).push_back(shown);
            }
            // ...and where this set can be earned: the places its missions run in,
            // each once - a contract in two of Pyro's regions names both ("Pyro IV,
            // Pyro V, Terminus"), so one in Terminus alone adds nothing new. Only
            // worth a line when it names more than the mission offered, whose own
            // region is already in the column at the right.
            auto placesOf = [](const std::string& region) {
                std::vector<std::wstring> out;
                size_t from = 0;
                while (from < region.size()) {
                    const size_t comma = region.find(", ", from);
                    const std::string name =
                        region.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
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
            if (places.size() > placesOf(jurisdictionOf(src)).size()) {
                for (const auto& place : places) {
                    if (!whereLine.empty()) whereLine += L", ";
                    whereLine += place;
                }
            }
        }
        // The ladder the set is on, and the player's place on it: the outfit
        // and ladder of the mission that leads the row. What they hold, what
        // comes next and how far along they are, which of the set's runs
        // gets them there soonest, and what it all rests on.
        const int lf = src.repFaction, ll = src.repLadder;
        const bool onLadder = open && ranksKnown_ && lf >= 0 && ll >= 0 && ll < REP_LADDER_COUNT;
        Standing mine;
        std::wstring rankFrom, rankAmount, rankNext, rankSource;
        float rankFrac = -1.0f;
        if (onLadder) {
            mine = standingOn(lf, ll);
            const RepLadder& lad = REP_LADDERS[ll];
            const std::wstring unit = toW(lad.name);
            const std::wstring held = toW(REP_RANKS[lad.first + mine.rank].name);
            if (mine.rank >= lad.count - 1) {
                rankFrom = held + L" - Highest rank";
                rankAmount = L"Approx. " + roughly(mine.reputation) + L" " + unit;
            } else {
                const long long low = REP_RANKS[lad.first + mine.rank].min;
                const long long high = REP_RANKS[lad.first + mine.rank + 1].min;
                rankFrom = held + L"  \u2192  " + toW(REP_RANKS[lad.first + mine.rank + 1].name);
                rankAmount = L"Approx. " + roughly(mine.reputation) + L" of " + grouped(high) + L" " + unit;
                rankFrac = high > low ? (float)(mine.reputation - low) / (float)(high - low) : 0.0f;
                // the run of this set's that brings the next rank soonest
                int best = -1;
                for (int r : set.rungs) {
                    const CraftSource& s = CRAFT_SOURCES[r];
                    if (s.repFaction != lf || s.repLadder != ll || s.repGain <= 0 || rungOpen(r) != 1) continue;
                    if (best < 0 || s.repGain > CRAFT_SOURCES[best].repGain) best = r;
                }
                if (best >= 0) {
                    const long long gain = CRAFT_SOURCES[best].repGain;
                    const long long runs = (std::max)(1LL, (high - mine.reputation + gain - 1) / gain);
                    rankNext = L"Next rank in approx. " + std::to_wstring(runs) + (runs == 1 ? L" run of " : L" runs of ") +
                               contractTitle(CRAFT_SOURCES[best]) + L" (+" + grouped(gain) + L" " + unit + L" each)";
                }
            }
            const std::wstring version = toW(Reputation::versionName(ranksFrom_));
            const std::wstring counted =
                ranksFrom_ == Reputation::LIVE_WIPE ? L"since the " + version + L" reset" : L"in the " + version + L" logs";
            const std::wstring since =
                mine.completions > 0 ? L", +" + grouped(mine.gained) + L" " + unit + L" since" : std::wstring();
            if (mine.anchorRank >= 0) {
                const std::wstring at = toW(REP_RANKS[lad.first + mine.anchorRank].name);
                rankSource = L"From your logs: " + at + L" since " + dayOf(mine.anchorStamp) + L" (you took a " + at +
                             L" mission)" + since + L".";
            } else if (mine.set) {
                const std::wstring at =
                    toW(REP_RANKS[lad.first + Reputation::rankOf(ll, mine.reputation - mine.gained)].name);
                rankSource = L"You set " + at + L" on " + dayOf(mine.setStamp) + since + L".";
            } else if (mine.completions > 0) {
                rankSource = L"From your logs: +" + grouped(mine.gained) + L" " + unit + L" from " +
                             std::to_wstring(mine.completions) + (mine.completions == 1 ? L" mission " : L" missions ") +
                             counted + L".";
            } else {
                rankSource = L"Your logs show nothing of this outfit " + counted + L".";
            }
            rankSource += mine.set ? L" Pick another rank above to change it." : L" Not right? Pick your rank above.";
        }
        // Every rank of the ladder as a pill to pick, the one held lit, and
        // with a rank set by hand one more that goes back to the logs. One
        // routine to measure and to draw, like the tags.
        auto rankChips = [&](float x0, float y0, bool draw) -> float {
            if (!onLadder) return 0.0f;
            const RepLadder& lad = REP_LADDERS[ll];
            float x = x0, ty = y0;
            auto one = [&](const std::wstring& label, bool on, int kind, int value) {
                Gdiplus::RectF w;
                g.MeasureString(label.c_str(), -1, &bodyFont, Gdiplus::PointF(0, 0), &w);
                const float tw = (std::min)(w.Width + scaleF(16), textW);
                if (x > x0 && x + tw > x0 + textW) {
                    x = x0;
                    ty += tagH + tagGap;
                }
                if (draw) {
                    const Gdiplus::RectF pill(x, ty, tw, tagH);
                    const bool hot = isHot(hoverGrind_, pill);
                    if (on) {
                        fillRoundRect(g, pill, tagH / 2.0f, tint(COL_ACCENT, hot ? 62 : 44));
                        g.DrawString(label.c_str(), -1, &bodyFont, pill, &tagFormat, &accentBrush);
                    } else {
                        fillRoundRect(g, pill, tagH / 2.0f, hot ? COL_HOVER : COL_CARD_HI);
                        g.DrawString(label.c_str(), -1, &bodyFont, pill, &tagFormat, hot ? &textBrush : &dimBrush);
                    }
                    grindHits_.push_back({pill, kind, value});
                }
                x += tw + tagGap;
            };
            for (int k = 0; k < lad.count; k++) {
                one(toW(REP_RANKS[lad.first + k].name), k == mine.rank, 6, (lf << 16) | (ll << 8) | k);
            }
            if (mine.set) one(L"Reset to game logs", false, 8, (lf << 16) | (ll << 8));
            return ty + tagH - y0;
        };

        // The row's second line: the outfit, the ladder, what is open of it
        // and what else it pays into - broken where its parts meet onto a
        // line more where it is longer than the column it stands in
        // (A set can still be fed only by contracts whose name the files
        // never spell out - LOC_UNINITIALIZED in the game's own data. Those
        // read as the outfit, see contractTitle.)
        const bool unnamed = rawTitle(src.title);
        std::wstring note = unnamed ? std::wstring(L"Not named in game files") : toW(src.faction);
        {
            // Every separator below leads with the thing before it, so an
            // empty outfit must not leave a dot hanging at the front
            auto add = [&](const std::wstring& text) {
                if (!note.empty()) note += L"  \u00B7  ";
                note += text;
            };
            if (set.rungs.size() > 1) {
                // What the set is: a ladder, and how far it reaches - not a count of
                // table rows (missions times blueprints), which means nothing to a player.
                const CraftSource& low = CRAFT_SOURCES[set.rungs.front()];
                const CraftSource& high = CRAFT_SOURCES[set.rungs.back()];
                std::wstring ladder = std::to_wstring(set.rungs.size()) + L" missions";
                if (*low.standing && *high.standing) {
                    ladder += standingRank(low.standing) == standingRank(high.standing)
                                  ? L" at " + toW(low.standing)
                                  : L" by rank, " + toW(low.standing) + L" \u2192 " + toW(high.standing);
                }
                add(ladder);
            } else if (*src.standing) {
                add(toW(src.standing));
            }
            if (set.open >= 0 && !set.rungs.empty()) {
                const int n = (int)set.rungs.size();
                bool later = false;   // one of them asks for more than the player has yet
                for (int r : set.rungs) later = later || rungOpen(r) == -1;
                if (n == 1) {
                    add(set.open ? L"Available" : later ? L"Not available yet" : L"No longer offered");
                } else if (set.open == n) {
                    add(L"All " + std::to_wstring(n) + L" available");
                } else if (set.open == 0) {
                    add(later ? L"None available yet" : L"None offered anymore");
                } else {
                    add(std::to_wstring(set.open) + L" of " + std::to_wstring(n) + L" available");
                }
            }
            if (set.chance != 100) add(std::to_wstring(set.chance) + L" % payout");
            if (!set.also.empty()) {
                add(L"Also pays into " + std::to_wstring(set.also.size()) +
                    (set.also.size() == 1 ? L" more set" : L" more sets"));
            }
        }
        // up to where the line's own words on the right begin
        const float noteRoom = (std::max)(scaleF(40), runsX - scaleF(104) - scaleF(10) - left);
        const Fitted noteLines = fitLines(g, note, subFont, noteRoom);

        // What else a run of these missions pays out of, a line each for what
        // of it is still missing and which of this set's missions feed it -
        // each on more lines where it is longer than the card is wide
        struct AlsoWords {
            Fitted head, by;
            bool missing = false;   // something of it still to get: the head in amber
            int via = 0;
        };
        std::vector<AlsoWords> alsoWords;
        if (open) {
            for (const auto& a : set.also) {
                const std::vector<int>& og = poolGroups()[a.group];
                const CraftSource& any = CRAFT_SOURCES[og.front()];
                int missing = 0;
                std::wstring names;
                int named = 0;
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
                    missing ? std::to_wstring(missing) + L" of " + std::to_wstring(any.poolCount) + L" missing: " + names
                            : L"All " + std::to_wstring(any.poolCount) + L" in library";
                std::wstring by = L"from ";
                for (size_t k = 0; k < a.by.size(); k++) by += (k ? L", " : L"") + a.by[k];
                AlsoWords w;
                w.missing = missing > 0;
                w.head = fitLines(g, head, subFont, textW);
                // (the missions' names stay whole: broken after a comma)
                w.by = fitLines(g, by, subFont, textW - scaleF(12), L", ", true);
                // the set opens under one of the missions that link the
                // two: a row of that set with one of their names
                w.via = og.front();
                for (int m : og) {
                    if (std::find(a.by.begin(), a.by.end(), contractTitle(CRAFT_SOURCES[m])) != a.by.end()) {
                        w.via = m;
                        break;
                    }
                }
                alsoWords.push_back(std::move(w));
            }
        }

        // Measured first, drawn second, from the same figures: a row that
        // reserves less than it paints cuts its own last line off. Folded, a
        // row is its two lines; open, each part below them that has anything
        // to say, a heading and its body.
        const float headH = scaleF(44) + noteLines.more;
        const float bodyTop = scaleF(44) + noteLines.more;   // the first heading, from the row's top line
        const float labelH = scaleF(15);      // a heading, to its body
        const float after = scaleF(9);        // a body, to the next heading - or the card's foot
        float rowH = headH;
        float missH = 0, ladderH = 0, alsoH = 0, whereH = 0;
        float rankH = 0, chipsH = 0, sourceH = 0;
        const float rankLineH = scaleF(23);   // the rank and its bar, to the pills
        const float rungH = scaleF(15);
        Gdiplus::RectF measured;
        if (open) {
            rowH = bodyTop;
            missH = tags(hits, stillMissing, 0, 0, false);
            if (missH > 0) rowH += labelH + missH + after;
            // the ladder, one line per rung; a set fed by one mission has none
            if (set.rungs.size() > 1) {
                ladderH = rungH * (float)set.rungs.size();
                rowH += labelH + ladderH + after;
            }
            // ...the player's rank on it
            if (onLadder) {
                chipsH = rankChips(0, 0, false);
                g.MeasureString(rankSource.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, textW, scaleF(400)), nullptr,
                                &measured);
                sourceH = measured.Height;
                rankH = rankLineH + chipsH + scaleF(5) + (rankNext.empty() ? 0.0f : rungH) + sourceH;
                rowH += labelH + rankH + after;
            }
            // ...and the other sets the same missions pay out of, two lines
            // each and more where they are long
            if (!alsoWords.empty()) {
                for (const AlsoWords& w : alsoWords) alsoH += rungH * 2.0f + w.head.more + w.by.more;
                rowH += labelH + alsoH + after;
            }
            if (!whereLine.empty()) {
                g.MeasureString(whereLine.c_str(), -1, &bodyFont,
                                Gdiplus::RectF(0, 0, textW, scaleF(400)), nullptr, &measured);
                whereH = measured.Height;
                rowH += labelH + whereH + after;
            }
        }
        // (the band starts above the row's top line and must end clear of
        // the rule over the foot, lit or not)
        if (y - scaleF(4) + rowH > footY - scaleF(12)) break;

        // Folded, the band only shows under the pointer. Open, it is a card
        // lifted off the page: a shadow, a surface, light along its head
        // fading out down it, and a line of amber round it. The light is
        // white, the glass sheets' own; the line and the name say which row
        // is open, and amber is kept for that and for the figures.
        const Gdiplus::RectF band(M, y - scaleF(4), right - M, rowH);
        if (open) {
            dropShadow(g, band, scaleF(R_CARD), scaleF(10));
            fillRoundRect(g, band, scaleF(R_CARD), COL_CARD);
            cardLight(g, band, scaleF(R_CARD), scaleF(44));
            const float glowH = (std::min)(band.Height, scaleF(64));
            // (the brush a little taller than what it fills, so the tile a
            // gradient brush starts again with never shows at the bottom)
            Gdiplus::LinearGradientBrush glow(Gdiplus::RectF(band.X, band.Y, band.Width, glowH + scaleF(2)),
                                              tint(COL_TEXT, 12), tint(COL_TEXT, 0),
                                              Gdiplus::LinearGradientModeVertical);
            Gdiplus::GraphicsPath glowPath;
            addRoundRect(glowPath, Gdiplus::RectF(band.X, band.Y, band.Width, glowH), scaleF(R_CARD));
            g.FillPath(&glow, &glowPath);
            strokeRoundRect(g, band, scaleF(R_CARD), tint(COL_ACCENT, 150));
        } else if (isHot(hoverGrind_, band)) {
            fillRoundRect(g, band, scaleF(R_CONTROL), COL_CARD);
        }
        // (the row's own hit goes in after its contents - see the end of the row)

        // the row's two lines, each on a whole pixel
        const float headBase = std::floor(y + nameAsc + 0.5f);
        const float subBase = headBase + scaleF(16);

        // The row's head names the ladder, not one rung of it: the lead
        // mission first, then the others in rank order as far as the column
        // holds them, and "+3" for the rest. A name the game is showing can
        // then be found with the eye. Cut where the column ends, measured,
        // because the head is drawn without a box and would run under the
        // figures at the right.
        {
            const float headW = missX - scaleF(76) - left - scaleF(12);
            std::vector<std::wstring> names;
            names.push_back(contractTitle(src));
            for (size_t r = 0; r < set.rungs.size(); r++) {
                if ((int)r == set.lead) continue;
                names.push_back(contractTitle(CRAFT_SOURCES[set.rungs[r]]));
            }
            std::wstring head = names[0];
            size_t shown = 1;
            for (; shown < names.size(); shown++) {
                const std::wstring more = head + L"  \u00B7  " + names[shown];
                const std::wstring tail = (shown + 1 < names.size())
                                              ? L"  \u00B7  +" + std::to_wstring(names.size() - shown - 1)
                                              : std::wstring();
                g.MeasureString((more + tail).c_str(), -1, &nameFont, Gdiplus::PointF(0, 0), &measured);
                if (measured.Width > headW) break;
                head = more;
            }
            if (shown < names.size()) head += L"  \u00B7  +" + std::to_wstring(names.size() - shown);
            g.DrawString(head.c_str(), -1, &nameFont, Gdiplus::PointF(left, headBase - nameAsc),
                         open ? &accentBrush : &textBrush);
        }
        {
            // the second line, on as many as it was measured to take
            Gdiplus::StringFormat noteLine;
            noteLine.SetTrimming(Gdiplus::StringTrimmingNone);
            g.DrawString(noteLines.text.c_str(), -1, &subFont,
                         Gdiplus::RectF(left + scaleF(1), subBase - subAsc, noteRoom, scaleF(16) + noteLines.more),
                         &noteLine, &dimBrush);
        }
        {
            figure(std::to_wstring(set.missing),
                   L"of " + std::to_wstring((std::max)(set.poolSize, set.poolCount)), missX, headBase,
                   &textBrush, &faintBrush);
            figure(L"~" + std::to_wstring((int)(set.runs + 0.5)), L"runs", runsX, headBase,
                   set.inSystem ? &accentBrush : &dimBrush, set.inSystem ? &dimBrush : &faintBrush);
            // ...or where the log has this mission right now: taken, or
            // just finished and blocked by its outfit for a while
            const std::wstring live = contractMoment(src);
            if (!live.empty() || set.respawn > 0) {
                const std::wstring again =
                    !live.empty() ? live : L"Again after " + std::to_wstring(set.respawn) + L" min";
                g.DrawString(again.c_str(), -1, &subFont,
                             Gdiplus::RectF(runsX - scaleF(104), subBase - subAsc, scaleF(104),
                                            scaleF(16)),
                             &rightAlign, live.empty() ? &faintBrush : &accentBrush);
            }
            std::wstring where;
            for (int b = 0; b < 3; b++) {
                if (!(set.systems & (1u << b))) continue;
                if (!where.empty()) where += L", ";
                where += CRAFT_SYSTEM_NAMES[b + 1];
            }
            if (where.empty()) where = L"—";
            g.DrawString(where.c_str(), -1, &subFont,
                         Gdiplus::RectF(edge - whereW, headBase - subAsc, whereW, scaleF(16)),
                         &rightEllipsis, set.inSystem ? &dimBrush : &faintBrush);
            // ...and under it the region the mission wants you standing in.
            // Pyro's four are not a detail: each has its own reward pool, so
            // the same contract run in the wrong one fills a different set.
            const std::string region = jurisdictionOf(src);
            if (!region.empty()) {
                g.DrawString((L"in " + toW(region)).c_str(), -1, &subFont,
                             Gdiplus::RectF(edge - whereW, subBase - subAsc, whereW, scaleF(16)),
                             &rightEllipsis, &accentBrush);
            }
        }

        if (open) {
            float uy = y + bodyTop;
            auto heading = [&](const wchar_t* text) {
                g.DrawString(text, -1, &headFont, Gdiplus::PointF(left, uy), &faintBrush);
                uy += labelH;
            };
            if (missH > 0) {
                heading(L"STILL MISSING");
                // (two pixels down in their own room: a tag is a box, and a
                // box right under its heading crowds it the way words do not)
                tags(hits, stillMissing, left, uy + scaleF(2), true);
                uy += missH + after;
            }
            if (set.rungs.size() > 1) {
                // Every rung on its own line, lowest standing first: the rank
                // at the left, the mission beside it, the lead rung lit. What
                // the game offers at your rank is the line with your rank on
                // it. Between the two runs the ladder itself, a dot a rung,
                // the lead one amber.
                heading(L"BY RANK");
                const float rankW = scaleF(124);
                const float railX = left + rankW + scaleF(8);
                const float nameX = railX + scaleF(9);
                {
                    Gdiplus::Pen rail(COL_BORDER, scaleF(1.5f));
                    g.DrawLine(&rail, railX, uy + rungH / 2.0f, railX,
                               uy + rungH * ((float)set.rungs.size() - 0.5f));
                }
                // With the player's ranks known: a lock on each rung they
                // are not offered yet, a ring on each they have grown out
                // of, what the first locked one takes, and which is theirs
                int firstLocked = -1, hereRung = -1;
                for (size_t r = 0; r < set.rungs.size(); r++) {
                    const CraftSource& s = CRAFT_SOURCES[set.rungs[r]];
                    if (firstLocked < 0 && rungOpen(set.rungs[r]) == -1) firstLocked = (int)r;
                    if (onLadder && s.repFaction == lf && s.repLadder == ll && s.repRank == mine.rank) hereRung = (int)r;
                }
                Gdiplus::StringFormat noteCut;
                noteCut.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                noteCut.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
                for (size_t r = 0; r < set.rungs.size(); r++) {
                    const CraftSource& rung = CRAFT_SOURCES[set.rungs[r]];
                    const bool lit = (int)r == set.lead;
                    const int state = rungOpen(set.rungs[r]);
                    const float cy = uy + rungH / 2.0f;
                    if (state == -1) {
                        // a padlock on the rail, the rail cut round it
                        Gdiplus::SolidBrush gap(COL_CARD);
                        g.FillRectangle(&gap, railX - scaleF(4.5f), cy - scaleF(5.5f), scaleF(9), scaleF(11));
                        // (the shackle as a line through points: the Linux
                        // build's stand-in for GDI+ draws no arcs)
                        Gdiplus::Pen shackle(COL_TEXT_FAINT, scaleF(1.3f));
                        Gdiplus::PointF bow[11];
                        bow[0] = Gdiplus::PointF(railX - scaleF(2.3f), cy - scaleF(1.2f));
                        for (int k = 0; k <= 8; k++) {
                            const float a = 3.14159265f * (1.0f + k / 8.0f);
                            bow[k + 1] = Gdiplus::PointF(railX + scaleF(2.3f) * std::cos(a),
                                                         cy - scaleF(2.1f) + scaleF(2.7f) * std::sin(a));
                        }
                        bow[10] = Gdiplus::PointF(railX + scaleF(2.3f), cy - scaleF(1.2f));
                        g.DrawLines(&shackle, bow, 11);
                        Gdiplus::SolidBrush body(COL_TEXT_FAINT);
                        g.FillRectangle(&body, railX - scaleF(3.3f), cy - scaleF(1.4f), scaleF(6.6f), scaleF(5.2f));
                    } else if (state == -2) {
                        // a ring: offered once, no more at this rank
                        Gdiplus::SolidBrush gap(COL_CARD);
                        g.FillEllipse(&gap, railX - scaleF(4), cy - scaleF(4), scaleF(8), scaleF(8));
                        Gdiplus::Pen ring(COL_TEXT_FAINT, scaleF(1.2f));
                        g.DrawEllipse(&ring, railX - scaleF(2.6f), cy - scaleF(2.6f), scaleF(5.2f), scaleF(5.2f));
                    } else if (lit) {
                        Gdiplus::SolidBrush halo(tint(COL_ACCENT, 60));
                        g.FillEllipse(&halo, railX - scaleF(5), cy - scaleF(5), scaleF(10), scaleF(10));
                        Gdiplus::SolidBrush dot(COL_ACCENT);
                        g.FillEllipse(&dot, railX - scaleF(3), cy - scaleF(3), scaleF(6), scaleF(6));
                    } else {
                        Gdiplus::SolidBrush dot(state == 1 ? COL_TEXT_DIM : COL_TEXT_FAINT);
                        g.FillEllipse(&dot, railX - scaleF(2.25f), cy - scaleF(2.25f), scaleF(4.5f), scaleF(4.5f));
                    }
                    std::wstring rank = *rung.standing ? toW(rung.standing) : L"\u2014";
                    g.DrawString(rank.c_str(), -1, &subFont,
                                 Gdiplus::RectF(left, uy, rankW, rungH), &rightEllipsis,
                                 lit ? &dimBrush : &faintBrush);
                    std::wstring name = contractTitle(rung);
                    if (rung.intro) name += L"  (intro)";
                    g.DrawString(name.c_str(), -1, &subFont,
                                 Gdiplus::RectF(nameX, uy, edge - nameX, rungH),
                                 nullptr, state < 0 ? &faintBrush : lit ? &textBrush : &dimBrush);
                    std::wstring note;
                    const Gdiplus::Brush* noteInk = &faintBrush;
                    if ((int)r == hereRung) {
                        note = L"Current location";
                        noteInk = &accentBrush;
                    } else if ((int)r == firstLocked) {
                        const Standing at = standingOn(rung.repFaction, rung.repLadder);
                        const long long need = Reputation::rankMin(rung.repLadder, rung.repRank) - at.reputation;
                        note = L"Approx. " + roughly((std::max)(need, 0LL)) + L" " + toW(REP_LADDERS[rung.repLadder].name) +
                               L" remaining";
                    } else if (state == -2) {
                        note = L"Offered up to " +
                               toW(REP_RANKS[REP_LADDERS[rung.repLadder].first + rung.repRankMax].name);
                    }
                    if (const std::wstring live = contractMoment(rung); !live.empty()) {
                        note = note.empty() ? live : note + L"  \u00B7  " + live;
                        noteInk = &accentBrush;
                    }
                    if (!note.empty()) {
                        g.MeasureString(name.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &measured);
                        const float nx = nameX + measured.Width + scaleF(4);
                        if (nx < edge - scaleF(60)) {
                            g.DrawString((L"\u00B7  " + note).c_str(), -1, &subFont,
                                         Gdiplus::RectF(nx, uy, edge - nx, rungH), &noteCut, noteInk);
                        }
                    }
                    uy += rungH;
                }
                uy += after;
            }
            if (onLadder) {
                // The rank, where it leads and how far along - words at both
                // ends, a bar between - the ranks to pick from, the run that
                // gets there soonest, and what it all rests on
                heading(L"YOUR RANK");
                Gdiplus::RectF fw, aw;
                g.MeasureString(rankFrom.c_str(), -1, &bodyFont, Gdiplus::PointF(0, 0), &fw);
                g.MeasureString(rankAmount.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &aw);
                g.DrawString(rankFrom.c_str(), -1, &bodyFont, Gdiplus::PointF(left, uy), &textBrush);
                g.DrawString(rankAmount.c_str(), -1, &subFont,
                             Gdiplus::RectF(edge - aw.Width - scaleF(4), uy + scaleF(1), aw.Width + scaleF(4), scaleF(16)),
                             &rightAlign, &dimBrush);
                if (rankFrac >= 0.0f) {
                    const float bx = left + fw.Width + scaleF(14), bx2 = edge - aw.Width - scaleF(16);
                    if (bx2 - bx > scaleF(60)) {
                        const float bh = scaleF(6), by = uy + scaleF(6);
                        fillRoundRect(g, Gdiplus::RectF(bx, by, bx2 - bx, bh), bh / 2.0f, COL_CARD_HI);
                        const float done = (bx2 - bx) * std::clamp(rankFrac, 0.0f, 1.0f);
                        if (done >= bh) fillRoundRect(g, Gdiplus::RectF(bx, by, done, bh), bh / 2.0f, COL_ACCENT);
                    }
                }
                uy += rankLineH;
                rankChips(left, uy, true);
                uy += chipsH + scaleF(5);
                if (!rankNext.empty()) {
                    Gdiplus::StringFormat cut;
                    cut.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                    cut.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
                    g.DrawString(rankNext.c_str(), -1, &subFont, Gdiplus::RectF(left, uy, textW, rungH), &cut, &dimBrush);
                    uy += rungH;
                }
                g.DrawString(rankSource.c_str(), -1, &subFont, Gdiplus::RectF(left, uy, textW, sourceH), nullptr,
                             &faintBrush);
                uy += sourceH + after;
            }
            if (!alsoWords.empty()) {
                // What else a run of these missions pays out of: a contract
                // with more than one pool - the game's "Pool 2" - fills that
                // set with the same run. Each line: what of it is still
                // missing, then which of this set's missions feed it. A click
                // opens that set, and the pointer over one lights it.
                heading(L"THE SAME RUNS ALSO PAY OUT OF");
                Gdiplus::StringFormat lines;
                lines.SetTrimming(Gdiplus::StringTrimmingNone);
                for (const AlsoWords& w : alsoWords) {
                    const float headLinesH = rungH + w.head.more, byLinesH = rungH + w.by.more;
                    const Gdiplus::RectF link(left, uy, textW, headLinesH + byLinesH);
                    const bool hot = isHot(hoverGrind_, link);
                    if (hot) {
                        fillRoundRect(g,
                                      Gdiplus::RectF(link.X - scaleF(6), link.Y, link.Width + scaleF(12),
                                                     link.Height + scaleF(1)),
                                      scaleF(R_CONTROL), COL_CARD_HI);
                    }
                    g.DrawString(w.head.text.c_str(), -1, &subFont, Gdiplus::RectF(left, uy, textW, headLinesH + scaleF(1)),
                                 &lines, w.missing ? (hot ? &accentHiBrush : &accentBrush) : &dimBrush);
                    g.DrawString(w.by.text.c_str(), -1, &subFont,
                                 Gdiplus::RectF(left + scaleF(12), uy + headLinesH, textW - scaleF(12), byLinesH + scaleF(1)),
                                 &lines, &faintBrush);
                    grindHits_.push_back({link, 5, w.via});
                    uy += headLinesH + byLinesH;
                }
                uy += after;
            }
            if (!whereLine.empty()) {
                heading(L"YOU HAVE TO BE IN ONE OF");
                g.DrawString(whereLine.c_str(), -1, &bodyFont,
                             Gdiplus::RectF(left, uy, textW, whereH), nullptr, &dimBrush);
                uy += whereH + after;
            }
        }
        grindHits_.push_back({band, 2, i});
        y += rowH + scaleF(4);
        drawn++;
    }

    // ---- the foot: what the number does and does not know ----
    hairline(g, M, footY - scaleF(6), right);
    {
        const std::wstring note =
            L"Each payout awards a recipe not yet owned, so one run per blueprint. "
            L"Only Rayari's three sets pay out by chance, at 25 %.";
        g.DrawString(note.c_str(), -1, &subFont,
                     Gdiplus::RectF(left, footY + scaleF(2), edge - left, scaleF(32)), nullptr,
                     &faintBrush);
        std::wstring keys = L"Click a row for missing blueprints  ·  Scroll "
                            L"with mouse wheel  ·  G / Esc: Close";
        if (drawn < (int)sets.size()) {
            keys = L"Showing " + std::to_wstring(grindScroll_ + 1) + L"–" +
                   std::to_wstring(grindScroll_ + drawn) + L" of " +
                   std::to_wstring((int)sets.size()) + L"  ·  " + keys;
        }
        g.DrawString(keys.c_str(), -1, &subFont,
                     Gdiplus::RectF(left, (float)ch - scaleF(18), edge - left, scaleF(16)), &rightAlign,
                     &faintBrush);
    }
}

}  // namespace SCMiner
