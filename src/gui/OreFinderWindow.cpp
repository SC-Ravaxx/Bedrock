// The Ore Finder window: making, placing and toggling it, its messages,
// the presets from a note, the gem menu, the Aaron Halo card and menu and
// the market column. The page itself is painted by OreFinderPaint.cpp.
#include "GuiInternal.h"

namespace SCMiner {

#define TIMER_PLAN_PULSE   11   // the Ore Finder's best-paid ore, blinking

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
    keepPlanPulse();
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
}

// The red row's beat, the reader's 600 ms: only while the Ore Finder is open
// and there are prices to have picked the ore by. A picture holds it still
// (setPlanPulseForShot).
void MinerGUI::keepPlanPulse() {
    if (!planner_) return;
    if (plannerVisible_ && uexEnabled_ && uexPrices_ && !uexPrices_->empty() && !headless_) {
        SetTimer(planner_, TIMER_PLAN_PULSE, 600, nullptr);
    } else {
        KillTimer(planner_, TIMER_PLAN_PULSE);
        planPulse_ = false;
    }
}

void MinerGUI::setPlanPulseForShot(bool on) {
    planPulse_ = on;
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
    {"Aberdeen", true, L"Pembroke suit"},
    {"Arial", true, L"Pembroke suit"},
    {"Pyro I", true, L"Pembroke suit"},
    {"Pyro VI (Terminus)", false, L"Novikov suit"},
};

}  // namespace

MinerGUI::SuitWords MinerGUI::suitWordsAt(const std::string& place) {
    for (const SurfaceSuit& s : SURFACE_SUITS) {
        if (_stricmp(s.place, place.c_str()) != 0) continue;
        SuitWords words;
        words.row = std::wstring(s.hot ? L"Hot" : L"Cold") + L" - " + s.suit;
        words.state = s.hot ? L"HOT SURFACE" : L"COLD SURFACE";
        words.rest = std::wstring(L" - ") + s.suit;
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
    if (g_guiInstance) return g_guiInstance->handlePlannerMessage(hwnd, uMsg, wParam, lParam);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

bool MinerGUI::createPlanner() {
    if (planner_) return true;
    RECT desired = {0, 0, scale(PLANNER_WIDTH), scale(PLANNER_HEIGHT)};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    AdjustWindowRectExForDpi(&desired, style, FALSE, 0, dpi_);
    // Owned by the main window: it stays in front of it and minimises with it
    planner_ = CreateWindowExW(0, L"SCMinerPlanner", L"Bedrock \u00B7 Ore Finder",
                               style, CW_USEDEFAULT, CW_USEDEFAULT,
                               desired.right - desired.left, desired.bottom - desired.top,
                               hwnd_, nullptr, hInstance_, nullptr);
    if (!planner_) {
        std::cerr << "[GUI] planner window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(planner_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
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
    RECT main, mine;
    GetWindowRect(hwnd_, &main);
    GetWindowRect(planner_, &mine);
    const int w = mine.right - mine.left, h = mine.bottom - mine.top;
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfo(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    int x = main.left - w - scale(8);
    if (x < mi.rcWork.left) x = main.right + scale(8);
    if (x + w > mi.rcWork.right) x = (std::max)((int)mi.rcWork.left, (int)mi.rcWork.right - w);
    int y = main.top;
    if (y + h > mi.rcWork.bottom) y = (std::max)((int)mi.rcWork.top, (int)mi.rcWork.bottom - h);
    SetWindowPos(planner_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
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
        plannerScroll_ = 0;
        // the list of places on where the player is, if they have moved on
        // since it last was
        if (plannerByPlace_ && presetPlannerPlaces()) settlePlannerPlace();
        placePlanner();
        ShowWindow(planner_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
        InvalidateRect(planner_, nullptr, TRUE);
    } else {
        ShowWindow(planner_, SW_HIDE);
    }
    keepPlanPulse();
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
            // The wheel walks the list of places (or of ores, for a place)
            // when it is longer than its card; the painting keeps it in
            // range. Not under the UEX card, nor on the market tab.
            if (uexCard_.step) return 0;
            const int notches = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
            // ...and over the list of places on the left, that one: three
            // rows a notch, as Windows scrolls a list
            POINT at = {(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)};
            ScreenToClient(hwnd, &at);
            if (plannerByPlace_ && plannerPlaceList_.Contains((float)at.x, (float)at.y)) {
                plannerPlaceScroll_ = (std::max)(0, plannerPlaceScroll_ - 3 * notches);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (plannerUex_) return 0;
            plannerScroll_ = (std::max)(0, plannerScroll_ - notches);
            InvalidateRect(hwnd, nullptr, TRUE);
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
                    plannerMineral_ = hit.kind == 11 ? "ROC deposits" : "Hand minables";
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
            // Nothing in this window is typed into, so the app's keys mean
            // here what they mean in the main window
            switch (wParam) {
                case VK_ESCAPE:
                case 'F':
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
                case 'O':
                    toggleOverlayMode();
                    return 0;
                case 'B':
                    toggleCrafting();
                    return 0;
                case 'R':
                    toggleRefinery();
                    return 0;
                case 'N':
                    toggleNotes();
                    return 0;
                case VK_F1:
                    showKeys(!keysOpen_);
                    if (hwnd_) SetForegroundWindow(hwnd_);
                    return 0;
                default:
                    break;
            }
            break;
        case WM_TIMER:
            if (wParam == TIMER_PLAN_PULSE) {
                planPulse_ = !planPulse_;
                // the row alone: nothing else in the window moves
                if (planBlinkRow_.Width > 0) {
                    RECT row = {(LONG)planBlinkRow_.X - 3, (LONG)planBlinkRow_.Y - 3,
                                (LONG)(planBlinkRow_.X + planBlinkRow_.Width) + 3,
                                (LONG)(planBlinkRow_.Y + planBlinkRow_.Height) + 3};
                    InvalidateRect(hwnd, &row, FALSE);
                }
                return 0;
            }
            break;
        case WM_CLOSE:
            plannerVisible_ = false;
            railRepaint();
            ShowWindow(hwnd, SW_HIDE);
            keepPlanPulse();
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

    const auto placesWord = [](int n) { return std::to_wstring(n) + (n == 1 ? L" place" : L" places"); };
    struct Entry { std::wstring label, count; std::string value; };
    std::vector<Entry> entries;
    if (!plannerUex_) {
        int all = 0;
        for (const OreLocation& o : bestOfFamily(family)) {
            if (plannerSystem_ == "ALL" || _stricmp(o.system, plannerSystem_.c_str()) == 0) all++;
        }
        entries.push_back({L"All", placesWord(all), ""});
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
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font fieldFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font windowFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font noteFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::SolidBrush greenBrush(COL_GREEN);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
    Gdiplus::StringFormat oneLine;
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    float yy = y + scaleF(12);
    if (draw) g.DrawString(L"GETTING THERE", -1, &labelFont, Gdiplus::PointF(x, yy), &faintBrush);
    yy += scaleF(20);
    // From and to, each a field that drops the list of places
    const float gap = scaleF(10);
    const float fieldW = (width - gap) / 2;
    const float fieldH = scaleF(26);
    if (draw) {
        g.DrawString(L"FROM", -1, &labelFont, Gdiplus::PointF(x, yy), &faintBrush);
        g.DrawString(L"TO", -1, &labelFont, Gdiplus::PointF(x + fieldW + gap, yy), &faintBrush);
    }
    yy += scaleF(15);
    for (int side = 1; draw && side <= 2; side++) {
        const Gdiplus::RectF field(side == 1 ? x : x + fieldW + gap, yy, fieldW, fieldH);
        const bool open = haloMenu_ == side;
        mainscanField(g, field, scaleF(1.0f), isHot(hoverPlan_, field), open,
                      !(side == 1 ? haloFrom_ : haloTo_).empty());
        float tx = field.X + scaleF(10);
        // the destination plotted in the star map: a green dot before it
        if (side == 2 && plan.plotted) {
            Gdiplus::SolidBrush dot(COL_GREEN);
            g.FillEllipse(&dot, tx, field.Y + fieldH / 2 - scaleF(3.5f), scaleF(7), scaleF(7));
            tx += scaleF(14);
        }
        const std::wstring name = toW(side == 1 ? plan.from : plan.to);
        g.DrawString(name.c_str(), -1, &fieldFont, Gdiplus::RectF(tx, field.Y, field.GetRight() - scaleF(30) - tx, fieldH),
                     &oneLine, &textBrush);
        planHits_.push_back({field, 15, side == 1 ? "from" : "to"});
        if (open) haloMenuAnchor_ = Gdiplus::RectF(x, field.Y, width, fieldH);
    }
    yy += fieldH + scaleF(8);

    // The bands the route reaches, the one to go for marked
    const HaloPass* best = bestHaloPass(plan.passes);
    const float rowH = scaleF(23);
    if (best) {
        const float tx = x + scaleF(8), tw = width - scaleF(16);
        const float exitX = tx + scaleF(56), noteX = tx + scaleF(132);
        if (draw) {
            g.DrawString(L"BAND", -1, &labelFont, Gdiplus::PointF(tx, yy), &faintBrush);
            g.DrawString(L"EXIT AT", -1, &labelFont, Gdiplus::PointF(exitX, yy), &faintBrush);
            g.DrawString(L"WINDOW", -1, &labelFont, Gdiplus::RectF(tx, yy, tw, scaleF(14)), &rightAlign, &faintBrush);
        }
        yy += scaleF(18);
        for (const HaloPass& pass : plan.passes) {
            if (draw) {
                const bool marked = &pass == best;
                if (marked) {
                    fillRoundRect(g, Gdiplus::RectF(x, yy - scaleF(2), width, rowH), scaleF(R_CONTROL), tint(COL_GREEN, 34));
                    fillRoundRect(g, Gdiplus::RectF(x, yy - scaleF(2), scaleF(3), rowH), scaleF(1.5f), COL_GREEN);
                }
                // all on one baseline, the figures' capitals in the middle of the row
                const float baseline = yy - scaleF(2) + rowH / 2 + scaleF(4.5f);
                const std::wstring number = std::to_wstring(pass.band);
                g.DrawString(number.c_str(), -1, &figureFont,
                             Gdiplus::PointF(tx + scaleF(2), std::round(baseline - fontAscent(figureFont))), &textBrush);
                const std::wstring exit = toW(gigametres(pass.exitKm * 1000));
                g.DrawString(exit.c_str(), -1, &figureFont,
                             Gdiplus::PointF(exitX, std::round(baseline - fontAscent(figureFont))),
                             marked ? &accentBrush : &textBrush);
                const wchar_t* note = pass.band == HALO_DENSEST_BAND ? L"densest"
                                      : pass.band == HALO_SPARSE_BAND ? L"sparse"
                                                                      : L"";
                g.DrawString(note, -1, &noteFont, Gdiplus::PointF(noteX, std::round(baseline - fontAscent(noteFont))),
                             marked && pass.band == HALO_DENSEST_BAND ? &greenBrush : &faintBrush);
                wchar_t window[48];
                std::swprintf(window, 48, L"%.1f \u2013 %.1f", pass.enterKm / 1e6, pass.leaveKm / 1e6);
                g.DrawString(window, -1, &windowFont,
                             Gdiplus::RectF(tx, std::round(baseline - fontAscent(windowFont)), tw, rowH), &rightAlign,
                             &dimBrush);
            }
            yy += rowH;
        }
    }

    // ...and what to do with them
    if (best) {
        const std::wstring foot = L"Plot " + toW(plan.to) + L", then leave quantum travel at the distance left.";
        yy += scaleF(8);
        Gdiplus::RectF footH;
        g.MeasureString(foot.c_str(), -1, &noteFont, Gdiplus::RectF(0, 0, width, scaleF(200)), nullptr, &footH);
        if (draw) {
            g.DrawString(foot.c_str(), -1, &noteFont, Gdiplus::RectF(x, yy, width, footH.Height + scaleF(2)), nullptr,
                         &faintBrush);
        }
        yy += footH.Height + scaleF(4);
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

// A listing's unit as its player wrote it, SCU written the usual way
static std::wstring unitWord(const std::string& unit) {
    if (unit.empty()) return L"unit";
    std::string lower = unit;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (lower == "scu") return L"SCU";
    if (lower == "cscu") return L"cSCU";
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
    return L"UEX market: Player buying " + toW(bestPart->ore) + L" (quality " + std::to_wstring(bestPart->quality) +
           L") at " + formatNumber((int)(std::min)(bestBuyer->price, 2.0e9)) + L" aUEC per " +
           unitWord(bestBuyer->unit);
}

// The UEX tab's column: what players buy the ore for - the dearest first, as
// the one to sell to - and what they sell it for, the cheapest first; each
// with its quality in its rarity's colour, where and who. A listing opens
// its page on uexcorp.space, where writing to the player starts: the API has
// no way to begin a conversation.
void MinerGUI::paintMarketColumn(Gdiplus::Graphics& g, int cw, int ch, float cardX, float top) {
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font titleFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font priceFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font qualityFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    const float M = (float)scale(MARGIN);
    const float pad = scaleF(14);
    const float rx = cardX + pad;
    const float rw = (float)cw - M - pad - rx;
    const float cardW = (float)cw - M - cardX;
    const std::string ore = marketOre();
    const long long now = (long long)std::time(nullptr);

    // for the ground's families, a row of their gems to pick from
    float y = top - scaleF(6);
    if (plannerMineral_ == "ROC deposits" || plannerMineral_ == "Hand minables") {
        float gx = cardX;
        for (const std::string& gem : gemsOf(plannerMineral_ == "ROC deposits" ? MiningFamily::ROC : MiningFamily::FPS)) {
            Gdiplus::RectF measured;
            g.MeasureString(toW(gem).c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &measured);
            const float w = measured.Width + scaleF(14);
            if (gx + w > (float)cw - M) {
                gx = cardX;
                y += scaleF(24);
            }
            const Gdiplus::RectF chip(gx, y, w, scaleF(20));
            const bool on = gem == ore;
            drawButton(g, chip, toW(gem).c_str(), subFont, on ? ButtonKind::Selected : ButtonKind::Secondary,
                       isHot(hoverPlan_, chip), scaleF(R_CONTROL));
            planHits_.push_back({chip, 8, gem});
            gx += w + scaleF(6);
        }
        y += scaleF(30);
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
    const float rowH = scaleF(38);
    const float headH = scaleF(34);
    const float footH = scaleF(30);
    const float room = (float)ch - scaleF(64) - y;

    std::wstring oreUpper = toW(ore);
    std::transform(oreUpper.begin(), oreUpper.end(), oreUpper.begin(), ::towupper);
    // The heading and, on the right, how many and the order: on one line
    // where they fit, the count and the order on a line under the heading
    // where a long ore's name would run into them
    float sortW = 0;
    for (const wchar_t* way : {L"Newest", L"Price"}) {
        Gdiplus::RectF wayW;
        g.MeasureString(way, -1, &subFont, Gdiplus::PointF(0, 0), &wayW);
        sortW += wayW.Width + scaleF(8);
    }
    auto countOf = [](const std::vector<const UexListing*>& rows) {
        std::wstring count = rows.empty() ? L"" : std::to_wstring(rows.size()) + (rows.size() == 1 ? L" listing" : L" listings");
        if (!count.empty()) count += L"  \u00B7  sort:";
        return count;
    };
    auto headTwoLines = [&](const wchar_t* label, const std::vector<const UexListing*>& rows) {
        Gdiplus::RectF labelW;
        g.MeasureString(label, -1, &smallFont, Gdiplus::PointF(0, 0), &labelW);
        const std::wstring count = countOf(rows);
        const float countW = count.empty() ? 0.0f : lineWidth(g, count, subFont);
        return labelW.Width + scaleF(3) + lineWidth(g, oreUpper, smallFont) + scaleF(8) + countW + sortW > rw;
    };
    const float headMore = scaleF(16);   // the count and the order, on a line of their own
    const wchar_t* buyLabel = L"PLAYERS BUYING  \u00B7";
    const wchar_t* sellLabel = L"PLAYERS SELLING  \u00B7";
    const float buyHeadH = headH + (headTwoLines(buyLabel, buying) ? headMore : 0.0f);
    const float sellHeadH = headH + (headTwoLines(sellLabel, selling) ? headMore : 0.0f);
    // A listing's title beside its price, on more lines where it is longer
    // than that (three at most: the rest of a longer one is cut). The room
    // is what Windows leaves it, the quality and the price as wide as GDI+
    // lays them out, so a shot breaks a title where Windows does.
    struct TitlePlace {
        float x = 0, room = 0, more = 0;
        std::wstring lines;   // the title broken into lines, as many as hold it
        std::wstring rest;    // the third line and what follows it, on the third and cut
    };
    Gdiplus::RectF oneTitle, twoTitles;
    g.MeasureString(L"Ag", -1, &titleFont, Gdiplus::PointF(0, 0), &oneTitle);
    g.MeasureString(L"Ag\nAg", -1, &titleFont, Gdiplus::RectF(0, 0, 100000.0f, 100000.0f), &twoTitles);
    const float titleStep = (std::max)(1.0f, twoTitles.Height - oneTitle.Height);   // a line, to the next
    auto titlePlace = [&](const UexListing& listing) {
        TitlePlace at;
        const std::wstring price = formatNumber((int)(std::min)(listing.price, 2.0e9));
        const std::wstring unit = L" aUEC / " + unitWord(listing.unit);
        at.x = rx;
        if (listing.quality > 0) at.x += lineWidth(g, L"Q" + std::to_wstring(listing.quality), qualityFont) + scaleF(4);
        at.room = rx + rw - lineWidth(g, unit, subFont) - lineWidth(g, price, priceFont) - scaleF(10) - at.x;
        const Fitted fitted = fitLines(g, toW(listing.title), titleFont, at.room);
        if (fitted.more <= 0) return at;
        std::vector<std::wstring> lines;
        for (size_t from = 0;;) {
            const size_t end = fitted.text.find(L'\n', from);
            lines.push_back(fitted.text.substr(from, end == std::wstring::npos ? std::wstring::npos : end - from));
            if (end == std::wstring::npos) break;
            from = end + 1;
        }
        if (lines.size() <= 3) {
            at.lines = fitted.text;
            at.more = fitted.more;
        } else {
            at.lines = lines[0] + L"\n" + lines[1];
            for (size_t k = 2; k < lines.size(); k++) at.rest += (k > 2 ? L" " : L"") + lines[k];
            at.more = titleStep * 2.0f;
        }
        return at;
    };
    auto rowsOnly = [&](const std::vector<const UexListing*>& rows, int shown) {
        float h = 0;
        for (int i = 0; i < shown && i < (int)rows.size(); i++) h += rowH + titlePlace(*rows[(size_t)i]).more;
        return h;
    };
    auto rowsHeight = [&](const std::vector<const UexListing*>& rows, int shown) {
        return rows.empty() || shown == 0 ? scaleF(24) : rowsOnly(rows, shown);
    };
    // the hint under the last card: in the card's padding as well, and on
    // two lines where even that is too narrow
    const std::wstring hint = L"Click a listing to open it on uexcorp.space and message the player";
    const float hintLeft = cardX + scaleF(6);
    const Fitted hintLines = fitLines(g, hint, subFont, rx + rw - hintLeft);
    const float lastFootH = footH + hintLines.more;
    // the two cards share what room there is, the buyers first: they are
    // who the miner sells to
    const float rowsRoom = room - buyHeadH - sellHeadH - lastFootH - scaleF(20);
    const int fits = (std::max)(1, (int)(rowsRoom / rowH));
    int buyShown = (int)(std::min)(buying.size(), (size_t)(std::max)(1, fits - (std::min)((int)selling.size(), fits / 2)));
    int sellShown = (int)(std::min)(selling.size(), (size_t)(std::max)(0, fits - buyShown));
    // ...a row fewer where long titles take second lines, the sellers first
    while (buyShown + sellShown > 1 && rowsOnly(buying, buyShown) + rowsOnly(selling, sellShown) > rowsRoom) {
        if (sellShown > 0 && sellShown >= buyShown) sellShown--;
        else if (buyShown > 1) buyShown--;
        else sellShown--;
    }

    auto card = [&](const wchar_t* label, const std::vector<const UexListing*>& rows, int shown, bool last) {
        const float cardHeadH = last ? sellHeadH : buyHeadH;
        const bool twoLineHead = cardHeadH > headH;
        const float rowsH = rowsHeight(rows, shown);
        const float h = cardHeadH + rowsH + (last ? lastFootH : scaleF(8));
        const Gdiplus::RectF box(cardX, y, cardW, h);
        fillRoundRect(g, box, scaleF(R_CARD), COL_CARD);
        cardLight(g, box, scaleF(R_CARD), scaleF(44));
        cardEdge(g, box, scaleF(R_CARD));
        float ry = y + scaleF(10);
        g.DrawString(label, -1, &smallFont, Gdiplus::PointF(rx, ry), &faintBrush);
        {
            Gdiplus::RectF measured;
            g.MeasureString(label, -1, &smallFont, Gdiplus::PointF(0, 0), &measured);
            g.DrawString(oreUpper.c_str(), -1, &smallFont, Gdiplus::PointF(rx + measured.Width + scaleF(3), ry), &textBrush);
        }
        const float sortY = twoLineHead ? ry + headMore : ry;
        // the order, on the right: the one in use bright, the other a link
        float sortLeft = rx + rw;
        for (const wchar_t* way : {L"Newest", L"Price"}) {
            const bool on = (way == std::wstring(L"Newest")) == marketByRecent_;
            Gdiplus::RectF wayW;
            g.MeasureString(way, -1, &subFont, Gdiplus::PointF(0, 0), &wayW);
            sortLeft -= wayW.Width;
            const Gdiplus::RectF hit(sortLeft - scaleF(3), sortY - scaleF(2), wayW.Width + scaleF(6), scaleF(18));
            Gdiplus::SolidBrush wayBrush(on ? COL_TEXT : (isHot(hoverPlan_, hit) ? COL_ACCENT_HI : COL_ACCENT));
            g.DrawString(way, -1, &subFont, Gdiplus::PointF(sortLeft, sortY + scaleF(1)), &wayBrush);
            if (!on) planHits_.push_back({hit, 9, MinerGUI::fromW(way)});
            sortLeft -= scaleF(8);
        }
        const std::wstring count = countOf(rows);
        g.DrawString(count.c_str(), -1, &subFont, Gdiplus::RectF(rx, sortY + scaleF(1), sortLeft - rx, scaleF(15)),
                     &rightAlign, &faintBrush);
        ry += scaleF(24) + (twoLineHead ? headMore : 0.0f);
        if (rows.empty()) {
            std::wstring none;
            if (!uexEnabled_) none = L"";
            else if (entry == uexMarket_.end()) none = L"Loading listings from uexcorp.space\u2026";
            else if (!entry->second.listings) none = L"Listings could not be loaded from uexcorp.space (" + toW(entry->second.note) + L")";
            else none = L"No open listings";
            g.DrawString(none.c_str(), -1, &subFont, Gdiplus::PointF(rx, ry + scaleF(2)), &dimBrush);
        }
        for (int i = 0; i < shown && i < (int)rows.size(); i++) {
            const UexListing& listing = *rows[(size_t)i];
            const TitlePlace at = titlePlace(listing);
            const float thisH = rowH + at.more;
            const Gdiplus::RectF band(rx - scaleF(8), ry - scaleF(3), rw + scaleF(16), thisH - scaleF(2));
            const bool hot = isHot(hoverPlan_, band);
            if (hot) fillRoundRect(g, band, scaleF(R_CONTROL), COL_HOVER);
            // a listing the player is talking about opens at their thread; one they
            // are not, at the listing, where a conversation starts - logged in by
            // the browser's cookie
            const bool talking = uexThreads_ && uexThreads_->hasThread(listing.id);
            const std::string thread = talking ? uexThreads_->threadUrl(listing.id) : std::string();
            planHits_.push_back({band, 7, thread.empty() ? listing.url() : thread});
            // the price and its unit, as the player wrote them
            const std::wstring price = formatNumber((int)(std::min)(listing.price, 2.0e9));
            const std::wstring unit = L" aUEC / " + unitWord(listing.unit);
            Gdiplus::RectF priceW, unitW;
            g.MeasureString(price.c_str(), -1, &priceFont, Gdiplus::PointF(0, 0), &priceW);
            g.MeasureString(unit.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &unitW);
            const float unitX = rx + rw - unitW.Width;
            g.DrawString(unit.c_str(), -1, &subFont, Gdiplus::PointF(unitX, ry + scaleF(3)), &dimBrush);
            g.DrawString(price.c_str(), -1, &priceFont, Gdiplus::PointF(unitX - priceW.Width, ry), &textBrush);
            // the quality, in its rarity's colour, before the title
            if (listing.quality > 0) {
                const std::wstring q = L"Q" + std::to_wstring(listing.quality);
                Gdiplus::SolidBrush qualityBrush(qualityColor(listing.quality));
                g.DrawString(q.c_str(), -1, &qualityFont, Gdiplus::PointF(rx, ry + scaleF(1)), &qualityBrush);
            }
            if (!at.lines.empty()) {
                // on lines of their own, broken between words; past three,
                // the third ends in dots
                Gdiplus::StringFormat lines;
                lines.SetTrimming(Gdiplus::StringTrimmingNone);
                const float linesH = at.rest.empty() ? oneTitle.Height + at.more : oneTitle.Height + titleStep;
                g.DrawString(at.lines.c_str(), -1, &titleFont, Gdiplus::RectF(at.x, ry, at.room, linesH + scaleF(1)),
                             &lines, hot ? &accentBrush : &textBrush);
                if (!at.rest.empty()) {
                    g.DrawString(at.rest.c_str(), -1, &titleFont,
                                 Gdiplus::RectF(at.x, ry + titleStep * 2.0f, at.room, oneTitle.Height + scaleF(1)),
                                 &oneLine, hot ? &accentBrush : &textBrush);
                }
            } else {
                g.DrawString(toW(listing.title).c_str(), -1, &titleFont, Gdiplus::RectF(at.x, ry, at.room, scaleF(18)),
                             &oneLine, hot ? &accentBrush : &textBrush);
            }
            const float subY = ry + scaleF(18) + at.more;
            // where, who, and how long it stands - and the player's own
            // conversation about it, where there is one
            std::wstring sub = toW(listing.user);
            if (!listing.location.empty()) sub = toW(listing.location) + L"  \u00B7  " + sub;
            // how lately its player touched it: UEX approves a listing anew
            // on every edit or renewal, and lets it lapse 60 days after
            if (listing.renewed > 0) {
                sub += (listing.renewed - listing.added > 86400 ? L"  \u00B7  renewed " : L"  \u00B7  posted ") +
                       reportAge(listing.renewed, now);
            }
            float subX = rx;
            if (talking) {
                const wchar_t* mine = L"Your conversation  \u00B7  ";
                Gdiplus::RectF mineW;
                g.MeasureString(mine, -1, &subFont, Gdiplus::PointF(0, 0), &mineW);
                g.DrawString(mine, -1, &subFont, Gdiplus::PointF(rx, subY), &accentBrush);
                subX += mineW.Width;
            }
            g.DrawString(sub.c_str(), -1, &subFont, Gdiplus::RectF(subX, subY, rx + rw - subX, scaleF(15)), &oneLine,
                         &dimBrush);
            ry += thisH;
        }
        if (last) {
            Gdiplus::StringFormat hintFormat;
            hintFormat.SetAlignment(Gdiplus::StringAlignmentFar);
            hintFormat.SetTrimming(Gdiplus::StringTrimmingNone);
            g.DrawString(hintLines.text.c_str(), -1, &subFont,
                         Gdiplus::RectF(hintLeft, y + h - scaleF(22) - hintLines.more, rx + rw - hintLeft,
                                        scaleF(15) + hintLines.more),
                         &hintFormat, &faintBrush);
        }
        y += h + scaleF(10);
    };
    card(buyLabel, buying, buyShown, false);
    card(sellLabel, selling, sellShown, true);
}

}  // namespace SCMiner
