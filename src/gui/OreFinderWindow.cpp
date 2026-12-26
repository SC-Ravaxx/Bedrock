// The Ore Finder window: making, placing and toggling it, its messages,
// the presets from a note, the gem menu, the Aaron Halo card and menu and
// the market column. The page itself is painted by OreFinderPaint.cpp.
#include "OreFinderWords.h"
#include "Lang.h"

namespace SCMiner {

void MinerGUI::setTrades(std::vector<Trade> trades) {
    trades_ = std::move(trades);
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
}

void MinerGUI::setUexPrices(bool enabled, std::shared_ptr<const UexPrices> prices, long long fetchedAt,
                            const std::string& note) {
    uexEnabled_ = enabled;
    uexPrices_ = std::move(prices);
    uexFetchedAt_ = fetchedAt;
    uexNote_ = note;
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
}

std::string MinerGUI::plannerPresetKey() const {
    std::string system = currentSystem_;
    for (char& c : system) c = (char)toupper((unsigned char)c);
    return system + "|" + placeNamed(fromW(placeOre_));
}

bool MinerGUI::presetPlannerPlaces() {
    const std::string key = plannerPresetKey();
    if (key == plannerPresetFor_) return false;
    plannerPresetFor_ = key;
    const size_t bar = key.find('|');
    const std::string system = key.substr(0, bar), here = key.substr(bar + 1);
    if (!system.empty() && !placeGroups(system).empty()) plannerSystem_ = system;
    if (!here.empty()) plannerPlace_ = here;   // (settlePlannerPlace checks it is listed)
    plannerPlaceScroll_ = 0;
    plannerRevealPlace_ = true;
    return true;
}

void MinerGUI::settlePlannerPlace() {
    const std::vector<PlaceGroup> groups = placeGroups(plannerSystem_);
    const std::string here = placeNamed(fromW(placeOre_));
    for (const std::string& place : {plannerPlace_, plannerPlacePick_, here}) {
        if (place.empty() || !placeListed(groups, place)) continue;
        if (place != plannerPlace_) plannerRevealPlace_ = true;
        plannerPlace_ = plannerPlacePick_ = place;
        return;
    }
    plannerPlace_ = plannerPlacePick_ = groups.empty() ? std::string() : groups.front().places.front();
    plannerRevealPlace_ = true;
}

std::vector<OreLocation> MinerGUI::minedAt(const std::string& place) {
    std::vector<OreLocation> out;
    for (MiningFamily family : {MiningFamily::Ship, MiningFamily::ROC, MiningFamily::FPS}) {
        const std::vector<OreLocation> rows = oresAt(place, family);
        out.insert(out.end(), rows.begin(), rows.end());
    }
    return out;
}

// The places whose surface the game's files make plainly too hot or too
// cold for ordinary armor. One base temperature per body, state@temperature
// in records\roomsystem\atmospherestatetemplates\system\<sys>\<body>.xml:
// Aberdeen 523 K (250 C), Arial 498 K (225 C), Pyro I 499 K (226 C), Pyro VI
// 140 K (-133 C). TemperatureResistance of the suits: Pembroke Exploration
// Suit -75 to 225 C, Novikov Exploration Suit -225 to 75 C, ordinary armor
// about -97 to 121 C. The other bodies' figures are no answer (Daymar's says
// 160 C, players measured 108 C at most): no hint there, nor on the Terminus
// Ring, a belt. Names as the ore tables spell them, matched whole.

namespace {

struct SurfaceSuit {
    const char* place;
    bool hot;
    const wchar_t* suit;
};
const SurfaceSuit SURFACE_SUITS[] = {
    {"Aberdeen", true, TR_NOOP(L"Pembroke suit")},
    {"Arial", true, TR_NOOP(L"Pembroke suit")},
    {"Pyro I", true, TR_NOOP(L"Pembroke suit")},
    {"Pyro VI (Terminus)", false, TR_NOOP(L"Novikov suit")},
};

}  // namespace

MinerGUI::SuitWords MinerGUI::suitWordsAt(const std::string& place) {
    for (const SurfaceSuit& s : SURFACE_SUITS) {
        if (_stricmp(s.place, place.c_str()) != 0) continue;
        SuitWords words;
        words.row = std::wstring(s.hot ? tr(L"Hot") : tr(L"Cold")) + L" - " + tr(s.suit);
        words.state = s.hot ? tr(L"HOT SURFACE") : tr(L"COLD SURFACE");
        words.rest = std::wstring(L" - ") + tr(s.suit);
        return words;
    }
    return {};
}

// ---------------------------------------------------------------------------
// Ore Finder: pick the ore first, then see where its rocks are. The same
// table as the "where to find" card, turned around - for choosing the belt,
// the Lagrange point or the planet before the trip.
// ---------------------------------------------------------------------------
LRESULT CALLBACK MinerGUI::PlannerProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->toolMessage(hwnd, uMsg, wParam, lParam, &MinerGUI::handlePlannerMessage);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

bool MinerGUI::createPlanner() {
    if (planner_) return true;
    // no taller than the screen the main window is on (ToolWindows.cpp)
    const DWORD style = TOOL_STYLE | WS_CLIPCHILDREN;
    const SIZE size = toolWindowSize(style, PLANNER_WIDTH, PLANNER_HEIGHT, 0, workAreaOf(hwnd_));
    // Owned by the main window: it stays in front of it and minimises with it
    planner_ = CreateWindowExW(0, L"SCMinerPlanner", tr(L"Bedrock \u00B7 Ore Finder"),
                               style, CW_USEDEFAULT, CW_USEDEFAULT, size.cx, size.cy,
                               hwnd_, nullptr, hInstance_, nullptr);
    if (!planner_) {
        std::cerr << "[GUI] planner window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(planner_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    addToolPage(planner_, PLANNER_WIDTH, PLANNER_HEIGHT);
    placePlanner();
    return true;
}

// Left of the main window when the screen has room there, else to its right
void MinerGUI::placePlanner() {
    if (headless_) {
        SetWindowPos(planner_, HWND_BOTTOM, -32000, -31000, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        return;
    }
    RECT main;
    GetWindowRect(hwnd_, &main);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfo(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    const SIZE size = fittedToolSize(planner_, mi.rcWork);
    const int w = size.cx, h = size.cy;
    int x = main.left - w - scale(8);
    if (x < mi.rcWork.left) x = main.right + scale(8);
    if (x + w > mi.rcWork.right) x = (std::max)((int)mi.rcWork.left, (int)mi.rcWork.right - w);
    int y = main.top;
    if (y + h > mi.rcWork.bottom) y = (std::max)((int)mi.rcWork.top, (int)mi.rcWork.bottom - h);
    SetWindowPos(planner_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

void MinerGUI::paintPlannerTo(HDC hdc) {
    if (planner_) paintPlanner(hdc);
}

void MinerGUI::togglePlanner() {
    if (!planner_ && !createPlanner()) return;
    plannerVisible_ = !plannerVisible_;
    railRepaint();   // the rail shows it open or shut
    gemMenu_.clear();   // a list of gems left open does not wait for its return
    haloMenu_ = 0;      // ...nor one of places
    if (plannerVisible_) {
        // the list of places on where the player is, if they have moved on
        // since it last was
        if (plannerByPlace_ && presetPlannerPlaces()) settlePlannerPlace();
        placePlanner();
        if (!bringUpOverGame(planner_)) ShowWindow(planner_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
        InvalidateRect(planner_, nullptr, TRUE);
    } else {
        ShowWindow(planner_, SW_HIDE);
    }
}

LRESULT MinerGUI::handlePlannerMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintPlanner(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE:
            trackHover(hwnd, hoverPlan_, lParam);
            return 0;
        case WM_MOUSELEAVE:
            clearHover(hwnd, hoverPlan_);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEWHEEL: {
            // The wheel moves the page where the window is shorter than it, and else walks the list of
            // places when that is longer than its panel; the painting keeps it in range. Not under the
            // UEX card.
            if (uexCard_.step) return 0;
            // The page first, where the window is shorter than it
            if (scrollPage(hwnd, GET_WHEEL_DELTA_WPARAM(wParam))) return 0;
            const int notches = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
            // ...and over the list of places on the left, that one: three
            // rows a notch, as Windows scrolls a list
            POINT at = {(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)};
            ScreenToClient(hwnd, &at);
            if (plannerByPlace_ && plannerPlaceList_.Contains((float)at.x, (float)at.y)) {
                plannerPlaceScroll_ = (std::max)(0, plannerPlaceScroll_ - 3 * notches);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            const float px = (float)(short)LOWORD(lParam);
            const float py = (float)(short)HIWORD(lParam);
            // Report to UEX, while it is up, takes every click: its buttons,
            // and anywhere off the card closes it
            if (uexCard_.step) {
                for (const auto& hit : uexCard_.hits) {
                    if (!hit.rect.Contains(px, py)) continue;
                    pressUexCard(hit.action, uexCard_, hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (!uexCard_.rect.Contains(px, py)) {
                    uexCard_.step = 0;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            // A family's list of gems answers next: a gem in it is picked,
            // its arrow shuts it, and a click anywhere else shuts it and goes
            // on to what lies there
            if (!gemMenu_.empty()) {
                const std::string family = gemMenu_;
                gemMenu_.clear();
                InvalidateRect(hwnd, nullptr, TRUE);
                if (gemMenuList_.Contains(px, py)) {
                    for (size_t i = gemMenuHitsFrom_; i < planHits_.size(); i++) {
                        const auto& hit = planHits_[i];
                        if (hit.kind != 14 || !hit.rect.Contains(px, py)) continue;
                        plannerMineral_ = family;
                        plannerGem_ = hit.value;
                        plannerPlace_.clear();
                        break;
                    }
                    return 0;
                }
                for (const auto& hit : planHits_) {
                    if (hit.kind == 13 && hit.value == family && hit.rect.Contains(px, py)) return 0;
                }
            }
            // ...and the Aaron Halo's list of places the same way: its field
            // shuts it
            if (haloMenu_) {
                const int menu = haloMenu_;
                haloMenu_ = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
                if (haloMenuList_.Contains(px, py)) {
                    for (size_t i = haloMenuHitsFrom_; i < planHits_.size(); i++) {
                        const auto& hit = planHits_[i];
                        if (hit.kind != 16 || !hit.rect.Contains(px, py)) continue;
                        (menu == 1 ? haloFrom_ : haloTo_) = hit.value;
                        // a place picked to go to that no route from the new
                        // start runs through the belt to is dropped
                        NavPoint a, b;
                        if (menu == 1 && !haloTo_.empty() &&
                            !(navPoint(haloFrom_, "Stanton", a) && navPoint(haloTo_, "Stanton", b) &&
                              runsThroughHalo(a, b))) {
                            haloTo_.clear();
                        }
                        break;
                    }
                    return 0;
                }
                const std::string field = menu == 1 ? "from" : "to";
                for (const auto& hit : planHits_) {
                    if (hit.kind == 15 && hit.value == field && hit.rect.Contains(px, py)) return 0;
                }
            }
            for (const auto& hit : planHits_) {
                if (!hit.rect.Contains(px, py)) continue;
                if (hit.kind == 5) {
                    uexCard_.step = 1;
                    uexCard_.keyChangesAtPaste = -1;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (hit.kind == 6) {
                    // the market is an ore's: the list of ores beside it
                    plannerUex_ = true;
                    plannerByPlace_ = false;
                    plannerPlace_.clear();
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (hit.kind == 7) {
                    // the listing's page: where writing to the player starts
                    ShellExecuteW(hwnd, L"open", toW(hit.value).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    return 0;
                }
                if (hit.kind == 8) {
                    plannerGem_ = hit.value;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (hit.kind == 9) {
                    marketByRecent_ = hit.value == "newest";
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (hit.kind == 10) {
                    // a place in the list: what else is mined there, in the
                    // system the tabs are on
                    plannerPlace_ = hit.value;
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (hit.kind == 11 || hit.kind == 12) {
                    // a gem of a place: the places of that gem, in its family
                    plannerMineral_ = hit.kind == 11 ? TR_NOOP("ROC deposits") : TR_NOOP("Hand minables");
                    plannerGem_ = hit.value;
                    plannerPlace_.clear();
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (hit.kind == 13) {
                    // a family's arrow: the list of its gems
                    gemMenu_ = hit.value;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (hit.kind == 15) {
                    // a field of the Aaron Halo's way in: its list of places
                    haloMenu_ = hit.value == "from" ? 1 : 2;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (hit.kind == 16) return 0;   // (a place in a list that has just shut)
                if (hit.kind == 17) {
                    // a place in the list of places: what is mined there
                    plannerPlace_ = plannerPlacePick_ = hit.value;
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (hit.kind == 18) {
                    if (hit.value == "place") {
                        // the list of places: on the player's own system and
                        // place if they have moved on since it last was, the
                        // card on its pick (again, after an ore of the card)
                        plannerUex_ = false;
                        if (!plannerByPlace_) {
                            plannerByPlace_ = true;
                            presetPlannerPlaces();
                        }
                        settlePlannerPlace();
                    } else {
                        // ...the list of ores, the card on the ore picked
                        plannerByPlace_ = false;
                        plannerPlace_.clear();
                    }
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (hit.kind == 1) {
                    plannerUex_ = false;
                    plannerSystem_ = hit.value;
                    // The ore that was picked may not be mined here at all;
                    // leaving it selected answers with an empty column
                    if (!plannerMineral_.empty() && plannerMineral_ != "ROC deposits" &&
                        plannerMineral_ != "Hand minables" &&
                        !oreInSystem(plannerMineral_, plannerSystem_)) {
                        plannerMineral_.clear();
                    }
                    // the list of places stays, the card on a place of it
                    if (plannerByPlace_) {
                        plannerPlaceScroll_ = 0;
                        settlePlannerPlace();
                    } else {
                        plannerPlace_.clear();
                    }
                }
                else if (hit.kind == 3) {
                    // ...and the main window has to hear about it: the field
                    // up there lists what is being watched for
                    toggleLookingFor(watchName(hit.value));
                    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
                }
                else if (hit.kind == 4) {
                    // UEX's badge: their site, in the browser
                    ShellExecuteW(hwnd, L"open", toW(hit.value).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    return 0;
                }
                else {
                    // an ore or a family: its places, the card of a place left.
                    // A family's row over the places is all of its gems; the
                    // UEX tab stays on the gem it shows.
                    if (hit.kind == 2 && !plannerUex_) plannerGem_.clear();
                    plannerMineral_ = hit.value;
                    plannerPlace_.clear();
                }
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            break;
        }
        case WM_KEYDOWN:
            // Nothing in this window is typed into: Esc closes what is open
            // on it, then the window, O is the overlay's key as in the main
            // window, and F1 the main window's keys card
            switch (wParam) {
                case 'O':
                    toggleOverlayMode();
                    return 0;
                case VK_ESCAPE:
                    if (uexCard_.step) {
                        uexCard_.step = 0;
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    if (!gemMenu_.empty()) {
                        gemMenu_.clear();
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    if (haloMenu_) {
                        haloMenu_ = 0;
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    togglePlanner();
                    return 0;
                case VK_F1:
                    showKeys(!keysOpen_);
                    if (hwnd_) SetForegroundWindow(hwnd_);
                    return 0;
                default:
                    break;
            }
            break;
        case WM_CLOSE:
            plannerVisible_ = false;
            railRepaint();
            ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

// The list a ground family's arrow opens over the ores: all of its gems,
// then each gem of the system on the tabs with how many places it has
// there. Under the row where the window has room, else over it - in the
// window as it is, both rows sit at its foot. The UEX tab shows one gem's
// market, so there it has no "All".
void MinerGUI::paintGemMenu(Gdiplus::Graphics& g, int ch) {
    gemMenuHitsFrom_ = planHits_.size();
    gemMenuList_ = Gdiplus::RectF();
    if (gemMenu_.empty() || gemMenuAnchor_.Width <= 0) return;
    const MiningFamily family = gemMenu_ == "ROC deposits" ? MiningFamily::ROC : MiningFamily::FPS;
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), faintBrush(COL_TEXT_FAINT), accentBrush(COL_ACCENT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat rightOne;
    rightOne.SetAlignment(Gdiplus::StringAlignmentFar);
    rightOne.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightOne.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const auto placesWord = [](int n) { return std::to_wstring(n) + (n == 1 ? tr(L" place") : tr(L" places")); };
    struct Entry { std::wstring label, count; std::string value; };
    std::vector<Entry> entries;
    if (!plannerUex_) {
        int all = 0;
        for (const OreLocation& o : bestOfFamily(family)) {
            if (plannerSystem_ == "ALL" || _stricmp(o.system, plannerSystem_.c_str()) == 0) all++;
        }
        entries.push_back({tr(L"All"), placesWord(all), ""});
    }
    const auto gems = gemsIn(family, plannerSystem_);
    for (const auto& gem : gems) entries.push_back({toW(gem.first), placesWord(gem.second), gem.first});
    // lit: what the column beside it shows, when it shows this family
    const bool lit = plannerMineral_ == gemMenu_ && plannerPlace_.empty();
    std::string on;
    if (lit && plannerUex_) {
        on = marketOre();
    } else if (lit) {
        for (const auto& gem : gems) {
            if (gem.first == plannerGem_) on = plannerGem_;
        }
    }

    const float entryH = scaleF(22), pad = scaleF(4);
    const float listW = gemMenuAnchor_.Width;
    const float listH = entryH * (float)entries.size() + 2 * pad;
    const float lx = gemMenuAnchor_.X;
    float ly = gemMenuAnchor_.GetBottom() + scaleF(4);
    // under its row where it ends above the footer, else over the row
    if (ly + listH > (float)ch - scaleF(24)) ly = (std::max)(scaleF(8), gemMenuAnchor_.Y - scaleF(4) - listH);
    gemMenuList_ = Gdiplus::RectF(lx, ly, listW, listH);
    dropShadow(g, gemMenuList_, scaleF(R_CONTROL), scaleF(10));
    fillRoundRect(g, gemMenuList_, scaleF(R_CONTROL), COL_CARD_HI);

    float ey = ly + pad;
    for (const auto& e : entries) {
        const Gdiplus::RectF entry(lx + pad, ey, listW - 2 * pad, entryH);
        const bool held = lit && e.value == on;
        const bool hot = isHot(hoverPlan_, entry);
        if (held) fillRoundRect(g, entry, scaleF(4), tint(COL_ACCENT, hot ? 62 : 44));
        else if (hot) fillRoundRect(g, entry, scaleF(4), COL_HOVER);
        const Gdiplus::RectF words(entry.X + scaleF(8), entry.Y, entry.Width - scaleF(16), entry.Height);
        g.DrawString(e.count.c_str(), -1, &textFont, words, &rightOne, &faintBrush);
        g.DrawString(e.label.c_str(), -1, &textFont, words, &oneLine, held ? &accentBrush : &textBrush);
        planHits_.push_back({entry, 14, e.value});
        ey += entryH;
    }
}

// ---- the Aaron Halo's way in, in the Ore Finder ---------------------------

MinerGUI::HaloPlan MinerGUI::haloPlan() const {
    HaloPlan plan;
    NavPoint a, b;
    auto inStanton = [](const std::string& name, NavPoint& p) { return !name.empty() && navPoint(name, "Stanton", p); };
    // From: picked by hand; else where the route plotted set off, or where
    // the player is; else ARC-L1
    const std::string here = _stricmp(whereSystem_.c_str(), "Stanton") == 0 ? wherePlace_ : std::string();
    for (const std::string& name : {haloFrom_, routeFrom_, here, std::string("ARC-L1")}) {
        if (inStanton(name, a)) {
            plan.from = name;
            break;
        }
    }
    // To: only a place a route from there runs through the belt to - picked
    // by hand; else the route plotted; else the nearest such place through
    // the densest band
    auto through = [&](const std::string& name) {
        return name != plan.from && inStanton(name, b) && runsThroughHalo(a, b);
    };
    if (through(haloTo_)) {
        plan.to = haloTo_;
    } else if (through(routeTo_)) {
        plan.to = routeTo_;
        plan.plotted = true;
    } else {
        plan.to = nearestHaloDestination(plan.from);
        if (!plan.to.empty()) navPoint(plan.to, "Stanton", b);
    }
    if (!plan.to.empty()) plan.passes = haloBandsReached(a, b);
    return plan;
}

// Under the Aaron Halo's ores: the way in from one place to another, band by
// band - where to leave quantum travel (the distance left to the
// destination) and while how much is left the ship is still in the band
float MinerGUI::drawHaloCard(Gdiplus::Graphics& g, float x, float y, float width, const HaloPlan& plan, bool draw) {
    namespace K = cockpit;
    const float px = scaleF(1.0f);
    const float panelX = x - K::PANEL_PAD * px, panelW = width + 2 * K::PANEL_PAD * px;
    if (draw) {
        K::rowRule(g, px, panelX, y + 4 * px, panelW);
        K::groupLabel(g, px, x, y + 21 * px, tr(L"GETTING THERE"));
    }
    // From and to, each a field that drops the list of places
    const float gap = 10 * px, fieldW = (width - gap) / 2;
    float yy = y + 40 * px;
    if (draw) {
        K::groupLabel(g, px, x, yy, tr(L"FROM"));
        const float after = K::groupLabel(g, px, x + fieldW + gap, yy, tr(L"TO"));
        // the destination plotted in the star map: a green dot by its field
        if (plan.plotted) {
            Gdiplus::SolidBrush dot(COL_GREEN);
            g.FillEllipse(&dot, after + 6 * px, yy - 7 * px, 7 * px, 7 * px);
        }
    }
    yy += 18 * px;
    for (int side = 1; draw && side <= 2; side++) {
        const float fx = side == 1 ? x : x + fieldW + gap;
        const Gdiplus::RectF field = K::dropdown(g, px, fx, yy, toW(side == 1 ? plan.from : plan.to),
                                                 {.w = fieldW, .open = haloMenu_ == side, .hover = hoverPlan_});
        planHits_.push_back({field, 15, side == 1 ? "from" : "to"});
        if (haloMenu_ == side) haloMenuAnchor_ = Gdiplus::RectF(x, field.Y, width, field.Height);
    }
    yy += 12 * px;

    // The bands the route reaches, the one to go for marked
    const HaloPass* best = bestHaloPass(plan.passes);
    const float rowH = 23 * px;
    if (best) {
        const float tx = x + 8 * px, exitX = tx + 56 * px, noteX = tx + 132 * px, right = x + width - 8 * px;
        if (draw) {
            K::columnLabels(g, px, yy, {{tx, tr(L"BAND")},
                                        {exitX, tr(L"EXIT AT")},
                                        {right, tr(L"WINDOW"), K::Align::Right}});
        }
        yy += K::LABEL_ROW * px;
        for (const HaloPass& pass : plan.passes) {
            if (draw) {
                const bool marked = &pass == best;
                if (marked) K::rowGround(g, px, panelX, yy, panelW, rowH, K::RowKind::Yours);
                const float base = yy + 16 * px;
                K::text(g, px, tx, base, std::to_wstring(pass.band), K::Style::Number);
                K::text(g, px, exitX, base, toW(gigametres(pass.exitKm * 1000)), K::Style::Number,
                        marked ? COL_ACCENT : COL_TEXT);
                const wchar_t* note = pass.band == HALO_DENSEST_BAND ? tr(L"densest")
                                      : pass.band == HALO_SPARSE_BAND ? tr(L"sparse")
                                                                      : L"";
                K::text(g, px, noteX, base, note, K::Style::Small,
                        marked && pass.band == HALO_DENSEST_BAND ? COL_GREEN : COL_TEXT_FAINT);
                wchar_t window[48];
                std::swprintf(window, 48, L"%.1f \u2013 %.1f", pass.enterKm / 1e6, pass.leaveKm / 1e6);
                K::text(g, px, right, base, window, K::Style::Value, COL_TEXT_DIM, K::Align::Right);
            }
            yy += rowH;
        }
    }

    // ...and what to do with them
    if (best) {
        const std::wstring foot = tr(L"Plot ") + toW(plan.to) + tr(L", then leave quantum travel at the distance left.");
        const Gdiplus::Font noteFont = K::font(K::Style::Small, px);
        const Fitted lines = fitLines(g, foot, noteFont, width);
        yy += 6 * px;
        for (const std::wstring& line : fittedRows(lines)) {
            yy += 14 * px;
            if (draw) K::text(g, px, x, yy, line, K::Style::Small, COL_TEXT_FAINT);
        }
        yy += 4 * px;
    }
    return yy - y;
}

// The places a route can be planned from and to, over the Aaron Halo's
// card: a planet and its moons to a row, then a planet's Lagrange points,
// each place in its own column. To go to, only the places a route from the
// start runs through the belt to; every place is one to set off from (each
// has some). The other end of the route is not one to pick.
void MinerGUI::paintHaloMenu(Gdiplus::Graphics& g, int ch) {
    haloMenuHitsFrom_ = planHits_.size();
    haloMenuList_ = Gdiplus::RectF();
    if (!haloMenu_ || haloMenuAnchor_.Width <= 0) return;
    const HaloPlan plan = haloPlan();
    const std::string& shown = haloMenu_ == 1 ? plan.from : plan.to;
    const std::string& other = haloMenu_ == 1 ? plan.to : plan.from;
    std::vector<const HaloPlace*> places;
    if (haloMenu_ == 2) {
        places = haloDestinations(plan.from);
    } else {
        for (const HaloPlace& place : HALO_PLACES) places.push_back(&place);
    }
    if (places.empty()) return;
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), faintBrush(COL_TEXT_FAINT), accentBrush(COL_ACCENT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    // the rows that keep a place, the planets and moons over the Lagrange
    // points with a rule between them; a place's column is its own
    int rowAt[HALO_PLACE_ROWS];
    int rows = 0, bodyRows = 0;
    for (int r = 0; r < HALO_PLACE_ROWS; r++) {
        const bool kept =
            std::any_of(places.begin(), places.end(), [r](const HaloPlace* place) { return place->row == r; });
        rowAt[r] = kept ? rows++ : -1;
        if (kept && r < HALO_BODY_ROWS) bodyRows++;
    }
    int columnOf[HALO_PLACE_COUNT];
    for (int i = 0, row = -1, column = 0; i < HALO_PLACE_COUNT; i++) {
        column = HALO_PLACES[i].row == row ? column + 1 : 0;
        row = HALO_PLACES[i].row;
        // a Lagrange point in the column of its number: CRU-L2's stays empty
        const std::string name = HALO_PLACES[i].name;
        if (row >= HALO_BODY_ROWS && name.size() >= 2 && name[name.size() - 2] == 'L' && name.back() >= '1' &&
            name.back() <= '5') {
            column = name.back() - '1';
        }
        columnOf[i] = column;
    }
    const bool ruled = bodyRows > 0 && bodyRows < rows;

    const int columns = 5;
    const float entryH = scaleF(22), pad = scaleF(4), rule = scaleF(7);
    const float listW = haloMenuAnchor_.Width;
    const float listH = entryH * (float)rows + (ruled ? rule : 0.0f) + 2 * pad;
    const float lx = haloMenuAnchor_.X;
    float ly = haloMenuAnchor_.GetBottom() + scaleF(4);
    if (ly + listH > (float)ch - scaleF(8)) ly = (std::max)(scaleF(8), haloMenuAnchor_.Y - scaleF(4) - listH);
    haloMenuList_ = Gdiplus::RectF(lx, ly, listW, listH);
    dropShadow(g, haloMenuList_, scaleF(R_CONTROL), scaleF(10));
    fillRoundRect(g, haloMenuList_, scaleF(R_CONTROL), COL_CARD_HI);

    const float cellW = (listW - 2 * pad) / (float)columns;
    if (ruled) {
        hairline(g, lx + pad + scaleF(8), ly + pad + entryH * (float)bodyRows + rule / 2, lx + listW - pad - scaleF(8));
    }
    for (const HaloPlace* place : places) {
        const float ey =
            ly + pad + entryH * (float)rowAt[place->row] + (ruled && place->row >= HALO_BODY_ROWS ? rule : 0.0f);
        const Gdiplus::RectF entry(lx + pad + cellW * (float)columnOf[place - HALO_PLACES], ey, cellW, entryH);
        const bool held = shown == place->name;
        const bool taken = other == place->name;
        const bool hot = !taken && isHot(hoverPlan_, entry);
        if (held) fillRoundRect(g, entry, scaleF(4), tint(COL_ACCENT, hot ? 62 : 44));
        else if (hot) fillRoundRect(g, entry, scaleF(4), COL_HOVER);
        const std::wstring name = toW(place->name);
        // (the whole cell but a little at its left: "microTech" takes most of it)
        g.DrawString(name.c_str(), -1, &textFont,
                     Gdiplus::RectF(entry.X + scaleF(6), entry.Y, entry.Width - scaleF(6), entryH), &oneLine,
                     held ? &accentBrush : taken ? &faintBrush : &textBrush);
        if (!taken) planHits_.push_back({entry, 16, place->name});
    }
}

void MinerGUI::openHaloForShot(const std::string& from, const std::string& to, int menu) {
    haloFrom_ = from;
    haloTo_ = to;
    showPlaceFinderFor("Aaron Halo");
    haloMenu_ = menu;
    if (planner_) InvalidateRect(planner_, nullptr, TRUE);
}

std::string MinerGUI::marketOre() const {
    if (plannerMineral_ == "ROC deposits" || plannerMineral_ == "Hand minables") {
        const auto gems = gemsOf(plannerMineral_ == "ROC deposits" ? MiningFamily::ROC : MiningFamily::FPS);
        if (std::find(gems.begin(), gems.end(), plannerGem_) != gems.end()) return plannerGem_;
        return gems.empty() ? std::string() : gems.front();
    }
    return plannerMineral_;
}

std::string MinerGUI::uexMarketWanted() const {
    if (!plannerVisible_ || !plannerUex_ || !uexEnabled_) return "";
    return marketOre();
}

// The footer's room under the market's panels, px at 100 %
constexpr float FOOT_ROOM_MARKET = 24;

// A listing's unit as its player wrote it, SCU written the usual way
static std::wstring unitWord(const std::string& unit) {
    if (unit.empty()) return tr(L"unit");
    std::string lower = unit;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (lower == "scu") return tr(L"SCU");
    if (lower == "cscu") return tr(L"cSCU");
    return toW(unit);
}

std::wstring MinerGUI::rockMarketLine() const {
    if (!uexEnabled_ || !everRead_) return L"";
    // the best part first: of two good ones, the one a player pays more for
    const RockPartRead* bestPart = nullptr;
    const UexListing* bestBuyer = nullptr;
    for (const RockPartRead& part : rockContents_.parts) {
        if (part.inert || part.quality < 900) continue;
        const auto entry = uexMarket_.find(part.ore);
        if (entry == uexMarket_.end() || !entry->second.listings) continue;
        const auto buyers = UexMarket::buyersFor(*entry->second.listings, part.quality);
        if (buyers.empty()) continue;
        const UexListing* top = nullptr;
        for (const UexListing& listing : *entry->second.listings) {
            if (listing.buying && listing.slug == buyers.front().slug) top = &listing;
        }
        if (top && (!bestBuyer || top->price > bestBuyer->price)) {
            bestBuyer = top;
            bestPart = &part;
        }
    }
    if (!bestBuyer) return L"";
    return tr(L"UEX market: Player buying ") + toW(bestPart->ore) + tr(L" (quality ") + std::to_wstring(bestPart->quality) +
           tr(L") at ") + formatNumber((int)(std::min)(bestBuyer->price, 2.0e9)) + tr(L" aUEC per ") +
           unitWord(bestBuyer->unit);
}

// The UEX tab's column: what players buy the ore for - the dearest first, as the one to sell to - and what
// they sell it for, the cheapest first; each with its quality in its rarity's colour, where and who. A
// listing opens its page on uexcorp.space, where writing to the player starts: the API has no way to begin
// a conversation. The rows fill the window: the page does not grow with the market.
void MinerGUI::paintMarketColumn(Gdiplus::Graphics& g, int cw, int ch, float cardX, float top) {
    namespace K = cockpit;
    using namespace orefinder;
    const float px = scaleF(1.0f);
    const float w = (float)cw - (float)scale(MARGIN) - cardX;
    const float nameX = cardX + K::PANEL_PAD * px, end = cardX + w - K::PANEL_PAD * px;
    const float titleX = nameX + 48 * px;   // after the quality's column
    const std::string ore = marketOre();
    const long long now = (long long)std::time(nullptr);

    // for the ground's families, their gems to pick from, a line of segments as many as fit
    float y = top;
    if (plannerMineral_ == "ROC deposits" || plannerMineral_ == "Hand minables") {
        const auto gems = gemsOf(plannerMineral_ == "ROC deposits" ? MiningFamily::ROC : MiningFamily::FPS);
        for (size_t from = 0; from < gems.size();) {
            std::vector<std::wstring> line = {toW(gems[from])};
            size_t to = from + 1;
            for (; to < gems.size(); to++) {
                line.push_back(toW(gems[to]));
                if (K::segmentedWidth(g, px, line) > w) {
                    line.pop_back();
                    break;
                }
            }
            K::Segments how;
            how.on.clear();
            how.hover = hoverPlan_;
            for (size_t i = from; i < to; i++) {
                if (gems[i] == ore) how.on.push_back((int)(i - from));
            }
            const K::SegmentPlaces places = K::segmented(g, px, cardX, y + 12 * px, line, how);
            for (size_t i = 0; i < places.segments.size(); i++) planHits_.push_back({places.segments[i], 8, gems[from + i]});
            y += 28 * px;
            from = to;
        }
        y += 4 * px;
    }

    const auto entry = uexMarket_.find(ore);
    const std::vector<UexListing>* listings =
        entry != uexMarket_.end() && entry->second.listings ? entry->second.listings.get() : nullptr;
    std::vector<const UexListing*> buying, selling;
    if (listings) {
        for (const UexListing& listing : *listings) (listing.buying ? buying : selling).push_back(&listing);
        if (marketByRecent_) {
            // the most lately renewed first, either side
            auto newer = [](const UexListing* a, const UexListing* b) { return a->renewed > b->renewed; };
            std::stable_sort(buying.begin(), buying.end(), newer);
            std::stable_sort(selling.begin(), selling.end(), newer);
        } else {
            // a seller is worth looking at for asking least
            std::reverse(selling.begin(), selling.end());
        }
    }

    // A listing as it is set: its title beside the price on up to three lines, the facts under them
    struct Listing {
        std::wstring quality, price, unit;
        std::vector<std::wstring> title;
        std::vector<std::vector<Fact>> facts;
        float gap = 0, height = 0;
        bool talking = false;
    };
    auto listingOf = [&](const UexListing& listing) {
        Listing l;
        l.price = formatNumber((int)(std::min)(listing.price, 2.0e9));
        const std::wstring unit = unitWord(listing.unit);
        // "/ UNIT", "/ SCU"; a unit the player wrote small ("cSCU") keeps its letters
        l.unit = L"/ " + (unit == tr(L"cSCU") ? unit : K::caps(unit));
        if (listing.quality > 0) l.quality = tr(L"Q") + std::to_wstring(listing.quality);
        const float priceLeft = end - K::textWidth(g, px, l.unit, K::Style::Unit) - 5 * px -
                                K::textWidth(g, px, l.price, K::Style::Number);
        float room = priceLeft - 8 * px - titleX;   // the first line's, the price beside it
        std::wstringstream in(toW(listing.title));
        std::wstring line;
        for (std::wstring word; in >> word;) {
            const std::wstring longer = line.empty() ? word : line + L" " + word;
            if (!line.empty() && l.title.size() < 2 && K::textWidth(g, px, longer, K::Style::Strong) > room) {
                l.title.push_back(K::cut(g, px, line, K::Style::Strong, room));
                line = word;
                room = end - titleX;
            } else {
                line = longer;
            }
        }
        l.title.push_back(K::cut(g, px, line, K::Style::Strong, room));
        // where, who, and how long it stands - and the player's own conversation about it
        l.talking = uexThreads_ && uexThreads_->hasThread(listing.id);
        std::vector<Fact> facts;
        if (l.talking) facts.push_back({K::Icon::Chat, unjoined(tr(L"Your conversation  \u00B7  ")), COL_ACCENT});
        if (!listing.location.empty()) facts.push_back({K::Icon::Pin, toW(listing.location), COL_TEXT_DIM});
        facts.push_back({K::Icon::Person, toW(listing.user), COL_TEXT_DIM});
        // how lately its player touched it: UEX approves a listing anew on every edit or renewal, and
        // lets it lapse 60 days after
        if (listing.renewed > 0) {
            const std::wstring how = listing.renewed - listing.added > 86400 ? unjoined(tr(L"  \u00B7  renewed "))
                                                                             : unjoined(tr(L"  \u00B7  posted "));
            facts.push_back({K::Icon::Clock, how + L" " + reportAge(listing.renewed, now), COL_TEXT_DIM});
        }
        l.gap = (l.talking ? 8 : 14) * px;
        l.facts = flow(g, px, facts, end - nameX, end - nameX, l.gap);
        if (l.facts.size() > 1) {
            l.gap = 8 * px;
            l.facts = flow(g, px, facts, end - nameX, end - nameX, l.gap);
        }
        l.height = (42 + 16 * (float)(l.title.size() - 1) + 16 * (float)(l.facts.size() - 1)) * px;
        return l;
    };
    std::vector<Listing> buys, sells;
    for (const UexListing* listing : buying) buys.push_back(listingOf(*listing));
    for (const UexListing* listing : selling) sells.push_back(listingOf(*listing));

    const std::wstring oreName = toW(ore);
    auto countOf = [](size_t n) {
        return n == 0 ? std::wstring() : std::to_wstring(n) + (n == 1 ? tr(L" listing") : tr(L" listings"));
    };
    const std::wstring buyTitle = unjoined(tr(L"PLAYERS BUYING  \u00B7"));
    const std::wstring sellTitle = unjoined(tr(L"PLAYERS SELLING  \u00B7"));
    // the count on a line of its own where a long ore's name would run into it
    auto countUnder = [&](const std::wstring& title, size_t n) {
        return (K::PANEL_PAD * 2 + 22 + 10 + 10) * px + K::textWidth(g, px, K::caps(title), K::Style::Head) +
                   K::textWidth(g, px, K::caps(oreName), K::Style::Head) +
                   K::textWidth(g, px, countOf(n), K::Style::Value) >
               w;
    };
    auto headH = [&](const std::wstring& title, size_t n) {
        return (K::HEAD_H + 1 + 28 + (countUnder(title, n) ? 18 : 0)) * px;
    };
    // the hint under the last panel, on two lines where it needs them
    const std::vector<std::wstring> hint = wrapped(
        g, px, tr(L"Click a listing to open it on uexcorp.space and message the player"), K::Style::Small, w - 16 * px);
    const float hintH = (26 + 14 * (float)(hint.size() - 1)) * px;
    // the two panels share what room there is, the buyers first: they are who the miner sells to
    const float room = (float)ch - FOOT_ROOM_MARKET * px - y;
    const float rowsRoom = room - headH(buyTitle, buys.size()) - headH(sellTitle, sells.size()) - 4 * px - hintH -
                           12 * px;
    const int fits = (std::max)(1, (int)(rowsRoom / (42 * px)));
    int buyShown = (int)(std::min)(buys.size(), (size_t)(std::max)(1, fits - (std::min)((int)sells.size(), fits / 2)));
    int sellShown = (int)(std::min)(sells.size(), (size_t)(std::max)(0, fits - buyShown));
    auto rowsOnly = [](const std::vector<Listing>& rows, int shown) {
        float h = 0;
        for (int i = 0; i < shown && i < (int)rows.size(); i++) h += rows[(size_t)i].height;
        return h;
    };
    // ...a row fewer where long titles take more lines, the sellers first
    while (buyShown + sellShown > 1 && rowsOnly(buys, buyShown) + rowsOnly(sells, sellShown) > rowsRoom) {
        if (sellShown > 0 && sellShown >= buyShown) sellShown--;
        else if (buyShown > 1) buyShown--;
        else sellShown--;
    }

    auto panel = [&](const K::Sign& sign, const std::wstring& title, const std::vector<const UexListing*>& raw,
                     const std::vector<Listing>& rows, int shown, bool last) {
        const bool under = countUnder(title, rows.size());
        const float rowsH = rows.empty() || shown == 0 ? 24 * px : rowsOnly(rows, shown);
        const float h = headH(title, rows.size()) + rowsH + (last ? hintH : 4 * px);
        K::panel(g, px, cardX, y, w, h);
        const K::Head head = K::panelHead(g, px, cardX, y, w, sign, title,
                                          {.sub = oreName, .right = under ? L"" : countOf(rows.size())});
        float at = head.content;
        if (under) {
            K::text(g, px, end, at + 14 * px, countOf(rows.size()), K::Style::Value, COL_TEXT, K::Align::Right);
            at += 18 * px;
        }
        // the order: the one in use chosen, a click on the other takes it
        const float after = K::groupLabel(g, px, nameX, at + 19 * px, tr(L"Sort"));
        const K::SegmentPlaces sort = K::segmented(g, px, after + 8 * px, at + 15 * px, {tr(L"Price"), tr(L"Newest")},
                                                   {.on = {marketByRecent_ ? 1 : 0}, .hover = hoverPlan_});
        planHits_.push_back({sort.segments[marketByRecent_ ? 0 : 1], 9, marketByRecent_ ? "price" : "newest"});
        K::columnLabels(g, px, at + 4 * px, {{end, tr(L"aUEC"), K::Align::Right}});
        at += 28 * px;
        if (rows.empty()) {
            std::wstring none;
            if (!uexEnabled_) none = L"";
            else if (entry == uexMarket_.end()) none = tr(L"Loading listings from uexcorp.space\u2026");
            else if (!entry->second.listings) none = tr(L"Listings could not be loaded from uexcorp.space (") + shownW(entry->second.note) + L")";
            else none = tr(L"No open listings");
            K::text(g, px, nameX, at + 16 * px, K::cut(g, px, none, K::Style::Small, end - nameX), K::Style::Small,
                    COL_TEXT_DIM);
            at += 24 * px;
        }
        for (int i = 0; i < shown && i < (int)rows.size(); i++) {
            const UexListing& listing = *raw[(size_t)i];
            const Listing& l = rows[(size_t)i];
            K::rowRule(g, px, cardX, at, w);
            const Gdiplus::RectF band(cardX, at + px, w, l.height - px);
            const bool hot = isHot(hoverPlan_, band);
            if (hot) K::rowGround(g, px, band.X, band.Y, band.Width, band.Height, K::RowKind::Hovered);
            // a listing the player is talking about opens at their thread; one they are not, at the
            // listing, where a conversation starts - logged in by the browser's cookie
            const std::string thread = l.talking ? uexThreads_->threadUrl(listing.id) : std::string();
            planHits_.push_back({band, 7, thread.empty() ? listing.url() : thread});
            const float base = at + 18 * px;
            if (!l.quality.empty()) {
                K::chip(g, px, nameX, base, l.quality, {.colour = qualityColor(listing.quality), .style = K::Style::Count});
            }
            // the price and its unit, as the player wrote them
            const float unitLeft = K::text(g, px, end, base, l.unit, K::Style::Unit, COL_TEXT_DIM, K::Align::Right);
            K::text(g, px, unitLeft - 5 * px, base, l.price, K::Style::Number, COL_TEXT, K::Align::Right);
            for (size_t k = 0; k < l.title.size(); k++) {
                K::text(g, px, titleX, base + 16 * (float)k * px, l.title[k], K::Style::Strong,
                        hot ? COL_ACCENT : COL_TEXT);
            }
            const float factsAt = base + 16 * (float)l.title.size() * px;
            for (size_t k = 0; k < l.facts.size(); k++) {
                drawFacts(g, px, nameX, factsAt + 16 * (float)k * px, l.facts[k], l.gap, end);
            }
            at += l.height;
        }
        if (last) {
            K::rowRule(g, px, cardX, at, w);
            for (size_t k = 0; k < hint.size(); k++) {
                K::text(g, px, cardX + w / 2, at + (17 + 14 * (float)k) * px, hint[k], K::Style::Small, COL_TEXT_FAINT,
                        K::Align::Centre);
            }
        }
        y += h + 12 * px;
    };
    panel(K::Icon::Cart, buyTitle, buying, buys, buyShown, false);
    panel(K::Icon::Tag, sellTitle, selling, sells, sellShown, true);
}

std::vector<std::string> MinerGUI::marketSortHitsForCheck(bool byRecent) {
    Gdiplus::Bitmap page(PLANNER_WIDTH, PLANNER_HEIGHT);
    Gdiplus::Graphics g(&page);
    prepareGraphics(g);
    marketByRecent_ = byRecent;
    planHits_.clear();
    paintMarketColumn(g, PLANNER_WIDTH, PLANNER_HEIGHT, scaleF(244), scaleF(96));
    std::vector<std::string> values;
    for (const PlanHit& hit : planHits_) {
        if (hit.kind == 9) values.push_back(hit.value);
    }
    return values;
}

}  // namespace SCMiner
