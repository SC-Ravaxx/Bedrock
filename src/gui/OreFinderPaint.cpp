// The Ore Finder's page: pick the ore first, then see where its rocks are
// (paintPlanner).
#include "Cockpit.h"
#include "Lang.h"

namespace SCMiner {

namespace K = cockpit;

namespace {

// The page's grid in px at 100 %, from the approved sheet (dichte/orefinder_cockpit.png, 620 x 880)
constexpr float BODY_TOP = 96;       // the panels' top, under the system tabs
constexpr float FOOT_ROOM = 24;      // the footer's line under them
constexpr float LEFT_W = 216;        // the list of ores or places
constexpr float GUTTER = 12;         // ...and the gap to the column beside it
constexpr float ROW_H = 22;          // an ore's or a place's row
constexpr float ORE_HEAD = 17;       // a rarity's word over its ores
constexpr float PLACE_HEAD = 20;     // a kind's heading over its places
constexpr float PANEL_GAP = 10;      // between two panels of the right column
constexpr float SNAP = 12;           // a last panel this near the left one's bottom reaches down to it
constexpr float COL2 = 202;          // a place's system, an outpost's region, from the panel's left
constexpr float FIND_ROW = 22;       // a place's row ...
constexpr float MORE_LINE = 12;      // ... and what its second line adds
constexpr float ROCK_ROW = 21;       // a part of a rock
constexpr float SHARE_AT = 70;       // the rock table's columns from the names: the share, ...
constexpr float BAR_AT = 143;        // ... its bar ...
constexpr float BAR_W = 48;          // ... of this width, ...
constexpr float BAR_LEAST = 20;      // ... not drawn narrower than this, ...
constexpr float RANGE_END = 72;      // ... the quality range ending this far before the mostly column's end
constexpr float SELL_ROW = 34;       // a terminal's two lines ...
constexpr float SELL_LINE = 14;      // ... and a third
constexpr float DEAL_ROW = 34;       // a deal's two lines
constexpr float BETWEEN = 14;        // between two facts on a line

// A heading's key from before this look ("WHERE TO FIND  ·", "  ·  posted ") without its joining dots, so
// that the languages keep their rows
std::wstring unjoined(const std::wstring& words) {
    const wchar_t* const around = L" \u00B7";
    const size_t from = words.find_first_not_of(around), to = words.find_last_not_of(around);
    return from == std::wstring::npos ? std::wstring() : words.substr(from, to - from + 1);
}

// ...and two words one key joins with a dot ("Share of rock  ·  Quality")
std::pair<std::wstring, std::wstring> halves(const std::wstring& words) {
    const size_t dot = words.find(L'\u00B7');
    if (dot == std::wstring::npos) return {words, std::wstring()};
    return {unjoined(words.substr(0, dot)), unjoined(words.substr(dot + 1))};
}

// The words in lines `room` wide, as the kit measures them (tracked capitals too), broken between words
std::vector<std::wstring> wrapped(Gdiplus::Graphics& g, float s, const std::wstring& words, K::Style style,
                                  float room) {
    std::vector<std::wstring> lines;
    std::wstring line;
    std::wstringstream in(words);
    for (std::wstring word; in >> word;) {
        const std::wstring longer = line.empty() ? word : line + L" " + word;
        if (!line.empty() && K::textWidth(g, s, longer, style) > room) {
            lines.push_back(line);
            line = word;
        } else {
            line = longer;
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

// A colour between two roles: the sheet's unpicked names, between the text and the dim
Gdiplus::Color between(const Gdiplus::Color& a, const Gdiplus::Color& b, float share) {
    auto one = [share](int from, int to) { return (BYTE)std::lround((float)from + (float)(to - from) * share); };
    return Gdiplus::Color(255, one(a.GetR(), b.GetR()), one(a.GetG(), b.GetG()), one(a.GetB(), b.GetB()));
}

// One fact of a line of facts: its icon (or none), its words, their colour
struct Fact {
    K::Sign icon;
    std::wstring words;
    Gdiplus::Color colour;
};

float factWidth(Gdiplus::Graphics& g, float s, const Fact& fact) {
    return fact.icon ? K::iconValueWidth(g, s, fact.words) : K::textWidth(g, s, fact.words, K::Style::Small);
}

// Facts set side by side into lines, the first `room` wide, those under it `wide`
std::vector<std::vector<Fact>> flow(Gdiplus::Graphics& g, float s, const std::vector<Fact>& facts, float room,
                                    float wide, float gap) {
    std::vector<std::vector<Fact>> lines(1);
    float used = 0;
    for (const Fact& fact : facts) {
        const float w = factWidth(g, s, fact);
        if (!lines.back().empty() && used + gap + w > (lines.size() == 1 ? room : wide)) {
            lines.emplace_back();
            used = 0;
        }
        used += (lines.back().empty() ? 0.0f : gap) + w;
        lines.back().push_back(fact);
    }
    return lines;
}

void drawFacts(Gdiplus::Graphics& g, float s, float x, float base, const std::vector<Fact>& line, float gap,
               float end) {
    for (const Fact& fact : line) {
        const std::wstring words =
            K::cut(g, s, fact.words, K::Style::Small, end - x - (fact.icon ? K::iconValueWidth(g, s, L"") : 0.0f));
        x = gap + (fact.icon ? K::iconValue(g, s, x, base, fact.icon, words, fact.colour)
                             : K::text(g, s, x, base, words, K::Style::Small, fact.colour));
    }
}

}  // namespace

void MinerGUI::paintPlanner(HDC hdc) {
    const std::string shown = (plannerPlace_.empty() ? "ore " + plannerMineral_ + " " + plannerPickedGem()
                                                     : "at " + plannerPlace_) +
                              " in " + plannerSystem_ + (plannerUex_ ? " market" : "");
    if (shown != plannerScrollList_) {
        plannerScrollList_ = shown;
        if (ToolPage* page = toolPageOf(planner_)) page->top = 0;
    }
    // the panels set the page's height: once more where this painting changed it
    if (drawPlannerPage(hdc)) drawPlannerPage(hdc);
}

std::string MinerGUI::plannerPickedGem() const {
    const bool roc = plannerMineral_ == "ROC deposits", fps = plannerMineral_ == "Hand minables";
    if ((!roc && !fps) || !plannerPlace_.empty() || plannerGem_.empty()) return std::string();
    for (const auto& gem : gemsIn(roc ? MiningFamily::ROC : MiningFamily::FPS, plannerSystem_)) {
        if (gem.first == plannerGem_) return plannerGem_;
    }
    return std::string();
}

int MinerGUI::oreFinderPageHeight(int designH, float contentBottom, float footRoom) {
    return (std::max)(designH, (int)std::ceil(contentBottom + footRoom));
}

MinerGUI::RockColumns MinerGUI::oreFinderRockColumns(float w, float nameW, float shareW, float rangeW,
                                                     float mostlyW) {
    RockColumns c;
    c.end = w - 2 * K::PANEL_PAD;
    c.shareX = (std::max)(SHARE_AT, nameW + 8);
    c.rangeR = c.end - (std::max)(RANGE_END, mostlyW + 10);
    c.barX = (std::max)(c.shareX + BAR_AT - SHARE_AT, c.shareX + shareW + 8);
    c.barW = (std::min)(BAR_W, c.rangeR - rangeW - 6 - c.barX);
    if (c.barW < BAR_LEAST) c.barW = 0;
    return c;
}

bool MinerGUI::oreFinderGroundNote(const std::string& note) {
    auto ends = [&](const char* with) {
        const size_t n = std::strlen(with);
        return note.size() >= n && note.compare(note.size() - n, n, with) == 0;
    };
    return note == "caves" || note == "loose rock" || ends(" ground");
}

bool MinerGUI::drawPlannerPage(HDC hdc) {
    const PageView paged = pageView(planner_);
    const int cw = paged.width, ch = paged.pageH;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    float contentBottom = 0;   // the right column's panels end here (the market fits the window)
    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        Gdiplus::SolidBrush bgBrush(COL_BG);
        g.FillRectangle(&bgBrush, 0, 0, cw, ch);
        planHits_.clear();

        Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font tabFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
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

        const float listTop = (float)scale(108);
        const float leftW = scaleF(214);
        const bool placesScroll = paintLeftPanel(g, ch, byPlace);   // (the footer says how to see the rest)
        // a list whose family is not in the system on the tabs goes with it
        if (gemMenuAnchor_.Width <= 0) gemMenu_.clear();

        haloMenuAnchor_ = Gdiplus::RectF();   // (the Aaron Halo's fields set it while one's list is open)
        // The UEX tab puts the marketplace where the places are
        if (plannerUex_) {
            paintMarketColumn(g, cw, ch, M + leftW + M, listTop);
        } else {
            const float x = M + scaleF(LEFT_W + GUTTER), w = (float)cw - M - x;
            const std::string gem = plannerPickedGem();
            float y = paintFindPanel(g, x, scaleF(BODY_TOP), w, byPlace, gem);
            if (!byPlace) {
                y = paintRockPanel(g, x, y, w);
                y = paintSellPanel(g, x, y, w, gem);
                y = paintTradesPanel(g, x, y, w);
            }
            contentBottom = y - scaleF(PANEL_GAP);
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
    const int asked = oreFinderPageHeight(scale(PLANNER_HEIGHT), contentBottom, scaleF(FOOT_ROOM));
    const bool changed = asked != plannerPageH_;
    plannerPageH_ = asked;
    showPage(hdc, memDC, paged);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
    return changed;
}

// The left panel: its two tabs, and under them the ores or the places. True where the places run past it.
bool MinerGUI::paintLeftPanel(Gdiplus::Graphics& g, int ch, bool byPlace) {
    const float px = scaleF(1.0f);
    const float x = (float)scale(MARGIN), w = scaleF(LEFT_W), top = scaleF(BODY_TOP);
    const float bottom = (float)ch - scaleF(FOOT_ROOM);
    plannerPlaceList_ = Gdiplus::RectF();
    gemMenuAnchor_ = Gdiplus::RectF();
    K::panel(g, px, x, top, w, bottom - top);
    const K::TabPlaces tabs = K::headTabs(g, px, x, top, w, {tr(L"By ore"), tr(L"By place")},
                                          plannerByPlace_ ? 1 : 0, hoverPlan_);
    planHits_.push_back({tabs.tabs[0], 18, "ore"});
    planHits_.push_back({tabs.tabs[1], 18, "place"});
    if (plannerByPlace_) return paintPlaceList(g, x, tabs.content + px, w, bottom);
    paintOreList(g, x, tabs.content + px, w, byPlace);
    return false;
}

// The ship ores of the system on the tabs by rarity, then the two ground families
void MinerGUI::paintOreList(Gdiplus::Graphics& g, float x, float y, float w, bool byPlace) {
    const float px = scaleF(1.0f);
    const Gdiplus::Color plain = between(COL_TEXT, COL_TEXT_DIM, 0.54f);
    bool first = true;
    // `value` is the row's figure; a ground family's also says what it is per, and ends in its arrow
    auto oreRow = [&](const std::string& name, const Gdiplus::Color& dot, const std::wstring& value, int kind) {
        const bool chosen = !byPlace && plannerMineral_ == name;
        const Gdiplus::RectF row(x, y, w, ROW_H * px);
        const bool hot = isHot(hoverPlan_, row);
        if (chosen || hot) {
            K::rowGround(g, px, x, y + px, w, 20 * px, chosen ? K::RowKind::Selected : K::RowKind::Hovered);
        }
        // A tick box in front of every ore puts it on the list: ticked, a marker that says this ore
        // blinks red in the reader. The box takes the click; the rest of the row still picks the ore.
        const Gdiplus::RectF box = K::checkbox(g, px, x + 12 * px, y + 5 * px, lookingForOre(watchName(name)),
                                               COL_WANTED, {.hover = hot});
        Gdiplus::SolidBrush dotBrush(dot);
        g.FillEllipse(&dotBrush, x + 31 * px, y + 8 * px, 6 * px, 6 * px);
        const float base = y + 15 * px;
        float left = x + w - 10 * px;   // where the figure begins
        const bool family = kind == 2;
        if (family) {
            const bool open = gemMenu_ == name;
            // the whole end of the row takes the click
            const Gdiplus::RectF arrow(x + w - 24 * px, y, 24 * px, ROW_H * px);
            const bool arrowHot = isHot(hoverPlan_, arrow);
            if (arrowHot || open) {
                fillRoundRect(g, Gdiplus::RectF(arrow.X + 2 * px, y + 3 * px, 19 * px, 16 * px), 4 * px, COL_HOVER);
            }
            K::chevron(g, px, x + w - 13 * px, y + 11 * px, open ? K::Direction::Up : K::Direction::Down,
                       (arrowHot || open) ? COL_TEXT : COL_TEXT_DIM);
            planHits_.push_back({arrow, 13, name});   // before the row, so the arrow wins the click
            if (open) gemMenuAnchor_ = Gdiplus::RectF(x + 4 * px, y, w - 8 * px, ROW_H * px);
            const size_t per = value.find(L" / ");   // "4,000 / node": the figure, then what it is per
            const std::wstring figure = per == std::wstring::npos ? value : value.substr(0, per);
            left = x + w - 22 * px;
            if (per != std::wstring::npos) {
                left = K::text(g, px, left, base, value.substr(per), K::Style::Small, COL_TEXT_FAINT, K::Align::Right);
            }
            left = K::text(g, px, left, base, figure, K::Style::Count, COL_TEXT_DIM, K::Align::Right);
        } else {
            left = K::text(g, px, left, base, value, K::Style::Count, COL_TEXT_DIM, K::Align::Right);
        }
        K::text(g, px, x + 44 * px, base,
                K::cut(g, px, groupNameW(name), K::Style::Body, left - 4 * px - (x + 44 * px)), K::Style::Body,
                chosen ? COL_TEXT : plain);
        planHits_.push_back({box, 3, name});   // before the row, so the box wins the click
        planHits_.push_back({row, kind, name});
        y += ROW_H * px;
    };
    // a heading over its rows; the first says what the figures are
    auto heading = [&](const std::wstring& word, const Gdiplus::Color& colour) {
        K::text(g, px, x + 12 * px, y + 13 * px, K::caps(word), K::Style::Label, colour);
        if (first) K::columnLabels(g, px, y - 2 * px, {{x + w - 10 * px, tr(L"Signature"), K::Align::Right}});
        first = false;
        y += ORE_HEAD * px;
    };
    for (const Rarity rarity : {Rarity::Legendary, Rarity::Epic, Rarity::Rare, Rarity::Uncommon, Rarity::Common}) {
        // Counted first: a heading with nothing under it reads worse than no heading at all, and with a
        // system picked most groups lose members - Stanton has no Legendary ore of its own.
        const bool any = std::any_of(std::begin(MINERAL_SIGNATURES), std::end(MINERAL_SIGNATURES), [&](const auto& m) {
            return m.rarity == rarity && oreInSystem(m.name, plannerSystem_);
        });
        if (!any) continue;
        heading(shownW(rarityName(rarity)), getRarityColor(rarity));
        for (const auto& m : MINERAL_SIGNATURES) {
            if (m.rarity != rarity || !oreInSystem(m.name, plannerSystem_)) continue;
            oreRow(m.name, getMineralColor(m.name), formatNumber(m.baseSignature), 0);
        }
    }
    const bool anyRoc = familyInSystem((int)MiningFamily::ROC, plannerSystem_);
    const bool anyFps = familyInSystem((int)MiningFamily::FPS, plannerSystem_);
    if (anyRoc || anyFps) {
        heading(tr(L"GROUND"), COL_TEXT_DIM);
        if (anyRoc) oreRow(TR_NOOP("ROC deposits"), COL_ACCENT, tr(L"4,000 / node"), 2);
        if (anyFps) oreRow(TR_NOOP("Hand minables"), COL_GREEN, tr(L"3,000 / node"), 2);
    }
}

// The places in the system on the tabs, each kind under its heading (OrePlaces.h), the figure how many
// ores the card lists for it. Over all systems the list is longer than the panel: the wheel walks it, a
// group's heading staying on top while its rows go by, and a bar at the panel's side shows where in it
// the view is. A heading counts as a row. True where it scrolls.
bool MinerGUI::paintPlaceList(Gdiplus::Graphics& g, float x, float top, float w, float bottom) {
    const float px = scaleF(1.0f);
    struct PlaceItem { std::wstring heading; std::string place; int group; };
    std::vector<PlaceItem> items;
    int pickAt = -1;
    for (const PlaceGroup& group : placeGroups(plannerSystem_)) {
        std::wstring head = shownW(group.kind);
        if (!group.system.empty()) head = toW(group.system) + L"  \u00B7  " + head;
        const int at = (int)items.size();
        items.push_back({head, "", at});
        for (const std::string& place : group.places) {
            if (place == plannerPlace_) pickAt = (int)items.size();
            items.push_back({L"", place, at});
        }
    }
    const float rowH = ROW_H * px, headH = PLACE_HEAD * px;
    const float room = bottom - 4 * px - top;
    auto itemH = [&](int i) { return items[(size_t)i].heading.empty() ? rowH : headH; };
    // how many fit from `first` on, under its group's heading kept on top - and no heading last with
    // none of its rows under it
    auto fitFrom = [&](int first) {
        float h = items[(size_t)first].heading.empty() ? headH : 0.0f;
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
    const bool scrolls = lastFirst > 0;
    plannerPlaceList_ = Gdiplus::RectF(0, top, x + w + GUTTER / 2 * px, room);
    float y = top;
    auto heading = [&](const std::wstring& words) {
        K::text(g, px, x + 12 * px, y + 14 * px, K::caps(words), K::Style::Label, COL_TEXT_FAINT);
        y += headH;
    };
    if (shown > 0 && items[(size_t)first].heading.empty()) heading(items[(size_t)items[(size_t)first].group].heading);
    const Gdiplus::Color plain = between(COL_TEXT, COL_TEXT_DIM, 0.54f);
    for (int i = first; i < first + shown; i++) {
        const PlaceItem& item = items[(size_t)i];
        if (!item.heading.empty()) {
            heading(item.heading);
            continue;
        }
        const Gdiplus::RectF row(x, y, w, rowH);
        const bool chosen = item.place == plannerPlace_;
        if (chosen || isHot(hoverPlan_, row)) {
            K::rowGround(g, px, x, y + px, w, 20 * px, chosen ? K::RowKind::Selected : K::RowKind::Hovered);
        }
        const float base = y + 15 * px;
        const float left = K::text(g, px, x + w - 12 * px, base, std::to_wstring(oresAtCount(item.place)),
                                   K::Style::Count, COL_TEXT_DIM, K::Align::Right);
        // a place has neither box nor dot: its name further left than an ore's
        const float nx = x + 22 * px;
        K::text(g, px, nx, base, K::cut(g, px, toW(item.place), K::Style::Body, left - 6 * px - nx), K::Style::Body,
                chosen ? COL_TEXT : plain);
        planHits_.push_back({row, 17, item.place});
        y += rowH;
    }
    if (scrolls) {
        const float thumb = (std::max)(scaleF(28), room * (float)shown / (float)items.size());
        const float at = (room - thumb) * (float)first / (float)lastFirst;
        const float bx = x + w - 6 * px;
        fillRoundRect(g, Gdiplus::RectF(bx, top, 3 * px, room), 1.5f * px, tint(COL_TEXT, 18));
        fillRoundRect(g, Gdiplus::RectF(bx, top + at, 3 * px, thumb), 1.5f * px, tint(COL_TEXT, 80));
    }
    return scrolls;
}

// Where the picked ore is mined - or what is mined at the picked place - on the first panel of the right
// column; under the places, the outposts of a planet whose rocks spawn by the ground, or the Aaron Halo's
// way in
float MinerGUI::paintFindPanel(Gdiplus::Graphics& g, float x, float y, float w, bool byPlace,
                               const std::string& gem) {
    const float px = scaleF(1.0f);
    const float nameX = x + K::PANEL_PAD * px, end = x + w - K::PANEL_PAD * px;
    const bool roc = plannerMineral_ == "ROC deposits", fps = plannerMineral_ == "Hand minables";
    const bool all = plannerSystem_ == "ALL";
    std::vector<OreLocation> rows = byPlace        ? minedAt(plannerPlace_)
                                    : !gem.empty() ? locationsFor(gem, roc ? MiningFamily::ROC : MiningFamily::FPS)
                                    : roc          ? bestOfFamily(MiningFamily::ROC)
                                    : fps          ? bestOfFamily(MiningFamily::FPS)
                                                   : locationsFor(plannerMineral_, MiningFamily::Ship);
    if (!all) {
        rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const OreLocation& o) {
                       return _stricmp(o.system, plannerSystem_.c_str()) != 0;
                   }), rows.end());
    }
    // A planet whose rocks spawn by the ground (Nyx I) is no place to set a course for: under the places,
    // the outposts to quantum to around which the ore is most of the rocks (GROUND_PLACES); for a hand
    // gem of its caves, those with a cave nearest them (CAVE_PLACES)
    struct OutpostRow {
        std::wstring name, region, figure;
    };
    std::vector<OutpostRow> outposts;
    std::wstring outpostsHead, outpostsGround, outpostsFigures;
    if (!byPlace && !roc) {
        for (const OreLocation& row : rows) {
            if (!fps) {
                for (const GroundPlace& place : groundPlacesFor(plannerMineral_, row.location)) {
                    std::wstringstream pct;
                    pct << std::fixed << std::setprecision(1) << place.share << L" %";
                    outposts.push_back({toW(place.name), toW(place.region), pct.str()});
                }
                outpostsFigures = tr(L"Share within 20 km");
            } else if (std::strcmp(row.note, "caves") == 0) {
                for (const CavePlace& place : cavePlacesFor(row.location)) {
                    std::wstringstream km;
                    km << std::fixed << std::setprecision(1) << place.caveKm << tr(L" km");
                    outposts.push_back({toW(place.name), toW(place.region), km.str()});
                }
                outpostsFigures = tr(L"Nearest cave");
            }
            if (outposts.empty()) continue;
            outpostsHead = toW(row.location) + L" " + unjoined(tr(L" outposts  \u00B7"));
            outpostsGround = toW(row.note);
            break;
        }
    }

    // Each row's words: the name, after it what kind of place it is, its system in a column, and on a
    // second line which places a generic name stands for, the ground it spawns on, or the suit its
    // surface asks for. A name too long for its column sends the kind, then the system, down as well.
    struct Row {
        std::wstring name, kind, system;
        std::vector<std::wstring> more;   // the note, in its lines
        bool ground = false;
        std::wstring suit, kindDown, systemDown;
        std::wstring headed;              // a ground family's heading over its first gem of a place
        float below = 0;                  // what the lines under the first add
    };
    const float big = px * 15 / 13;       // a place's name stays 15 px
    const float shareW = K::textWidth(g, px, L"100.0 %", K::Style::Number);
    const float room = end - x - K::PANEL_PAD * px;
    std::vector<Row> words;
    {
        MiningFamily before = MiningFamily::Ship;
        // A note the same on every row of a place's card is the place's own (Lagrange A's points) and
        // says nothing about the ore; Nyx I's says the ground each ore spawns on
        const bool notesDiffer = std::any_of(rows.begin(), rows.end(), [&](const OreLocation& o) {
            return std::strcmp(o.note, rows.front().note) != 0;
        });
        for (const OreLocation& row : rows) {
            Row r;
            r.name = byPlace ? toW(row.mineral) : toW(row.location);
            if (!byPlace && (roc || fps) && gem.empty()) r.name += L"  \u00B7  " + toW(row.mineral);
            if (!byPlace) r.kind = toW(row.kind);
            if (all) r.system = toW(row.system);
            const std::wstring note = !byPlace || notesDiffer ? toW(row.note) : std::wstring();
            r.ground = oreFinderGroundNote(row.note);
            if (!note.empty()) r.more = wrapped(g, px, note, K::Style::Small, room - K::iconValueWidth(g, px, L""));
            if (!byPlace) r.suit = suitWordsAt(row.location).row;
            if (byPlace && row.family != before) {
                r.headed = shownW(row.family == MiningFamily::ROC ? TR_NOOP("ROC deposits")
                                                                  : TR_NOOP("Hand minables"));
            }
            before = row.family;
            const float nameW = K::textWidth(g, big, r.name, K::Style::Strong);
            const float column = r.system.empty() ? end - shareW - 8 * px : x + COL2 * px - 6 * px;
            const float kindW = r.kind.empty() ? 0.0f : 6 * px + K::textWidth(g, px, r.kind, K::Style::Small);
            if (nameX + nameW + kindW > column) r.kindDown.swap(r.kind);
            if (nameX + nameW > column) r.systemDown.swap(r.system);
            const bool first = !r.kindDown.empty() || !r.systemDown.empty() || !r.suit.empty();
            const size_t lines = r.more.size() + (first && r.more.empty() ? 1 : 0);
            r.below = (float)lines * MORE_LINE * px;
            words.push_back(std::move(r));
        }
    }

    const std::wstring title = unjoined(byPlace ? tr(L"MINED AT  \u00B7") : tr(L"WHERE TO FIND  \u00B7"));
    const std::wstring subject = byPlace ? toW(plannerPlace_) : groupNameW(!gem.empty() ? gem : plannerMineral_);
    const size_t count = rows.size();
    const std::wstring counted = std::to_wstring(count) + (byPlace ? (count == 1 ? tr(L" ore") : tr(L" ores"))
                                                                   : (count == 1 ? tr(L" place") : tr(L" places")));
    // the count on a line of its own where a long place's name would run into it (Breaker Stations Large Geode)
    const float headW = (K::PANEL_PAD * 2 + 22 + 10 + 10) * px +
                        K::textWidth(g, px, K::caps(title), K::Style::Head) +
                        K::textWidth(g, px, K::caps(subject), K::Style::Head) +
                        K::textWidth(g, px, counted, K::Style::Value);
    const bool countUnder = headW > w;
    const SuitWords placeSuit = byPlace ? suitWordsAt(plannerPlace_) : SuitWords();

    // ...measured, then drawn
    const float content = y + (K::HEAD_H + 1) * px;
    const float labels = content + (countUnder ? 18 * px : 0.0f) + (placeSuit.state.empty() ? 0.0f : 18 * px);
    float next = labels + 34 * px;   // the next row's baseline
    for (const Row& r : words) next += FIND_ROW * px + r.below + (r.headed.empty() ? 0.0f : FIND_ROW * px);
    if (words.empty()) next += FIND_ROW * px;
    const float rowsEnd = next - 9 * px;
    bool figuresUnder = false;
    float bottom = rowsEnd;
    const float groundW = outposts.empty() ? 0.0f : K::chipWidth(g, px, outpostsGround);
    if (!outposts.empty()) {
        figuresUnder = K::textWidth(g, px, K::caps(outpostsHead), K::Style::Label) + 8 * px + groundW + 8 * px +
                           K::textWidth(g, px, K::caps(outpostsFigures), K::Style::Label) > end - nameX;
        bottom = rowsEnd - 3 * px + (37 + 13) * px + (figuresUnder ? 16 * px : 0.0f);
        for (size_t i = 0; i < outposts.size(); i++) {
            const bool down = nameX + K::textWidth(g, big, outposts[i].name, K::Style::Strong) > x + (COL2 - 6) * px;
            bottom += (i ? FIND_ROW * px : 0.0f) + (down ? MORE_LINE * px : 0.0f);
        }
    }
    const bool haloPlace = byPlace && plannerPlace_ == "Aaron Halo";
    HaloPlan halo;
    if (haloPlace) {
        halo = haloPlan();
        bottom += drawHaloCard(g, nameX, rowsEnd, end - nameX, halo, false) + 8 * px;
    }

    K::panel(g, px, x, y, w, bottom - y);
    K::panelHead(g, px, x, y, w, K::Icon::Pin, title, {.sub = subject, .right = countUnder ? L"" : counted});
    if (countUnder) K::text(g, px, end, content + 14 * px, counted, K::Style::Value, COL_TEXT, K::Align::Right);
    if (!placeSuit.state.empty()) {
        const float base = content + (countUnder ? 18 * px : 0.0f) + 15 * px;
        const float at = K::text(g, px, nameX, base, placeSuit.state, K::Style::Small, COL_YELLOW);
        K::text(g, px, at, base, placeSuit.rest, K::Style::Small, COL_TEXT_DIM);
    }
    if (!rows.empty()) {
        std::vector<K::Column> columns = {{nameX, byPlace ? tr(L"Ore") : tr(L"Place")}};
        if (all) columns.push_back({x + COL2 * px, tr(L"System")});
        columns.push_back({end, tr(L"Chance"), K::Align::Right});
        K::columnLabels(g, px, labels - px, columns);
    }

    float base = labels + 34 * px;
    if (rows.empty()) {
        K::text(g, px, nameX, base - 12 * px, tr(L"No known locations for this ore"), K::Style::Small, COL_TEXT_DIM);
    }
    for (size_t i = 0; i < rows.size(); i++) {
        const OreLocation& row = rows[i];
        const Row& r = words[i];
        if (!r.headed.empty()) {
            // a ground family's first gem at the place: the family's name and signature over it
            K::groupLabel(g, px, nameX, base, r.headed);
            K::text(g, px, end, base, row.family == MiningFamily::ROC ? tr(L"4,000 / node") : tr(L"3,000 / node"),
                    K::Style::Small, COL_TEXT_FAINT, K::Align::Right);
            base += FIND_ROW * px;
        }
        // the row the pointer is on, so the name and its figure stay on one line for the eye. A click
        // turns the list round: a place opens what is mined there, an ore of a place its places, a gem
        // the places of that gem.
        const Gdiplus::RectF band(x, base - 16 * px, w, FIND_ROW * px + r.below);
        const bool hot = isHot(hoverPlan_, band);
        if (hot) K::rowGround(g, px, band.X, band.Y, band.Width, band.Height, K::RowKind::Hovered);
        if (!byPlace) planHits_.push_back({band, 10, row.location});
        else if (row.family == MiningFamily::Ship) planHits_.push_back({band, 0, row.mineral});
        else planHits_.push_back({band, row.family == MiningFamily::ROC ? 11 : 12, row.mineral});
        const float after = K::text(g, big, nameX, base, r.name, K::Style::Strong, hot ? COL_ACCENT : COL_TEXT);
        if (!r.kind.empty()) K::text(g, px, after + 6 * px, base, r.kind, K::Style::Small, COL_TEXT_FAINT);
        if (!r.system.empty()) K::text(g, px, x + COL2 * px, base, r.system, K::Style::Small, COL_TEXT_DIM);
        // (a rock on loose rock has no share to show: SHARE_UNKNOWN)
        if (shareKnown(row)) {
            std::wstringstream pct;
            pct << std::fixed << std::setprecision(1) << row.chance << L" %";
            K::text(g, px, end, base, pct.str(), K::Style::Number, COL_TEXT, K::Align::Right);
        }
        float under = base + 15 * px, at = nameX;
        for (size_t k = 0; k < r.more.size(); k++) {
            at = K::iconValue(g, px, nameX, under + (float)k * MORE_LINE * px,
                              k ? K::Sign() : K::Sign(r.ground ? K::Icon::Terrain : K::Icon::Pin), r.more[k]) +
                 BETWEEN * px;
        }
        if (!r.more.empty()) under += (float)(r.more.size() - 1) * MORE_LINE * px;
        for (const auto& [text, colour] : {std::pair(r.kindDown, COL_TEXT_FAINT), std::pair(r.systemDown, COL_TEXT_DIM),
                                           std::pair(r.suit, COL_YELLOW)}) {
            if (!text.empty()) at = K::text(g, px, at, under, text, K::Style::Small, colour) + BETWEEN * px;
        }
        base += FIND_ROW * px + r.below;
    }

    if (!outposts.empty()) {
        const float top = rowsEnd - 3 * px;
        K::rowRule(g, px, x, top, w);
        const float after = K::groupLabel(g, px, nameX, top + 17 * px, outpostsHead);
        K::chip(g, px, after + 8 * px, top + 17 * px, outpostsGround);
        K::columnLabels(g, px, top + (figuresUnder ? 18 : 2) * px, {{end, outpostsFigures, K::Align::Right}});
        float at = top + (figuresUnder ? 53 : 37) * px;
        for (const OutpostRow& place : outposts) {
            const float wide = K::textWidth(g, big, place.name, K::Style::Strong);
            const bool down = nameX + wide > x + (COL2 - 6) * px;
            K::text(g, big, nameX, at, place.name, K::Style::Strong);
            K::text(g, px, down ? nameX : x + COL2 * px, down ? at + 15 * px : at, place.region, K::Style::Small,
                    COL_TEXT_FAINT);
            K::text(g, px, end, at, place.figure, K::Style::Number, COL_TEXT, K::Align::Right);
            at += FIND_ROW * px + (down ? MORE_LINE * px : 0.0f);
        }
    }
    if (haloPlace) drawHaloCard(g, nameX, rowsEnd, end - nameX, halo, true);
    return bottom + PANEL_GAP * px;
}

// For a ship's ore: what a rock of it is made of, part by part, and at what quality each part comes
// (ROCK_PARTS) - why the scan panel lists the same ore twice, and where the quality a recipe asks for is
// to be had - and in which other rocks the ore is a side ore
float MinerGUI::paintRockPanel(Gdiplus::Graphics& g, float x, float y, float w) {
    if (plannerMineral_ == "ROC deposits" || plannerMineral_ == "Hand minables") return y;
    const float px = scaleF(1.0f);
    struct Line {
        std::wstring name, share, range, mostly, whole;
        float from = 0, to = 0;
    };
    // (each part's quality at the values of the rocks of the system asked about, oreFinderRockSystem)
    const std::string rockSystem = oreFinderRockSystem(plannerSystem_, currentSystem_);
    auto lineOf = [&](const RockPart& part) {
        auto one = [](float v) {
            wchar_t text[16];
            std::swprintf(text, 16, L"%.1f", v);
            std::wstring s = text;
            if (s.size() > 2 && s.compare(s.size() - 2, 2, L".0") == 0) s.resize(s.size() - 2);
            return s;
        };
        Line line;
        line.name = toW(part.ore);
        line.share = one(part.least) + L"\u2013" + one(part.most) + L" %";
        line.from = part.least;
        line.to = part.most;
        const PartQuality q = rockPartQuality(part, rockSystem);
        if (!q.known) {
            line.whole = q.anyQuality ? tr(L"Any quality") : tr(L"Lower qualities only");
            return line;
        }
        line.range = std::to_wstring(q.low);
        if (q.high != q.low) line.range += L"\u2013" + std::to_wstring(q.high);
        if (q.mostly) line.mostly = std::to_wstring(q.mostly);
        if (q.mostlyOr) line.mostly += tr(L" or ") + std::to_wstring(q.mostlyOr);
        return line;
    };
    std::vector<Line> parts;
    // the rocks this ore is a side ore of, by its share of them
    struct Side {
        Line line;
        std::vector<std::wstring> rocks;
    };
    std::vector<Side> sides;
    for (int i = 0; i < ROCK_PART_COUNT; i++) {
        const RockPart& part = ROCK_PARTS[i];
        if (_stricmp(part.rock, plannerMineral_.c_str()) == 0) {
            parts.push_back(lineOf(part));
        } else if (_stricmp(part.ore, plannerMineral_.c_str()) == 0) {
            const Line line = lineOf(part);
            auto at = std::find_if(sides.begin(), sides.end(), [&](const Side& s) { return s.line.share == line.share; });
            if (at == sides.end()) at = sides.insert(sides.end(), {line, {}});
            at->line = line;
            const std::wstring rock = toW(part.rock);
            if (std::find(at->rocks.begin(), at->rocks.end(), rock) == at->rocks.end()) at->rocks.push_back(rock);
        }
    }
    if (parts.empty()) return y;

    const float nameX = x + K::PANEL_PAD * px, end = x + w - K::PANEL_PAD * px;
    float nameW = 0, shareW = 0, rangeW = 0, mostlyW = 0;
    auto measure = [&](const Line& line) {
        nameW = (std::max)(nameW, K::textWidth(g, px, line.name, K::Style::Strong));
        shareW = (std::max)(shareW, K::textWidth(g, px, line.share, K::Style::Small));
        rangeW = (std::max)(rangeW, K::textWidth(g, px, line.range, K::Style::Value));
        mostlyW = (std::max)(mostlyW, K::textWidth(g, px, line.mostly, K::Style::Value));
    };
    for (const Line& line : parts) measure(line);
    std::vector<std::vector<std::wstring>> sideHeads;
    for (const Side& side : sides) {
        measure(side.line);
        std::wstring names;
        for (size_t k = 0; k < side.rocks.size(); k++) {
            if (k) names += k + 1 == side.rocks.size() ? tr(L" and ") : L", ";
            names += side.rocks[k];
        }
        sideHeads.push_back(wrapped(g, px, K::caps(fill(tr(L"Also secondary ore in {0} rocks"), {names})),
                                    K::Style::Label, end - nameX));
    }
    const RockColumns c = oreFinderRockColumns(w / px, nameW / px, shareW / px, rangeW / px, mostlyW / px);

    const float content = y + (K::HEAD_H + 1) * px;
    float bottom = content + 34 * px + (float)(parts.size() - 1) * ROCK_ROW * px;
    // each side share: its heading (10 px over it and under it, 13 a line) and its row
    for (const auto& head : sideHeads) bottom += (10 + 13 * (float)head.size() + ROCK_ROW) * px;
    bottom += 12 * px;
    K::panel(g, px, x, y, w, bottom - y);
    K::panelHead(g, px, x, y, w, K::Icon::Rock, unjoined(tr(L"ROCK COMPOSITION  \u00B7")),
                 {.sub = groupNameW(plannerMineral_)});
    const auto [shareLabel, qualityLabel] = halves(tr(L"Share of rock  \u00B7  Quality"));
    K::columnLabels(g, px, content - px,
                    {{nameX, tr(L"Ore")},
                     {nameX + c.shareX * px, shareLabel},
                     {nameX + c.rangeR * px, qualityLabel, K::Align::Right},
                     {end, unjoined(tr(L"Mostly ")), K::Align::Right}});
    auto row = [&](float base, const Line& line) {
        K::text(g, px, nameX, base, line.name, K::Style::Strong);
        K::text(g, px, nameX + c.shareX * px, base, line.share, K::Style::Small, COL_TEXT_DIM);
        if (c.barW > 0) {
            K::rangeBar(g, px, nameX + c.barX * px, base - 8 * px, c.barW * px, line.from, line.to, 100.0,
                        {.h = 8, .gap = 1});
        }
        if (!line.whole.empty()) {
            K::text(g, px, end, base, line.whole, K::Style::Value, COL_TEXT_DIM, K::Align::Right);
            return;
        }
        K::text(g, px, nameX + c.rangeR * px, base, line.range, K::Style::Value, COL_TEXT_DIM, K::Align::Right);
        K::text(g, px, end, base, line.mostly, K::Style::Value, COL_TEXT, K::Align::Right);
    };
    float base = content + 34 * px;
    for (const Line& line : parts) {
        row(base, line);
        base += ROCK_ROW * px;
    }
    for (size_t i = 0; i < sides.size(); i++) {
        K::rowRule(g, px, x, base - 13 * px, w);
        float at = base + 4 * px;
        for (const std::wstring& line : sideHeads[i]) {
            K::text(g, px, nameX, at, line, K::Style::Label, COL_TEXT_DIM);
            at += 13 * px;
        }
        base = at + 6 * px;
        row(base, sides[i].line);
        base += ROCK_ROW * px;
    }
    return bottom + PANEL_GAP * px;
}

// Where the ore sells best once refined: the five terminals paying most for a SCU of it, out of every
// system, as players report them to uexcorp.space, each with how old its report is. Under the five, where
// none of them is in the system the player is in, the best buyer there - the best price is often a jump
// away. A terminal whose stock of it is high says it is nearly full: it may not take a whole hold. For the
// ground's two families, a row a gem instead: the terminal paying most for it.
float MinerGUI::paintSellPanel(Gdiplus::Graphics& g, float x, float y, float w, const std::string& gem) {
    if (!uexEnabled_ || plannerMineral_.empty()) return y;
    const float px = scaleF(1.0f);
    const float nameX = x + K::PANEL_PAD * px, end = x + w - K::PANEL_PAD * px;
    const bool roc = plannerMineral_ == "ROC deposits", fps = plannerMineral_ == "Hand minables";
    const long long nowUtc = (long long)std::time(nullptr);
    struct SellLine {
        std::wstring name, price;
        double value = 0;
        std::vector<Fact> facts;
        bool home = false;   // the best in the player's own system, under the five
    };
    std::vector<SellLine> lines;
    std::wstring none;   // in place of the rows: still asking, could not ask, nobody buys it
    std::wstring tail;   // under them: the gems no price was reported for
    // the facts under a terminal's (or a gem's) name; `lead` the terminal where the row is a gem's
    auto lineOf = [&](const std::wstring& name, const UexOffer& offer, const std::wstring& lead) {
        SellLine line;
        line.name = name;
        line.value = offer.price;
        line.price = formatNumber((int)(offer.price + 0.5));
        if (!lead.empty()) line.facts.push_back({{}, lead, COL_TEXT_DIM});
        // "Stanton  ·  Crusader": the system, then the body it is on or by
        const std::wstring place = toW(offer.place);
        const size_t dot = place.find(L"  \u00B7  ");
        if (!place.empty()) line.facts.push_back({{}, place.substr(0, dot), COL_TEXT_FAINT});
        if (dot != std::wstring::npos) line.facts.push_back({K::Icon::Pin, place.substr(dot + 5), COL_TEXT_DIM});
        // a price is as good as how lately someone saw it
        if (offer.reported > 0) line.facts.push_back({K::Icon::Clock, reportAge(offer.reported, nowUtc), COL_TEXT_DIM});
        if (offer.nearlyFull()) line.facts.push_back({{}, unjoined(tr(L"  \u00B7  Nearly full")), COL_ACCENT});
        return line;
    };
    if (!uexPrices_) {
        none = uexNote_.empty() ? std::wstring(tr(L"Loading prices from uexcorp.space\u2026"))
                                : tr(L"Prices could not be loaded from uexcorp.space (") + shownW(uexNote_) +
                                      tr(L") - Retrying in a few minutes");
    } else if (roc || fps) {
        // the family's gems, each by the terminal paying most for it, the dearest first - or the one gem
        // picked. UEX knows a few only as ore: Saldynium is "Saldynium (Ore)" there
        const MiningFamily family = roc ? MiningFamily::ROC : MiningFamily::FPS;
        std::vector<std::pair<std::string, const UexOffer*>> gems;
        std::vector<std::string> unpriced;
        for (const auto& place : ORE_LOCATIONS) {
            if (place.family != family) continue;
            const std::string one = place.mineral;
            if (!gem.empty() && one != gem) continue;
            const bool seen = std::any_of(gems.begin(), gems.end(), [&](const auto& g2) { return g2.first == one; }) ||
                              std::find(unpriced.begin(), unpriced.end(), one) != unpriced.end();
            if (seen) continue;
            const UexOffer* best = nullptr;
            for (const char* suffix : {"", " (Ore)", " (Raw)"}) {
                const auto& offers = uexPrices_->offersFor(one + suffix);
                if (!offers.empty()) {
                    best = &offers.front();
                    break;
                }
            }
            if (best) gems.push_back({one, best});
            else unpriced.push_back(one);
        }
        std::sort(gems.begin(), gems.end(), [](const auto& a, const auto& b) { return a.second->price > b.second->price; });
        for (const auto& one : gems) lines.push_back(lineOf(toW(one.first), *one.second, toW(one.second->terminal)));
        if (gems.empty()) {
            none = gem.empty() ? std::wstring(tr(L"No terminal reported buying any of these in the last 30 days"))
                               : tr(L"No terminal reported buying ") + toW(gem) + tr(L" in the last 30 days");
        }
        if (!unpriced.empty() && gem.empty()) {
            tail = tr(L"No prices reported for ");
            for (size_t i = 0; i < unpriced.size(); i++) {
                if (i) tail += i + 1 == unpriced.size() ? tr(L" and ") : L", ";
                tail += toW(unpriced[i]);
            }
            tail += L".";
        }
    } else {
        const auto& offers = uexPrices_->offersFor(plannerMineral_);
        if (offers.empty()) {
            none = tr(L"No terminal reported buying refined ") + toW(plannerMineral_) + tr(L" in the last 30 days");
        }
        bool homeListed = false;
        for (const UexOffer& offer : offers) {
            lines.push_back(lineOf(toW(offer.terminal), offer, L""));
            if (!currentSystem_.empty() && _stricmp(offer.system.c_str(), currentSystem_.c_str()) == 0) homeListed = true;
        }
        if (!offers.empty() && !homeListed) {
            if (const UexOffer* home = uexPrices_->bestIn(plannerMineral_, currentSystem_)) {
                SellLine line = lineOf(toW(home->terminal), *home, L"");
                line.home = true;
                lines.push_back(std::move(line));
            }
        }
    }
    // the one value of the panel: the best price, where no other is as high
    const bool keyed = !lines.empty() && (lines.size() == 1 || lines[0].value > lines[1].value);
    std::vector<std::vector<std::vector<Fact>>> facts;
    std::vector<float> priceWs;
    for (size_t i = 0; i < lines.size(); i++) {
        priceWs.push_back(K::textWidth(g, px, lines[i].price, keyed && i == 0 ? K::Style::Key : K::Style::Number));
        facts.push_back(flow(g, px, lines[i].facts, end - nameX - priceWs[i] - 8 * px, end - nameX, BETWEEN * px));
    }
    const std::vector<std::wstring> noneLines = wrapped(g, px, none, K::Style::Small, end - nameX);
    const std::vector<std::wstring> tailLines = wrapped(g, px, tail, K::Style::Small, end - nameX);
    // whose prices they are, and how old the list is
    std::wstring source, asOf;
    if (uexPrices_) {
        source = tr(L"Prices reported by players on uexcorp.space");
        if (uexFetchedAt_ > 0) {
            asOf = unjoined(tr(L"  \u00B7  As of ")) + L" " + clockOf(uexFetchedAt_, nowUtc);
            if (!uexNote_.empty()) asOf += tr(L" (update failed since)");
        }
    }
    const bool footTwo = !asOf.empty() && K::textWidth(g, px, source, K::Style::Small) + 12 * px +
                                                  K::iconValueWidth(g, px, asOf) > end - nameX;

    const float content = y + (K::HEAD_H + 1) * px;
    const float first = content + 35 * px;
    float last = first;   // the lowest baseline
    {
        float base = first;
        for (size_t i = 0; i < lines.size(); i++) {
            if (lines[i].home) base += FIND_ROW * px;
            last = base + (14 + SELL_LINE * (float)(facts[i].size() - 1)) * px;
            base += (SELL_ROW + SELL_LINE * (float)(facts[i].size() - 1)) * px;
        }
    }
    if (lines.empty()) last = content + (20 + 14 * (float)(noneLines.size() - 1)) * px;
    last += 14 * px * (float)tailLines.size();
    float foot = last + 20 * px + (footTwo ? 14 * px : 0.0f);
    float bottom = uexPrices_ ? foot + 10 * px : last + 12 * px;
    // a panel ending just short of the left one reaches down to it
    const float designBottom = (float)scale(PLANNER_HEIGHT) - FOOT_ROOM * px;
    if (bottom <= designBottom && designBottom - bottom <= SNAP * px) {
        foot += designBottom - bottom;
        bottom = designBottom;
    }

    K::panel(g, px, x, y, w, bottom - y);
    const auto [refined, perScu] = halves(tr(L"Refined  \u00B7  aUEC per SCU"));
    const auto [bestTerminal, perScuGem] = halves(tr(L"Best terminal  \u00B7  aUEC per SCU"));
    K::panelHead(g, px, x, y, w, K::Icon::Coin, unjoined(tr(L"WHERE TO SELL  \u00B7")),
                 {.sub = groupNameW(gem.empty() ? plannerMineral_ : gem)});
    if (!roc && !fps) K::chip(g, px, end, y + 21 * px, refined, {.align = K::Align::Right});
    if (!lines.empty()) {
        K::columnLabels(g, px, content - px,
                        {{nameX, roc || fps ? bestTerminal : std::wstring(tr(L"Terminal"))},
                         {end, roc || fps ? perScuGem : perScu, K::Align::Right}});
    }
    for (size_t i = 0; i < noneLines.size(); i++) {
        K::text(g, px, nameX, content + (20 + 14 * (float)i) * px, noneLines[i], K::Style::Small, COL_TEXT_DIM);
    }
    float base = first;
    for (size_t i = 0; i < lines.size(); i++) {
        const SellLine& line = lines[i];
        if (line.home) {
            // set off from the five: it is not one of them
            K::rowRule(g, px, x, base - 15 * px, w);
            K::groupLabel(g, px, nameX, base + 2 * px, unjoined(tr(L"Best in your system  \u00B7  ")));
            base += FIND_ROW * px;
        }
        const float tall = (SELL_ROW + SELL_LINE * (float)(facts[i].size() - 1)) * px;
        const Gdiplus::RectF band(x, base - 14 * px, w, tall - 2 * px);
        if (isHot(hoverPlan_, band)) K::rowGround(g, px, band.X, band.Y, band.Width, band.Height, K::RowKind::Hovered);
        K::text(g, px, nameX, base, K::cut(g, px, line.name, K::Style::Strong, end - nameX - priceWs[i] - 8 * px),
                K::Style::Strong);
        for (size_t k = 0; k < facts[i].size(); k++) {
            drawFacts(g, px, nameX, base + (14 + SELL_LINE * (float)k) * px, facts[i][k], BETWEEN * px, end);
        }
        if (keyed && i == 0) {
            K::text(g, px, end, base + 9 * px, line.price, K::Style::Key, COL_ACCENT, K::Align::Right);
        } else {
            K::text(g, px, end, base + px, line.price, K::Style::Number, COL_TEXT, K::Align::Right);
        }
        base += tall;
        if (i + 1 < lines.size() && !lines[i + 1].home) K::rowRule(g, px, x, base - 15 * px, w);
    }
    for (size_t i = 0; i < tailLines.size(); i++) {
        K::text(g, px, nameX, last - 14 * px * (float)(tailLines.size() - 1 - i), tailLines[i], K::Style::Small,
                COL_TEXT_FAINT);
    }
    if (uexPrices_) {
        K::text(g, px, nameX, footTwo ? foot - 14 * px : foot, source, K::Style::Small, COL_TEXT_FAINT);
        if (!asOf.empty()) {
            K::iconValue(g, px, end - K::iconValueWidth(g, px, asOf), foot, K::Icon::Clock, asOf, COL_TEXT_FAINT);
        }
    }
    return bottom + PANEL_GAP * px;
}

// What the player bought and sold of the ore at the terminals, the newest deal first - the refined
// material or the ore as it came out of the rock, whichever the terminal took. A request the shop refused
// is no deal.
float MinerGUI::paintTradesPanel(Gdiplus::Graphics& g, float x, float y, float w) {
    if (plannerMineral_.empty() || plannerMineral_ == "ROC deposits" || plannerMineral_ == "Hand minables") return y;
    std::vector<const Trade*> deals;
    for (auto deal = trades_.rbegin(); deal != trades_.rend(); ++deal) {
        if (deal->refused) continue;
        std::string name = TradeBook::nameOf(deal->resource);
        // a commodity the tables do not know - one a later patch brought - has no name, and no name is
        // no ore's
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
    if (deals.empty()) return y;
    const float px = scaleF(1.0f);
    const float nameX = x + K::PANEL_PAD * px, end = x + w - K::PANEL_PAD * px, wordsX = nameX + 48 * px;
    const Gdiplus::Font subFont = K::font(K::Style::Small, px);
    struct DealWords {
        std::wstring verb, price, day, market;
        bool marketFirst = false;            // after the price, on the first line
        std::vector<std::wstring> sub;       // what, how much and where, broken where its parts meet
    };
    auto dealWords = [&](const Trade& deal) {
        static const wchar_t* const MONTHS[] = {TR_NOOP(L"Jan"), TR_NOOP(L"Feb"), TR_NOOP(L"Mar"), TR_NOOP(L"Apr"), TR_NOOP(L"May"), TR_NOOP(L"Jun"),
                                                TR_NOOP(L"Jul"), TR_NOOP(L"Aug"), TR_NOOP(L"Sep"), TR_NOOP(L"Oct"), TR_NOOP(L"Nov"), TR_NOOP(L"Dec")};
        DealWords d;
        d.verb = deal.sold ? tr(L"Sold") : tr(L"Bought");
        d.price = formatNumber((int)(deal.perScu() + 0.5)) + tr(L" aUEC / SCU");
        // the player's own day: the log's stamp is UTC, and an evening's deal in America or a morning's
        // in Australia would stand a day off
        if (const long long utc = Reputation::epochOf(deal.stamp); utc > 0) {
            const std::time_t t = (std::time_t)utc;
            std::tm local{};
            if (localtime_s(&local, &t) == 0 && local.tm_mon >= 0 && local.tm_mon < 12) {
                d.day = std::to_wstring(local.tm_mday) + L" " + tr(MONTHS[local.tm_mon]) + L" " +
                        std::to_wstring(local.tm_year + 1900);
            }
        } else if (deal.stamp.size() >= 10) {
            const int month = std::atoi(deal.stamp.substr(5, 2).c_str());
            const int dayOfMonth = std::atoi(deal.stamp.substr(8, 2).c_str());
            if (month >= 1 && month <= 12 && dayOfMonth >= 1) {
                d.day = std::to_wstring(dayOfMonth) + L" " + tr(MONTHS[month - 1]) + L" " + toW(deal.stamp.substr(0, 4));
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
        const std::wstring sub = toW(TradeBook::nameOf(deal.resource)) + L"  \u00B7  " + amount + L"  \u00B7  " + where;
        // ...and beside it what the market says now: for a sale what the best buyer pays, for a purchase
        // what the cheapest seller asks. The refined material only: UEX has next to no prices for ore as
        // it came out of the rock.
        if (uexEnabled_ && uexPrices_) {
            const std::string traded = TradeBook::nameOf(deal.resource);
            if (!traded.empty() && traded.find(" (") == std::string::npos) {
                if (deal.sold) {
                    const double best = uexPrices_->bestPrice(traded);
                    if (best > 0) d.market = tr(L"Currently up to ") + formatNumber((int)(best + 0.5));
                } else if (const UexOffer* cheapest = uexPrices_->cheapestBuy(traded)) {
                    d.market = tr(L"Currently from ") + formatNumber((int)(cheapest->price + 0.5));
                }
            }
        }
        // On the first line, right after the player's own price, where there is room between it and the
        // day; else on the second, at its end, and the words before it go on to a third line
        float marketW = 0;
        if (!d.market.empty()) {
            const float wide = K::textWidth(g, px, d.market, K::Style::Small);
            d.marketFirst = wordsX + K::textWidth(g, px, d.price, K::Style::Strong) + 6 * px + wide + 8 * px <=
                            end - K::textWidth(g, px, d.day, K::Style::Small);
            if (!d.marketFirst) marketW = wide + 8 * px;
        }
        d.sub = fittedRows(fitLines(g, sub, subFont, end - wordsX - marketW));
        return d;
    };
    const int shown = (std::min)((int)deals.size(), 4);
    std::vector<DealWords> words;
    float tall = 0;
    for (int i = 0; i < shown; i++) {
        words.push_back(dealWords(*deals[(size_t)i]));
        tall += (DEAL_ROW + 14 * (float)(words.back().sub.size() - 1)) * px;
    }
    const float content = y + (K::HEAD_H + 1) * px;
    const bool earlier = (int)deals.size() > shown;
    const float bottom = content + 20 * px + tall - (DEAL_ROW - 28) * px + (earlier ? 16 * px : 0.0f);
    K::panel(g, px, x, y, w, bottom - y);
    K::panelHead(g, px, x, y, w, K::Icon::Clock, unjoined(tr(L"YOUR TRADES  \u00B7")),
                 {.sub = groupNameW(plannerMineral_), .right = tr(L"From game log"), .rightStyle = K::Style::Small,
                  .rightColour = COL_TEXT_FAINT});
    float base = content + 20 * px;
    for (size_t i = 0; i < words.size(); i++) {
        const DealWords& d = words[i];
        // "sold  15,960 aUEC / SCU" and on the right the day; under it what exactly, how much, and where
        if (i) K::rowRule(g, px, x, base - 15 * px, w);
        K::text(g, px, nameX, base, d.verb, K::Style::Small, COL_TEXT_DIM);
        const float after = K::text(g, px, wordsX, base, d.price, K::Style::Strong);
        K::text(g, px, end, base, d.day, K::Style::Small, COL_TEXT_DIM, K::Align::Right);
        if (!d.market.empty()) {
            K::text(g, px, d.marketFirst ? after + 6 * px : end, d.marketFirst ? base : base + 15 * px, d.market,
                    K::Style::Small, COL_TEXT_DIM, d.marketFirst ? K::Align::Left : K::Align::Right);
        }
        for (size_t k = 0; k < d.sub.size(); k++) {
            K::text(g, px, wordsX, base + (15 + 14 * (float)k) * px, d.sub[k], K::Style::Small, COL_TEXT_FAINT);
        }
        base += (DEAL_ROW + 14 * (float)(d.sub.size() - 1)) * px;
    }
    if (earlier) {
        K::text(g, px, end, base - 3 * px, L"+" + std::to_wstring((int)deals.size() - shown) + tr(L" earlier"),
                K::Style::Small, COL_TEXT_FAINT, K::Align::Right);
    }
    return bottom + PANEL_GAP * px;
}

}  // namespace SCMiner
