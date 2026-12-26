// The Wallet page, under Blueprints on the rail: the aUEC balance as Game
// Telemetry tells it (Wallet.h) - the balance and the day's change; on the
// Day tab the day's course and its changes (the last day's while the game
// does not run), on Summary what it earned and spent by kind and per hour, on
// History the days before it, each to be looked at in its turn. A day: the
// sessions begun on it, one past midnight its evening's (walletDays).

#include "Cockpit.h"
#include "Lang.h"
#include "RefineryWorth.h"
#include "WalletKinds.h"
#include "WalletPeriods.h"
#include "WalletActivity.h"
#include "WalletLog.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <cwchar>
#include <utility>
#include <vector>

namespace SCMiner {

namespace K = cockpit;

namespace {

// A key value or the balance and its unit on one baseline, further apart than the kit's key_value sets them: GDI+
// draws a wide figure up to 3 % past its advances, and the unit's first letter then stands on its last digit
constexpr float UNIT_ROOM = 8.0f;
void drawFigure(Gdiplus::Graphics& g, float s, float x, float base, const std::wstring& value, const std::wstring& unit,
                const Gdiplus::Color& colour, cockpit::Style style = cockpit::Style::Key) {
    const float right = cockpit::text(g, s, x, base, value, style, colour);
    cockpit::text(g, s, right + UNIT_ROOM * s, base, cockpit::caps(unit), cockpit::Style::Unit, COL_TEXT_DIM);
}

// What made a change, as the wallet keeps it - in English, the way WalletLog
// makes it: it is written to the wallet file, compared and handed to plugins -,
// shown in the language: each kind of line is known by its English head and put
// together again from its whole sentence. A line of no known kind is shown as
// it is; in English every line comes out as it went in.
std::wstring walletWhatW(const std::string& what) {
    if (isHandKind(what)) return shownW(what);   // a kind set by hand (WalletChange.cpp)
    static const std::string EACH = " \xC2\xB7 ", TIMES = " \xC3\x97 ", TAIL = " each";
    const size_t dot = what.rfind(EACH);
    if (dot != std::string::npos && what.size() > dot + EACH.size() + TAIL.size() &&
        what.compare(what.size() - TAIL.size(), TAIL.size(), TAIL) == 0) {
        const std::string price = what.substr(dot + EACH.size(), what.size() - TAIL.size() - dot - EACH.size());
        return walletWhatW(what.substr(0, dot)) + L" \u00B7 " + fill(tr(L"{0} each"), {toW(price)});
    }
    if (what == "Refinery order") return tr(L"Refinery order");
    if (what == "Insurance claim") return tr(L"Insurance claim");
    if (what == "Contract completed") return tr(L"Contract completed");
    const auto after = [&what](const std::string& head, std::string& rest) {
        if (what.compare(0, head.size(), head) != 0) return false;
        rest = what.substr(head.size());
        return true;
    };
    std::string rest;
    if (after("Contract: ", rest)) return fill(tr(L"Contract: {0}"), {toW(rest)});
    const bool sold = after("Sold ", rest);
    if (!sold && !after("Bought ", rest)) return toW(what);
    // "12 SCU Gold", "12 SCU cargo": a figure before " SCU "
    const size_t scu = rest.find(" SCU ");
    if (scu != std::string::npos && scu > 0 && rest.find_first_not_of("0123456789.,") >= scu) {
        const std::string name = rest.substr(scu + 5);
        const std::wstring figure = toW(rest.substr(0, scu));
        const std::wstring shown = name == "cargo" ? std::wstring(tr(L"cargo")) : toW(name);
        if (sold) return fill(tr(L"Sold {0} SCU {1}"), {figure, shown});
        return fill(tr(L"Bought {0} SCU {1}"), {figure, shown});
    }
    // "3 \u00D7 item": a count before it
    const size_t times = rest.find(TIMES);
    if (times != std::string::npos && times > 0 && rest.find_first_not_of("0123456789,") >= times) {
        const std::wstring count = toW(rest.substr(0, times)), item = toW(rest.substr(times + TIMES.size()));
        if (sold) return fill(tr(L"Sold {0} \u00D7 {1}"), {count, item});
        return fill(tr(L"Bought {0} \u00D7 {1}"), {count, item});
    }
    if (sold) return fill(tr(L"Sold {0}"), {toW(rest)});
    return fill(tr(L"Bought {0}"), {toW(rest)});
}

std::tm localOf(long long t) {
    const std::time_t at = (std::time_t)t;
    std::tm out{};
#ifdef _WIN32
    localtime_s(&out, &at);
#else
    localtime_r(&at, &out);
#endif
    return out;
}

std::wstring clockOf(long long t) {
    const std::tm at = localOf(t);
    wchar_t s[16];
    std::swprintf(s, 16, L"%02d:%02d", at.tm_hour, at.tm_min);
    return s;
}

std::wstring dayOf(long long t) {
    static const wchar_t* const MONTHS[12] = {TR_NOOP(L"Jan"), TR_NOOP(L"Feb"), TR_NOOP(L"Mar"), TR_NOOP(L"Apr"), TR_NOOP(L"May"), TR_NOOP(L"Jun"),
                                              TR_NOOP(L"Jul"), TR_NOOP(L"Aug"), TR_NOOP(L"Sep"), TR_NOOP(L"Oct"), TR_NOOP(L"Nov"), TR_NOOP(L"Dec")};
    const std::tm at = localOf(t);
    wchar_t s[24];
    printInto(s, 24, L"%d %ls", at.tm_mday, tr(MONTHS[std::clamp(at.tm_mon, 0, 11)]));
    return s;
}

// A day as a card names it: TODAY and YESTERDAY as seen at `now`, any other
// by its date
std::wstring dayName(long long t, long long now) {
    const std::tm at = localOf(t), today = localOf(now);
    const auto same = [](const std::tm& a, const std::tm& b) { return a.tm_year == b.tm_year && a.tm_yday == b.tm_yday; };
    if (same(at, today)) return tr(L"TODAY");
    std::tm before = today;   // the day before at noon: a day of 23 or 25 hours moves no date
    before.tm_mday -= 1;
    before.tm_hour = 12;
    before.tm_min = 0;
    before.tm_sec = 0;
    before.tm_isdst = -1;
    if (same(at, localOf((long long)std::mktime(&before)))) return tr(L"YESTERDAY");
    return dayOf(t);
}

// Minutes between the time marks under a chart, so that five fit at most
int tickMinutes(long long seconds) {
    static const int STEPS[] = {1, 2, 5, 10, 15, 30, 60, 120, 180, 360, 720, 1440};
    for (int m : STEPS) {
        if (seconds / 60 / m <= 5) return m;
    }
    return 2880;
}

}  // namespace

void MinerGUI::setWallet(WalletView view) {
    wallet_ = std::move(view);
    walletDays_ = walletDays(wallet_.sessions);
    if (walletPick_ >= (int)walletDays_.size()) walletPick_ = -1;
    // (the rail shows the balance on every page)
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    walletWindowRepaint();
}

// The day the balance at the top is of: the one going on, else the last one
// - also while the game loads, until its own balance comes, and with Game
// Telemetry off or its server not started (a card under it says so)
int MinerGUI::walletCurrent() const {
    const int count = (int)walletDays_.size();
    return count > 0 ? count - 1 : -1;
}

// On the Day tab the day going on, else the last one; on History the day picked there
int MinerGUI::walletShownDay() const {
    const int count = (int)walletDays_.size(), current = walletCurrent();
    if (walletTab_ == 1) return -1;
    if (walletTab_ == 2) return walletPick_ >= 0 && walletPick_ < count && walletPick_ != current ? walletPick_ : -1;
    return current >= 0 ? current : count - 1;
}

MinerGUI::WalletEsc MinerGUI::walletEscCloses(int tab, const WalletDay* dayShown, long long panelAt, int activityOpen) {
    if (dayShown && panelAt != 0) {
        for (const Wallet::Change& c : dayShown->changes) {
            if (c.at == panelAt) return WalletEsc::Panel;
        }
    }
    if (tab == 1 && activityOpen >= 0) return WalletEsc::Activity;
    return WalletEsc::Nothing;
}

// (the goal's picker, in the tabs' place, takes its own Esc: walletGoalKey)
bool MinerGUI::closeWalletShown() {
    if (!walletPage_ || !railShown() || walletGoalPickerUp() || !closeWalletOpen()) return false;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

bool MinerGUI::closeWalletOpen() {
    const int day = walletShownDay();
    const WalletDay* shown = day >= 0 ? &walletDays_[(size_t)day] : nullptr;
    switch (walletEscCloses(walletTab_, shown, walletOpen_, walletActivityOpen_)) {
        case WalletEsc::Panel: walletOpen_ = 0; return true;
        case WalletEsc::Activity: walletActivityOpen_ = -1; return true;
        case WalletEsc::Nothing: break;
    }
    return false;
}

std::wstring MinerGUI::railWalletWord(Gdiplus::Color& ink, bool& figure) const {
    ink = Gdiplus::Color(0, 0, 0, 0);
    figure = false;
    const int current = walletCurrent();
    if (current < 0) return tr(L"Wallet");
    const WalletDay& s = walletDays_[(size_t)current];
    if (s.total() > 0) ink = COL_GREEN;
    if (s.total() < 0) ink = COL_RED;
    figure = true;
    return shortAuec(s.last());
}

void MinerGUI::showWalletPage() {
    closeOtherSheets(walletPage_);   // the scan page's lists and cards go
    endPluginTyping(false);
    pluginPage_ = false;
    gearPage_ = false;   // (one page at a time)
    leaveShopsPage();
    leaveCommunityPage();
    if (!walletPage_) walletFreshLook();
    walletPage_ = true;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::walletFreshLook() {
    walletScroll_ = 0.0f;
    walletTab_ = 0;
    walletPick_ = -1;
    walletGoalOpen_ = false;
}

void MinerGUI::scrollWallet(int wheelDelta) {
    walletScroll_ = (std::max)(0.0f, walletScroll_ - wheelDelta / (float)WHEEL_DELTA * scaleF(56));
}

void MinerGUI::leaveWalletPage() {
    if (!walletPage_) return;
    walletPage_ = false;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::walletPageForShot(int tab, int day, float scroll) {
    showWalletPage();
    walletTab_ = std::clamp(tab, 0, 2);
    walletPick_ = day < (int)walletDays_.size() ? day : -1;
    walletScroll_ = scroll;   // (held to the page's length when drawn)
}

void MinerGUI::walletPeriodForShot(int period) {
    walletPeriod_ = std::clamp(period, 0, 3);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::pressWallet(HWND hwnd, float px, float py) {
    for (const WalletHit& h : walletHits_) {
        if (!h.rect.Contains(px, py)) continue;
        if ((h.kind >= 20 && h.kind < 30) || (h.kind >= 40 && h.kind < 45)) {
            // a change's panel - KIND, SPLIT -, Export CSV (WalletChange.cpp, WalletSplitPanel.cpp)
            pressWalletChange(h.kind, h.value);
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
        if (h.kind >= 45 && h.kind < 50) {
            // the savings goal's row and its picker (WalletGoalCard.cpp)
            pressWalletGoal(h.kind, h.value);
            InvalidateRect(hwnd, nullptr, FALSE);
            return;
        }
        switch (h.kind) {
            case 0:
                // a day of History's list: its course and changes
                walletPick_ = h.value;
                walletScroll_ = 0.0f;
                break;
            case 1:
                // back to the list
                walletPick_ = -1;
                walletScroll_ = 0.0f;
                break;
            case 3:
                walletTab_ = h.value;
                walletPick_ = -1;
                walletScroll_ = 0.0f;
                break;
            case 10:
                // a period of Summary's (WalletPeriods.h)
                walletPeriod_ = h.value;
                walletScroll_ = 0.0f;
                break;
            case 30:
                // a row of BY ACTIVITY opened, or closed again (WalletActivityCard.cpp)
                walletActivityOpen_ = walletActivityOpen_ == h.value ? -1 : h.value;
                break;
            case 2:
                // Game Telemetry, in the Settings (at the PC: not from a phone)
                if (phoneTapping_) return;
                if (!settingsVisible_) toggleSettings();
                settingsPage_ = PAGE_GAME;
                if (settings_) InvalidateRect(settings_, nullptr, FALSE);
                break;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
}

namespace {

// The page's panels at 100 %, from the approved sheet (wallet_cockpit): the balance panel's first rule under its
// top, the refinery orders' row, what the change adds on a line of its own, the gap it keeps beside the balance
constexpr float BALANCE_RULE = 94.0f, WORTH_H = 30.0f, BALANCE_WRAP = 30.0f, SIDE_GAP = 16.0f;
// A state's head (today's 15 px) and its button (today's height)
constexpr float STATE_HEAD_PX = 15.0f, STATE_BUTTON_H = 28.0f;
// The chart's panel and Summary's head; the changes' column labels, a row, one with facts, where the change's figures
// end; a fact's gap and the least it is cut to
constexpr float CHART_H = 176.0f, SUMMARY_H = 99.0f;
constexpr float CHANGES_LABELS = 26.0f, CHANGE_ROW = 30.0f, CHANGE_ROW_WHAT = 43.0f, CHANGE_END = 290.0f;
constexpr float FACT_GAP = 16.0f, FACT_LEAST = 60.0f;
// EARNED, SPENT and History: a row, the panel's end under the last one, the share bar from the panel's left
constexpr float LIST_ROW = 34.0f, LIST_END = 10.0f, SHARE_END = 4.0f, SHARE_BAR_X = 154.0f, SHARE_BAR_W = 180.0f;
// The DAYS panel as the approved mockup has the card, under the kit's head: its height, the tallest bar's top, the
// line bars stand on where no day lost, the deepest red bar's bottom (its figure then still above the dates), the
// dates' baseline
constexpr float BARS_CARD_H = 158.0f, BAR_TOP = 54.0f, BAR_ZERO = 112.0f, BAR_BOTTOM = 118.0f, BAR_DATES = 144.0f;

const wchar_t* periodName(WalletPeriod period) {
    if (period == WalletPeriod::Week) return tr(L"LAST 7 DAYS");
    if (period == WalletPeriod::Month) return tr(L"LAST 30 DAYS");
    return tr(L"ALL DAYS");
}

// A period's first and last date: "14 - 20 Nov"
std::wstring periodDates(const WalletPeriodSums& sums) {
    if (sums.days.empty()) return {};
    const long long first = sums.days.front().at, last = sums.days.back().at;
    const std::tm a = localOf(first), b = localOf(last);
    if (sums.days.size() == 1) return dayOf(first);
    if (a.tm_year == b.tm_year && a.tm_mon == b.tm_mon) return std::to_wstring(a.tm_mday) + L" \u2013 " + dayOf(last);
    return dayOf(first) + L" \u2013 " + dayOf(last);
}

// ...and its days of play: "4 days"
std::wstring periodDays(const WalletPeriodSums& sums) {
    return sums.daysPlayed == 1 ? std::wstring(tr(L"1 day")) : fill(tr(L"{0} days"), {std::to_wstring(sums.daysPlayed)});
}

// The Summary's period picked (walletPeriod_), within WalletPeriod's four
WalletPeriod periodPicked(int period) { return (WalletPeriod)std::clamp(period, 0, (int)WalletPeriod::All); }

// A bar's figure: in full below a hundred thousand, then short as on the
// rail: +220 k
std::wstring barFigure(long long v) { return (v > 0 ? L"+" : L"") + shortAuec(v); }

}  // namespace

void MinerGUI::drawWalletPage(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY + 1), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    walletHits_.clear();
    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = M + scaleF(6);
    const float x0 = cardX + K::PANEL_PAD * px, x1 = cardX + cardW - K::PANEL_PAD * px;
    const float top = (float)scale(LY_CONTEXT);
    const auto& days = walletDays_;
    const int count = (int)days.size();
    const bool live = wallet_.mode == WalletView::Live && count > 0;
    const int current = walletCurrent();

    float y = current >= 0 ? drawWalletBalance(g, cardX, cardW, top, live) : drawWalletNoBalance(g, cardX, cardW, top);
    if (current >= 0 && (wallet_.mode == WalletView::Off || wallet_.mode == WalletView::Refused)) {
        y = drawWalletNoUpdates(g, cardX, cardW, y + scaleF(8));
    }

    // ---- the savings goal's picker, in the place of the tabs and what is
    // under them (WalletGoalCard.cpp) ----
    if (walletGoalPickerUp()) {
        drawWalletGoalPicker(g, cardX, cardW, std::round(y + scaleF(12)), ch, days[(size_t)current].last());
        return;
    }

    // ---- the tabs: the day, its summary, and History - the days before it ----
    const float segY = std::round(y + scaleF(12)), segH = scaleF(28);
    {
        std::vector<Segment> segs(3);
        segs[0].text = tr(L"Day");
        segs[1].text = tr(L"Summary");
        segs[2].text = tr(L"History");
        segs[(size_t)std::clamp(walletTab_, 0, 2)].on = true;
        const std::vector<Gdiplus::RectF> places =
            drawSegmented(g, left - scaleF(2), segY, segH, segs, buttonFont, figureFont, scaleF(10), px, hoverMain_);
        for (size_t k = 0; k < places.size(); k++) walletHits_.push_back({places[k], 3, (int)k});
    }
    drawWalletExport(g, cardX + cardW, segY, segH, buttonFont);

    // ---- under them, scrolled as one: a day's course and changes, or
    // History's list ----
    const float viewTop = walletTab_ == 1 && count > 0
                              ? drawWalletPeriodRow(g, left - scaleF(2), std::round(segY + segH + scaleF(12)), segH)
                              : std::round(segY + segH + scaleF(12));
    const Gdiplus::RectF view(cardX - scaleF(2), viewTop, cardW + scaleF(4), (std::max)(0.0f, (float)ch - scaleF(12) - viewTop));
    std::vector<int> earlier;   // newest first
    for (int i = count - 1; i >= 0; i--) {
        if (i != current) earlier.push_back(i);
    }
    const bool history = walletTab_ == 2;
    const bool summary = walletTab_ == 1;
    const int shown = walletShownDay();
    const bool picked = history && shown >= 0;
    // ...each card naming its day: TODAY while the game runs, else as seen now
    const auto nameOf = [&](int i, bool going) {
        return going ? std::wstring(tr(L"TODAY")) : dayName(days[(size_t)i].from(), wallet_.now);
    };
    const float gap = scaleF(12);
    // Summary: the day going on, else the last one - or the last 7 or 30
    // days, or all (WalletPeriods.h) - what it earned and spent, kind by
    // kind, the most first
    const int summed = summary ? (current >= 0 ? current : count - 1) : -1;
    const WalletPeriod period = periodPicked(walletPeriod_);
    const bool periods = summed >= 0 && period != WalletPeriod::Today;
    const WalletPeriodSums sums = summed >= 0 ? walletPeriodSums(period, days, wallet_.now, live) : WalletPeriodSums{};
    const WalletKinds kinds = walletKinds(sums.changes);
    const ActivitySums activity = summed >= 0 ? walletActivitySums(sums) : ActivitySums{};
    float contentH = scaleF(24);   // a line saying there is nothing
    if (summed >= 0) {
        contentH = scaleF(SUMMARY_H) + gap + walletSharesHeight(kinds.earned.size()) + gap +
                   walletSharesHeight(kinds.spent.size()) + (periods ? scaleF(BARS_CARD_H) + gap : 0.0f) +
                   walletActivityHeight(activity);
    } else if (shown >= 0) {
        contentH = scaleF(CHART_H) + gap + walletChangesHeight(g, days[(size_t)shown], x0, x1);
    } else if (history && !earlier.empty()) {
        contentH = scaleF(K::HEAD_H + 1.0f + LIST_END + (float)earlier.size() * LIST_ROW);
    }
    walletScroll_ = std::clamp(walletScroll_, 0.0f, (std::max)(0.0f, contentH - view.Height));
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(view);
    y = viewTop - walletScroll_;

    if (shown < 0 && summed < 0 && !(history && !earlier.empty())) {
        // nothing to show on this tab
        const wchar_t* none = history ? tr(L"No earlier days yet") : tr(L"Nothing yet");
        K::text(g, px, x0, y + scaleF(16), none, K::Style::Body, COL_TEXT_FAINT);
    }

    if (shown >= 0) {
        const WalletDay& s = days[(size_t)shown];
        const bool going = live && shown == current;
        y = drawWalletChart(g, cardX, cardW, y, s, nameOf(shown, going), going, picked, view) + gap;
        drawWalletChanges(g, cardX, cardW, y, s, view);
    }

    // ---- Summary: how long, what came of it an hour; then earned and spent
    // by kind ----
    if (summed >= 0) {
        const WalletDay& s = days[(size_t)summed];
        const bool going = live && summed == current;
        y = drawWalletSummaryHead(g, cardX, cardW, y, periods ? std::wstring(periodName(period)) : nameOf(summed, going), s,
                                  periods ? &sums : nullptr, sums.total, going, view) + gap;
        if (periods) {
            const Gdiplus::RectF chart(cardX, y, cardW, scaleF(BARS_CARD_H));
            drawWalletBars(g, chart, sums);
            g.SetClip(view);
            y = chart.GetBottom() + gap;
        }
        y = drawWalletActivity(g, Gdiplus::RectF(cardX, y, cardW, 0.0f), activity, view);
        y = drawWalletShares(g, cardX, cardW, y, true, kinds.earned, view) + gap;
        drawWalletShares(g, cardX, cardW, y, false, kinds.spent, view);
    }

    if (history && shown < 0 && !earlier.empty()) drawWalletHistory(g, cardX, cardW, y, earlier, current >= 0, view);
    g.Restore(unclipped);
}

bool MinerGUI::walletChangeWraps(float balanceWidth, float changeWidth, float room, float gap) {
    return balanceWidth + gap + changeWidth > room;
}

// The balance, and the day's change beside it (under it where both are too wide for one line); under them what the
// open refinery orders will fetch and the two together, and the savings goal's row. Gives the panel's bottom.
float MinerGUI::drawWalletBalance(Gdiplus::Graphics& g, float cardX, float cardW, float y, bool live) {
    const float px = scaleF(1.0f);
    const float x0 = cardX + K::PANEL_PAD * px, x1 = cardX + cardW - K::PANEL_PAD * px;
    const WalletDay& s = walletDays_[(size_t)walletCurrent()];
    RefineryWorth worth;
    if (uexPrices_ && !refineryOrders_.empty()) worth = refineryWorth(refineryOrders_, *uexPrices_);
    const bool withWorth = worth.aUec > 0;

    const std::wstring figure = aUec(s.last()), unit = tr(L"aUEC"), change = signedUec(s.total());
    const std::wstring day = live ? std::wstring(tr(L"TODAY")) : dayName(s.from(), wallet_.now);
    const std::wstring since = live ? tr(L"since ") + clockOf(s.from()) : clockOf(s.from()) + L" \u2013 " + clockOf(s.to());
    const float changeW = K::keyValueWidth(g, px, change, day), sinceW = K::iconValueWidth(g, px, since);
    const bool wraps = walletChangeWraps(K::keyValueWidth(g, px, figure, unit, K::Style::Hero),
                                         (std::max)(changeW, sinceW), x1 - x0, scaleF(SIDE_GAP));
    const float extra = wraps ? scaleF(BALANCE_WRAP) : 0.0f;
    const float ruleTop = std::round(y + scaleF(BALANCE_RULE) + extra);
    const float goalTop = std::round(ruleTop + (withWorth ? scaleF(WORTH_H) : 0.0f));
    const float goalH = walletGoalRowHeight();
    const float bottom = goalTop + (goalH > 0.0f ? goalH : scaleF(2));
    K::panel(g, px, cardX, y, cardW, bottom - y);
    const K::Head head = K::panelHead(g, px, cardX, y, cardW, K::Icon::Coin, tr(L"BALANCE"), {.right = toW(wallet_.channel)});
    const float top = head.content;

    drawFigure(g, px, x0, top + scaleF(48), figure, unit, COL_ACCENT, K::Style::Hero);
    const Gdiplus::Color tone = s.total() > 0 ? COL_GREEN : s.total() < 0 ? COL_RED : COL_TEXT_DIM;
    if (wraps) {
        const float base = top + scaleF(48 + BALANCE_WRAP);
        drawFigure(g, px, x0, base, change, day, tone);
        K::iconValue(g, px, x1 - sinceW, base, K::Icon::Clock, since);
    } else {
        K::keyValue(g, px, x1, top + scaleF(27), change, day, tone, K::Align::Right);
        K::iconValue(g, px, x1 - sinceW, top + scaleF(48), K::Icon::Clock, since);
    }

    if (withWorth) {
        K::rowRule(g, px, cardX, ruleTop, cardW);
        const float base = ruleTop + scaleF(19);
        const std::wstring inOrders =
            tr(L"In ") + std::to_wstring(worth.orders) + (worth.orders == 1 ? tr(L" refinery order") : tr(L" refinery orders"));
        const float after = K::iconValue(g, px, x0, base, K::Icon::Flask, inOrders);
        K::text(g, px, after + scaleF(8), base, aUec(worth.aUec), K::Style::Value);
        const float from = K::text(g, px, x1, base, aUec(s.last() + worth.aUec), K::Style::Value, COL_ACCENT, K::Align::Right);
        K::text(g, px, from - scaleF(8), base, tr(L"In all"), K::Style::Small, COL_TEXT_DIM, K::Align::Right);
    }
    if (goalH > 0.0f) drawWalletGoalRow(g, cardX, cardW, goalTop, s.last());
    return bottom;
}

// Under a balance, why no new one comes: Game Telemetry off, and where it is turned on - or the game's server not
// started, its port blocked. Gives the panel's bottom.
float MinerGUI::drawWalletNoUpdates(Gdiplus::Graphics& g, float cardX, float cardW, float y) {
    const float px = scaleF(1.0f), big = px * STATE_HEAD_PX / Type::STRONG.px;
    const float x0 = cardX + K::PANEL_PAD * px, room = cardW - 2 * K::PANEL_PAD * px;
    const bool off = wallet_.mode == WalletView::Off;
    const float h = scaleF(off ? 104.0f : 64.0f);
    K::panel(g, px, cardX, y, cardW, h);
    const std::wstring head = off ? tr(L"Game Telemetry is off") : tr(L"Game Telemetry could not start");
    const std::wstring why = off ? std::wstring(tr(L"Bedrock reads the aUEC balance from it."))
                                 : tr(L"Port ") + std::to_wstring(wallet_.port) + tr(L" is blocked on this PC.");
    K::text(g, big, x0, y + scaleF(28), K::cut(g, big, head, K::Style::Strong, room), K::Style::Strong,
            off ? COL_TEXT : COL_RED);
    K::text(g, px, x0, y + scaleF(50), K::cut(g, px, why, K::Style::Body, room), K::Style::Body, COL_TEXT_DIM);
    if (off) drawWalletSettingsButton(g, x0, y + scaleF(78), tr(L"Turn on in Settings"));
    return y + h;
}

// The state's own button, as tall as today's, from x
void MinerGUI::drawWalletSettingsButton(Gdiplus::Graphics& g, float x, float mid, const wchar_t* words) {
    const float px = scaleF(1.0f);
    K::Button how{.h = STATE_BUTTON_H, .hover = hoverMain_};
    walletHits_.push_back({K::button(g, px, x + K::buttonWidth(g, px, words, how), mid, words, how), 2, 0});
}

// No balance to show: why, and where it is turned on - or that the game's server did not start, its port blocked.
// Gives the panel's bottom.
float MinerGUI::drawWalletNoBalance(Gdiplus::Graphics& g, float cardX, float cardW, float y) {
    const float px = scaleF(1.0f), big = px * STATE_HEAD_PX / Type::STRONG.px;
    const float x0 = cardX + K::PANEL_PAD * px, room = cardW - 2 * K::PANEL_PAD * px;
    const bool off = wallet_.mode == WalletView::Off;
    const bool waiting = wallet_.mode == WalletView::Waiting;
    const bool refused = wallet_.mode == WalletView::Refused;
    const bool button = !waiting && !refused;
    const float h = scaleF(button ? 130.0f : 94.0f);
    K::panel(g, px, cardX, y, cardW, h);
    K::panelHead(g, px, cardX, y, cardW, K::Icon::Coin, tr(L"BALANCE"), {.right = toW(wallet_.channel)});
    const std::wstring head = off       ? tr(L"Game Telemetry is off")
                              : refused ? tr(L"Game Telemetry could not start")
                              : waiting ? tr(L"Waiting for Star Citizen")
                                        : tr(L"No balance yet");
    const std::wstring line = off       ? std::wstring(tr(L"Bedrock reads the aUEC balance from it."))
                              : refused ? tr(L"Port ") + std::to_wstring(wallet_.port) + tr(L" is blocked on this PC.")
                              : waiting ? std::wstring(tr(L"The balance comes once the game has loaded."))
                                        : std::wstring(tr(L"Bedrock reads it from Game Telemetry while Star Citizen runs."));
    K::text(g, big, x0, y + scaleF(56), K::cut(g, big, head, K::Style::Strong, room), K::Style::Strong,
            refused ? COL_RED : COL_TEXT);
    K::text(g, px, x0, y + scaleF(78), K::cut(g, px, line, K::Style::Body, room), K::Style::Body, COL_TEXT_DIM);
    if (button) drawWalletSettingsButton(g, x0, y + scaleF(104), off ? tr(L"Turn on in Settings") : tr(L"Game Telemetry in Settings"));
    return y + h;
}

// The day's course: the balance as a step for each change, the changes marked green or red; the highest and the
// lowest it came to as rules, their figures right of the plot; the time under it. Gives the panel's bottom.
float MinerGUI::drawWalletChart(Gdiplus::Graphics& g, float cardX, float cardW, float y, const WalletDay& s,
                                const std::wstring& name, bool going, bool picked, const Gdiplus::RectF& view) {
    const float px = scaleF(1.0f);
    const float x0 = cardX + K::PANEL_PAD * px, x1 = cardX + cardW - K::PANEL_PAD * px;
    const long long end = going ? (std::max)(wallet_.now, s.to()) : s.to();
    const float bottom = y + scaleF(CHART_H);
    K::panel(g, px, cardX, y, cardW, bottom - y);
    wholeLineClip(g, view, y + scaleF(9), y + scaleF(27));
    const K::Head head =
        K::panelHead(g, px, cardX, y, cardW, K::Icon::Chart, name,
                     {.right = clockOf(s.from()) + L" \u2013 " + (going ? std::wstring(tr(L"now")) : clockOf(end))});
    g.SetClip(view);
    if (picked) {
        // back to History's list
        const wchar_t* back = tr(L"All days");
        const float w = K::buttonWidth(g, px, back), mid = y + scaleF(16), xr = head.room.GetRight();
        const Gdiplus::RectF at(xr - w, mid - scaleF(K::CONTROL_H / 2), w, scaleF(K::CONTROL_H));
        walletHit(K::button(g, px, xr, mid, back, {.hover = isHot(hoverMain_, at) &&
                                                           view.Contains((float)hoverMain_.x, (float)hoverMain_.y)}),
                  view, 1, 0);
    }

    long long lo = s.first(), hi = s.first();
    for (const Wallet::Session& part : s.sessions) {
        lo = (std::min)(lo, part.first);
        hi = (std::max)(hi, part.first);
    }
    for (const Wallet::Change& c : s.changes) {
        lo = (std::min)(lo, c.balance);
        hi = (std::max)(hi, c.balance);
    }
    const std::wstring hiText = aUec(hi), loText = aUec(lo);
    const float figuresW = (std::max)(K::textWidth(g, px, hiText, K::Style::Count), K::textWidth(g, px, loText, K::Style::Count));
    const float top = head.content, plotRight = x1 - figuresW - scaleF(10);
    const float hiY = top + scaleF(18), loY = top + scaleF(100), floorY = top + scaleF(110);
    const long long t0 = s.from(), t1 = (std::max)(end, s.from() + 60);
    const auto X = [&](long long t) {
        return x0 + (float)((double)(std::clamp(t, t0, t1) - t0) / (double)(t1 - t0)) * (plotRight - x0);
    };
    const auto Y = [&](long long b) {
        return hi > lo ? loY - (float)((double)(b - lo) / (double)(hi - lo)) * (loY - hiY) : (hiY + loY) / 2;
    };
    {
        Gdiplus::Pen grid(K::lineInk(), 1.0f);
        const auto level = [&](long long b, const std::wstring& text) {
            const float gy = std::round(Y(b)) + 0.5f;
            g.DrawLine(&grid, x0, gy, plotRight, gy);
            K::text(g, px, x1, gy + scaleF(4), text, K::Style::Count, COL_TEXT_DIM, K::Align::Right);
        };
        level(hi, hiText);
        if (lo != hi) level(lo, loText);
    }
    // (a session begun at another balance than the one before it ended
    // with - it moved while the game was closed - a step without a mark)
    std::vector<Gdiplus::PointF> line;
    line.emplace_back(X(t0), Y(s.first()));
    long long was = s.first();
    for (const Wallet::Session& part : s.sessions) {
        if (part.first != was) {
            line.emplace_back(X(part.from), Y(was));
            line.emplace_back(X(part.from), Y(part.first));
            was = part.first;
        }
        for (const Wallet::Change& c : part.changes) {
            line.emplace_back(X(c.at), Y(was));
            line.emplace_back(X(c.at), Y(c.balance));
            was = c.balance;
        }
    }
    line.emplace_back(X(t1), Y(was));
    {
        Gdiplus::GraphicsPath under;
        for (size_t k = 1; k < line.size(); k++) under.AddLine(line[k - 1].X, line[k - 1].Y, line[k].X, line[k].Y);
        under.AddLine(line.back().X, line.back().Y, line.back().X, floorY);
        under.AddLine(line.back().X, floorY, line.front().X, floorY);
        under.CloseFigure();
        Gdiplus::SolidBrush fill(tint(COL_ACCENT, 26));
        g.FillPath(&fill, &under);
        Gdiplus::Pen stroke(COL_ACCENT, scaleF(2.0f));
        stroke.SetLineJoin(Gdiplus::LineJoinRound);
        g.DrawLines(&stroke, line.data(), (INT)line.size());
    }
    for (const Wallet::Change& c : s.changes) {
        const float r = scaleF(4), rim = scaleF(1.5f), cx = X(c.at), cy = Y(c.balance);
        Gdiplus::SolidBrush ring(K::panelFace());
        g.FillEllipse(&ring, cx - r - rim / 2, cy - r - rim / 2, 2 * r + rim, 2 * r + rim);
        Gdiplus::SolidBrush dot(c.delta > 0 ? COL_GREEN : COL_RED);
        g.FillEllipse(&dot, cx - r + rim / 2, cy - r + rim / 2, 2 * r - rim, 2 * r - rim);
    }
    const int step = tickMinutes(t1 - t0);
    const std::tm first = localOf(t0);
    const long long dayStart = t0 - (first.tm_hour * 3600LL + first.tm_min * 60LL + first.tm_sec);
    for (long long t = dayStart + ((t0 - dayStart) / (step * 60LL) + 1) * step * 60LL; t < t1; t += step * 60LL) {
        const float tx = X(t);
        if (tx - x0 < scaleF(14) || plotRight - tx < scaleF(14)) continue;
        K::text(g, px, tx, top + scaleF(130), clockOf(t), K::Style::Count, COL_TEXT_FAINT, K::Align::Centre);
    }
    return bottom;
}

// The day's list: its head and column labels, a row a change (a line taller where it says what made it), and the
// open change's panel
float MinerGUI::walletChangesHeight(Gdiplus::Graphics& g, const WalletDay& s, float left, float right) {
    float h = K::HEAD_H + 1.0f + CHANGES_LABELS + LIST_END + (s.changes.empty() ? CHANGE_ROW : 0.0f);
    for (const Wallet::Change& c : s.changes) h += c.what.empty() ? CHANGE_ROW : CHANGE_ROW_WHAT;
    return scaleF(h) + walletPanelRoom(g, s, left, right);
}

// The changes, the newest first: when, how much, the balance after - and under them, where it is known, what made it
void MinerGUI::drawWalletChanges(Gdiplus::Graphics& g, float cardX, float cardW, float y, const WalletDay& s,
                                 const Gdiplus::RectF& view) {
    const float px = scaleF(1.0f);
    const float x0 = cardX + K::PANEL_PAD * px, x1 = cardX + cardW - K::PANEL_PAD * px;
    const float deltaRight = cardX + scaleF(CHANGE_END);
    K::panel(g, px, cardX, y, cardW, walletChangesHeight(g, s, x0, x1));
    // each line of the list whole or not at all at the view's edges (wholeLineClip)
    wholeLineClip(g, view, y + scaleF(9), y + scaleF(27));
    const K::Head head = K::panelHead(g, px, cardX, y, cardW, K::Icon::Changes, tr(L"CHANGES"));
    wholeLineClip(g, view, head.content + scaleF(6), head.content + scaleF(21));
    K::columnLabels(g, px, head.content + scaleF(2),
                    {{x0, tr(L"TIME")}, {deltaRight, tr(L"CHANGE"), K::Align::Right}, {x1, tr(L"BALANCE"), K::Align::Right}});
    float ry = head.content + scaleF(CHANGES_LABELS);
    if (s.changes.empty()) {
        wholeLineClip(g, view, ry + scaleF(6), ry + scaleF(23));
        K::text(g, px, x0, ry + scaleF(19), tr(L"No change yet"), K::Style::Body, COL_TEXT_FAINT);
    }
    for (auto c = s.changes.rbegin(); c != s.changes.rend(); ++c) {
        const float rowH = scaleF(c->what.empty() ? CHANGE_ROW : CHANGE_ROW_WHAT);
        if (ry + rowH >= view.Y && ry <= view.GetBottom()) {
            g.SetClip(view);
            drawWalletRow(g, *c, Gdiplus::RectF(cardX, ry, cardW, rowH), view);
            K::rowRule(g, px, cardX, ry, cardW);
            const float base = ry + scaleF(19);
            wholeLineClip(g, view, ry + scaleF(3), ry + scaleF(24));
            K::text(g, px, x0, base, clockOf(c->at), K::Style::Value);
            K::text(g, px, deltaRight, base, signedUec(c->delta), K::Style::Number,
                    c->delta > 0 ? COL_GREEN : c->delta < 0 ? COL_RED : COL_TEXT_DIM, K::Align::Right);
            K::text(g, px, x1, base, aUec(c->balance), K::Style::Value, COL_TEXT_DIM, K::Align::Right);
            if (!c->what.empty()) {
                const float factBase = ry + scaleF(36);
                wholeLineClip(g, view, ry + scaleF(23), ry + scaleF(40));
                const float pillW = drawSalePill(g, *c, x1, factBase);
                drawWalletFacts(g, walletFacts(c->what), x0, factBase, x1 - x0 - pillW);
            }
        }
        ry += rowH;
        g.SetClip(view);
        ry += drawWalletPanel(g, *c, x0, x1, ry, view);
    }
    g.SetClip(view);
}

// What made a change, as the wallet keeps it (WalletLog's labels, "Sold 2 SCU Gold · ARC-L1 ..."), as facts: the
// head in the language, then where, the ship of a claim, or the price of each
std::vector<MinerGUI::WalletFact> MinerGUI::walletFacts(const std::string& what) {
    using Kind = WalletFactKind;
    const auto starts = [&what](std::string_view head) { return what.compare(0, head.size(), head) == 0; };
    // (a contract's title is the game's: its dots are part of it)
    if (starts("Contract")) return {{Kind::Document, walletWhatW(what)}};
    const Kind head = starts("Sold ")             ? Kind::Cube
                      : starts("Bought ")         ? Kind::Cart
                      : starts("Refinery order")  ? Kind::Flask
                      : starts("Insurance claim") ? Kind::Shield
                                                  : Kind::Document;
    std::vector<WalletFact> facts;
    static constexpr std::string_view EACH = " each";
    size_t from = 0;
    while (from <= what.size()) {
        const size_t dot = what.find(LABEL_DOT, from);
        const std::string part = what.substr(from, dot == std::string::npos ? std::string::npos : dot - from);
        const bool each = part.size() > EACH.size() && part.compare(part.size() - EACH.size(), EACH.size(), EACH) == 0;
        if (facts.empty()) facts.push_back({head, walletWhatW(part)});
        else if (each) facts.push_back({Kind::Coin, fill(tr(L"{0} each"), {toW(part.substr(0, part.size() - EACH.size()))})});
        else facts.push_back({head == Kind::Shield && facts.size() == 1 ? Kind::Ship : Kind::Pin, toW(part)});
        if (dot == std::string::npos) break;
        from = dot + LABEL_DOT.size();
    }
    return facts;
}

// The room of each fact on a row `room` wide: where they are too wide together the first gives way first, none below
// `least` while another has more
std::vector<float> MinerGUI::walletFactRooms(std::vector<float> wide, float gap, float room, float least) {
    float over = wide.empty() ? 0.0f : gap * (float)(wide.size() - 1) - room;
    for (const float w : wide) over += w;
    for (float& w : wide) {
        if (over <= 0.0f) break;
        const float give = (std::min)(over, (std::max)(0.0f, w - least));
        w -= give;
        over -= give;
    }
    return wide;
}

void MinerGUI::drawWalletFacts(Gdiplus::Graphics& g, const std::vector<WalletFact>& facts, float x, float base, float room) {
    static constexpr K::Icon ICONS[] = {K::Icon::Cart, K::Icon::Cube, K::Icon::Flask, K::Icon::Shield,
                                        K::Icon::Ship, K::Icon::Pin,  K::Icon::Coin,  K::Icon::Document};
    const float px = scaleF(1.0f);
    std::vector<float> wide;
    for (const WalletFact& f : facts) wide.push_back(K::iconValueWidth(g, px, f.words));
    const std::vector<float> rooms = walletFactRooms(wide, scaleF(FACT_GAP), room, scaleF(FACT_LEAST));
    for (size_t i = 0; i < facts.size(); i++) {
        const std::wstring words =
            K::cut(g, px, facts[i].words, K::Style::Small, rooms[i] - (wide[i] - K::textWidth(g, px, facts[i].words, K::Style::Small)));
        x = K::iconValue(g, px, x, base, ICONS[(size_t)facts[i].kind], words) + scaleF(FACT_GAP);
    }
}

// Summary's head: the day or period and its span, what an hour of play brought and the whole of it, and how long was
// played (over a period: on how many days). `period` null: the day. Gives the panel's bottom.
float MinerGUI::drawWalletSummaryHead(Gdiplus::Graphics& g, float cardX, float cardW, float y, const std::wstring& name,
                                      const WalletDay& s, const WalletPeriodSums* period, long long total, bool going,
                                      const Gdiplus::RectF& view) {
    const float px = scaleF(1.0f);
    const float x0 = cardX + K::PANEL_PAD * px, x1 = cardX + cardW - K::PANEL_PAD * px;
    const long long end = going ? (std::max)(wallet_.now, s.to()) : s.to();
    // an hour's worth: of the hours in the game, not the ones between
    const long long seconds = period ? period->played : (std::max)(60LL, s.played(end));
    const float bottom = y + scaleF(SUMMARY_H);
    K::panel(g, px, cardX, y, cardW, bottom - y);
    wholeLineClip(g, view, y + scaleF(9), y + scaleF(27));
    const K::Head head = K::panelHead(
        g, px, cardX, y, cardW, K::Icon::Clock, name,
        {.right = period ? periodDates(*period)
                         : clockOf(s.from()) + L" \u2013 " + (going ? std::wstring(tr(L"now")) : clockOf(end))});
    const float top = head.content;
    const auto tone = [](long long v) { return v > 0 ? COL_GREEN : v < 0 ? COL_RED : COL_TEXT_DIM; };
    const long long hourly = aUecAnHour(total, seconds);
    wholeLineClip(g, view, top + scaleF(5), top + scaleF(40));
    drawFigure(g, px, x0, top + scaleF(32), signedUec(hourly), tr(L"aUEC an hour"), tone(hourly));
    std::wstring inAll = tr(L" in all");
    inAll.erase(0, inAll.find_first_not_of(L' '));
    const float from = K::text(g, px, x1, top + scaleF(32), inAll, K::Style::Small, COL_TEXT_DIM, K::Align::Right);
    K::text(g, px, from - scaleF(6), top + scaleF(32), signedUec(total), K::Style::Number, tone(total), K::Align::Right);
    wholeLineClip(g, view, top + scaleF(41), top + scaleF(59));
    float x = x0;
    if (period) x = K::iconValue(g, px, x, top + scaleF(54), K::Icon::Calendar, periodDays(*period)) + scaleF(FACT_GAP);
    wchar_t lasted[48];
    printInto(lasted, 48, tr(L"%lld h %02lld min played"), seconds / 3600, seconds / 60 % 60);
    K::iconValue(g, px, x, top + scaleF(54), K::Icon::Hourglass, lasted);
    g.SetClip(view);
    return bottom;
}

float MinerGUI::walletSharesHeight(size_t rows) const {
    return scaleF(K::HEAD_H + 1.0f + SHARE_END + (float)(std::max)((size_t)1, rows) * LIST_ROW);
}

// EARNED or SPENT: a row a kind - its name, its share of the panel's total as a bar, its sum. Gives the panel's bottom.
float MinerGUI::drawWalletShares(Gdiplus::Graphics& g, float cardX, float cardW, float y, bool earned,
                                 const std::vector<std::pair<std::string, long long>>& rows, const Gdiplus::RectF& view) {
    const float px = scaleF(1.0f);
    const float x0 = cardX + K::PANEL_PAD * px, x1 = cardX + cardW - K::PANEL_PAD * px;
    const float barX = cardX + scaleF(SHARE_BAR_X), bottom = y + walletSharesHeight(rows.size());
    long long sum = 0;
    for (const auto& r : rows) sum += r.second;
    const auto tone = [](long long v) { return v > 0 ? COL_GREEN : v < 0 ? COL_RED : COL_TEXT_DIM; };
    K::panel(g, px, cardX, y, cardW, bottom - y);
    wholeLineClip(g, view, y + scaleF(9), y + scaleF(27));
    const K::Head head = K::panelHead(g, px, cardX, y, cardW, earned ? K::Icon::Earned : K::Icon::Spent,
                                      earned ? tr(L"EARNED") : tr(L"SPENT"),
                                      {.right = signedUec(sum), .rightColour = tone(sum)});
    float ry = head.content;
    if (rows.empty()) {
        wholeLineClip(g, view, ry + scaleF(6), ry + scaleF(27));
        K::text(g, px, x0, ry + scaleF(22), tr(L"Nothing"), K::Style::Body, COL_TEXT_FAINT);
    }
    for (size_t i = 0; i < rows.size(); i++, ry += scaleF(LIST_ROW)) {
        g.SetClip(view);
        if (i > 0) K::rowRule(g, px, cardX, ry, cardW);
        wholeLineClip(g, view, ry + scaleF(6), ry + scaleF(27));
        const auto& [kind, money] = rows[i];
        K::text(g, px, x0, ry + scaleF(22), K::cut(g, px, shownW(kind), K::Style::Strong, barX - scaleF(8) - x0),
                K::Style::Strong, kind == "Not known" ? COL_TEXT_FAINT : COL_TEXT);
        K::segBar(g, px, barX, ry + scaleF(16), scaleF(SHARE_BAR_W), sum ? (double)money / (double)sum : 0.0,
                  {.partial = true});
        K::text(g, px, x1, ry + scaleF(22), signedUec(money), K::Style::Number, tone(money), K::Align::Right);
    }
    g.SetClip(view);
    return bottom;
}

// History: the days before, when and how much came of each
void MinerGUI::drawWalletHistory(Gdiplus::Graphics& g, float cardX, float cardW, float y, const std::vector<int>& earlier,
                                 bool afterToday, const Gdiplus::RectF& view) {
    const float px = scaleF(1.0f);
    const float x0 = cardX + K::PANEL_PAD * px, x1 = cardX + cardW - K::PANEL_PAD * px;
    K::panel(g, px, cardX, y, cardW, scaleF(K::HEAD_H + 1.0f + LIST_END + (float)earlier.size() * LIST_ROW));
    wholeLineClip(g, view, y + scaleF(9), y + scaleF(27));
    const K::Head head = K::panelHead(g, px, cardX, y, cardW, K::Icon::Calendar,
                                      afterToday ? tr(L"EARLIER DAYS") : tr(L"DAYS"));
    float timesX = x0;   // the times in one column, after the longest day
    for (const int i : earlier) {
        timesX = (std::max)(timesX, x0 + K::textWidth(g, px, dayOf(walletDays_[(size_t)i].from()), K::Style::Strong));
    }
    timesX += scaleF(16);
    float ry = head.content;
    for (size_t k = 0; k < earlier.size(); k++, ry += scaleF(LIST_ROW)) {
        const WalletDay& s = walletDays_[(size_t)earlier[k]];
        const Gdiplus::RectF row(cardX, ry, cardW, scaleF(LIST_ROW));
        g.SetClip(view);
        if (isHot(hoverMain_, row) && view.Contains((float)hoverMain_.x, (float)hoverMain_.y)) {
            K::rowGround(g, px, cardX, ry + 1.0f, cardW, row.Height - 1.0f, K::RowKind::Hovered);
        }
        if (k > 0) K::rowRule(g, px, cardX, ry, cardW);
        wholeLineClip(g, view, ry + scaleF(6), ry + scaleF(27));
        const float base = ry + scaleF(22);
        K::text(g, px, x0, base, dayOf(s.from()), K::Style::Strong);
        K::iconValue(g, px, timesX, base, K::Icon::Clock, clockOf(s.from()) + L" \u2013 " + clockOf(s.to()));
        K::text(g, px, x1 - scaleF(16), base, signedUec(s.total()), K::Style::Number,
                s.total() > 0 ? COL_GREEN : s.total() < 0 ? COL_RED : COL_TEXT_DIM, K::Align::Right);
        K::chevron(g, px, x1 - scaleF(4), ry + scaleF(18), K::Direction::Right);
        walletHit(row, view, 0, earlier[k]);
    }
    g.SetClip(view);
}

// Summary's periods, under the tabs and drawn as they are: Today, the last 7
// days, the last 30, all (WalletPeriods.h); gives the y under the row
float MinerGUI::drawWalletPeriodRow(Gdiplus::Graphics& g, float x, float y, float h) {
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY + 1), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    std::vector<Segment> segs(4);
    segs[0].text = tr(L"Today");
    segs[1].text = tr(L"7 days");
    segs[2].text = tr(L"30 days");
    segs[3].text = tr(L"All");
    segs[(size_t)periodPicked(walletPeriod_)].on = true;
    const std::vector<Gdiplus::RectF> places =
        drawSegmented(g, x, y, h, segs, buttonFont, figureFont, scaleF(10), scaleF(1.0f), hoverMain_);
    for (size_t k = 0; k < places.size(); k++) walletHits_.push_back({places[k], 10, (int)k});
    return std::round(y + h + scaleF(12));
}

// A period's days as bars (WEEKS: its weeks, where All spans more than 30
// days), green up and red down from one line on one scale, a flat mark where
// nothing came of a day; the best in the head. Where the figures and dates do
// not fit under every bar: only the best's and the worst's figures, and the
// first, the middle and the last date
void MinerGUI::drawWalletBars(Gdiplus::Graphics& g, const Gdiplus::RectF& card, const WalletPeriodSums& sums) {
    const float px = scaleF(1.0f);
    const float left = card.X + K::PANEL_PAD * px, right = card.GetRight() - K::PANEL_PAD * px, wide = right - left;
    K::panel(g, px, card.X, card.Y, card.Width, card.Height);
    bool weeks = false;
    const std::vector<WalletBar> bars = walletBars(periodPicked(walletPeriod_), sums.days, weeks);
    if (bars.empty()) return;
    const K::Head head = K::panelHead(g, px, card.X, card.Y, card.Width, K::Icon::Chart, weeks ? tr(L"WEEKS") : tr(L"DAYS"));
    const int best = walletBest(bars), worst = walletWorst(bars);
    if (best >= 0) {
        // "Best", its day and its figure, on one baseline right in the head
        const WalletBar& b = bars[(size_t)best];
        const float base = card.Y + scaleF(21);
        float x = K::text(g, px, right, base, signedUec(b.total), K::Style::Value,
                          b.total > 0 ? COL_GREEN : b.total < 0 ? COL_RED : COL_TEXT_DIM, K::Align::Right);
        x = K::text(g, px, x - scaleF(8), base, weeks ? fill(tr(L"week of {0}"), {dayOf(b.at)}) : dayOf(b.at),
                    K::Style::Small, COL_TEXT_DIM, K::Align::Right);
        K::text(g, px, x - scaleF(8), base, tr(L"Best"), K::Style::Small, COL_TEXT_FAINT, K::Align::Right);
    }
    // one scale for the bars up and down: the line at BAR_ZERO, higher where
    // the days that lost need the room below it
    long long up = 0, down = 0;
    for (const WalletBar& b : bars) {
        up = (std::max)(up, b.total);
        down = (std::max)(down, -b.total);
    }
    const float top = card.Y + scaleF(BAR_TOP), bottom = card.Y + scaleF(BAR_BOTTOM);
    float zero = card.Y + scaleF(BAR_ZERO);
    double perAuec = 0.0;
    if (up + down > 0) {
        perAuec = (double)(bottom - top - px) / (double)(up + down);
        if (top + (float)(perAuec * (double)up) > zero) {
            perAuec = (double)(zero - top) / (double)up;
            if (down > 0) perAuec = (std::min)(perAuec, (double)(bottom - zero - px) / (double)down);
        } else {
            zero = top + (float)(perAuec * (double)up);
        }
    }
    zero = std::round(zero);
    K::rowRule(g, px, left, zero, wide);
    const float col = wide / (float)bars.size();
    const float barW = (std::min)(scaleF(28), std::round(col * 0.6f)), markW = (std::min)(scaleF(12), barW);
    // a figure over each bar and a date under it where each fits its column
    std::vector<std::wstring> figures(bars.size()), dates(bars.size());
    float widest = 0.0f;
    for (size_t i = 0; i < bars.size(); i++) {
        dates[i] = dayOf(bars[i].at);
        widest = (std::max)(widest, K::textWidth(g, px, dates[i], K::Style::Small));
        if (bars[i].total == 0) continue;
        figures[i] = barFigure(bars[i].total);
        widest = (std::max)(widest, K::textWidth(g, px, figures[i], K::Style::Count));
    }
    const bool every = widest + scaleF(2) <= col;
    const auto centre = [&](size_t i) { return left + col * ((float)i + 0.5f); };
    const auto height = [&](const WalletBar& b) {
        return (std::max)(scaleF(3), (float)(perAuec * (double)std::llabs(b.total)));
    };
    for (size_t i = 0; i < bars.size(); i++) {
        const WalletBar& b = bars[i];
        const float cx = centre(i);
        if (b.total == 0) {
            // (a step over the panel's tone: the field's would be lost on it)
            fillRoundRect(g, Gdiplus::RectF(std::round(cx - markW / 2), zero - px, markW, scaleF(3)), px, COL_BORDER);
        } else {
            const float h = height(b);
            fillRoundRect(g, Gdiplus::RectF(std::round(cx - barW / 2), b.total > 0 ? zero - h : zero + px, barW, h),
                          scaleF(2), b.total > 0 ? COL_GREEN : COL_RED);
        }
    }
    // a text centred on `cx`, on the baseline `base`, kept inside the card;
    // where it went
    const auto place = [&](const std::wstring& text, K::Style style, float cx, float base) {
        const float w = K::textWidth(g, px, text, style);
        const float x = (std::max)(left, (std::min)(cx - w / 2, right - w));
        return Gdiplus::RectF(x, base - scaleF(9), w, scaleF(11));
    };
    const auto figureBase = [&](size_t i) {
        const WalletBar& b = bars[i];
        return b.total > 0 ? zero - height(b) - scaleF(5) : zero + px + height(b) + scaleF(13);
    };
    for (size_t i = 0; i < bars.size(); i++) {
        if (!every && i != 0 && i != bars.size() / 2 && i + 1 != bars.size()) continue;
        const Gdiplus::RectF at = place(dates[i], K::Style::Small, centre(i), card.Y + scaleF(BAR_DATES));
        K::text(g, px, at.X, card.Y + scaleF(BAR_DATES), dates[i], K::Style::Small, COL_TEXT_FAINT);
    }
    // the figures over the bars up and under those down: each where all fit,
    // else the best's and the worst's - the worst's not where it would sit on
    // the best's
    std::vector<size_t> figured;
    if (every) {
        for (size_t i = 0; i < bars.size(); i++) figured.push_back(i);
    } else if (best >= 0) {
        figured.push_back((size_t)best);
        const Gdiplus::RectF a = place(figures[(size_t)best], K::Style::Count, centre((size_t)best), figureBase((size_t)best)),
                             b = place(figures[(size_t)worst], K::Style::Count, centre((size_t)worst), figureBase((size_t)worst));
        const bool apart = b.X >= a.GetRight() || a.X >= b.GetRight() || b.Y >= a.GetBottom() || a.Y >= b.GetBottom();
        if (worst != best && apart) figured.push_back((size_t)worst);
    }
    for (const size_t i : figured) {
        if (bars[i].total == 0) continue;
        const Gdiplus::RectF at = place(figures[i], K::Style::Count, centre(i), figureBase(i));
        K::text(g, px, at.X, figureBase(i), figures[i], K::Style::Count, COL_TEXT_DIM);
    }
}

}  // namespace SCMiner
