// The Ore Finder's page: pick the ore first, then see where its rocks are
// (paintPlanner).
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

void MinerGUI::paintPlanner(HDC hdc) {
    const PageView paged = pageView(planner_);
    const int cw = paged.width, ch = paged.pageH;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        Gdiplus::SolidBrush bgBrush(COL_BG);
        g.FillRectangle(&bgBrush, 0, 0, cw, ch);
        planHits_.clear();

        Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font smallFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font pctFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font tabFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font placeFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
        Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
        Gdiplus::SolidBrush textBrush(COL_TEXT);
        Gdiplus::SolidBrush accentBrush(COL_ACCENT);
        Gdiplus::StringFormat centered;
        centered.SetAlignment(Gdiplus::StringAlignmentCenter);
        centered.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::StringFormat rightAlign;
        rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);

        const float M = (float)scale(MARGIN);
        g.FillRectangle(&accentBrush, M, (float)scale(18), scaleF(8), scaleF(8));
        g.DrawString(tr(L"Ore Finder"), -1, &markFont, Gdiplus::PointF(M + scaleF(14), (float)scale(8)), &textBrush);
        // UEX's badge in the top right, small and faded so it does not catch the
        // eye: the prices under WHERE TO SELL are theirs. Its lettering alone, on
        // the window's own ground - a black plate behind it stands out too much.
        // Level with the title; a click opens their site.
        if (uexEnabled_) {
            const int badgeH = scale(12);
            if (Gdiplus::Bitmap* badge = uexBadge(badgeH)) {
                const Gdiplus::RectF at((float)std::lround((float)cw - M - (float)badge->GetWidth()), (float)scale(16),
                                        (float)badge->GetWidth(), (float)badgeH);
                g.DrawImage(badge, at);
                // a little more than the letters take the click: they are small
                planHits_.push_back({Gdiplus::RectF(at.X - scaleF(4), at.Y - scaleF(5), at.Width + scaleF(8),
                                                    at.Height + scaleF(10)),
                                     4, "https://uexcorp.space"});
            }
        }
        g.DrawString(plannerByPlace_
                         ? tr(L"Select a place before the trip \u00B7 Ores mined there, highest chance first")
                         : tr(L"Select an ore before the trip \u00B7 Locations where it is the main ore, highest chance first"),
                     -1, &subFont, Gdiplus::PointF(M + scaleF(15), (float)scale(36)), &dimBrush);

        // System tabs: words, the one in use bright with an amber bar lying
        // on the rule under the row
        const wchar_t* systems[4] = {tr(L"All"), L"Stanton", L"Pyro", L"Nyx"};
        const char* systemKeys[4] = {"ALL", "STANTON", "PYRO", "NYX"};
        float px = M;
        const float tabY = (float)scale(64), tabH = scaleF(24);
        hairline(g, M, tabY + tabH, (float)cw - M);
        for (int i = 0; i < 4; i++) {
            Gdiplus::RectF measured;
            g.MeasureString(systems[i], -1, &tabFont, Gdiplus::PointF(0, 0), &measured);
            const float tabW = measured.Width + scaleF(16);
            Gdiplus::RectF tab(px, tabY, tabW, tabH);
            const bool on = !plannerUex_ && plannerSystem_ == systemKeys[i];
            Gdiplus::RectF words(tab.X, tab.Y - scaleF(2), tab.Width, tab.Height);
            g.DrawString(systems[i], -1, &tabFont, words, &centered,
                         (on || isHot(hoverPlan_, tab)) ? &textBrush : &dimBrush);
            if (on) {
                fillRoundRect(g, Gdiplus::RectF(px + scaleF(8), tabY + tabH - scaleF(1.5f), tabW - scaleF(16), scaleF(2)),
                              scaleF(1), COL_ACCENT);
            }
            planHits_.push_back({tab, 1, systemKeys[i]});
            px += tabW + scaleF(4);
        }
        // ...and at the row's far end the marketplace: what players on UEX
        // buy and sell the ore for
        if (uexEnabled_) {
            Gdiplus::RectF measured;
            g.MeasureString(tr(L"UEX market"), -1, &tabFont, Gdiplus::PointF(0, 0), &measured);
            const float tabW = measured.Width + scaleF(16);
            const Gdiplus::RectF tab((float)cw - M - tabW, tabY, tabW, tabH);
            Gdiplus::RectF words(tab.X, tab.Y - scaleF(2), tab.Width, tab.Height);
            g.DrawString(tr(L"UEX market"), -1, &tabFont, words, &centered,
                         (plannerUex_ || isHot(hoverPlan_, tab)) ? &textBrush : &dimBrush);
            if (plannerUex_) {
                fillRoundRect(g, Gdiplus::RectF(tab.X + scaleF(8), tabY + tabH - scaleF(1.5f), tabW - scaleF(16), scaleF(2)),
                              scaleF(1), COL_ACCENT);
            }
            planHits_.push_back({tab, 6, ""});
        }

        // A place link turns the list on the right round: what is mined
        // HERE. The card then answers for the place, not for an ore, so no
        // ore on the left is marked as the one picked - two selections on
        // one window would each say the card is about them.
        const bool byPlace = !plannerPlace_.empty();

        // Left column: the ship ores by rarity, then the ground families -
        // or the places. Two tabs over it, as the Blueprints window has
        // them over its two lists: the words alone, the chosen one in full
        // ink on a short amber rule, both on one hairline.
        const float listTop = (float)scale(108);
        const float leftW = scaleF(214);
        const float rowH = scaleF(21), groupH = scaleF(20);
        {
            const wchar_t* lists[2] = {tr(L"By ore"), tr(L"By place")};
            hairline(g, M, listTop + scaleF(17), M + leftW);
            float tx = M;
            for (int i = 0; i < 2; i++) {
                const bool on = plannerByPlace_ == (i == 1);
                Gdiplus::RectF tab(tx, listTop - scaleF(4), leftW / 2 - scaleF(2), scaleF(22));
                const bool hot = isHot(hoverPlan_, tab);
                g.DrawString(lists[i], -1, &tabFont, tab, &centered, (on || hot) ? &textBrush : &dimBrush);
                if (on) {
                    Gdiplus::RectF w;
                    g.MeasureString(lists[i], -1, &tabFont, Gdiplus::PointF(0, 0), &w);
                    const float lineW = w.Width - scaleF(2);
                    fillRoundRect(g, Gdiplus::RectF(tab.X + (tab.Width - lineW) / 2, tab.GetBottom() - scaleF(2),
                                                    lineW, scaleF(2)),
                                  scaleF(1), COL_ACCENT);
                }
                planHits_.push_back({tab, 18, i == 1 ? "place" : "ore"});
                tx += leftW / 2 + scaleF(4);
            }
        }
        float y = listTop + scaleF(26);
        plannerPlaceList_ = Gdiplus::RectF();
        bool placesScroll = false;   // (the footer says how to see the rest)
        const Rarity order[5] = {Rarity::Legendary, Rarity::Epic, Rarity::Rare, Rarity::Uncommon, Rarity::Common};
        auto oreRow = [&](const std::string& name, const Gdiplus::Color& chipColor, const std::wstring& right,
                          int kind, bool chosen) {
            Gdiplus::RectF row(M, y, leftW, rowH);
            if (!chosen && isHot(hoverPlan_, row)) fillRoundRect(g, row, scaleF(R_CONTROL), COL_CARD_HI);
            if (chosen) selectionFrame(g, row, scaleF(R_CONTROL));
            // A tick box in front of every ore puts it on the list: ticked, a
            // marker that says this ore blinks red in the reader. The box takes
            // the click; the rest of the row still picks the ore.
            const bool watched = lookingForOre(watchName(name));
            Gdiplus::RectF box(M + scaleF(8), y + rowH / 2 - scaleF(6), scaleF(12), scaleF(12));
            if (watched) {
                fillRoundRect(g, box, scaleF(2), COL_WANTED);
                Gdiplus::Pen tick(inkOn(COL_WANTED), scaleF(1.8f));
                g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(6), box.X + scaleF(5), box.Y + scaleF(8.5f));
                g.DrawLine(&tick, box.X + scaleF(5), box.Y + scaleF(8.5f), box.X + scaleF(9.5f), box.Y + scaleF(3.5f));
            } else {
                fillRoundRect(g, box, scaleF(2), COL_CARD);
                strokeRoundRect(g, box, scaleF(2), isHot(hoverPlan_, row) ? COL_TEXT_FAINT : COL_BORDER);
            }
            Gdiplus::SolidBrush chip(chipColor);
            g.FillEllipse(&chip, M + scaleF(26), y + rowH / 2 - scaleF(3), scaleF(6), scaleF(6));
            g.DrawString(groupNameW(name).c_str(), -1, &rowFont, Gdiplus::PointF(M + scaleF(38), y + scaleF(2)),
                         chosen ? &textBrush : &dimBrush);
            // A ground family's arrow at the row's end opens the list of its
            // gems over the ores; the figure moves in for it
            const bool family = kind == 2;
            Gdiplus::RectF sig(M, y + scaleF(4), leftW - scaleF(family ? 24 : 8), rowH);
            g.DrawString(right.c_str(), -1, &numFont, sig, &rightAlign, &faintBrush);
            planHits_.push_back({box, 3, name});   // before the row, so the box wins the click
            if (family) {
                const bool open = gemMenu_ == name;
                // the whole end of the row takes the click; its face sits
                // inside the row's frame
                const Gdiplus::RectF arrow(M + leftW - scaleF(22), y, scaleF(22), rowH);
                const Gdiplus::RectF face(arrow.X + scaleF(2), y + scaleF(3), arrow.Width - scaleF(5), rowH - scaleF(6));
                const bool arrowHot = isHot(hoverPlan_, arrow);
                if (arrowHot || open) fillRoundRect(g, face, scaleF(4), COL_HOVER);
                drawChevron(g, face.X + face.Width / 2, y + rowH / 2, scaleF(1), open,
                            (arrowHot || open) ? COL_TEXT : COL_TEXT_DIM);
                planHits_.push_back({arrow, 13, name});   // ...and the arrow too
                if (open) gemMenuAnchor_ = row;
            }
            planHits_.push_back({row, kind, name});
            y += rowH;
        };
        for (Rarity rarity : order) {
            if (plannerByPlace_) break;
            // Counted first: a heading with nothing under it reads worse than
            // no heading at all, and with a system picked most groups lose
            // members - Stanton has no Legendary ore of its own.
            int inGroup = 0;
            for (const auto& m : MINERAL_SIGNATURES) {
                if (m.rarity == rarity && oreInSystem(m.name, plannerSystem_)) inGroup++;
            }
            if (!inGroup) continue;
            std::wstring head = shownW(rarityName(rarity));
            std::transform(head.begin(), head.end(), head.begin(), ::towupper);
            Gdiplus::SolidBrush headBrush(getRarityColor(rarity));
            g.DrawString(head.c_str(), -1, &smallFont, Gdiplus::PointF(M, y + scaleF(4)), &headBrush);
            y += groupH;
            for (const auto& m : MINERAL_SIGNATURES) {
                if (m.rarity != rarity) continue;
                if (!oreInSystem(m.name, plannerSystem_)) continue;
                oreRow(m.name, getMineralColor(m.name), formatNumber(m.baseSignature), 0,
                       !byPlace && plannerMineral_ == m.name);
            }
        }
        const bool anyRoc = familyInSystem((int)MiningFamily::ROC, plannerSystem_);
        const bool anyFps = familyInSystem((int)MiningFamily::FPS, plannerSystem_);
        gemMenuAnchor_ = Gdiplus::RectF();
        if ((anyRoc || anyFps) && !plannerByPlace_) {
            y += scaleF(4);
            g.DrawString(tr(L"GROUND"), -1, &smallFont, Gdiplus::PointF(M, y + scaleF(4)), &faintBrush);
            y += groupH;
            if (anyRoc) {
                oreRow(TR_NOOP("ROC deposits"), COL_ACCENT, tr(L"4,000 / node"), 2,
                       !byPlace && plannerMineral_ == "ROC deposits");
            }
            if (anyFps) {
                oreRow(TR_NOOP("Hand minables"), COL_GREEN, tr(L"3,000 / node"), 2,
                       !byPlace && plannerMineral_ == "Hand minables");
            }
        }
        if (plannerByPlace_) {
            // The places in the system on the tabs, each kind under its
            // heading (OrePlaces.h), the figure how many ores the card lists
            // for it. Over all systems the list is longer than the column:
            // the wheel walks it, a group's heading staying on top while its
            // rows go by, and a bar at the column's side shows where in it
            // the view is. A heading counts as a row.
            struct PlaceItem { std::wstring heading; std::string place; int group; };
            std::vector<PlaceItem> items;
            int pickAt = -1;
            for (const PlaceGroup& group : placeGroups(plannerSystem_)) {
                std::wstring head = shownW(group.kind);
                if (!group.system.empty()) head = toW(group.system) + L"  \u00B7  " + head;
                std::transform(head.begin(), head.end(), head.begin(), ::towupper);
                const int at = (int)items.size();
                items.push_back({head, "", at});
                for (const std::string& place : group.places) {
                    if (place == plannerPlace_) pickAt = (int)items.size();
                    items.push_back({L"", place, at});
                }
            }
            const float top = y;
            const float room = (float)ch - scaleF(28) - top;   // down to the footer
            auto itemH = [&](int i) { return items[(size_t)i].heading.empty() ? rowH : groupH; };
            // how many fit from `first` on, under its group's heading kept on
            // top - and no heading last with none of its rows under it
            auto fitFrom = [&](int first) {
                float h = items[(size_t)first].heading.empty() ? groupH : 0.0f;
                int n = 0;
                for (int i = first; i < (int)items.size() && h + itemH(i) <= room; i++, n++) h += itemH(i);
                if (n > 1 && !items[(size_t)(first + n - 1)].heading.empty()) n--;
                return n;
            };
            int lastFirst = 0;   // the first row in view with the list's end in view
            while (lastFirst < (int)items.size() && lastFirst + fitFrom(lastFirst) < (int)items.size()) lastFirst++;
            plannerPlaceScroll_ = std::clamp(plannerPlaceScroll_, 0, lastFirst);
            if (plannerRevealPlace_ && pickAt >= 0 &&
                (pickAt < plannerPlaceScroll_ || pickAt >= plannerPlaceScroll_ + fitFrom(plannerPlaceScroll_))) {
                // the pick out of view: its group from the top
                plannerPlaceScroll_ = (std::min)(items[(size_t)pickAt].group, lastFirst);
            }
            plannerRevealPlace_ = false;
            const int first = plannerPlaceScroll_;
            const int shown = items.empty() ? 0 : fitFrom(first);
            plannerPlaceList_ = Gdiplus::RectF(0, top, M + leftW + M / 2, room);
            placesScroll = lastFirst > 0;
            auto heading = [&](const std::wstring& words) {
                g.DrawString(words.c_str(), -1, &smallFont, Gdiplus::PointF(M, y + scaleF(4)), &faintBrush);
                y += groupH;
            };
            Gdiplus::StringFormat trimmed;   // (no name is too long today, at any scale)
            trimmed.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            trimmed.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            if (shown > 0 && items[(size_t)first].heading.empty()) heading(items[(size_t)items[(size_t)first].group].heading);
            for (int i = first; i < first + shown; i++) {
                const PlaceItem& item = items[(size_t)i];
                if (!item.heading.empty()) {
                    heading(item.heading);
                    continue;
                }
                Gdiplus::RectF row(M, y, leftW, rowH);
                const bool chosen = item.place == plannerPlace_;
                if (chosen) selectionFrame(g, row, scaleF(R_CONTROL));
                else if (isHot(hoverPlan_, row)) fillRoundRect(g, row, scaleF(R_CONTROL), COL_CARD_HI);
                const std::wstring count = std::to_wstring(oresAtCount(item.place));
                g.DrawString(count.c_str(), -1, &numFont, Gdiplus::RectF(M, y + scaleF(4), leftW - scaleF(8), rowH),
                             &rightAlign, &faintBrush);
                // a place has neither box nor dot: its name further left than
                // an ore's, where the Blueprints window's lists have theirs
                const float nx = M + scaleF(22);
                const float nameW = M + leftW - scaleF(8) - lineWidth(g, count, numFont) - scaleF(6) - nx;
                g.DrawString(toW(item.place).c_str(), -1, &rowFont, Gdiplus::RectF(nx, y + scaleF(2), nameW, rowH),
                             &trimmed, chosen ? &textBrush : &dimBrush);
                planHits_.push_back({row, 17, item.place});
                y += rowH;
            }
            if (placesScroll) {
                // as the What's new card has it: the track only just there,
                // the part in view clearly on it
                const float thumb = (std::max)(scaleF(28), room * (float)shown / (float)items.size());
                const float at = (room - thumb) * (float)first / (float)lastFirst;
                const float bx = M + leftW + scaleF(4);
                fillRoundRect(g, Gdiplus::RectF(bx, top, scaleF(3), room), scaleF(1.5f), tint(COL_TEXT, 18));
                fillRoundRect(g, Gdiplus::RectF(bx, top + at, scaleF(3), thumb), scaleF(1.5f), tint(COL_TEXT, 80));
            }
        }
        // a list whose family is not in the system on the tabs goes with it
        if (gemMenuAnchor_.Width <= 0) gemMenu_.clear();

        haloMenuAnchor_ = Gdiplus::RectF();   // (the Aaron Halo's fields set it while one's list is open)
        // The UEX tab puts the marketplace where the places are
        if (plannerUex_) {
            paintMarketColumn(g, cw, ch, M + leftW + M, listTop);
        } else {
            // Right column: where the picked ore is, on a card of its own - the
            // answer to the pick on the left, and as tall as the answer is. The
            // gutter to it is the window's margin, as in the Refinery.
            const float cardX = M + leftW + M;
            const float pad = scaleF(14);
            const float rx = cardX + pad;
            const float rw = (float)cw - M - pad - rx;

            const bool roc = (plannerMineral_ == "ROC deposits");
            const bool fps = (plannerMineral_ == "Hand minables");
            // For the ground's two families, the gem picked in their list on
            // the left, if the system on the tabs has it; else all of them,
            // each place by its likeliest gem
            std::string pickedGem;
            if ((roc || fps) && !byPlace && !plannerGem_.empty()) {
                for (const auto& gem : gemsIn(roc ? MiningFamily::ROC : MiningFamily::FPS, plannerSystem_)) {
                    if (gem.first == plannerGem_) pickedGem = plannerGem_;
                }
            }
            std::vector<OreLocation> rows = byPlace ? minedAt(plannerPlace_)
                                          : !pickedGem.empty()
                                              ? locationsFor(pickedGem, roc ? MiningFamily::ROC : MiningFamily::FPS)
                                          : roc ? bestOfFamily(MiningFamily::ROC)
                                          : fps ? bestOfFamily(MiningFamily::FPS)
                                                : locationsFor(plannerMineral_, MiningFamily::Ship);
            if (plannerSystem_ != "ALL") {
                rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const OreLocation& o) {
                               return _stricmp(o.system, plannerSystem_.c_str()) != 0;
                           }), rows.end());
            }
            // A planet whose rocks spawn by the ground (Nyx I) is no place to
            // set a course for: under the places, the outposts to quantum to
            // around which the ore is most of the rocks (GROUND_PLACES); for
            // a hand gem of its caves, those with a cave nearest them
            // (CAVE_PLACES)
            struct OutpostRow {
                std::string name, region;
                std::wstring figure;
            };
            std::vector<OutpostRow> outposts;
            std::wstring outpostsHead, outpostsGround, outpostsFigures;
            if (!byPlace && !roc) {
                for (const OreLocation& row : rows) {
                    if (!fps) {
                        for (const GroundPlace& place : groundPlacesFor(plannerMineral_, row.location)) {
                            std::wstringstream pct;
                            pct << std::fixed << std::setprecision(1) << place.share << L" %";
                            outposts.push_back({place.name, place.region, pct.str()});
                        }
                        outpostsFigures = tr(L"Share within 20 km");
                    } else if (std::strcmp(row.note, "caves") == 0) {
                        for (const CavePlace& place : cavePlacesFor(row.location)) {
                            std::wstringstream km;
                            km << std::fixed << std::setprecision(1) << place.caveKm << tr(L" km");
                            outposts.push_back({place.name, place.region, km.str()});
                        }
                        outpostsFigures = tr(L"Nearest cave");
                    }
                    if (outposts.empty()) continue;
                    outpostsHead = toW(row.location) + tr(L" outposts  \u00B7");
                    outpostsGround = toW(row.note);
                    std::transform(outpostsHead.begin(), outpostsHead.end(), outpostsHead.begin(), ::towupper);
                    std::transform(outpostsGround.begin(), outpostsGround.end(), outpostsGround.begin(), ::towupper);
                    break;
                }
            }

            // The heading names what is asked about in the bright ink, after
            // the quiet words that say which way round the list runs; on the
            // right, the system and how many. Those go on a line under the
            // heading where a long place's name would run into them (Breaker
            // Stations Large Geode), as the market's count does.
            const std::wstring label = byPlace ? tr(L"MINED AT  \u00B7") : tr(L"WHERE TO FIND  \u00B7");
            std::wstring subject = byPlace ? toW(plannerPlace_) : groupNameW(!pickedGem.empty() ? pickedGem : plannerMineral_);
            std::transform(subject.begin(), subject.end(), subject.begin(), ::towupper);
            const size_t count = rows.size();
            std::wstring scope = (plannerSystem_ == "ALL") ? tr(L"All systems") : toW(plannerSystem_);
            scope += L"  \u00B7  " + std::to_wstring(count) +
                     (byPlace ? (count == 1 ? tr(L" ore") : tr(L" ores")) : (count == 1 ? tr(L" place") : tr(L" places")));
            Gdiplus::RectF labelW;
            g.MeasureString(label.c_str(), -1, &smallFont, Gdiplus::PointF(0, 0), &labelW);
            const bool scopeUnder =
                labelW.Width + scaleF(3) + lineWidth(g, subject, smallFont) + scaleF(8) + lineWidth(g, scope, subFont) > rw;
            const float scopeDown = scopeUnder ? scaleF(16) : 0.0f;
            // A place whose surface asks for a suit names it on a line of
            // its own under the heading; the rows go down by that line
            const SuitWords placeSuit = byPlace ? suitWordsAt(plannerPlace_) : SuitWords();
            const float suitDown = placeSuit.state.empty() ? 0.0f : scaleF(16);
            Gdiplus::SolidBrush cautionBrush(COL_YELLOW);

            float ry = listTop + scaleF(28) + scopeDown + suitDown;
            const float prowH = scaleF(27);
            // Each row's words: the name, and after it in the small face what
            // kind of place it is, which ones a generic name stands for, the
            // system and, in the Caution colour, the suit where the surface asks
            // for one. Where the two do not fit beside the figure, the small
            // words take a second line under the name (Lagrange C names five
            // points, the Pyro belt a sentence). A place's gems follow its ship's
            // ores, each family under its name and signature as on the left.
            struct PlaceWords { std::wstring name, sub, suit; bool twoLines = false, headed = false; };
            std::vector<PlaceWords> words;
            const float lineH = scaleF(14);   // the second line
            const float headH = scaleF(26);   // a family's heading over its first gem
            {
                Gdiplus::RectF pctW;
                g.MeasureString(L"100.0 %", -1, &pctFont, Gdiplus::PointF(0, 0), &pctW);
                const float room = rw - pctW.Width - scaleF(10);
                MiningFamily before = MiningFamily::Ship;
                // A note the same on every row of a place's card is the place's
                // own (Lagrange A's points) and says nothing about the ore; Nyx
                // I's says the ground each ore spawns on
                const bool notesDiffer = std::any_of(rows.begin(), rows.end(), [&](const OreLocation& o) {
                    return std::strcmp(o.note, rows.front().note) != 0;
                });
                for (const OreLocation& row : rows) {
                    PlaceWords w;
                    w.name = byPlace ? toW(row.mineral) : toW(row.location);
                    if (!byPlace && (roc || fps) && pickedGem.empty()) w.name += L"  ·  " + toW(row.mineral);
                    w.sub = toW(row.kind);
                    if (row.note[0]) w.sub += L"  ·  " + toW(row.note);
                    if (plannerSystem_ == "ALL") w.sub += L"  ·  " + toW(row.system);
                    if (byPlace) w.sub = toW(row.system) + L"  ·  " + toW(row.kind);
                    if (byPlace && notesDiffer && row.note[0]) w.sub += L"  ·  " + toW(row.note);
                    if (!byPlace) w.suit = suitWordsAt(row.location).row;
                    if (!w.suit.empty()) w.sub += L"  \u00B7  ";
                    w.headed = byPlace && row.family != before;
                    before = row.family;
                    Gdiplus::RectF nameW, subW;
                    g.MeasureString(w.name.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &nameW);
                    g.MeasureString((w.sub + w.suit).c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &subW);
                    w.twoLines = nameW.Width + subW.Width > room;
                    words.push_back(std::move(w));
                }
            }
            // ...the outposts' rows as the places' rows, under a heading as a
            // family's over its gems: the planet and the ground, and on the
            // right what the figures are
            std::vector<PlaceWords> outpostWords;
            bool figuresUnder = false;
            float outpostsH = 0;
            if (!outposts.empty()) {
                Gdiplus::RectF pctW;
                g.MeasureString(L"100.0 %", -1, &pctFont, Gdiplus::PointF(0, 0), &pctW);
                const float room = rw - pctW.Width - scaleF(10);
                for (const OutpostRow& place : outposts) {
                    PlaceWords w;
                    w.name = toW(place.name);
                    w.sub = toW(place.region);
                    w.twoLines = lineWidth(g, w.name, placeFont) + lineWidth(g, w.sub, subFont) > room;
                    outpostsH += prowH + (w.twoLines ? lineH : 0.0f);
                    outpostWords.push_back(std::move(w));
                }
                figuresUnder = lineWidth(g, outpostsHead, smallFont) + scaleF(3) + lineWidth(g, outpostsGround, smallFont) +
                                   scaleF(8) + lineWidth(g, outpostsFigures, subFont) >
                               rw;
                outpostsH += headH + (figuresUnder ? scaleF(16) : 0.0f);
            }
            // Under the places, for a ship's ore: what a rock of it is made of,
            // part by part, and at what quality each part comes (ROCK_PARTS) -
            // why the scan panel lists the same ore twice, and where the quality
            // a recipe asks for is to be had. Worked out first: the list above
            // gives way to it.
            struct PartLine { std::wstring name, share, quality; };
            std::vector<PartLine> partLines;
            std::wstring sideNote;
            if (!byPlace && !roc && !fps) {
                auto shareOf = [](float low, float high) {
                    auto one = [](float v) {
                        wchar_t text[16];
                        std::swprintf(text, 16, L"%.1f", v);
                        std::wstring s = text;
                        if (s.size() > 2 && s.compare(s.size() - 2, 2, L".0") == 0) s.resize(s.size() - 2);
                        return s;
                    };
                    return one(low) + L"\u2013" + one(high) + L" %";
                };
                // the rocks this ore is a side ore of, by its share of them
                std::vector<std::pair<std::wstring, std::vector<std::wstring>>> hosts;
                const RockPart* sidePart = nullptr;
                // (each part's quality at the values of the rocks of the system asked about, oreFinderRockSystem)
                const std::string rockSystem = oreFinderRockSystem(plannerSystem_, currentSystem_);
                for (int i = 0; i < ROCK_PART_COUNT; i++) {
                    const RockPart& part = ROCK_PARTS[i];
                    if (_stricmp(part.rock, plannerMineral_.c_str()) == 0) {
                        partLines.push_back(
                            {toW(part.ore), shareOf(part.least, part.most), rockPartQuality(part, rockSystem)});
                    } else if (_stricmp(part.ore, plannerMineral_.c_str()) == 0) {
                        const std::wstring share = shareOf(part.least, part.most);
                        sidePart = &part;
                        auto at = std::find_if(hosts.begin(), hosts.end(), [&](const auto& h) { return h.first == share; });
                        if (at == hosts.end()) {
                            hosts.push_back({share, {}});
                            at = hosts.end() - 1;
                        }
                        const std::wstring rock = toW(part.rock);
                        if (std::find(at->second.begin(), at->second.end(), rock) == at->second.end()) at->second.push_back(rock);
                    }
                }
                if (!partLines.empty() && !hosts.empty()) {
                    sideNote = tr(L"Also secondary ore: ");
                    for (size_t h = 0; h < hosts.size(); h++) {
                        if (h) sideNote += L", ";
                        const auto& rocks = hosts[h].second;
                        // "of an Ouratite rock", "of a Gold rock", "of Gold and Beryl rocks"
                        if (rocks.size() == 1) {
                            const wchar_t first = rocks[0].empty() ? L'x' : (wchar_t)::towlower(rocks[0][0]);
                            sideNote += fill(std::wstring(L"aeiou").find(first) != std::wstring::npos ? tr(L"{0} of an {1} rock")
                                                                                                     : tr(L"{0} of a {1} rock"),
                                             {hosts[h].first, rocks[0]});
                        } else {
                            std::wstring names;
                            for (size_t k = 0; k < rocks.size(); k++) {
                                if (k) names += k + 1 == rocks.size() ? tr(L" and ") : L", ";
                                names += rocks[k];
                            }
                            sideNote += fill(tr(L"{0} of {1} rocks"), {hosts[h].first, names});
                        }
                    }
                    // (the quality in one piece, "Mostly 511 · 318–783": the
                    // line breaks before it, not at its dot)
                    if (sidePart) {
                        std::wstring quality = rockPartQuality(*sidePart, rockSystem);
                        std::replace(quality.begin(), quality.end(), L' ', L'\u00A0');
                        sideNote += L" \u2014 " + quality + L".";
                    }
                }
            }
            const float partH = scaleF(20);
            float sideH = 0;
            if (!sideNote.empty()) {
                Gdiplus::RectF measured;
                g.MeasureString(sideNote.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, rw, scaleF(200)), nullptr, &measured);
                sideH = measured.Height + scaleF(6);
            }
            const float rockCardH =
                partLines.empty() ? 0.0f : scaleF(34) + partH * (float)partLines.size() + sideH + scaleF(8);
            // ...and where the ore sells best once refined: the five terminals
            // paying most for a SCU of it, out of every system, as players report
            // them to uexcorp.space, each with how old its report is. Under the
            // five, where none of them is in the system the player is in, the best
            // buyer there - the best price is often a jump away. A terminal whose
            // stock of it is high says it is nearly full: it may not take a whole
            // hold. For the ground's two families, a line a gem instead: the
            // terminal paying most for it.
            struct SellLine {
                std::wstring terminal, sub, price;
                bool twoLines = false;
                bool nearlyFull = false;
                bool home = false;   // the best in the player's own system, under the five
            };
            std::vector<SellLine> sellLines;
            std::wstring sellNote;   // in place of the lines: still asking, could not ask, nobody buys it
            std::wstring sellTail;   // under them: the gems no price was reported for
            const bool sellCard = uexEnabled_ && !byPlace && !plannerMineral_.empty();
            const long long nowUtc = (long long)std::time(nullptr);
            const std::wstring fullTag = tr(L"  \u00B7  Nearly full");
            if (sellCard) {
                if (!uexPrices_) {
                    sellNote = uexNote_.empty() ? tr(L"Loading prices from uexcorp.space\u2026")
                                                : tr(L"Prices could not be loaded from uexcorp.space (") + shownW(uexNote_) +
                                                      tr(L") - Retrying in a few minutes");
                } else {
                    Gdiplus::RectF priceW, fullW;
                    g.MeasureString((roc || fps) ? L"0,000,000" : L"000,000", -1, &pctFont, Gdiplus::PointF(0, 0), &priceW);
                    g.MeasureString(fullTag.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &fullW);
                    const float room = rw - priceW.Width - scaleF(10);
                    // `lead` stands in the small words before the place: the
                    // terminal, where the line is named after a gem
                    auto lineOf = [&](const std::wstring& name, const UexOffer& offer, const std::wstring& lead) {
                        SellLine line;
                        line.terminal = name;
                        line.sub = lead + toW(offer.place);
                        // a price is as good as how lately someone saw it
                        if (offer.reported > 0) {
                            line.sub += (line.sub.empty() ? L"" : L"  \u00B7  ") + reportAge(offer.reported, nowUtc);
                        }
                        line.price = formatNumber((int)(offer.price + 0.5));
                        line.nearlyFull = offer.nearlyFull();
                        Gdiplus::RectF nameW, subW;
                        g.MeasureString(line.terminal.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &nameW);
                        g.MeasureString(line.sub.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &subW);
                        line.twoLines = nameW.Width + subW.Width + (line.nearlyFull ? fullW.Width : 0.0f) > room;
                        return line;
                    };
                    if (roc || fps) {
                        // the family's gems, each by the terminal paying most for
                        // it, the dearest first - or the one gem picked. UEX knows
                        // a few only as ore: Saldynium is "Saldynium (Ore)" there
                        const MiningFamily family = roc ? MiningFamily::ROC : MiningFamily::FPS;
                        std::vector<std::pair<std::string, const UexOffer*>> gems;
                        std::vector<std::string> unpriced;
                        for (const auto& place : ORE_LOCATIONS) {
                            if (place.family != family) continue;
                            const std::string gem = place.mineral;
                            if (!pickedGem.empty() && gem != pickedGem) continue;
                            const bool seen = std::any_of(gems.begin(), gems.end(), [&](const auto& g2) { return g2.first == gem; }) ||
                                              std::find(unpriced.begin(), unpriced.end(), gem) != unpriced.end();
                            if (seen) continue;
                            const UexOffer* best = nullptr;
                            for (const char* suffix : {"", " (Ore)", " (Raw)"}) {
                                const auto& offers = uexPrices_->offersFor(gem + suffix);
                                if (!offers.empty()) {
                                    best = &offers.front();
                                    break;
                                }
                            }
                            if (best) gems.push_back({gem, best});
                            else unpriced.push_back(gem);
                        }
                        std::sort(gems.begin(), gems.end(), [](const auto& a, const auto& b) { return a.second->price > b.second->price; });
                        for (const auto& gem : gems) {
                            sellLines.push_back(lineOf(toW(gem.first), *gem.second, toW(gem.second->terminal) + L"  \u00B7  "));
                        }
                        if (gems.empty()) {
                            sellNote = pickedGem.empty()
                                           ? std::wstring(tr(L"No terminal reported buying any of these in the last 30 days"))
                                           : tr(L"No terminal reported buying ") + toW(pickedGem) + tr(L" in the last 30 days");
                        }
                        if (!unpriced.empty() && pickedGem.empty()) {
                            sellTail = tr(L"No prices reported for ");
                            for (size_t i = 0; i < unpriced.size(); i++) {
                                if (i) sellTail += i + 1 == unpriced.size() ? tr(L" and ") : L", ";
                                sellTail += toW(unpriced[i]);
                            }
                            sellTail += L".";
                        }
                    } else {
                        const auto& offers = uexPrices_->offersFor(plannerMineral_);
                        if (offers.empty()) {
                            sellNote = tr(L"No terminal reported buying refined ") + toW(plannerMineral_) +
                                       tr(L" in the last 30 days");
                        }
                        bool homeListed = false;
                        for (const UexOffer& offer : offers) {
                            sellLines.push_back(lineOf(toW(offer.terminal), offer, L""));
                            if (!currentSystem_.empty() && _stricmp(offer.system.c_str(), currentSystem_.c_str()) == 0) {
                                homeListed = true;
                            }
                        }
                        if (!offers.empty() && !homeListed) {
                            if (const UexOffer* home = uexPrices_->bestIn(plannerMineral_, currentSystem_)) {
                                SellLine line = lineOf(toW(home->terminal), *home, tr(L"Best in your system  \u00B7  "));
                                line.home = true;
                                sellLines.push_back(std::move(line));
                            }
                        }
                    }
                }
            }
            const float sellRowH = scaleF(22);
            const float homeGap = scaleF(7);   // the rule over the player's own system's line
            float sellTailH = 0;
            if (!sellTail.empty()) {
                Gdiplus::RectF measured;
                g.MeasureString(sellTail.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, rw, scaleF(200)), nullptr, &measured);
                sellTailH = measured.Height + scaleF(4);
            }
            float sellCardH = 0;
            if (sellCard) {
                float lines = 0;
                for (const SellLine& line : sellLines) {
                    lines += sellRowH + (line.twoLines ? lineH : 0.0f) + (line.home ? homeGap : 0.0f);
                }
                if (sellLines.empty()) {
                    Gdiplus::RectF measured;
                    g.MeasureString(sellNote.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, rw, scaleF(200)), nullptr,
                                    &measured);
                    lines = measured.Height + scaleF(6);
                }
                sellCardH = scaleF(34) + lines + sellTailH + (uexPrices_ ? scaleF(22) : scaleF(6));   // the source under them
            }
            // ...and under that what the player bought and sold of the ore at
            // the terminals, the newest deal first - the refined material or the
            // ore as it came out of the rock, whichever the terminal took. A
            // request the shop refused is no deal.
            std::vector<const Trade*> deals;
            if (!byPlace && !roc && !fps && !plannerMineral_.empty()) {
                for (auto deal = trades_.rbegin(); deal != trades_.rend(); ++deal) {
                    if (deal->refused) continue;
                    std::string name = TradeBook::nameOf(deal->resource);
                    // a commodity the tables do not know - one a later patch
                    // brought - has no name, and no name is no ore's
                    if (name.empty()) continue;
                    const size_t bracket = name.find(" (");
                    if (bracket != std::string::npos) name.resize(bracket);
                    bool same = _stricmp(name.c_str(), plannerMineral_.c_str()) == 0;
                    // the recipes' spelling against the tables': Aluminum, Aluminium
                    for (int m = 0; !same && m < CRAFT_MATERIAL_COUNT; m++) {
                        same = _stricmp(CRAFT_MATERIALS[m].name, name.c_str()) == 0 &&
                               _stricmp(CRAFT_MATERIALS[m].locationName, plannerMineral_.c_str()) == 0;
                    }
                    if (same) deals.push_back(&*deal);
                }
            }
            // Each deal's words, and how they lie - worked out once for the
            // card's height and again to draw it
            struct DealWords {
                std::wstring verb, price, day, sub, market;
                bool marketFirst = false;   // after the price, on the first line
                float subRoom = 0;
                Fitted subLines;            // what, how much and where, broken where its parts meet
            };
            auto dealWords = [&](const Trade& deal) {
                static const wchar_t* const MONTHS[] = {TR_NOOP(L"Jan"), TR_NOOP(L"Feb"), TR_NOOP(L"Mar"), TR_NOOP(L"Apr"), TR_NOOP(L"May"), TR_NOOP(L"Jun"),
                                                        TR_NOOP(L"Jul"), TR_NOOP(L"Aug"), TR_NOOP(L"Sep"), TR_NOOP(L"Oct"), TR_NOOP(L"Nov"), TR_NOOP(L"Dec")};
                DealWords w;
                w.verb = deal.sold ? tr(L"Sold") : tr(L"Bought");
                w.price = formatNumber((int)(deal.perScu() + 0.5)) + tr(L" aUEC / SCU");
                // the player's own day: the log's stamp is UTC, and an evening's deal
                // in America or a morning's in Australia would stand a day off
                if (const long long utc = Reputation::epochOf(deal.stamp); utc > 0) {
                    const std::time_t t = (std::time_t)utc;
                    std::tm local{};
                    if (localtime_s(&local, &t) == 0 && local.tm_mon >= 0 && local.tm_mon < 12) {
                        w.day = std::to_wstring(local.tm_mday) + L" " + tr(MONTHS[local.tm_mon]) + L" " +
                                std::to_wstring(local.tm_year + 1900);
                    }
                } else if (deal.stamp.size() >= 10) {
                    const int month = std::atoi(deal.stamp.substr(5, 2).c_str());
                    const int dayOfMonth = std::atoi(deal.stamp.substr(8, 2).c_str());
                    if (month >= 1 && month <= 12 && dayOfMonth >= 1) {
                        w.day = std::to_wstring(dayOfMonth) + L" " + tr(MONTHS[month - 1]) + L" " + toW(deal.stamp.substr(0, 4));
                    }
                }
                // "50 SCU", "12.40 SCU": whole where it is whole
                wchar_t amount[48];
                printInto(amount, 48, std::abs(deal.scu - std::round(deal.scu)) < 0.005 ? tr(L"%.0f SCU") : tr(L"%.2f SCU"),
                              deal.scu);
                std::wstring where = toW(deal.place);
                if (where.empty()) {
                    // the shop as the game names it, without the prefix every one of them has
                    std::string shop = deal.shop;
                    if (shop.rfind("SCShop_", 0) == 0) shop = shop.substr(7);
                    std::replace(shop.begin(), shop.end(), '_', ' ');
                    where = toW(shop);
                }
                w.sub = toW(TradeBook::nameOf(deal.resource)) + L"  \u00B7  " + amount + L"  \u00B7  " + where;
                // ...and beside it what the market says now: for a sale what
                // the best buyer pays, for a purchase what the cheapest seller
                // asks. The refined material only: UEX has next to no prices for
                // ore as it came out of the rock.
                if (uexEnabled_ && uexPrices_) {
                    const std::string traded = TradeBook::nameOf(deal.resource);
                    if (!traded.empty() && traded.find(" (") == std::string::npos) {
                        if (deal.sold) {
                            const double best = uexPrices_->bestPrice(traded);
                            if (best > 0) w.market = tr(L"Currently up to ") + formatNumber((int)(best + 0.5));
                        } else if (const UexOffer* cheapest = uexPrices_->cheapestBuy(traded)) {
                            w.market = tr(L"Currently from ") + formatNumber((int)(cheapest->price + 0.5));
                        }
                    }
                }
                // On the first line, right after the player's own price, where
                // there is room between it and the day; else on the second, at
                // its end, and the words before it go on to a third line where
                // the two do not fit side by side
                float marketW = 0;
                if (!w.market.empty()) {
                    Gdiplus::RectF marketR, priceR, dayR;
                    g.MeasureString(w.market.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &marketR);
                    g.MeasureString(w.price.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &priceR);
                    g.MeasureString(w.day.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &dayR);
                    const float at = rx + scaleF(48) + priceR.Width + scaleF(4);
                    w.marketFirst = at + marketR.Width + scaleF(8) <= rx + rw - dayR.Width;
                    if (!w.marketFirst) marketW = marketR.Width + scaleF(8);
                }
                w.subRoom = rw - scaleF(48) - marketW;
                w.subLines = fitLines(g, w.sub, subFont, w.subRoom);
                return w;
            };
            const int dealsShown = (std::min)((int)deals.size(), 4);
            const float dealH = scaleF(34);
            float dealsH = 0;
            for (int i = 0; i < dealsShown; i++) dealsH += dealH + dealWords(*deals[(size_t)i]).subLines.more;
            const float dealCardH = deals.empty() ? 0.0f
                                                  : scaleF(34) + dealsH +
                                                        ((int)deals.size() > dealsShown ? scaleF(14) : 0.0f) + scaleF(4);
            // For the Aaron Halo, the way into it under its ores, on the same
            // card: the list above gives way to it
            const bool haloPlace = byPlace && plannerPlace_ == "Aaron Halo";
            HaloPlan halo;
            float haloH = 0;
            if (haloPlace) {
                halo = haloPlan();
                haloH = drawHaloCard(g, rx, 0, rw, halo, false);
            }
            const float roomDown = (float)ch - scaleF(64) - ry - (rockCardH > 0 ? rockCardH + scaleF(10) : 0.0f) -
                                   (sellCardH > 0 ? sellCardH + scaleF(10) : 0.0f) -
                                   (dealCardH > 0 ? dealCardH + scaleF(10) : 0.0f) - haloH - outpostsH;
            // More rows than the card has room for and the wheel walks them;
            // a list of another ore, place or system starts at its top
            const std::string listKey = (byPlace ? "at " + plannerPlace_ : "ore " + plannerMineral_ + " " + pickedGem) +
                                        " in " + plannerSystem_;
            if (listKey != plannerScrollList_) {
                plannerScrollList_ = listKey;
                plannerScroll_ = 0;
            }
            auto rowHeight = [&](int i) {
                return prowH + (words[i].twoLines ? lineH : 0.0f) + (words[i].headed ? headH : 0.0f);
            };
            // the furthest it goes: its last rows filling the room (and, with
            // not even the last row fitting, nowhere)
            int lastFirst = (int)words.size();
            for (float h = 0; lastFirst > 0 && h + rowHeight(lastFirst - 1) <= roomDown;) h += rowHeight(--lastFirst);
            plannerScroll_ = std::clamp(plannerScroll_, 0, lastFirst < (int)words.size() ? lastFirst : 0);
            const int first = plannerScroll_;
            int shown = 0;
            float rowsH = 0;
            for (int i = first; i < (int)words.size(); i++) {
                const float h = rowHeight(i);
                if (rowsH + h > roomDown) break;
                rowsH += h;
                shown++;
            }
            // ...in a card as tall as at the top of the list, so the cards
            // under it stay where they are while it scrolls
            float topH = 0;
            for (int i = 0; i < (int)words.size() && topH + rowHeight(i) <= roomDown; i++) topH += rowHeight(i);
            const bool more = first > 0 || first + shown < (int)rows.size();
            const float listH = more ? (std::max)(rowsH, topH) : rowsH;
            const float cardBottom = ry + listH + (rows.empty() ? scaleF(22) : 0.0f) +
                                     (more ? scaleF(14) : 0.0f) + haloH + outpostsH + scaleF(8);
            const Gdiplus::RectF card(cardX, listTop - scaleF(6), (float)cw - M - cardX, cardBottom - (listTop - scaleF(6)));
            fillRoundRect(g, card, scaleF(R_CARD), COL_CARD);
            cardLight(g, card, scaleF(R_CARD), scaleF(44));
            cardEdge(g, card, scaleF(R_CARD));

            g.DrawString(label.c_str(), -1, &smallFont, Gdiplus::PointF(rx, listTop + scaleF(4)), &faintBrush);
            g.DrawString(subject.c_str(), -1, &smallFont,
                         Gdiplus::PointF(rx + labelW.Width + scaleF(3), listTop + scaleF(4)), &textBrush);
            Gdiplus::RectF scopeRect(rx, listTop + scaleF(5) + scopeDown, rw, scaleF(14));
            g.DrawString(scope.c_str(), -1, &subFont, scopeRect, &rightAlign, &faintBrush);
            if (!placeSuit.state.empty()) {
                const Gdiplus::PointF at(rx, listTop + scaleF(5) + scopeDown + scaleF(16));
                g.DrawString(placeSuit.state.c_str(), -1, &subFont, at, &cautionBrush);
                g.DrawString(placeSuit.rest.c_str(), -1, &subFont,
                             Gdiplus::PointF(at.X + tailOffset(g, placeSuit.state, placeSuit.rest, subFont), at.Y),
                             &dimBrush);
            }

            if (rows.empty()) {
                g.DrawString(tr(L"No known locations for this ore"), -1, &subFont, Gdiplus::PointF(rx, ry + scaleF(4)), &dimBrush);
            }
            Gdiplus::StringFormat trimmed;   // a line longer than the card itself, still
            trimmed.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            trimmed.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            const float rowsTop = ry;
            for (int i = first; i < first + shown; i++) {
                const OreLocation& row = rows[i];
                const PlaceWords& w = words[i];
                if (w.headed) {
                    // a ground family's first gem at the place: the family's
                    // name and signature over it, as on the left, on one baseline
                    const bool rocGems = row.family == MiningFamily::ROC;
                    std::wstring head = shownW(rocGems ? TR_NOOP("ROC deposits") : TR_NOOP("Hand minables"));
                    std::transform(head.begin(), head.end(), head.begin(), ::towupper);
                    const float headY = ry + scaleF(10);
                    const float sigY = headY + fontAscent(smallFont) - fontAscent(numFont);
                    g.DrawString(head.c_str(), -1, &smallFont, Gdiplus::PointF(rx, headY), &faintBrush);
                    g.DrawString(rocGems ? tr(L"4,000 / node") : tr(L"3,000 / node"), -1, &numFont,
                                 Gdiplus::RectF(rx, sigY, rw, scaleF(14)), &rightAlign, &faintBrush);
                    ry += headH;
                }
                const float rowH = prowH + (w.twoLines ? lineH : 0.0f);
                // the row the pointer is on, so the name and its figure stay
                // on one line for the eye. A click turns the list round: a
                // place opens what is mined there, an ore of a place its
                // places, a gem the places of that gem.
                const Gdiplus::RectF band(rx - scaleF(8), ry, rw + scaleF(16), rowH);
                const bool hot = isHot(hoverPlan_, band);
                if (hot) fillRoundRect(g, band, scaleF(R_CONTROL), COL_HOVER);
                if (!byPlace) planHits_.push_back({band, 10, row.location});
                else if (row.family == MiningFamily::Ship) planHits_.push_back({band, 0, row.mineral});
                else planHits_.push_back({band, row.family == MiningFamily::ROC ? 11 : 12, row.mineral});
                g.DrawString(w.name.c_str(), -1, &placeFont, Gdiplus::PointF(rx, ry + scaleF(3)),
                             hot ? &accentBrush : &textBrush);
                Gdiplus::PointF subAt(rx, ry + scaleF(22));
                if (w.twoLines) {
                    g.DrawString(w.sub.c_str(), -1, &subFont, Gdiplus::RectF(subAt.X, subAt.Y, rw, lineH),
                                 &trimmed, &dimBrush);
                } else {
                    Gdiplus::RectF measured;
                    g.MeasureString(w.name.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &measured);
                    subAt = Gdiplus::PointF(rx + measured.Width, ry + scaleF(6));
                    g.DrawString(w.sub.c_str(), -1, &subFont, subAt, &dimBrush);
                }
                if (!w.suit.empty()) {
                    const float sx = subAt.X + tailOffset(g, w.sub, w.suit, subFont);
                    if (!w.twoLines) {
                        g.DrawString(w.suit.c_str(), -1, &subFont, Gdiplus::PointF(sx, subAt.Y), &cautionBrush);
                    } else if (sx < rx + rw) {
                        g.DrawString(w.suit.c_str(), -1, &subFont, Gdiplus::RectF(sx, subAt.Y, rx + rw - sx, lineH),
                                     &trimmed, &cautionBrush);
                    }
                }
                // (a rock on loose rock has no share to show: SHARE_UNKNOWN)
                if (shareKnown(row)) {
                    std::wstringstream pct;
                    pct << std::fixed << std::setprecision(1) << row.chance << L" %";
                    Gdiplus::RectF pctRect(rx, ry + scaleF(3), rw, prowH);
                    g.DrawString(pct.str().c_str(), -1, &pctFont, pctRect, &rightAlign, &textBrush);
                }
                // No rule under the row: the figure on the right says the same thing,
                // and a stack of part-width lines reads as a fence. The row under the
                // pointer lifts instead.
                ry += rowH;
            }
            if (more && shown > 0) {
                // The way the Blueprints list says it
                std::wstring moreText = tr(L"Showing ") + std::to_wstring(first + 1) + L"\u2013" +
                                        std::to_wstring(first + shown) + tr(L"  \u00B7  Scroll with mouse wheel");
                // (as tall as the line: the descenders of "Showing" hang below 12 px)
                Gdiplus::RectF r(rx, rowsTop + listH, rw, scaleF(15));
                g.DrawString(moreText.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
            } else if (more) {
                // no room for a single row under the cards below it
                std::wstring moreText = L"+" + std::to_wstring((int)rows.size() - first) + tr(L" more");
                Gdiplus::RectF r(rx, rowsTop, rw, scaleF(12));
                g.DrawString(moreText.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
            }
            if (!outposts.empty()) {
                float oy = rowsTop + listH + (rows.empty() ? scaleF(22) : 0.0f) + (more ? scaleF(14) : 0.0f);
                const float headY = oy + scaleF(10);
                g.DrawString(outpostsHead.c_str(), -1, &smallFont, Gdiplus::PointF(rx, headY), &faintBrush);
                Gdiplus::RectF headW;
                g.MeasureString(outpostsHead.c_str(), -1, &smallFont, Gdiplus::PointF(0, 0), &headW);
                g.DrawString(outpostsGround.c_str(), -1, &smallFont,
                             Gdiplus::PointF(rx + headW.Width + scaleF(3), headY), &textBrush);
                const float figuresY = figuresUnder ? headY + scaleF(16) : headY + scaleF(1);
                g.DrawString(outpostsFigures.c_str(), -1, &subFont, Gdiplus::RectF(rx, figuresY, rw, scaleF(14)),
                             &rightAlign, &faintBrush);
                oy += headH + (figuresUnder ? scaleF(16) : 0.0f);
                for (size_t i = 0; i < outposts.size(); i++) {
                    const PlaceWords& w = outpostWords[i];
                    g.DrawString(w.name.c_str(), -1, &placeFont, Gdiplus::PointF(rx, oy + scaleF(3)), &textBrush);
                    if (w.twoLines) {
                        g.DrawString(w.sub.c_str(), -1, &subFont, Gdiplus::RectF(rx, oy + scaleF(22), rw, lineH),
                                     &trimmed, &dimBrush);
                    } else {
                        Gdiplus::RectF measured;
                        g.MeasureString(w.name.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &measured);
                        g.DrawString(w.sub.c_str(), -1, &subFont, Gdiplus::PointF(rx + measured.Width, oy + scaleF(6)),
                                     &dimBrush);
                    }
                    g.DrawString(outposts[i].figure.c_str(), -1, &pctFont, Gdiplus::RectF(rx, oy + scaleF(3), rw, prowH),
                                 &rightAlign, &textBrush);
                    oy += prowH + (w.twoLines ? lineH : 0.0f);
                }
            }
            if (haloPlace) {
                drawHaloCard(g, rx, rowsTop + listH + (rows.empty() ? scaleF(22) : 0.0f) + (more ? scaleF(14) : 0.0f), rw,
                             halo, true);
            }

            // ...and what a rock of the ore holds, on a card of its own
            if (rockCardH > 0) {
                const Gdiplus::RectF rockCard(cardX, cardBottom + scaleF(10), (float)cw - M - cardX, rockCardH);
                fillRoundRect(g, rockCard, scaleF(R_CARD), COL_CARD);
                cardLight(g, rockCard, scaleF(R_CARD), scaleF(44));
                cardEdge(g, rockCard, scaleF(R_CARD));
                float py = rockCard.Y + scaleF(10);
                const std::wstring label2 = tr(L"ROCK COMPOSITION  \u00B7");
                std::wstring ore = groupNameW(plannerMineral_);
                std::transform(ore.begin(), ore.end(), ore.begin(), ::towupper);
                g.DrawString(label2.c_str(), -1, &smallFont, Gdiplus::PointF(rx, py), &faintBrush);
                {
                    Gdiplus::RectF measured;
                    g.MeasureString(label2.c_str(), -1, &smallFont, Gdiplus::PointF(0, 0), &measured);
                    g.DrawString(ore.c_str(), -1, &smallFont, Gdiplus::PointF(rx + measured.Width + scaleF(3), py),
                                 &textBrush);
                }
                g.DrawString(tr(L"Share of rock  \u00B7  Quality"), -1, &subFont,
                             Gdiplus::RectF(rx, py + scaleF(1), rw, scaleF(14)), &rightAlign, &faintBrush);
                py += scaleF(24);
                // the share after the longest name, the quality right of it
                // in what is left of the line
                float nameW = 0;
                for (const PartLine& part : partLines) {
                    Gdiplus::RectF m;
                    g.MeasureString(part.name.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &m);
                    nameW = (std::max)(nameW, m.Width);
                }
                const float shareX = rx + (std::min)(scaleF(128), nameW + scaleF(12));
                Gdiplus::StringFormat qualityLine;
                qualityLine.SetAlignment(Gdiplus::StringAlignmentFar);
                qualityLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                qualityLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
                for (const PartLine& part : partLines) {
                    g.DrawString(part.name.c_str(), -1, &placeFont, Gdiplus::PointF(rx, py), &textBrush);
                    g.DrawString(part.share.c_str(), -1, &subFont, Gdiplus::PointF(shareX, py + scaleF(3)), &dimBrush);
                    Gdiplus::RectF shareW;
                    g.MeasureString(part.share.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &shareW);
                    const float qx = shareX + shareW.Width + scaleF(8);
                    g.DrawString(part.quality.c_str(), -1, &subFont,
                                 Gdiplus::RectF(qx, py + scaleF(3), (std::max)(scaleF(20), rx + rw - qx), scaleF(16)),
                                 &qualityLine, &dimBrush);
                    py += partH;
                }
                if (!sideNote.empty()) {
                    g.DrawString(sideNote.c_str(), -1, &subFont,
                                 Gdiplus::RectF(rx, py + scaleF(4), rw, sideH), nullptr, &faintBrush);
                }
            }

            // ...and where it sells best, on a card of its own
            const float sellTop = cardBottom + scaleF(10) + (rockCardH > 0 ? rockCardH + scaleF(10) : 0.0f);
            if (sellCardH > 0) {
                const Gdiplus::RectF sellCardR(cardX, sellTop, (float)cw - M - cardX, sellCardH);
                fillRoundRect(g, sellCardR, scaleF(R_CARD), COL_CARD);
                cardLight(g, sellCardR, scaleF(R_CARD), scaleF(44));
                cardEdge(g, sellCardR, scaleF(R_CARD));
                float sy = sellCardR.Y + scaleF(10);
                const std::wstring label4 = tr(L"WHERE TO SELL  \u00B7");
                std::wstring ore = groupNameW(pickedGem.empty() ? plannerMineral_ : pickedGem);
                std::transform(ore.begin(), ore.end(), ore.begin(), ::towupper);
                g.DrawString(label4.c_str(), -1, &smallFont, Gdiplus::PointF(rx, sy), &faintBrush);
                {
                    Gdiplus::RectF measured;
                    g.MeasureString(label4.c_str(), -1, &smallFont, Gdiplus::PointF(0, 0), &measured);
                    g.DrawString(ore.c_str(), -1, &smallFont, Gdiplus::PointF(rx + measured.Width + scaleF(3), sy),
                                 &textBrush);
                }
                g.DrawString((roc || fps) ? tr(L"Best terminal  \u00B7  aUEC per SCU") : tr(L"Refined  \u00B7  aUEC per SCU"), -1,
                             &subFont, Gdiplus::RectF(rx, sy + scaleF(1), rw, scaleF(14)), &rightAlign, &faintBrush);
                sy += scaleF(24);
                if (sellLines.empty()) {
                    g.DrawString(sellNote.c_str(), -1, &subFont, Gdiplus::RectF(rx, sy + scaleF(2), rw, scaleF(200)), nullptr,
                                 &dimBrush);
                }
                Gdiplus::SolidBrush fullBrush(COL_ACCENT);
                for (const SellLine& line : sellLines) {
                    if (line.home) {
                        // set off from the five: it is not one of them
                        hairline(g, rx, sy + scaleF(1), rx + rw);
                        sy += homeGap;
                    }
                    const float tall = sellRowH + (line.twoLines ? lineH : 0.0f);
                    {
                        Gdiplus::RectF band(rx - scaleF(8), sy - scaleF(2), rw + scaleF(16), tall);
                        if (isHot(hoverPlan_, band)) fillRoundRect(g, band, scaleF(R_CONTROL), COL_HOVER);
                    }
                    g.DrawString(line.terminal.c_str(), -1, &placeFont, Gdiplus::PointF(rx, sy), &textBrush);
                    // the small words, and after them in amber when the terminal
                    // is nearly full
                    Gdiplus::PointF subAt;
                    if (line.twoLines) {
                        subAt = Gdiplus::PointF(rx, sy + scaleF(19));
                        g.DrawString(line.sub.c_str(), -1, &subFont, Gdiplus::RectF(rx, subAt.Y, rw, lineH), &trimmed, &dimBrush);
                    } else {
                        Gdiplus::RectF measured;
                        g.MeasureString(line.terminal.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &measured);
                        subAt = Gdiplus::PointF(rx + measured.Width, sy + scaleF(3));
                        g.DrawString(line.sub.c_str(), -1, &subFont, subAt, &dimBrush);
                    }
                    if (line.nearlyFull) {
                        Gdiplus::RectF subW;
                        g.MeasureString(line.sub.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &subW);
                        g.DrawString(fullTag.c_str(), -1, &subFont, Gdiplus::PointF(subAt.X + subW.Width, subAt.Y), &fullBrush);
                    }
                    g.DrawString(line.price.c_str(), -1, &pctFont, Gdiplus::RectF(rx, sy, rw, sellRowH), &rightAlign,
                                 &textBrush);
                    sy += tall;
                }
                if (!sellTail.empty()) {
                    g.DrawString(sellTail.c_str(), -1, &subFont, Gdiplus::RectF(rx, sy + scaleF(2), rw, sellTailH), nullptr,
                                 &faintBrush);
                }
                // whose prices they are, and how old the list is
                if (uexPrices_) {
                    std::wstring source = tr(L"Prices reported by players on uexcorp.space");
                    if (uexFetchedAt_ > 0) {
                        source += tr(L"  \u00B7  As of ") + clockOf(uexFetchedAt_, nowUtc);
                        if (!uexNote_.empty()) source += tr(L" (update failed since)");
                    }
                    g.DrawString(source.c_str(), -1, &subFont,
                                 Gdiplus::RectF(rx, sellCardR.Y + sellCardH - scaleF(21), rw, scaleF(14)), &rightAlign,
                                 &faintBrush);
                }
            }

            // ...and the deals, on the last card
            if (dealCardH > 0) {
                const float dealTop = sellTop + (sellCardH > 0 ? sellCardH + scaleF(10) : 0.0f);
                const Gdiplus::RectF dealCard(cardX, dealTop, (float)cw - M - cardX, dealCardH);
                fillRoundRect(g, dealCard, scaleF(R_CARD), COL_CARD);
                cardLight(g, dealCard, scaleF(R_CARD), scaleF(44));
                cardEdge(g, dealCard, scaleF(R_CARD));
                float dy = dealCard.Y + scaleF(10);
                const std::wstring label3 = tr(L"YOUR TRADES  \u00B7");
                std::wstring ore = groupNameW(plannerMineral_);
                std::transform(ore.begin(), ore.end(), ore.begin(), ::towupper);
                g.DrawString(label3.c_str(), -1, &smallFont, Gdiplus::PointF(rx, dy), &faintBrush);
                {
                    Gdiplus::RectF measured;
                    g.MeasureString(label3.c_str(), -1, &smallFont, Gdiplus::PointF(0, 0), &measured);
                    g.DrawString(ore.c_str(), -1, &smallFont, Gdiplus::PointF(rx + measured.Width + scaleF(3), dy),
                                 &textBrush);
                }
                g.DrawString(tr(L"From game log"), -1, &subFont,
                             Gdiplus::RectF(rx, dy + scaleF(1), rw, scaleF(14)), &rightAlign, &faintBrush);
                dy += scaleF(24);
                Gdiplus::StringFormat lines;
                lines.SetTrimming(Gdiplus::StringTrimmingNone);
                for (int i = 0; i < dealsShown; i++) {
                    const DealWords w = dealWords(*deals[(size_t)i]);
                    // "sold  15,960 aUEC / SCU" and on the right the day; under it
                    // what exactly, how much, and where
                    g.DrawString(w.verb.c_str(), -1, &subFont, Gdiplus::PointF(rx, dy + scaleF(3)), &dimBrush);
                    g.DrawString(w.price.c_str(), -1, &placeFont, Gdiplus::PointF(rx + scaleF(48), dy), &textBrush);
                    g.DrawString(w.day.c_str(), -1, &subFont, Gdiplus::RectF(rx, dy + scaleF(3), rw, scaleF(14)), &rightAlign,
                                 &dimBrush);
                    if (!w.market.empty()) {
                        if (w.marketFirst) {
                            Gdiplus::RectF priceR;
                            g.MeasureString(w.price.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &priceR);
                            g.DrawString(w.market.c_str(), -1, &subFont,
                                         Gdiplus::PointF(rx + scaleF(48) + priceR.Width + scaleF(4), dy + scaleF(3)), &dimBrush);
                        } else {
                            g.DrawString(w.market.c_str(), -1, &subFont, Gdiplus::RectF(rx, dy + scaleF(17), rw, scaleF(14)),
                                         &rightAlign, &dimBrush);
                        }
                    }
                    g.DrawString(w.subLines.text.c_str(), -1, &subFont,
                                 Gdiplus::RectF(rx + scaleF(48), dy + scaleF(17), w.subRoom, scaleF(15) + w.subLines.more),
                                 &lines, &faintBrush);
                    dy += dealH + w.subLines.more;
                }
                if ((int)deals.size() > dealsShown) {
                    const std::wstring more = L"+" + std::to_wstring((int)deals.size() - dealsShown) + tr(L" earlier");
                    g.DrawString(more.c_str(), -1, &subFont, Gdiplus::RectF(rx, dy, rw, scaleF(12)), &rightAlign, &faintBrush);
                }
            }

        }

        // Footer, without a rule over it, as the Refinery has it: the list
        // and the card end the page on their own
        const float fy = (float)ch - scaleF(20);
        Gdiplus::RectF fr(M, fy, (float)cw - 2 * M, scaleF(16));
        g.DrawString(tr(L"Game data 5.0"), -1, &subFont, fr, &rightAlign, &faintBrush);
        // ...and before it the way to Report to UEX, a link as the main
        // window's tip jar is one
        if (uexEnabled_) {
            Gdiplus::RectF dataW, linkW;
            g.MeasureString(tr(L"game data 5.0"), -1, &subFont, Gdiplus::PointF(0, 0), &dataW);
            const std::wstring link = uexAccount_.on              ? tr(L"UEX account \u00B7 Reporting on")
                                      : uexAccount_.keyEnd.empty() ? tr(L"Connect UEX")
                                                                   : tr(L"UEX account");
            g.MeasureString(link.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &linkW);
            const float lx = (float)cw - M - dataW.Width - scaleF(16) - linkW.Width;
            const Gdiplus::RectF hit(lx - scaleF(4), fy - scaleF(3), linkW.Width + scaleF(8), linkW.Height + scaleF(6));
            const bool hot = isHot(hoverPlan_, hit);
            Gdiplus::SolidBrush linkBrush(hot ? COL_ACCENT_HI : COL_ACCENT);
            g.DrawString(link.c_str(), -1, &subFont, Gdiplus::PointF(lx, fy), &linkBrush);
            Gdiplus::Pen rule(hot ? COL_ACCENT_HI : tint(COL_ACCENT, 150), 1.0f);
            g.DrawLine(&rule, lx, fy + linkW.Height - scaleF(2), lx + linkW.Width - scaleF(2), fy + linkW.Height - scaleF(2));
            planHits_.push_back({hit, 5, ""});
        }
        // the left's words
        std::wstring footer = plannerByPlace_ ? tr(L"Esc: Close")
                                              : tr(L"Esc: Close  \u00B7  Tick an ore to highlight it in scans");
        if (placesScroll) footer += tr(L"  \u00B7  Scroll for more places");
        g.DrawString(footer.c_str(), -1, &subFont, Gdiplus::PointF(M, fy), &faintBrush);
        // a family's list of gems over all of it but the UEX card, and the
        // Aaron Halo's list of places
        paintGemMenu(g, ch);
        if (haloMenuAnchor_.Width <= 0) haloMenu_ = 0;
        paintHaloMenu(g, ch);
        // Report to UEX, over everything else
        if (uexCard_.step) drawUexCard(g, cw, ch, uexCard_, hoverPlan_);
        else uexCard_.hits.clear();
    }
    showPage(hdc, memDC, paged);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

}  // namespace SCMiner
