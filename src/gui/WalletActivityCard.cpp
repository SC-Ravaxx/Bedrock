// The Wallet's Summary by activity (WalletActivity.h): the card BY ACTIVITY
// as the approved mockup has it - a row an activity with money or time in
// the period (Mining, Contracts, Trading, Other), its sum, and where time was
// recorded its time and aUEC an hour; one row opened at a time shows what it
// is made of (Mining: ORE SOLD, CONTRACTS, COSTS, TIME; Contracts: CONTRACTS;
// Trading: SOLD, BOUGHT; Other: EARNED, SPENT - each where it has rows).
#include "GuiInternal.h"
#include "Lang.h"
#include "WalletActivity.h"
#include "WalletPeriods.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <string>
#include <vector>

namespace SCMiner {

namespace {

// The card at 100 % as the mockup has it: the head over the first row, a
// row, an opened row's section head and line, the room after a section and
// after the last, the card's end under its last row
constexpr float ACT_HEAD = 40.0f, ACT_ROW = 45.0f, ACT_SECTION = 20.0f, ACT_LINE = 22.0f, ACT_SECTION_END = 6.0f,
                ACT_OPEN_END = 4.0f, ACT_CARD_END = 6.0f;
// Contracts opened: the biggest this many, then a line for the rest
constexpr size_t ACT_CONTRACTS_SHOWN = 8;
// A line's box in ems as GDI+ lays it out (Segoe UI 1.33, with room), and how
// far a scroll view's edge may cut into it, in px (ui-design.md, "clip:")
constexpr float LINE_BOX = 1.4f, CUT_TOLERATED = 1.0f;

const wchar_t* activityName(WalletActivity activity) {
    switch (activity) {
        case WalletActivity::Mining: return tr(L"Mining");
        case WalletActivity::Contracts: return tr(L"Contracts");
        case WalletActivity::Trading: return tr(L"Trading");
        case WalletActivity::Other: break;
    }
    return tr(L"Other");
}

std::wstring aUecW(long long v) {
    std::wstring s = std::to_wstring(v < 0 ? -v : v);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert((size_t)i, L",");
    return (v < 0 ? L"\u2212" : L"") + s;
}

std::wstring signedW(long long v) { return (v > 0 ? L"+" : L"") + aUecW(v); }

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
    return t + L" SCU";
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

Line moneyLine(std::wstring left, long long aUec) { return {std::move(left), signedW(aUec), aUec > 0 ? 1 : aUec < 0 ? -1 : 0}; }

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
    float h = ACT_HEAD + (float)rows.size() * ACT_ROW + ACT_CARD_END;
    for (const WalletActivity a : rows) {
        if ((int)a != walletActivityOpen_) continue;
        const std::vector<Section> sections = sectionsOf(a, sums);
        if (!sections.empty()) h += openHeight(sections);
    }
    return scaleF(h) + scaleF(12);   // (and the gap under it, as under the cards before it)
}

float MinerGUI::drawWalletActivity(Gdiplus::Graphics& g, const Gdiplus::RectF& at, const ActivitySums& sums,
                                  const Gdiplus::RectF& view) {
    const float y = at.Y;
    const std::vector<WalletActivity> rows = rowsOf(sums);
    if (rows.empty()) return y;
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font bodyFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font sumFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY + 1), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT), greenBrush(COL_GREEN),
        redBrush(COL_RED);
    const auto toneBrush = [&](int tone) -> const Gdiplus::Brush& {
        return tone > 0 ? greenBrush : tone < 0 ? redBrush : dimBrush;
    };
    const float px = scaleF(1.0f);
    const float left = at.X + scaleF(12), right = at.GetRight() - scaleF(12);
    // where the mockup puts the ink: a row's words and its sum, the mark
    // right of it, an opened row's lines
    const float nameX = left + scaleF(11), sumRight = right - scaleF(19), markRight = right - scaleF(3),
                lineX = left + scaleF(19);
    const Gdiplus::RectF card(at.X, y, at.Width, walletActivityHeight(sums) - scaleF(12));
    mainscanCard(g, card, px);
    // each line drawn whole or not at all where the view's edge would cut it
    const auto whole = [&](float base, const Gdiplus::Font& font) {
        const float top = std::round(base - fontAscent(font));
        wholeLineClip(g, view, top, top + font.GetSize() * LINE_BOX);
    };
    wholeLineClip(g, view, y + scaleF(12), y + scaleF(12) + labelFont.GetSize() * LINE_BOX);
    g.DrawString(tr(L"BY ACTIVITY"), -1, &labelFont, Gdiplus::PointF(left, y + scaleF(12)), &faintBrush);
    const bool pointed = view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
    float ry = y + scaleF(ACT_HEAD);
    for (const WalletActivity a : rows) {
        g.SetClip(view);
        const std::vector<Section> sections = sectionsOf(a, sums);
        const bool open = (int)a == walletActivityOpen_ && !sections.empty();
        const Gdiplus::RectF row(at.X + scaleF(6), ry - scaleF(6), at.Width - scaleF(12), scaleF(42));
        if (open) fillRoundRect(g, row, scaleF(R_CONTROL), COL_CARD_HI);
        else if (!sections.empty() && pointed && isHot(hoverMain_, row)) fillRoundRect(g, row, scaleF(R_CONTROL), COL_HOVER);
        const long long money = sums.aUec[(int)a];
        whole(ry + scaleF(13), sumFont);
        drawOnBaseline(g, activityName(a), bodyFont, textBrush, nameX, ry + scaleF(12));
        drawOnBaselineRight(g, signedW(money), sumFont, toneBrush(money > 0 ? 1 : money < 0 ? -1 : 0), left, sumRight,
                            ry + scaleF(13));
        if (!sections.empty() && !open) drawOnBaselineRight(g, L"\u203A", markFont, faintBrush, left, markRight, ry + scaleF(13));
        // the time recorded, and what an hour of it brought (Other: the time alone)
        long long perHour = 0;
        if (activityAnHour(sums, a, perHour)) {
            std::wstring words = hoursW(sums.seconds[(int)a]);
            if (a != WalletActivity::Other) words += L"  \u00B7  " + aUecW(perHour) + L" " + tr(L"an hour");
            whole(ry + scaleF(28), smallFont);
            drawOnBaseline(g, words, smallFont, faintBrush, nameX, ry + scaleF(28));
        }
        if (!sections.empty()) {
            const float y0 = (std::max)(row.Y, view.Y), y1 = (std::min)(row.GetBottom(), view.GetBottom());
            if (y1 - y0 >= 1.0f) walletHits_.push_back({Gdiplus::RectF(row.X, y0, row.Width, y1 - y0), 30, (int)a});
        }
        ry += scaleF(ACT_ROW);
        if (!open) continue;
        for (const Section& s : sections) {
            whole(ry + scaleF(12), labelFont);
            drawOnBaseline(g, s.title, labelFont, faintBrush, lineX, ry + scaleF(12));
            ry += scaleF(ACT_SECTION);
            for (const Line& l : s.lines) {
                whole(ry + scaleF(13), figureFont);
                drawOnBaseline(g, l.left, bodyFont, dimBrush, lineX, ry + scaleF(13));
                drawOnBaselineRight(g, l.right, figureFont, toneBrush(l.tone), lineX, sumRight, ry + scaleF(13));
                ry += scaleF(ACT_LINE);
            }
            ry += scaleF(ACT_SECTION_END);
        }
        ry += scaleF(ACT_OPEN_END);
    }
    g.SetClip(view);
    return card.GetBottom() + scaleF(12);
}

void MinerGUI::wholeLineClip(Gdiplus::Graphics& g, const Gdiplus::RectF& view, float top, float bottom) {
    float y0 = view.Y, y1 = view.GetBottom();
    if (bottom - y1 > CUT_TOLERATED && top < y1) y1 = (std::max)(y0, std::floor(top));
    if (y0 - top > CUT_TOLERATED && bottom > y0) y0 = (std::min)(y1, std::ceil(bottom));
    g.SetClip(Gdiplus::RectF(view.X, y0, view.Width, y1 - y0));
}

bool MinerGUI::closeWalletActivity() {
    if (walletActivityOpen_ < 0 || !walletPage_ || !railShown()) return false;
    walletActivityOpen_ = -1;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void MinerGUI::walletActivityForShot(int activity) {
    walletActivityOpen_ = activity >= 0 && activity < WALLET_ACTIVITIES ? activity : -1;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

}  // namespace SCMiner
