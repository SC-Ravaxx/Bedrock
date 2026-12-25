// The Wallet page, under Blueprints on the rail: the aUEC balance as Game
// Telemetry tells it (Wallet.h) - the balance and the day's change; on the
// Day tab the day's course and its changes (the last day's while the game
// does not run), on Summary what it earned and spent by kind and per hour, on
// History the days before it, each to be looked at in its turn. A day: the
// sessions begun on it, one past midnight its evening's (walletDays).

#include "GuiInternal.h"
#include "Lang.h"
#include "RefineryWorth.h"
#include "WalletKinds.h"
#include "WalletPeriods.h"
#include "WalletActivity.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <cwchar>
#include <utility>
#include <vector>

namespace SCMiner {

namespace {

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

// The balance card's label, and the channel the wallet is of where it is not
// LIVE's ("BALANCE  \u00B7  PTU")
std::wstring balanceLabel(const std::string& channel) {
    const std::wstring balance = tr(L"BALANCE");
    return channel.empty() ? balance : balance + L"  \u00B7  " + toW(channel);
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

// The DAYS card as the approved mockup has it, at 100 %: its height, the
// tallest bar's top, the line bars stand on where no day lost, the deepest
// red bar's bottom (its figure then still above the dates), the dates' baseline
constexpr float BARS_CARD_H = 150.0f, BAR_TOP = 46.0f, BAR_ZERO = 104.0f, BAR_BOTTOM = 110.0f, BAR_DATES = 136.0f;

const wchar_t* periodName(WalletPeriod period) {
    if (period == WalletPeriod::Week) return tr(L"LAST 7 DAYS");
    if (period == WalletPeriod::Month) return tr(L"LAST 30 DAYS");
    return tr(L"ALL DAYS");
}

// A period's first and last date and its days of play: "14 - 20 Nov, 4 days"
std::wstring periodDates(const WalletPeriodSums& sums) {
    std::wstring dates;
    if (!sums.days.empty()) {
        const long long first = sums.days.front().at, last = sums.days.back().at;
        const std::tm a = localOf(first), b = localOf(last);
        if (sums.days.size() == 1) dates = dayOf(first);
        else if (a.tm_year == b.tm_year && a.tm_mon == b.tm_mon) dates = std::to_wstring(a.tm_mday) + L" \u2013 " + dayOf(last);
        else dates = dayOf(first) + L" \u2013 " + dayOf(last);
        dates += L"  \u00B7  ";
    }
    return dates + (sums.daysPlayed == 1 ? std::wstring(tr(L"1 day")) : fill(tr(L"{0} days"), {std::to_wstring(sums.daysPlayed)}));
}

// The Summary's period picked (walletPeriod_), within WalletPeriod's four
WalletPeriod periodPicked(int period) { return (WalletPeriod)std::clamp(period, 0, (int)WalletPeriod::All); }

// A bar's figure: in full below a hundred thousand, then short as on the
// rail: +220 k
std::wstring barFigure(long long v) { return (v > 0 ? L"+" : L"") + shortAuec(v); }

}  // namespace

void MinerGUI::drawWalletPage(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font heroFont(&numeralFamily(), fontPixels(scaleF(40)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font sideFont(&numeralFamily(), fontPixels(scaleF(24)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font strongFont(&markFamily(), scaleF(Type::STRONG + 2), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font bodyFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font deltaFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY + 1), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font tickFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT), accentBrush(COL_ACCENT),
        greenBrush(COL_GREEN), redBrush(COL_RED);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat rightLine;
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    const auto deltaBrush = [&](long long v) -> Gdiplus::SolidBrush* {
        return v > 0 ? &greenBrush : v < 0 ? &redBrush : &dimBrush;
    };

    walletHits_.clear();
    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = M + scaleF(6), right = (float)cw - M - scaleF(6), wide = right - left;
    const float top = (float)scale(LY_CONTEXT);
    const auto& days = walletDays_;
    const int count = (int)days.size();
    const bool live = wallet_.mode == WalletView::Live && count > 0;
    const int current = walletCurrent();

    // ---- the balance, and the day's change beside it; under them what
    // the open refinery orders will fetch, and the two together ----
    RefineryWorth worth;
    if (uexPrices_ && !refineryOrders_.empty()) worth = refineryWorth(refineryOrders_, *uexPrices_);
    float y = top;
    if (current >= 0) {
        const WalletDay& s = days[(size_t)current];
        const bool withWorth = worth.aUec > 0;
        const float goalTop = y + scaleF(withWorth ? 128.0f : 100.0f);   // the savings goal's row (WalletGoalCard.cpp)
        const Gdiplus::RectF card(cardX, y, cardW, goalTop - y + walletGoalRowHeight());
        mainscanCard(g, card, px);
        if (card.GetBottom() > goalTop) drawWalletGoalRow(g, left, right, goalTop, s.last());
        if (withWorth) {
            hairline(g, left, std::round(y + scaleF(98)) + 0.5f, right);
            const float base = std::round(y + scaleF(106) + fontAscent(figureFont));
            const float smallY = std::round(base - fontAscent(smallFont));
            const float figureY = std::round(base - fontAscent(figureFont));
            const std::wstring inOrders =
                tr(L"In ") + std::to_wstring(worth.orders) + (worth.orders == 1 ? tr(L" refinery order") : tr(L" refinery orders"));
            g.DrawString(inOrders.c_str(), -1, &smallFont, Gdiplus::PointF(left, smallY), &faintBrush);
            g.DrawString(aUec(worth.aUec).c_str(), -1, &figureFont,
                         Gdiplus::PointF(left + lineWidth(g, inOrders, smallFont), figureY), &textBrush);
            const std::wstring all = aUec(s.last() + worth.aUec);
            const float allW = lineWidth(g, all, figureFont);
            g.DrawString(all.c_str(), -1, &figureFont, Gdiplus::RectF(left, figureY, wide, scaleF(18)), &rightLine,
                         &accentBrush);
            g.DrawString(tr(L"In all"), -1, &smallFont, Gdiplus::RectF(left, smallY, wide - allW, scaleF(16)), &rightLine,
                         &faintBrush);
        }
        g.DrawString(balanceLabel(wallet_.channel).c_str(), -1, &labelFont, Gdiplus::PointF(left, y + scaleF(12)),
                     &faintBrush);
        const std::wstring figure = aUec(s.last());
        const float figureX = left - scaleF(4);
        g.DrawString(figure.c_str(), -1, &heroFont, Gdiplus::PointF(figureX, y + scaleF(30)), &accentBrush);
        // "aUEC" on its baseline right after the figure's box: GDI+'s padding
        // at its end is the gap
        const float baseline = y + scaleF(30) + fontAscent(heroFont);
        const float unitX = figureX + lineWidth(g, figure, heroFont);
        g.DrawString(tr(L"aUEC"), -1, &bodyFont, Gdiplus::PointF(unitX, std::round(baseline - fontAscent(bodyFont))), &dimBrush);
        const std::wstring day = live ? std::wstring(tr(L"TODAY")) : dayName(s.from(), wallet_.now);
        g.DrawString(day.c_str(), -1, &labelFont, Gdiplus::RectF(left, y + scaleF(12), wide, scaleF(14)), &rightLine,
                     &faintBrush);
        g.DrawString(signedUec(s.total()).c_str(), -1, &sideFont, Gdiplus::RectF(left, y + scaleF(30), wide, scaleF(32)),
                     &rightLine, deltaBrush(s.total()));
        const std::wstring since = live ? tr(L"since ") + clockOf(s.from()) : clockOf(s.from()) + L" \u2013 " + clockOf(s.to());
        g.DrawString(since.c_str(), -1, &smallFont, Gdiplus::RectF(left, y + scaleF(68), wide, scaleF(16)), &rightLine,
                     &faintBrush);
        y = card.GetBottom();
        if (wallet_.mode == WalletView::Off || wallet_.mode == WalletView::Refused) {
            // ...and under it why no new balance comes: Game Telemetry off,
            // and where it is turned on - or the game's server not started,
            // its port blocked
            const bool off = wallet_.mode == WalletView::Off;
            const Gdiplus::RectF note(cardX, y + scaleF(8), cardW, scaleF(off ? 104.0f : 64.0f));
            mainscanCard(g, note, px);
            const wchar_t* head = off ? tr(L"Game Telemetry is off") : tr(L"Game Telemetry could not start");
            const std::wstring why = off ? std::wstring(tr(L"Bedrock reads the aUEC balance from it."))
                                         : tr(L"Port ") + std::to_wstring(wallet_.port) + tr(L" is blocked on this PC.");
            g.DrawString(head, -1, &strongFont, Gdiplus::RectF(left, note.Y + scaleF(12), wide, scaleF(22)), &oneLine,
                         off ? &textBrush : &redBrush);
            g.DrawString(why.c_str(), -1, &bodyFont, Gdiplus::RectF(left, note.Y + scaleF(36), wide, scaleF(18)), &oneLine,
                         &dimBrush);
            if (off) {
                const wchar_t* words = tr(L"Turn on in Settings");
                const Gdiplus::RectF b(left, note.Y + scaleF(64), lineWidth(g, words, buttonFont) + scaleF(28), scaleF(28));
                drawButton(g, b, words, buttonFont, ButtonKind::Secondary, isHot(hoverMain_, b), scaleF(R_CONTROL));
                walletHits_.push_back({b, 2, 0});
            }
            y = note.GetBottom();
        }
    } else {
        // no balance to show: why, and where it is turned on - or that the
        // game's server did not start, its port blocked
        const bool off = wallet_.mode == WalletView::Off;
        const bool waiting = wallet_.mode == WalletView::Waiting;
        const bool refused = wallet_.mode == WalletView::Refused;
        const bool button = !waiting && !refused;
        const Gdiplus::RectF card(cardX, y, cardW, scaleF(button ? 126.0f : 90.0f));
        mainscanCard(g, card, px);
        g.DrawString(balanceLabel(wallet_.channel).c_str(), -1, &labelFont, Gdiplus::PointF(left, y + scaleF(12)),
                     &faintBrush);
        const std::wstring head = off       ? tr(L"Game Telemetry is off")
                                  : refused ? tr(L"Game Telemetry could not start")
                                  : waiting ? tr(L"Waiting for Star Citizen")
                                            : tr(L"No balance yet");
        const std::wstring line = off       ? std::wstring(tr(L"Bedrock reads the aUEC balance from it."))
                                  : refused ? tr(L"Port ") + std::to_wstring(wallet_.port) + tr(L" is blocked on this PC.")
                                  : waiting ? std::wstring(tr(L"The balance comes once the game has loaded."))
                                            : std::wstring(tr(L"Bedrock reads it from Game Telemetry while Star Citizen runs."));
        g.DrawString(head.c_str(), -1, &strongFont, Gdiplus::RectF(left, y + scaleF(32), wide, scaleF(22)), &oneLine,
                     refused ? &redBrush : &textBrush);
        g.DrawString(line.c_str(), -1, &bodyFont, Gdiplus::RectF(left, y + scaleF(56), wide, scaleF(18)), &oneLine,
                     &dimBrush);
        if (button) {
            const wchar_t* words = off ? tr(L"Turn on in Settings") : tr(L"Game Telemetry in Settings");
            const Gdiplus::RectF b(left, y + scaleF(84), lineWidth(g, words, buttonFont) + scaleF(28), scaleF(28));
            drawButton(g, b, words, buttonFont, ButtonKind::Secondary, isHot(hoverMain_, b), scaleF(R_CONTROL));
            walletHits_.push_back({b, 2, 0});
        }
        y = card.GetBottom();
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
    const float chartH = scaleF(176);
    const float rowStep = scaleF(30);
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
    const std::vector<std::pair<std::string, long long>>& earned = kinds.earned;
    const std::vector<std::pair<std::string, long long>>& spent = kinds.spent;
    const auto sideH = [&](size_t rows) { return scaleF(40) + (float)(std::max)((size_t)1, rows) * rowStep; };
    // a change's row, a line taller where it says what made it
    const float whatH = scaleF(15);
    const auto changesH = [&](const WalletDay& s) {
        float h = scaleF(44) + scaleF(6) + (s.changes.empty() ? rowStep : 0.0f);
        for (const Wallet::Change& c : s.changes) h += rowStep + (c.what.empty() ? 0.0f : whatH);
        return h + walletPanelRoom(g, s, left, right);
    };
    float contentH = scaleF(24);   // a line saying there is nothing
    if (summed >= 0) {
        contentH = scaleF(84) + gap + sideH(earned.size()) + gap + sideH(spent.size()) +
                   (periods ? scaleF(BARS_CARD_H) + gap : 0.0f) + walletActivityHeight(activity);
    } else if (shown >= 0) {
        contentH = chartH + gap + changesH(days[(size_t)shown]);
    } else if (history && !earlier.empty()) {
        contentH = scaleF(44) + (float)earlier.size() * rowStep + scaleF(6);
    }
    walletScroll_ = std::clamp(walletScroll_, 0.0f, (std::max)(0.0f, contentH - view.Height));
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(view);
    const auto seen = [&](const Gdiplus::RectF& r) {
        return isHot(hoverMain_, r) && view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
    };
    const auto hit = [&](const Gdiplus::RectF& r, int kind, int value) {
        const float y0 = (std::max)(r.Y, view.Y), y1 = (std::min)(r.GetBottom(), view.GetBottom());
        if (y1 - y0 >= 1.0f) walletHits_.push_back({Gdiplus::RectF(r.X, y0, r.Width, y1 - y0), kind, value});
    };
    y = viewTop - walletScroll_;

    if (shown < 0 && summed < 0 && !(history && !earlier.empty())) {
        // nothing to show on this tab
        const wchar_t* none = history ? tr(L"No earlier days yet") : tr(L"Nothing yet");
        g.DrawString(none, -1, &bodyFont, Gdiplus::PointF(left, y + scaleF(2)), &faintBrush);
    }

    if (shown >= 0) {
        const WalletDay& s = days[(size_t)shown];
        const bool going = live && shown == current;
        // ---- the course of the balance through the day ----
        const Gdiplus::RectF card(cardX, y, cardW, chartH);
        mainscanCard(g, card, px);
        const std::wstring name = nameOf(shown, going);
        g.DrawString(name.c_str(), -1, &labelFont, Gdiplus::PointF(left, y + scaleF(12)), &faintBrush);
        const long long end = going ? (std::max)(wallet_.now, s.to()) : s.to();
        const std::wstring when = clockOf(s.from()) + L" \u2013 " + (going ? std::wstring(tr(L"now")) : clockOf(end));
        float whenRight = right;
        if (picked) {
            // back to History's list
            const wchar_t* back = tr(L"All days");
            const Gdiplus::RectF b(right - lineWidth(g, back, buttonFont) - scaleF(20), y + scaleF(7),
                                   lineWidth(g, back, buttonFont) + scaleF(20), scaleF(24));
            drawButton(g, b, back, buttonFont, ButtonKind::Secondary, seen(b), scaleF(R_CONTROL));
            hit(b, 1, 0);
            whenRight = b.X - scaleF(10);
        }
        g.DrawString(when.c_str(), -1, &smallFont, Gdiplus::RectF(left, y + scaleF(11), whenRight - left, scaleF(16)),
                     &rightLine, &faintBrush);

        // the chart: the balance as a step for each change, the changes
        // marked green or red; the highest and the lowest it came to as
        // lines, their figures right of the plot; the time under it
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
        const float figuresW = (std::max)(lineWidth(g, hiText, tickFont), lineWidth(g, loText, tickFont));
        const Gdiplus::RectF plot(left + scaleF(8), y + scaleF(44), wide - scaleF(16) - figuresW - scaleF(6), scaleF(100));
        const long long t0 = s.from(), t1 = (std::max)(end, s.from() + 60);
        const double pad = hi > lo ? (double)(hi - lo) * 0.12 : (std::max)(1.0, std::fabs((double)hi) * 0.01);
        const double bottom = (double)lo - pad, span = (double)(hi - lo) + 2 * pad;
        const auto X = [&](long long t) {
            return plot.X + (float)((double)(std::clamp(t, t0, t1) - t0) / (double)(t1 - t0)) * plot.Width;
        };
        const auto Y = [&](long long b) { return plot.GetBottom() - (float)(((double)b - bottom) / span) * plot.Height; };
        {
            Gdiplus::Pen grid(tint(COL_TEXT, 22), px);
            Gdiplus::StringFormat rightMiddle;
            rightMiddle.SetAlignment(Gdiplus::StringAlignmentFar);
            rightMiddle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            rightMiddle.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            const auto level = [&](long long b, const std::wstring& text) {
                const float gy = std::round(Y(b)) + 0.5f;
                g.DrawLine(&grid, plot.X, gy, plot.GetRight(), gy);
                g.DrawString(text.c_str(), -1, &tickFont,
                             Gdiplus::RectF(plot.GetRight(), gy - scaleF(8), right - plot.GetRight(), scaleF(16)),
                             &rightMiddle, &faintBrush);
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
            under.AddLine(line.back().X, line.back().Y, line.back().X, plot.GetBottom());
            under.AddLine(line.back().X, plot.GetBottom(), line.front().X, plot.GetBottom());
            under.CloseFigure();
            Gdiplus::SolidBrush fill(tint(COL_ACCENT, 26));
            g.FillPath(&fill, &under);
            Gdiplus::Pen stroke(COL_ACCENT, scaleF(2.0f));
            stroke.SetLineJoin(Gdiplus::LineJoinRound);
            g.DrawLines(&stroke, line.data(), (INT)line.size());
        }
        for (const Wallet::Change& c : s.changes) {
            const float r = scaleF(3.5f), cx = X(c.at), cy = Y(c.balance);
            Gdiplus::SolidBrush ring(COL_CARD);
            g.FillEllipse(&ring, cx - r - px * 1.5f, cy - r - px * 1.5f, 2 * r + px * 3, 2 * r + px * 3);
            Gdiplus::SolidBrush dot(c.delta > 0 ? COL_GREEN : COL_RED);
            g.FillEllipse(&dot, cx - r, cy - r, 2 * r, 2 * r);
        }
        {
            const int step = tickMinutes(t1 - t0);
            const std::tm first = localOf(t0);
            const long long dayStart = t0 - (first.tm_hour * 3600LL + first.tm_min * 60LL + first.tm_sec);
            long long t = dayStart + ((t0 - dayStart) / (step * 60LL) + 1) * step * 60LL;
            for (; t < t1; t += step * 60LL) {
                const float tx = X(t);
                if (tx - plot.X < scaleF(14) || plot.GetRight() - tx < scaleF(14)) continue;
                g.DrawString(clockOf(t).c_str(), -1, &tickFont,
                             Gdiplus::RectF(tx - scaleF(24), plot.GetBottom() + scaleF(6), scaleF(48), scaleF(14)),
                             &centred, &faintBrush);
            }
        }
        y = card.GetBottom() + gap;

        // ---- the changes, the newest first: when, how much, the balance
        // after - and under them, where it is known, what made it ----
        const Gdiplus::RectF list(cardX, y, cardW, changesH(s));
        mainscanCard(g, list, px);
        // each line of the list whole or not at all at the view's edges (wholeLineClip)
        wholeLineClip(g, view, y + scaleF(9), y + scaleF(27));
        g.DrawString(tr(L"CHANGES"), -1, &labelFont, Gdiplus::PointF(left, y + scaleF(12)), &faintBrush);
        float ry = y + scaleF(38);
        if (s.changes.empty()) {
            wholeLineClip(g, view, ry, ry + scaleF(20));
            g.DrawString(tr(L"No change yet"), -1, &bodyFont, Gdiplus::PointF(left + scaleF(8), ry + scaleF(2)), &faintBrush);
        }
        g.SetClip(view);
        const float deltaRight = right - scaleF(156);
        for (auto c = s.changes.rbegin(); c != s.changes.rend(); ++c) {
            const float rowH = rowStep + (c->what.empty() ? 0.0f : whatH);
            if (ry + rowH >= view.Y && ry <= view.GetBottom()) {
                // when, how much, the balance after: on the amount's baseline
                const float base = ry + fontAscent(deltaFont);
                drawWalletRow(g, *c,
                              Gdiplus::RectF(cardX + scaleF(6), base - scaleF(22), cardW - scaleF(12), rowH + scaleF(2)),
                              view);
                wholeLineClip(g, view, ry, ry + scaleF(20));
                g.DrawString(clockOf(c->at).c_str(), -1, &bodyFont,
                             Gdiplus::PointF(left + scaleF(8), std::round(base - fontAscent(bodyFont))), &dimBrush);
                g.DrawString(signedUec(c->delta).c_str(), -1, &deltaFont,
                             Gdiplus::RectF(left, ry, deltaRight - left, scaleF(20)), &rightLine, deltaBrush(c->delta));
                g.DrawString(aUec(c->balance).c_str(), -1, &figureFont,
                             Gdiplus::RectF(deltaRight, std::round(base - fontAscent(figureFont)), right - deltaRight,
                                            scaleF(18)),
                             &rightLine, &dimBrush);
                if (!c->what.empty()) {
                    const float whatY = std::round(base + scaleF(5));
                    wholeLineClip(g, view, whatY, whatY + scaleF(16));
                    const float pillW = drawSalePill(g, *c, right, whatY + fontAscent(smallFont));
                    g.DrawString(walletWhatW(c->what).c_str(), -1, &smallFont,
                                 Gdiplus::RectF(left + scaleF(8), whatY, wide - scaleF(8) - pillW, scaleF(16)),
                                 &oneLine, &faintBrush);
                }
                g.SetClip(view);
            }
            ry += rowH;
            ry += drawWalletPanel(g, *c, left, right, ry - scaleF(6), view);
        }
        y = list.GetBottom() + gap;
    }

    // ---- Summary: how long, what came of it an hour; then earned and spent
    // by kind ----
    if (summed >= 0) {
        const WalletDay& s = days[(size_t)summed];
        const bool going = live && summed == current;
        const long long end = going ? (std::max)(wallet_.now, s.to()) : s.to();
        // an hour's worth: of the hours in the game, not the ones between
        const long long seconds = periods ? sums.played : (std::max)(60LL, s.played(end));
        const Gdiplus::RectF head(cardX, y, cardW, scaleF(84));
        mainscanCard(g, head, px);
        const std::wstring name = periods ? std::wstring(periodName(period)) : nameOf(summed, going);
        g.DrawString(name.c_str(), -1, &labelFont, Gdiplus::PointF(left, y + scaleF(12)), &faintBrush);
        wchar_t lasted[48];
        printInto(lasted, 48, tr(L"%lld h %02lld min played"), seconds / 3600, seconds / 60 % 60);
        const std::wstring when = (periods ? periodDates(sums)
                                           : clockOf(s.from()) + L" \u2013 " + (going ? std::wstring(tr(L"now")) : clockOf(end))) +
                                  L"  \u00B7  " + lasted;
        g.DrawString(when.c_str(), -1, &smallFont, Gdiplus::RectF(left, y + scaleF(11), wide, scaleF(16)), &rightLine,
                     &faintBrush);
        const long long hourly = aUecAnHour(sums.total, seconds);
        const float base = std::round(y + scaleF(38) + fontAscent(sideFont));
        const std::wstring perHour = signedUec(hourly);
        g.DrawString(perHour.c_str(), -1, &sideFont, Gdiplus::PointF(left - scaleF(2), std::round(base - fontAscent(sideFont))),
                     deltaBrush(hourly));
        g.DrawString(tr(L"aUEC an hour"), -1, &bodyFont,
                     Gdiplus::PointF(left - scaleF(2) + lineWidth(g, perHour, sideFont), std::round(base - fontAscent(bodyFont))),
                     &dimBrush);
        g.DrawString((signedUec(sums.total) + tr(L" in all")).c_str(), -1, &figureFont,
                     Gdiplus::RectF(left, std::round(base - fontAscent(figureFont)), wide, scaleF(18)), &rightLine,
                     deltaBrush(sums.total));
        y = head.GetBottom() + gap;
        if (periods) {
            const Gdiplus::RectF chart(cardX, y, cardW, scaleF(BARS_CARD_H));
            drawWalletBars(g, chart, sums);
            y = chart.GetBottom() + gap;
        }
        y = drawWalletActivity(g, Gdiplus::RectF(cardX, y, cardW, 0.0f), activity, view);
        const auto side = [&](const wchar_t* title, const std::vector<std::pair<std::string, long long>>& rows) {
            const Gdiplus::RectF card(cardX, y, cardW, sideH(rows.size()));
            mainscanCard(g, card, px);
            long long sum = 0;
            for (const auto& r : rows) sum += r.second;
            wholeLineClip(g, view, y + scaleF(9), y + scaleF(27));
            g.DrawString(title, -1, &labelFont, Gdiplus::PointF(left, y + scaleF(12)), &faintBrush);
            g.DrawString(signedUec(sum).c_str(), -1, &figureFont, Gdiplus::RectF(left, y + scaleF(9), wide, scaleF(18)),
                         &rightLine, deltaBrush(sum));
            float ry = y + scaleF(38);
            wholeLineClip(g, view, ry, ry + scaleF(20));
            if (rows.empty()) {
                g.DrawString(tr(L"Nothing"), -1, &bodyFont, Gdiplus::PointF(left + scaleF(8), ry + scaleF(2)), &faintBrush);
            }
            for (const auto& r : rows) {
                wholeLineClip(g, view, ry, ry + scaleF(20));
                const float rowBase = ry + fontAscent(deltaFont);
                g.DrawString(shownW(r.first).c_str(), -1, &bodyFont,
                             Gdiplus::PointF(left + scaleF(8), std::round(rowBase - fontAscent(bodyFont))),
                             r.first == "Not known" ? &faintBrush : &textBrush);
                g.DrawString(signedUec(r.second).c_str(), -1, &deltaFont, Gdiplus::RectF(left, ry, wide, scaleF(20)),
                             &rightLine, deltaBrush(r.second));
                ry += rowStep;
            }
            g.SetClip(view);
            y = card.GetBottom() + gap;
        };
        side(tr(L"EARNED"), earned);
        side(tr(L"SPENT"), spent);
    }

    // ---- History: the days before, when and how much came of each ----
    if (history && shown < 0 && !earlier.empty()) {
        const Gdiplus::RectF list(cardX, y, cardW, contentH);
        mainscanCard(g, list, px);
        wholeLineClip(g, view, y + scaleF(9), y + scaleF(27));
        g.DrawString(current >= 0 ? tr(L"EARLIER DAYS") : tr(L"DAYS"), -1, &labelFont, Gdiplus::PointF(left, y + scaleF(12)),
                     &faintBrush);
        float ry = y + scaleF(38);
        for (const int i : earlier) {
            const WalletDay& s = days[(size_t)i];
            const Gdiplus::RectF row(cardX + scaleF(6), ry - scaleF(5), cardW - scaleF(12), rowStep - scaleF(2));
            g.SetClip(view);
            if (seen(row)) fillRoundRect(g, row, scaleF(R_CONTROL), COL_HOVER);
            wholeLineClip(g, view, ry, ry + scaleF(20));
            // the day and its times on the total's baseline
            const float textY = std::round(ry + fontAscent(deltaFont) - fontAscent(bodyFont));
            const std::wstring day = dayOf(s.from());
            g.DrawString(day.c_str(), -1, &bodyFont, Gdiplus::PointF(left + scaleF(8), textY), &textBrush);
            const std::wstring times = L"\u00B7  " + clockOf(s.from()) + L" \u2013 " + clockOf(s.to());
            g.DrawString(times.c_str(), -1, &bodyFont,
                         Gdiplus::PointF(left + scaleF(8) + lineWidth(g, day, bodyFont) + scaleF(4), textY), &dimBrush);
            g.DrawString(signedUec(s.total()).c_str(), -1, &deltaFont,
                         Gdiplus::RectF(left, ry, wide - scaleF(18), scaleF(20)), &rightLine, deltaBrush(s.total()));
            g.DrawString(L"\u203A", -1, &strongFont, Gdiplus::RectF(left, ry - scaleF(1), wide, scaleF(20)), &rightLine,
                         &faintBrush);
            hit(row, 0, i);
            ry += rowStep;
        }
    }
    g.Restore(unclipped);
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
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY + 1), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font tickFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT), greenBrush(COL_GREEN), redBrush(COL_RED);
    Gdiplus::StringFormat rightLine;
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    const float px = scaleF(1.0f);
    const float left = card.X + scaleF(12), right = card.GetRight() - scaleF(12), wide = right - left;
    mainscanCard(g, card, px);
    bool weeks = false;
    const std::vector<WalletBar> bars = walletBars(periodPicked(walletPeriod_), sums.days, weeks);
    if (bars.empty()) return;
    g.DrawString(weeks ? tr(L"WEEKS") : tr(L"DAYS"), -1, &labelFont, Gdiplus::PointF(left, card.Y + scaleF(12)), &faintBrush);
    const int best = walletBest(bars), worst = walletWorst(bars);
    if (best >= 0) {
        // "Best", its day and its figure, on one baseline right in the head
        const WalletBar& b = bars[(size_t)best];
        const std::wstring figure = signedUec(b.total);
        const float base = std::round(card.Y + scaleF(9) + fontAscent(figureFont));
        g.DrawString(figure.c_str(), -1, &figureFont,
                     Gdiplus::RectF(left, std::round(base - fontAscent(figureFont)), wide, scaleF(18)), &rightLine,
                     b.total > 0 ? &greenBrush : b.total < 0 ? &redBrush : &dimBrush);
        const std::wstring words = std::wstring(tr(L"Best")) + L"  \u00B7  " +
                                   (weeks ? fill(tr(L"week of {0}"), {dayOf(b.at)}) : dayOf(b.at));
        g.DrawString(words.c_str(), -1, &smallFont,
                     Gdiplus::RectF(left, std::round(base - fontAscent(smallFont)), wide - lineWidth(g, figure, figureFont),
                                    scaleF(16)),
                     &rightLine, &faintBrush);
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
    hairline(g, left, zero, right);
    const float col = wide / (float)bars.size();
    const float barW = (std::min)(scaleF(28), std::round(col * 0.6f)), markW = (std::min)(scaleF(12), barW);
    // a figure over each bar and a date under it where each fits its column
    std::vector<std::wstring> figures(bars.size()), dates(bars.size());
    float widest = 0.0f;
    for (size_t i = 0; i < bars.size(); i++) {
        dates[i] = dayOf(bars[i].at);
        widest = (std::max)(widest, lineWidth(g, dates[i], smallFont));
        if (bars[i].total == 0) continue;
        figures[i] = barFigure(bars[i].total);
        widest = (std::max)(widest, lineWidth(g, figures[i], tickFont));
    }
    const bool every = widest <= col;
    const auto centre = [&](size_t i) { return left + col * ((float)i + 0.5f); };
    const auto height = [&](const WalletBar& b) {
        return (std::max)(scaleF(3), (float)(perAuec * (double)std::llabs(b.total)));
    };
    for (size_t i = 0; i < bars.size(); i++) {
        const WalletBar& b = bars[i];
        const float cx = centre(i);
        if (b.total == 0) {
            fillRoundRect(g, Gdiplus::RectF(std::round(cx - markW / 2), zero - px, markW, scaleF(3)), px, COL_CARD_HI);
        } else {
            const float h = height(b);
            fillRoundRect(g, Gdiplus::RectF(std::round(cx - barW / 2), b.total > 0 ? zero - h : zero + px, barW, h),
                          scaleF(2), b.total > 0 ? COL_GREEN : COL_RED);
        }
    }
    // a text centred on `cx`, on the baseline `base`, kept inside the card;
    // where it went
    const auto place = [&](const std::wstring& text, const Gdiplus::Font& font, float cx, float base) {
        const float w = lineWidth(g, text, font);
        const float x = (std::max)(left, (std::min)(cx - w / 2, right - w));
        return Gdiplus::RectF(std::round(x), std::round(base - fontAscent(font)), w, fontAscent(font));
    };
    const auto figurePlace = [&](size_t i) {
        const WalletBar& b = bars[i];
        const float base = b.total > 0 ? zero - height(b) - scaleF(5) : zero + px + height(b) + scaleF(13);
        return place(figures[i], tickFont, centre(i), base);
    };
    for (size_t i = 0; i < bars.size(); i++) {
        if (!every && i != 0 && i != bars.size() / 2 && i + 1 != bars.size()) continue;
        const Gdiplus::RectF at = place(dates[i], smallFont, centre(i), card.Y + scaleF(BAR_DATES));
        g.DrawString(dates[i].c_str(), -1, &smallFont, Gdiplus::PointF(at.X, at.Y), &faintBrush);
    }
    // the figures over the bars up and under those down: each where all fit,
    // else the best's and the worst's - the worst's not where it would sit on
    // the best's
    std::vector<size_t> figured;
    if (every) {
        for (size_t i = 0; i < bars.size(); i++) figured.push_back(i);
    } else if (best >= 0) {
        figured.push_back((size_t)best);
        const Gdiplus::RectF a = figurePlace((size_t)best), b = figurePlace((size_t)worst);
        const bool apart = b.X >= a.GetRight() || a.X >= b.GetRight() || b.Y >= a.GetBottom() || a.Y >= b.GetBottom();
        if (worst != best && apart) figured.push_back((size_t)worst);
    }
    for (const size_t i : figured) {
        if (bars[i].total == 0) continue;
        const Gdiplus::RectF at = figurePlace(i);
        g.DrawString(figures[i].c_str(), -1, &tickFont, Gdiplus::PointF(at.X, at.Y), &dimBrush);
    }
}

}  // namespace SCMiner
