// The grind planner: the sets of missions behind a rank, the warning,
// making and placing the window, the rank menu and the window's messages.
// The planner's list is GrindList.cpp.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

namespace {

static const char* const CRAFT_SYSTEM_KEYS[] = {"", "Stanton", "Pyro", "Nyx"};

}  // namespace

void MinerGUI::paintGrindTo(HDC hdc) {
    if (grind_) paintGrind(hdc);
}

void MinerGUI::grindOpenOnlyForShot(bool on) {
    grindOpenOnly_ = on;
    grindScroll_ = 0;
    grindOpen_ = -1;
    if (grind_) InvalidateRect(grind_, nullptr, TRUE);
}

void MinerGUI::grindFromForShot(const std::vector<std::string>& outfits, bool open) {
    grindFactions_ = outfits;
    grindFactionPick_ = open;
    grindScroll_ = 0;
    grindOpen_ = -1;
    if (grind_) InvalidateRect(grind_, nullptr, TRUE);
}

// The set a run of CRAFT_POOL_ITEMS is, by the blueprints it names - the
// same key poolGroups() gathers the contracts by. -1 when no contract row has
// that pool as its own.
static int groupOfRun(int first, int count) {
    static const std::map<std::string, int> index = [] {
        std::map<std::string, int> out;
        const auto& groups = poolGroups();
        for (int gi = 0; gi < (int)groups.size(); gi++) {
            const CraftSource& src = CRAFT_SOURCES[groups[gi].front()];
            std::string key;
            for (int k = 0; k < src.poolCount; k++) {
                key += CRAFT_POOL_ITEMS[src.poolFirst + k];
                key += '\n';
            }
            out.emplace(key, gi);
        }
        return out;
    }();
    std::string key;
    for (int k = 0; k < count && first + k < CRAFT_POOL_ITEM_COUNT; k++) {
        key += CRAFT_POOL_ITEMS[first + k];
        key += '\n';
    }
    const auto at = index.find(key);
    return at == index.end() ? -1 : at->second;
}

// Where the player actually is, out of the line Game.log writes - "Pyro -
// Monox", "Nyx - open space", or the bare system.
//
// NOT the system filter. That follows the log too, but a system button
// pressed by hand holds it until the log names a DIFFERENT system, so the
// two come apart the moment somebody looks at another system's ores and
// then flies on. The planner shows the contracts where the player is, and
// the log is what knows.
int MinerGUI::systemIAmIn() const {
    std::wstring line = placeLine_;
    const size_t dash = line.find(L" - ");
    if (dash != std::wstring::npos) line.resize(dash);
    for (int i = 1; i <= 3; i++) {
        if (!line.empty() && _wcsicmp(line.c_str(), CRAFT_SYSTEM_NAMES[i]) == 0) return i;
    }
    // No place line at all - the filter is the next best thing the app knows
    for (int i = 1; i <= 3; i++) {
        if (_stricmp(currentSystem_.c_str(), CRAFT_SYSTEM_KEYS[i]) == 0) return i;
    }
    return 0;
}

// Which system the planner is showing. Left alone it follows the game log -
// the contracts where the player is, at the top, are the point of the
// window - and a chip overrides it until it is put back.
unsigned MinerGUI::grindMask() const {
    if (grindSystem_ >= 1 && grindSystem_ <= 3) return 1u << (grindSystem_ - 1);
    if (grindSystem_ == 4) return 1 | 2 | 4;
    const int here = systemIAmIn();
    if (here) return 1u << (here - 1);
    return 1 | 2 | 4;   // nothing known: everywhere, rather than nothing
}

// FROM's test for one contract. A list held to a card's set keeps all of
// that set's missions, whatever is picked.
bool MinerGUI::grindFromHas(int source) const {
    if (grindFactions_.empty() || grindGroup_ >= 0) return true;
    if (source < 0 || source >= CRAFT_SOURCE_COUNT) return false;
    return std::find(grindFactions_.begin(), grindFactions_.end(), CRAFT_SOURCES[source].faction) !=
           grindFactions_.end();
}

std::vector<MinerGUI::GrindSet> MinerGUI::grindSets(bool filtered, bool byOutfit) const {
    const unsigned want = grindMask();
    // What the finder holds, as words (searchWords)
    const std::vector<std::wstring> words =
        filtered ? searchWords(Chars::toWide(grindQuery_.text())) : std::vector<std::wstring>();
    const int onlyGroup = filtered ? grindGroup_ : -1;
    // FROM: a set stays when a picked outfit feeds it, and only that
    // outfit's missions count - its ladder, where it runs, the sets they
    // also pay into
    const bool byFrom = filtered && byOutfit && onlyGroup < 0 && !grindFactions_.empty();
    std::vector<GrindSet> out;
    std::vector<int> fromPicked;
    for (int gi = 0; gi < (int)poolGroups().size(); gi++) {
        if (onlyGroup >= 0 && gi != onlyGroup) continue;
        if (byFrom) {
            fromPicked.clear();
            for (int i : poolGroups()[gi]) {
                if (grindFromHas(i)) fromPicked.push_back(i);
            }
            if (fromPicked.empty()) continue;
        }
        const std::vector<int>& group = byFrom ? fromPicked : poolGroups()[gi];
        GrindSet set = {};
        set.group = gi;
        set.best = group.front();
        set.missions = (int)group.size();
        set.poolFirst = CRAFT_SOURCES[group.front()].poolFirst;
        set.poolCount = CRAFT_SOURCES[group.front()].poolCount;
        if (!set.poolCount) continue;

        // What is still missing out of the pool
        for (int k = 0; k < set.poolCount; k++) {
            const std::vector<int>* named = blueprintsNamed(CRAFT_POOL_ITEMS[set.poolFirst + k]);
            bool have = false;
            if (named) {
                for (int b : *named) have = have || isOwned(b);
            }
            if (!have) set.missing++;
        }
        if (!set.missing) continue;

        for (int i : group) {
            const CraftSource& src = CRAFT_SOURCES[i];
            const unsigned where = craftSystemsOf(src);
            set.systems |= where;
            set.poolSize = (std::max)(set.poolSize, (int)src.poolSize);
            if (where & want) set.inSystem++;
        }
        // The missions that feed the set, one per name, the lowest standing
        // first: an outfit's ladder. Bit Zeros feeds its black box set with
        // seven contracts, one per rank, and the game offers a player the
        // rung at their standing, so a row headed by the lowest rung alone
        // names a contract the player is not being offered. Where the planner
        // is looking first; the whole ladder when nothing runs there, so the
        // row still says what the set is. Within a standing the intro rung
        // goes last: it is what the game offers a newcomer, not everyone at
        // that standing, and it is that standing's other rung a player sees.
        std::vector<int> rungs;
        // (held to one set, every rung of it, wherever it runs: the card it
        // was opened from may be one of the rungs in another system)
        for (int pass = onlyGroup >= 0 ? 1 : 0; pass < 2 && rungs.empty(); pass++) {
            for (int i : group) {
                const CraftSource& src = CRAFT_SOURCES[i];
                if (pass == 0 && !(craftSystemsOf(src) & want)) continue;
                const std::wstring title = contractTitle(src);
                bool seen = false;
                for (int r : rungs) seen = seen || contractTitle(CRAFT_SOURCES[r]) == title;
                if (!seen) rungs.push_back(i);
            }
        }
        std::stable_sort(rungs.begin(), rungs.end(), [](int a, int b) {
            const CraftSource& x = CRAFT_SOURCES[a];
            const CraftSource& y = CRAFT_SOURCES[b];
            const int ra = standingRank(x.standing), rb = standingRank(y.standing);
            if (ra != rb) return ra < rb;
            if (x.intro != y.intro) return !x.intro;
            if (rawTitle(x.title) != rawTitle(y.title)) return !rawTitle(x.title);
            return contractTitle(x) < contractTitle(y);
        });
        // Which of them the game offers the player, at their rank with the
        // outfit (see Reputation): "Open to me" keeps only the sets where
        // that is at least one
        if (ranksKnown_) {
            set.open = 0;
            for (int r : rungs) set.open += rungOpen(r) == 1 ? 1 : 0;
            if (filtered && grindOpenOnly_ && set.open == 0 && onlyGroup < 0) continue;
        }
        // The finder: every word typed has to be in a mission's name, in an
        // outfit's, or in the name of a blueprint the set hands out -
        // "woodland" finds the set behind "ADP Arms Woodland" (findInSet).
        // A mission it names leads its row, so the row reads as the contract
        // on the screen in game.
        set.lead = 0;
        bool named = false;
        if (!words.empty()) {
            const SetFind found = findInSet(rungs, set.poolFirst, set.poolCount, words);
            // the finder narrows the list; a set it was opened on stays
            if (onlyGroup < 0 && !found.kept) continue;
            if (found.lead > 0) set.lead = found.lead;
            named = found.named;
        }
        // Unless a mission was asked for by name, the row is headed by the
        // one the game offers the player at their rank: the highest rung
        // they are offered, an outfit's intro last - the one they see on
        // the board, where the lowest rung is long behind them
        if (!named && set.open > 0) {
            int pick = -1;
            for (int r = (int)rungs.size() - 1; r >= 0 && pick < 0; r--) {
                if (rungOpen(rungs[r]) == 1 && !CRAFT_SOURCES[rungs[r]].intro) pick = r;
            }
            for (int r = (int)rungs.size() - 1; r >= 0 && pick < 0; r--) {
                if (rungOpen(rungs[r]) == 1) pick = r;
            }
            if (pick >= 0) set.lead = pick;
        }
        set.rungs = rungs;
        set.best = rungs.empty() ? group.front() : rungs[set.lead];
        // The other sets these missions pay out of, and which missions do:
        // on Foxwell's Nyx ladder the Orange rung pays out of the coolers as
        // well, the Red rungs do not
        for (int i : group) {
            const CraftSource& src = CRAFT_SOURCES[i];
            for (int k = 0; k < src.otherCount; k++) {
                const CraftPoolRun& run = CRAFT_OTHER_POOLS[src.otherFirst + k];
                const int og = groupOfRun(run.first, run.count);
                if (og < 0 || og == gi) continue;
                GrindSet::Also* at = nullptr;
                for (auto& a : set.also) {
                    if (a.group == og) at = &a;
                }
                if (!at) {
                    set.also.push_back({og, {}});
                    at = &set.also.back();
                }
                const std::wstring title = contractTitle(src);
                if (std::find(at->by.begin(), at->by.end(), title) == at->by.end()) at->by.push_back(title);
            }
        }
        const CraftSource& best = CRAFT_SOURCES[set.best];
        set.chance = best.chance ? best.chance : 100;
        set.respawn = best.respawn;

        // One run per missing recipe, divided by the contract's own chance of
        // paying out at all. Nothing in the game files says whether a payout can
        // repeat a recipe the player owns (the crafting records have no
        // exclude-owned flag); in play it does not, the contract card says the
        // same, and two windows of one app must not disagree about one number.
        //
        // Only Rayari rolls at all: 35 contracts at 25 %, across three of the
        // 104 sets. The other 3,375 pay every time.
        set.runs = (double)set.missing * 100.0 / (double)set.chance;
        out.push_back(set);
    }
    // Where the player is, first - that is the window's promise - and within
    // that the set with the most to gain
    std::stable_sort(out.begin(), out.end(), [](const GrindSet& a, const GrindSet& b) {
        if ((a.inSystem > 0) != (b.inSystem > 0)) return a.inSystem > 0;
        if (a.missing != b.missing) return a.missing > b.missing;
        if (a.runs != b.runs) return a.runs < b.runs;
        return std::string(CRAFT_SOURCES[a.best].title) < CRAFT_SOURCES[b.best].title;
    });
    return out;
}

std::vector<int> MinerGUI::grindFinds(const std::wstring& typed) {
    const std::vector<std::wstring> words = searchWords(typed);
    std::vector<int> out;
    for (const std::vector<int>& group : poolGroups()) {
        if (group.empty()) continue;
        const CraftSource& first = CRAFT_SOURCES[group.front()];
        if (findInSet(group, first.poolFirst, first.poolCount, words).kept) out.push_back(group.front());
    }
    return out;
}

std::string MinerGUI::grindFromCheckForShot(const std::string& outfit) {
    const std::vector<std::string> before = grindFactions_;
    grindFactions_ = {outfit};
    const std::vector<GrindSet> sets = grindSets();
    // the sets it feeds, counted without FROM
    int feeds = 0;
    for (const auto& set : grindSets(true, false)) {
        bool fed = false;
        for (int i : poolGroups()[set.group]) fed = fed || outfit == CRAFT_SOURCES[i].faction;
        feeds += fed ? 1 : 0;
    }
    std::string wrong;
    if (sets.empty()) wrong = "no set left";
    else if ((int)sets.size() != feeds) {
        wrong = std::to_string(sets.size()) + " sets, it feeds " + std::to_string(feeds);
    }
    for (const auto& set : sets) {
        for (int r : set.rungs) {
            if (wrong.empty() && outfit != CRAFT_SOURCES[r].faction) {
                wrong = std::string("\"") + CRAFT_SOURCES[r].title + "\" of " + CRAFT_SOURCES[r].faction;
            }
        }
    }
    grindFactions_ = before;
    return wrong;
}

// Whether the notice has been read. Kept beside the player's things rather
// than beside the exe, so an update does not ask again.
static const char* const GRIND_NOTICE_FILE = "grind_notice.txt";

void MinerGUI::loadGrindWarned() {
    std::error_code ec;
    grindWarned_ = std::filesystem::exists(AppPaths::file(GRIND_NOTICE_FILE), ec);
}

// Over everything, until the button is pressed. Nothing else in the window
// answers a click meanwhile - see where grindHits_ is cleared - so it cannot
// be clicked past by accident.
void MinerGUI::drawGrindWarning(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font btnFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font unitFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);

    // what is behind is frosted by the caller before this is drawn

    const float wide = (std::min)(scaleF(560), (float)cw - scaleF(60));
    const float high = scaleF(228);
    Gdiplus::RectF card((cw - wide) / 2.0f, (ch - high) / 2.5f, wide, high);
    glassSheet(g, card, scaleF(R_CARD), scaleF(18));

    const float left = card.X + scaleF(24);
    const float right = card.GetRight() - scaleF(24);
    float y = card.Y + scaleF(18);
    g.DrawString(tr(L"Before you start: your library"), -1, &markFont, Gdiplus::PointF(left - scaleF(2), y), &textBrush);
    y += scaleF(36);

    {
        const std::wstring blurb =
            tr(L"Bedrock determines owned blueprints from the game log, which only "
            L"covers a limited period. On a fresh installation it knows less "
            L"than you do, and this window may list blueprints already in your "
            L"inventory.\n\nMark the ones you own: open Blueprints and mark "
            L"them as owned. Each one added makes this list more accurate.");
        Gdiplus::RectF box(left - scaleF(2), y, right - left + scaleF(4), card.GetBottom() - scaleF(72) - y);
        g.DrawString(blurb.c_str(), -1, &textFont, box, nullptr, &dimBrush);
    }

    const float bw = scaleF(132);
    grindWarnHit_ = Gdiplus::RectF(right - bw, card.GetBottom() - scaleF(54), bw, scaleF(30));

    // How far the ticking has got, as a bar beside the button rather than a
    // sentence in the paragraph: the number the paragraph is asking the
    // player to raise, where it can be seen to be low
    {
        const int owned = ownedCount();
        const float barW = (std::min)(scaleF(220), grindWarnHit_.X - left - scaleF(24));
        const float midY = grindWarnHit_.Y + grindWarnHit_.Height / 2.0f;
        // The label, the count and the bar under them as one group, centred
        // on the button beside it: the words on one baseline just above the
        // button's middle, the bar as far below it
        const float base = std::floor(midY - scaleF(1) + 0.5f);
        g.DrawString(tr(L"IN YOUR LIBRARY"), -1, &headFont,
                     Gdiplus::PointF(left - scaleF(2), base - grindAscent(g, headFont)), &faintBrush);
        // the count set the way the planner sets its figures: the number
        // bold, what it is out of a size down beside it, ending over the
        // bar's end
        const std::wstring ownedText = formatNumber(owned);
        const std::wstring outOf = tr(L"of ") + formatNumber(CRAFT_BLUEPRINT_COUNT);
        Gdiplus::RectF ownedBox, outOfBox;
        g.MeasureString(ownedText.c_str(), -1, &numFont, Gdiplus::PointF(0, 0), &ownedBox);
        g.MeasureString(outOf.c_str(), -1, &unitFont, Gdiplus::PointF(0, 0), &outOfBox);
        const float barRight = left + barW + scaleF(2);
        g.DrawString(outOf.c_str(), -1, &unitFont,
                     Gdiplus::PointF(barRight - outOfBox.Width, base - grindAscent(g, unitFont)), &dimBrush);
        g.DrawString(ownedText.c_str(), -1, &numFont,
                     Gdiplus::PointF(barRight - outOfBox.Width + scaleF(1) - ownedBox.Width,
                                     base - grindAscent(g, numFont)),
                     &textBrush);
        const float barH = scaleF(4);
        const Gdiplus::RectF track(left, base + scaleF(6), barW, barH);
        fillRoundRect(g, track, barH / 2.0f, tint(COL_TEXT, 22));
        const float share = CRAFT_BLUEPRINT_COUNT > 0 ? (float)owned / (float)CRAFT_BLUEPRINT_COUNT : 0.0f;
        const float fillW = (std::min)(barW, (std::max)(barH, barW * share));
        fillRoundRect(g, Gdiplus::RectF(left, track.Y, fillW, barH), barH / 2.0f, COL_ACCENT);
    }

    // The one thing the notice is waiting for, so the one amber face on it
    drawButton(g, grindWarnHit_, tr(L"OK"), btnFont, ButtonKind::Primary, isHot(hoverGrind_, grindWarnHit_),
               scaleF(R_CONTROL));
    grindHits_.push_back({grindWarnHit_, 3, 0});
}

bool MinerGUI::createGrind() {
    if (grind_) return true;
    // no taller than the screen the main window is on (ToolWindows.cpp)
    const DWORD style = TOOL_STYLE | WS_CLIPCHILDREN;
    const SIZE size = toolWindowSize(style, GRIND_WIDTH, GRIND_HEIGHT, 0, workAreaOf(hwnd_));
    grind_ = CreateWindowExW(0, L"BedrockGrind", tr(L"Bedrock · Missions"),
                             style, CW_USEDEFAULT, CW_USEDEFAULT, size.cx, size.cy,
                             hwnd_, nullptr, hInstance_, nullptr);
    if (!grind_) {
        std::cerr << "[GUI] grind planner window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(grind_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    addToolPage(grind_, GRIND_WIDTH, GRIND_HEIGHT);
    placeGrind();
    return true;
}

void MinerGUI::placeGrind() {
    if (headless_) {
        SetWindowPos(grind_, HWND_BOTTOM, -32000, -30000, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        return;
    }
    // Beside the Blueprints window when that is up, since the two are read
    // together; beside the main window otherwise
    HWND anchor = (crafting_ && craftingVisible_) ? crafting_ : hwnd_;
    RECT host;
    GetWindowRect(anchor, &host);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfo(MonitorFromWindow(anchor, MONITOR_DEFAULTTONEAREST), &mi);
    const SIZE size = fittedToolSize(grind_, mi.rcWork);
    const int w = size.cx, h = size.cy;
    int x = host.right + scale(8);
    if (x + w > mi.rcWork.right) x = host.left - w - scale(8);
    if (x < mi.rcWork.left) x = (int)mi.rcWork.left;
    int y = host.top;
    if (y + h > mi.rcWork.bottom) y = (std::max)((int)mi.rcWork.top, (int)mi.rcWork.bottom - h);
    SetWindowPos(grind_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

void MinerGUI::toggleGrind() {
    if (!grind_ && !createGrind()) return;
    grindVisible_ = !grindVisible_;
    if (grindVisible_) {
        loadGrindWarned();
        grindScroll_ = 0;
        grindRankMenu_ = -1;
        placeGrind();
        if (!bringUpOverGame(grind_)) ShowWindow(grind_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
        InvalidateRect(grind_, nullptr, TRUE);
    } else {
        ShowWindow(grind_, SW_HIDE);
    }
    railRepaint();   // the rail shows it open or shut
}

void MinerGUI::grindWarningForShot(bool show) {
    grindWarned_ = !show;
    if (grind_) InvalidateRect(grind_, nullptr, TRUE);
}

void MinerGUI::grindRankMenuForShot(int source) {
    grindRankMenu_ = -1;
    if (source >= 0 && source < CRAFT_SOURCE_COUNT) {
        const CraftSource& src = CRAFT_SOURCES[source];
        if (src.repFaction >= 0 && src.repLadder >= 0) grindRankMenu_ = (src.repFaction << 8) | src.repLadder;
    }
    if (grind_) InvalidateRect(grind_, nullptr, TRUE);
}

void MinerGUI::openGrindForShot() {
    missionsTab_ = 1;
    toggleGrind();
    // The second row, not the first: a picture wants one folded row above the
    // open one, so both shapes are in it
    grindOpen_ = 1;
    if (grind_) InvalidateRect(grind_, nullptr, TRUE);
}

// The planner opened on a name: the finder filled in, the list narrowed to
// what it is true of, the first set unfolded so the ladder is in view. The
// Blueprints window sends a recipe's name this way - "which sets hand this
// out" - and a picture is taken of it with a word.
void MinerGUI::openGrindFor(const std::wstring& query) {
    missionsTab_ = 1;
    dbTyping_ = false;
    grindQuery_.set(Chars::fromWide(query));
    grindGroup_ = -1;
    // a question from outside: FROM would answer it for some outfits only
    grindFactions_.clear();
    grindFactionPick_ = false;
    grindTyping_ = false;
    grindScroll_ = 0;
    grindOpen_ = query.empty() ? -1 : 0;
    if (!grindVisible_) {
        toggleGrind();
    } else if (grind_) {
        SetForegroundWindow(grind_);
        InvalidateRect(grind_, nullptr, TRUE);
    }
}

void MinerGUI::grindSearchForShot(const std::wstring& query) {
    openGrindFor(query);
}

// The planner held to the one set a contract pays out of: the list is that
// set alone, the contract's own name in the finder so the row leads with it
// and the box says what the list is. A click into the box or Esc lets go.
void MinerGUI::openGrindForSet(int source) {
    if (source < 0 || source >= CRAFT_SOURCE_COUNT) return;
    int group = -1;
    const auto& groups = poolGroups();
    for (int gi = 0; gi < (int)groups.size() && group < 0; gi++) {
        for (int i : groups[gi]) {
            if (i == source) {
                group = gi;
                break;
            }
        }
    }
    openGrindFor(contractTitle(CRAFT_SOURCES[source]));
    grindGroup_ = group;
    if (grind_) InvalidateRect(grind_, nullptr, TRUE);
}

void MinerGUI::openGrindForGroup(int group, int source) {
    if (group < 0 || group >= (int)poolGroups().size()) return;
    openGrindFor(source >= 0 && source < CRAFT_SOURCE_COUNT ? contractTitle(CRAFT_SOURCES[source]) : std::wstring());
    grindGroup_ = group;
    if (grind_) InvalidateRect(grind_, nullptr, TRUE);
}

void MinerGUI::paintGrind(HDC hdc) {
    const PageView paged = pageView(grind_);
    const int cw = paged.width, ch = paged.pageH;
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        Gdiplus::SolidBrush bg(COL_BG);
        g.FillRectangle(&bg, 0, 0, cw, ch);
        grindHits_.clear();
        if (missionsTab_ == 0) {
            // the Database: every mission, nothing of the planner's over it
            frostGrind_.clear();
            paintMissionsDb(g, cw, ch);
        } else if (grindWarned_) {
            frostGrind_.clear();   // no glass up: its blur is not kept
            // Under the open rank list nothing of the page lights up
            const POINT hover = hoverGrind_;
            if (grindRankMenu_ >= 0 && grindRankList_.Contains((float)hover.x, (float)hover.y)) {
                hoverGrind_ = {-1, -1};
            }
            paintGrindList(g, cw, ch);
            hoverGrind_ = hover;
            paintGrindRankMenu(g, cw);
        } else {
            // The notice lies over the list as frosted glass. Nothing under
            // it lights up, and the blur comes out of the cache (frostGrind_)
            // while the page under it stays the same.
            Gdiplus::Bitmap base(cw, ch, PixelFormat32bppPARGB);
            const POINT hover = hoverGrind_;
            {
                Gdiplus::Graphics b(&base);
                prepareGraphics(b);
                b.FillRectangle(&bg, 0, 0, cw, ch);
                hoverGrind_ = {-1, -1};
                paintGrindList(b, cw, ch);
                hoverGrind_ = hover;
            }
            frostBackdrop(g, *frostOf(frostGrind_, base, cw, ch).blur, cw, ch);
            // Nothing under the notice may be clicked while it is up
            grindHits_.clear();
            grindRankMenu_ = -1;
            grindRankList_ = Gdiplus::RectF();
            drawGrindWarning(g, cw, ch);
        }
    }
    showPage(hdc, memDC, paged);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

// The ranks of one ladder, hung under its pill in the rank line: the one
// held lit, a click sets another - the same as the rank pills of an open
// set - and with a rank set by hand one more entry goes back to the logs.
// Drawn over the page; its entries are the last hits, from
// grindRankHitsFrom_ on, and the click handler asks them first.
void MinerGUI::paintGrindRankMenu(Gdiplus::Graphics& g, int cw) {
    grindRankHitsFrom_ = grindHits_.size();
    grindRankList_ = Gdiplus::RectF();
    if (grindRankMenu_ < 0) return;
    const int f = grindRankMenu_ >> 8, l = grindRankMenu_ & 0xff;
    if (f >= REP_FACTION_COUNT || l >= REP_LADDER_COUNT) {
        grindRankMenu_ = -1;
        return;
    }
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    const RepLadder& lad = REP_LADDERS[l];
    const Standing mine = standingOn(f, l);
    struct Entry { std::wstring label; int kind; int value; };
    std::vector<Entry> entries;
    for (int k = 0; k < lad.count; k++) {
        entries.push_back({toW(REP_RANKS[lad.first + k].name), 6, (f << 16) | (l << 8) | k});
    }
    if (mine.set) entries.push_back({tr(L"Reset to game logs"), 8, (f << 16) | (l << 8)});

    const float M = (float)scale(MARGIN);
    const float entryH = scaleF(22), pad = scaleF(4), gap = scaleF(5);
    float widest = 0;
    for (const auto& e : entries) {
        Gdiplus::RectF w;
        g.MeasureString(e.label.c_str(), -1, &textFont, Gdiplus::PointF(0, 0), &w);
        widest = (std::max)(widest, w.Width);
    }
    const float listW = (std::min)((float)cw - 2 * M, (std::max)(grindRankAnchor_.Width, widest + scaleF(28)));
    const float listH = entryH * (float)entries.size() + 2 * pad + (mine.set ? gap : 0.0f);
    const float lx = (std::max)(M, (std::min)(grindRankAnchor_.X, (float)cw - M - listW));
    const float ly = grindRankAnchor_.GetBottom() + scaleF(4);
    grindRankList_ = Gdiplus::RectF(lx, ly, listW, listH);
    dropShadow(g, grindRankList_, scaleF(R_CONTROL), scaleF(10));
    fillRoundRect(g, grindRankList_, scaleF(R_CONTROL), COL_CARD_HI);

    float ey = ly + pad;
    for (const auto& e : entries) {
        if (e.kind == 8) {
            hairline(g, lx + scaleF(8), ey + gap / 2.0f, lx + listW - scaleF(8));
            ey += gap;
        }
        const Gdiplus::RectF entry(lx + pad, ey, listW - 2 * pad, entryH);
        const bool held = e.kind == 6 && (e.value & 0xff) == mine.rank;
        const bool hot = isHot(hoverGrind_, entry);
        if (held) fillRoundRect(g, entry, scaleF(4), tint(COL_ACCENT, hot ? 62 : 44));
        else if (hot) fillRoundRect(g, entry, scaleF(4), COL_HOVER);
        g.DrawString(e.label.c_str(), -1, &textFont,
                     Gdiplus::RectF(entry.X + scaleF(8), entry.Y, entry.Width - scaleF(16), entry.Height), &oneLine,
                     held ? &accentBrush : (hot || e.kind == 6 ? &textBrush : &dimBrush));
        grindHits_.push_back({entry, e.kind, e.value});
        ey += entryH;
    }
}

LRESULT CALLBACK MinerGUI::GrindProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->toolMessage(hwnd, uMsg, wParam, lParam, &MinerGUI::handleGrindMessage);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

LRESULT MinerGUI::handleGrindMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintGrind(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE:
            trackHover(hwnd, hoverGrind_, lParam);
            return 0;
        case WM_MOUSELEAVE:
            clearHover(hwnd, hoverGrind_);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEWHEEL: {
            // The page first, where the window is shorter than it
            if (scrollPage(hwnd, GET_WHEEL_DELTA_WPARAM(wParam))) return 0;
            const int notches = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
            if (missionsTab_ == 0) dbScroll_ = (std::max)(0, dbScroll_ - notches);
            else grindScroll_ = (std::max)(0, grindScroll_ - notches);
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            const float px = (float)(short)LOWORD(lParam);
            const float py = (float)(short)HIWORD(lParam);
            // A click anywhere but in the finder gives the keys back to the
            // window's shortcuts; a click in it takes them
            const bool wasTyping = grindTyping_ || dbTyping_;
            grindTyping_ = false;
            dbTyping_ = false;
            // The rank list under a pill answers first: a rank in it is
            // set, and a click anywhere else shuts it and goes on to what
            // lies there
            const int menuWas = grindRankMenu_;
            if (grindRankMenu_ >= 0) {
                grindRankMenu_ = -1;
                if (grindRankList_.Contains(px, py)) {
                    for (size_t i = grindRankHitsFrom_; i < grindHits_.size(); i++) {
                        const auto& hit = grindHits_[i];
                        if (!hit.rect.Contains(px, py) || (hit.kind != 6 && hit.kind != 8)) continue;
                        if (rankSetCallback_) {
                            rankSetCallback_(hit.value >> 16, (hit.value >> 8) & 0xff,
                                             hit.kind == 8 ? -1 : hit.value & 0xff);
                        }
                        break;
                    }
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            for (const auto& hit : grindHits_) {
                if (!hit.rect.Contains(px, py)) continue;
                if (hit.kind >= 20) {
                    // the tabs, and the Database's own (MissionsDatabase.cpp)
                    missionsDbClick(hit);
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (hit.kind == 4) {
                    grindTyping_ = true;
                    // held to a card's set, the box showed that contract's
                    // name: a click into it is a new search, not an edit
                    if (grindGroup_ >= 0) {
                        grindGroup_ = -1;
                        grindQuery_.set({});
                        grindScroll_ = 0;
                        grindOpen_ = -1;
                    }
                } else if (hit.kind == 3) {
                    // Read. Written down so an update never asks again.
                    grindWarned_ = true;
                    std::ofstream out(AppPaths::file(GRIND_NOTICE_FILE), std::ios::trunc);
                    if (out.is_open()) out << "read\n";
                } else if (hit.kind == 1) {
                    grindSystem_ = hit.value;
                    grindScroll_ = 0;
                    grindOpen_ = -1;
                } else if (hit.kind == 2) {
                    grindOpen_ = (grindOpen_ == hit.value) ? -1 : hit.value;
                } else if (hit.kind == 5) {
                    openGrindForSet(hit.value);
                } else if (hit.kind == 6 || hit.kind == 8) {
                    // a rank picked, or the logs' word taken again
                    if (rankSetCallback_) {
                        rankSetCallback_(hit.value >> 16, (hit.value >> 8) & 0xff, hit.kind == 8 ? -1 : hit.value & 0xff);
                    }
                } else if (hit.kind == 7) {
                    grindOpenOnly_ = !grindOpenOnly_;
                    grindScroll_ = 0;
                    grindOpen_ = -1;
                } else if (hit.kind == 9) {
                    // a pill in the rank line: its ladder's ranks open under
                    // it, or shut again
                    grindRankMenu_ = (menuWas == hit.value) ? -1 : hit.value;
                } else if (hit.kind == 10 || hit.kind == 11) {
                    // FROM. Held to a card's set, it lets go of the set
                    // first, as the finder does.
                    bool changed = grindGroup_ >= 0;
                    if (changed) {
                        grindGroup_ = -1;
                        grindQuery_.set({});
                    }
                    if (hit.kind == 11) {
                        grindFactionPick_ = (hit.value == 1);
                    } else if (hit.value < 0) {
                        changed = changed || !grindFactions_.empty();
                        grindFactions_.clear();     // "Any": every outfit again
                    } else if (hit.value < (int)grindFactionHits_.size()) {
                        // each chip its own switch: a second one widens the list
                        const std::string outfit = grindFactionHits_[hit.value];
                        auto at = std::find(grindFactions_.begin(), grindFactions_.end(), outfit);
                        if (at == grindFactions_.end()) grindFactions_.push_back(outfit);
                        else grindFactions_.erase(at);
                        changed = true;
                    }
                    if (changed) {
                        grindScroll_ = 0;
                        grindOpen_ = -1;
                    }
                }
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            if (wasTyping) InvalidateRect(hwnd, nullptr, TRUE);
            break;
        }
        case WM_CHAR: {
            if (missionsTab_ == 0) {
                if (!dbTyping_) break;
                if (!fieldChar(dbQuery_, wParam, missionsHalf_)) return 0;
                // the list is another list now: from the top, nothing unfolded
                dbScroll_ = 0;
                dbOpen_ = -1;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            if (!grindTyping_) break;
            if (!fieldChar(grindQuery_, wParam, missionsHalf_)) return 0;
            grindGroup_ = -1;     // a word of one's own lets go of a card's set
            // the list is another list now: from the top, nothing unfolded
            grindScroll_ = 0;
            grindOpen_ = -1;
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }
        case WM_KEYDOWN:
            if (missionsTab_ == 0) {
                // the Database's keys first: its finder, its lists, its rows
                if (missionsDbKey(wParam)) {
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (wParam == VK_ESCAPE) {
                    toggleGrind();
                    return 0;
                }
            }
            if (grindTyping_) {
                // While the finder has the keys the letter shortcuts are off
                // - a G belongs to "Gallant", not to the window. Esc empties
                // the finder first and hands the keys back second.
                if (wParam == VK_ESCAPE) {
                    if (!grindQuery_.empty() || grindGroup_ >= 0) {
                        grindQuery_.set({});
                        grindGroup_ = -1;
                        grindScroll_ = 0;
                        grindOpen_ = -1;
                    } else {
                        grindTyping_ = false;
                    }
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                // the finder's own keys: the caret, Ctrl+A and what is
                // marked, Backspace and Delete, the clipboard, undo
                const FieldKey done = fieldKey(grindQuery_, wParam, hwnd);
                if (done != FieldKey::Other) {
                    if (done == FieldKey::Edited) {
                        grindGroup_ = -1;     // a word of one's own lets go of a card's set
                        grindScroll_ = 0;
                        grindOpen_ = -1;
                    }
                    if (done != FieldKey::Kept) InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if ((wParam >= 'A' && wParam <= 'Z') || (wParam >= '0' && wParam <= '9')) return 0;
            }
            switch (wParam) {
                case VK_ESCAPE:
                    // Esc shuts the rank list first, lets go of what the
                    // finder holds next, then of FROM, then folds the open
                    // row, then closes: a list narrowed or a row opened on
                    // purpose is not worth losing to a stray key
                    if (!grindWarned_) return 0;      // the notice is read first
                    if (grindRankMenu_ >= 0) {
                        grindRankMenu_ = -1;
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    }
                    if (!grindQuery_.empty() || grindGroup_ >= 0) {
                        grindQuery_.set({});
                        grindGroup_ = -1;
                        grindScroll_ = 0;
                        grindOpen_ = -1;
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    }
                    if (!grindFactions_.empty() || grindFactionPick_) {
                        if (!grindFactions_.empty()) {
                            grindScroll_ = 0;
                            grindOpen_ = -1;
                        }
                        grindFactions_.clear();
                        grindFactionPick_ = false;
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    }
                    if (grindOpen_ >= 0) {
                        grindOpen_ = -1;
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    }
                    toggleGrind();
                    return 0;
                case 'G':
                    toggleGrind();
                    return 0;
                case VK_DOWN:
                case VK_UP:
                    grindScroll_ = (std::max)(0, grindScroll_ + (wParam == VK_DOWN ? 1 : -1));
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                case VK_HOME:
                    grindScroll_ = 0;
                    InvalidateRect(hwnd, nullptr, TRUE);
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
                case 'F':
                    togglePlanner();
                    return 0;
                default:
                    break;
            }
            break;
        case WM_CLOSE:
            grindVisible_ = false;
            ShowWindow(hwnd, SW_HIDE);
            railRepaint();
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

}  // namespace SCMiner
