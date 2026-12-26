// The Wallet's Summary by activity (WalletActivity.h): the card BY ACTIVITY
// as the approved mockup has it - a row an activity with money or time in
// the period (Mining, Contracts, Trading, Other), its sum, and where time was
// recorded its time and aUEC an hour; one row opened at a time shows what it
// is made of (Mining: ORE SOLD, CONTRACTS, COSTS, TIME; Contracts: CONTRACTS;
// Trading: SOLD, BOUGHT; Other: EARNED, SPENT - each where it has rows).
#include "Cockpit.h"
#include "Lang.h"
#include "WalletActivity.h"
#include "WalletPeriods.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <string>
#include <vector>

namespace SCMiner {

namespace K = cockpit;

namespace {

// The panel at 100 % under the kit's head: a row, one with its time under the name, an opened row's section head
// and line, the room after a section and after the last, the panel's end under its last row
constexpr float ACT_ROW = 38.0f, ACT_ROW_TIMED = 46.0f, ACT_SECTION = 20.0f, ACT_LINE = 22.0f, ACT_SECTION_END = 6.0f,
                ACT_OPEN_END = 4.0f, ACT_CARD_END = 6.0f;
// Contracts opened: the biggest this many, then a line for the rest
constexpr size_t ACT_CONTRACTS_SHOWN = 8;
// How far a scroll view's edge may cut into a line, in px (ui-design.md, "clip:")
constexpr float CUT_TOLERATED = 1.0f;

const wchar_t* activityName(WalletActivity activity) {
    switch (activity) {
        case WalletActivity::Mining: return tr(L"Mining");
        case WalletActivity::Contracts: return tr(L"Contracts");
        case WalletActivity::Trading: return tr(L"Trading");
        case WalletActivity::Other: break;
    }
    return tr(L"Other");
}

// 6 h 40 min, 2 h 05 min, 20 min: a time played as the mockup has it (the
// time's existing keys)
std::wstring hoursW(long long seconds) {
    const long long hours = seconds / 3600, minutes = seconds / 60 % 60;
    if (hours == 0) return fill(tr(L"{0} min"), {std::to_wstring(minutes)});
    wchar_t mm[8];
    std::swprintf(mm, 8, L"%02lld", minutes);
    return fill(tr(L"{0} h {1} min"), {std::to_wstring(hours), mm});
}

// 35, 12.5: SCU as a terminal's deal has it
std::wstring scuW(double scu) {
    wchar_t s[32];
    if (std::fabs(scu - std::round(scu)) < 0.005) std::swprintf(s, 32, L"%.0f", scu);
    else std::swprintf(s, 32, L"%.2f", scu);
    std::wstring t = s;
    if (t.find(L'.') != std::wstring::npos) {
        while (t.back() == L'0') t.pop_back();
        if (t.back() == L'.') t.pop_back();
    }
    return t + tr(L" SCU");
}

// A commodity or a contract as the wallet names it: Bedrock's own words in the
// language, the game's names as they are
std::wstring nameW(const std::string& name) {
    if (name == "cargo") return tr(L"cargo");
    if (name == "Contract completed") return tr(L"Contract completed");
    return toW(name);
}

// A line of an opened row: the words left, the figure right in its colour
struct Line {
    std::wstring left, right;
    int tone;   // 1 green, -1 red, 0 dim
};
struct Section {
    const wchar_t* title;
    std::vector<Line> lines;
};

Line moneyLine(std::wstring left, long long money) {
    return {std::move(left), signedUec(money), money > 0 ? 1 : money < 0 ? -1 : 0};
}

// What an opened row shows, section by section - only those with lines
std::vector<Section> sectionsOf(WalletActivity activity, const ActivitySums& sums) {
    const std::wstring DOT = L"  \u00B7  ";
    std::vector<Section> out;
    const auto add = [&out](const wchar_t* title, std::vector<Line> lines) {
        if (!lines.empty()) out.push_back({title, std::move(lines)});
    };
    const auto goods = [&](const std::vector<ActivityRow>& rows) {
        std::vector<Line> lines;
        for (const ActivityRow& r : rows) lines.push_back(moneyLine(nameW(r.name) + DOT + scuW(r.scu), r.aUec));
        return lines;
    };
    const auto contracts = [&](const std::vector<ActivityRow>& rows, size_t most) {
        std::vector<Line> lines;
        long long rest = 0;
        for (size_t i = 0; i < rows.size(); i++) {
            if (i < most) lines.push_back(moneyLine(nameW(rows[i].name), rows[i].aUec));
            else rest += rows[i].aUec;
        }
        if (rows.size() > most) lines.push_back(moneyLine(fill(tr(L"{0} more"), {std::to_wstring(rows.size() - most)}), rest));
        return lines;
    };
    const auto kinds = [&](const std::vector<ActivityRow>& rows) {
        std::vector<Line> lines;
        for (const ActivityRow& r : rows) lines.push_back(moneyLine(shownW(r.name), r.aUec));
        return lines;
    };
    switch (activity) {
        case WalletActivity::Mining: {
            add(tr(L"ORE SOLD"), goods(sums.oreSold));
            add(tr(L"CONTRACTS"), contracts(sums.orders, sums.orders.size()));
            std::vector<Line> costs;
            for (const ActivityRow& r : sums.costs) {
                std::wstring words = r.name == "Refinery"          ? std::wstring(tr(L"Refinery"))
                                     : r.name == "Insurance claim" ? std::wstring(tr(L"Insurance claim"))
                                                                   : shownW(r.name);
                if (r.name == "Refinery") {
                    words += DOT + (r.count == 1 ? std::wstring(tr(L"1 order")) : std::to_wstring(r.count) + L" " + tr(L"orders"));
                }
                if (!r.detail.empty()) words += DOT + toW(r.detail);
                costs.push_back(moneyLine(words, r.aUec));
            }
            add(tr(L"COSTS"), costs);
            std::vector<Line> time;
            for (const ActivityRow& r : sums.ships) {
                if (r.seconds > 0) time.push_back({toW(r.name), hoursW(r.seconds), 0});
            }
            add(tr(L"TIME"), time);
            break;
        }
        case WalletActivity::Contracts:
            add(tr(L"CONTRACTS"), contracts(sums.contracts, ACT_CONTRACTS_SHOWN));
            break;
        case WalletActivity::Trading:
            add(tr(L"SOLD"), goods(sums.sold));
            add(tr(L"BOUGHT"), goods(sums.bought));
            break;
        case WalletActivity::Other:
            add(tr(L"EARNED"), kinds(sums.earned));
            add(tr(L"SPENT"), kinds(sums.spent));
            break;
    }
    return out;
}

// The activities with a row: money or time in the period
std::vector<WalletActivity> rowsOf(const ActivitySums& sums) {
    std::vector<WalletActivity> rows;
    for (int a = 0; a < WALLET_ACTIVITIES; a++) {
        const WalletActivity activity = (WalletActivity)a;
        if (sums.seconds[a] > 0 || !sectionsOf(activity, sums).empty()) rows.push_back(activity);
    }
    return rows;
}

// An opened row's height under it, at 100 %
float openHeight(const std::vector<Section>& sections) {
    float h = ACT_OPEN_END;
    for (const Section& s : sections) h += ACT_SECTION + (float)s.lines.size() * ACT_LINE + ACT_SECTION_END;
    return h;
}

}  // namespace

ActivitySums MinerGUI::walletActivitySums(const WalletPeriodSums& sums) const {
    std::vector<const Wallet::Session*> sessions;
    for (const size_t i : sums.dayIndexes) {
        if (i >= walletDays_.size()) continue;
        for (const Wallet::Session& s : walletDays_[i].sessions) sessions.push_back(&s);
    }
    return activitySums(sessions, walletGoods(wallet_.sessions, wallet_.now));
}

float MinerGUI::walletActivityHeight(const ActivitySums& sums) const {
    const std::vector<WalletActivity> rows = rowsOf(sums);
    if (rows.empty()) return 0.0f;
    float h = K::HEAD_H + 1.0f + ACT_CARD_END;
    for (const WalletActivity a : rows) {
        long long perHour = 0;
        h += activityAnHour(sums, a, perHour) ? ACT_ROW_TIMED : ACT_ROW;
        if ((int)a != walletActivityOpen_) continue;
        const std::vector<Section> sections = sectionsOf(a, sums);
        if (!sections.empty()) h += openHeight(sections);
    }
    return scaleF(h) + scaleF(12);   // (and the gap under it, as under the panels before it)
}

float MinerGUI::drawWalletActivity(Gdiplus::Graphics& g, const Gdiplus::RectF& at, const ActivitySums& sums,
                                  const Gdiplus::RectF& view) {
    const float y = at.Y;
    const std::vector<WalletActivity> rows = rowsOf(sums);
    if (rows.empty()) return y;
    const float px = scaleF(1.0f);
    const float x0 = at.X + K::PANEL_PAD * px, x1 = at.GetRight() - K::PANEL_PAD * px;
    const float sumRight = x1 - scaleF(16);   // the chevron stands right of the sums
    const auto tone = [](int t) { return t > 0 ? COL_GREEN : t < 0 ? COL_RED : COL_TEXT_DIM; };
    const Gdiplus::RectF card(at.X, y, at.Width, walletActivityHeight(sums) - scaleF(12));
    K::panel(g, px, card.X, y, card.Width, card.Height);
    // each line drawn whole or not at all where the view's edge would cut it
    const auto whole = [&](float base) { wholeLineClip(g, view, base - scaleF(16), base + scaleF(5)); };
    wholeLineClip(g, view, y + scaleF(9), y + scaleF(27));
    const K::Head head = K::panelHead(g, px, card.X, y, card.Width, K::Icon::Pulse, tr(L"BY ACTIVITY"));
    const bool pointed = view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
    float ry = head.content;
    for (const WalletActivity a : rows) {
        g.SetClip(view);
        const std::vector<Section> sections = sectionsOf(a, sums);
        const bool open = (int)a == walletActivityOpen_ && !sections.empty();
        long long perHour = 0;
        const bool timed = activityAnHour(sums, a, perHour);
        const Gdiplus::RectF row(card.X, ry, card.Width, scaleF(timed ? ACT_ROW_TIMED : ACT_ROW));
        if (open || (!sections.empty() && pointed && isHot(hoverMain_, row))) {
            K::rowGround(g, px, row.X, ry + 1.0f, row.Width, row.Height - 1.0f,
                         open ? K::RowKind::Selected : K::RowKind::Hovered);
        }
        if (a != rows.front()) K::rowRule(g, px, card.X, ry, card.Width);
        const long long money = sums.aUec[(int)a];
        const float base = ry + scaleF(timed ? 19.0f : 24.0f);
        whole(base);
        K::text(g, px, x0, base, activityName(a), K::Style::Strong);
        K::text(g, px, sumRight, base, signedUec(money), K::Style::Number, tone(money > 0 ? 1 : money < 0 ? -1 : 0),
                K::Align::Right);
        if (!sections.empty()) {
            K::chevron(g, px, x1 - scaleF(4), base - scaleF(4), open ? K::Direction::Down : K::Direction::Right);
        }
        // the time recorded, and what an hour of it brought (Other: the time alone)
        if (timed) {
            whole(ry + scaleF(37));
            const float next = K::iconValue(g, px, x0, ry + scaleF(37), K::Icon::Clock, hoursW(sums.seconds[(int)a]));
            if (a != WalletActivity::Other) {
                K::iconValue(g, px, next + scaleF(16), ry + scaleF(37), K::Icon::Coin, aUec(perHour) + L" " + tr(L"an hour"));
            }
        }
        if (!sections.empty()) walletHit(row, view, 30, (int)a);
        ry += row.Height;
        if (!open) continue;
        for (const Section& s : sections) {
            whole(ry + scaleF(14));
            K::groupLabel(g, px, x0, ry + scaleF(14), s.title);
            ry += scaleF(ACT_SECTION);
            for (const Line& l : s.lines) {
                whole(ry + scaleF(15));
                const float room = sumRight - K::textWidth(g, px, l.right, K::Style::Value) - scaleF(8) - x0;
                K::text(g, px, x0, ry + scaleF(15), K::cut(g, px, l.left, K::Style::Body, room), K::Style::Body, COL_TEXT_DIM);
                K::text(g, px, sumRight, ry + scaleF(15), l.right, K::Style::Value, tone(l.tone), K::Align::Right);
                ry += scaleF(ACT_LINE);
            }
            ry += scaleF(ACT_SECTION_END);
        }
        ry += scaleF(ACT_OPEN_END);
    }
    g.SetClip(view);
    return card.GetBottom() + scaleF(12);
}

std::pair<float, float> MinerGUI::wholeLineSpan(float viewTop, float viewBottom, float top, float bottom) {
    float y0 = viewTop, y1 = viewBottom;
    if (bottom - y1 > CUT_TOLERATED && top < y1) y1 = (std::max)(y0, std::floor(top));
    if (y0 - top > CUT_TOLERATED && bottom > y0) y0 = (std::min)(y1, std::ceil(bottom));
    return {y0, y1};
}

Gdiplus::RectF MinerGUI::wholeLineClip(Gdiplus::Graphics& g, const Gdiplus::RectF& view, float top, float bottom) {
    const auto [y0, y1] = wholeLineSpan(view.Y, view.GetBottom(), top, bottom);
    const Gdiplus::RectF clip(view.X, y0, view.Width, y1 - y0);
    g.SetClip(clip);
    return clip;
}

void MinerGUI::walletActivityForShot(int activity) {
    walletActivityOpen_ = activity >= 0 && activity < WALLET_ACTIVITIES ? activity : -1;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

}  // namespace SCMiner
