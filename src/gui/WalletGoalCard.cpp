// The Wallet's savings goal on the page (WalletGoal.h): its row in the balance
// card - GOAL, the goal's name, how much of it the balance holds and the hours
// left at the last 7 days' pace, a bar; without a goal "Set a goal" - and the
// picker a click on the row opens in the page's place under the card: Ship
// (UEX's prices), Gear (the Gear page's items) or an Amount typed. The row
// shows with LIVE's wallet alone; the picker is the PC's, the phone's page
// shows a goal's row and nothing to set one with.
#include "Cockpit.h"
#include "Lang.h"
#include "TextField.h"
#include "WalletGoal.h"
#include "WalletPeriods.h"
#include "WhereToBuy.h"

#include <algorithm>
#include <cmath>

namespace SCMiner {

namespace K = cockpit;

namespace {

// The page's hit kinds 45-49 (WalletHit): the goal's row, Remove goal, a
// segment of the picker, a row of its list
constexpr int HIT_GOAL = 45, HIT_REMOVE = 46, HIT_TAB = 47, HIT_PICK = 48;

// The goal's row at 100 %, from the approved sheet: the words' baseline under its rule, the button's middle, the
// bar's top under the baseline; the row with the bar, and the row without a goal
constexpr float GOAL_BASE = 20.0f, GOAL_MID = 16.0f, GOAL_BAR = 8.0f, GOAL_ROW_H = 39.0f, GOAL_NONE_H = 34.0f;

// The picker at 100 %, under the kit's head: the segments' and the field's tops and the segments' height (a tab
// row keeps its 28), the first row, a row's step, its two baselines and the price's, the foot's baseline under the
// rows and the room under it
constexpr float PICK_SEGS = 41.0f, PICK_SEGS_H = 28.0f, PICK_FIELD = 77.0f, PICK_ROWS = 109.0f, PICK_STEP = 44.0f,
                PICK_NAME = 19.0f, PICK_SHARE = 35.0f, PICK_PRICE = 27.0f, PICK_FOOT = 18.0f, PICK_FOOT_H = 22.0f,
                PICK_END = 10.0f;
// ...what may be typed into its field
constexpr size_t GOAL_TYPED_MOST = 32;

GoalKind kindOfTab(int tab) { return tab == 1 ? GoalKind::Gear : tab == 2 ? GoalKind::Amount : GoalKind::Ship; }

int tabOfKind(GoalKind kind) { return kind == GoalKind::Gear ? 1 : kind == GoalKind::Amount ? 2 : 0; }

// A goal's or a row's name: UEX's, or for a sum the sum in aUEC
std::wstring goalNameW(const std::string& name, long long price) {
    if (!name.empty()) return toW(name);
    return formatNumber(price) + L" " + tr(L"aUEC");
}

std::wstring shareW(int share) { return fill(tr(L"{0} %"), {std::to_wstring(share)}); }

}  // namespace

void MinerGUI::loadWalletGoal() { walletGoal_ = readWalletGoal(AppPaths::file(WALLET_GOAL_FILE)); }

void MinerGUI::keepWalletGoal(const WalletGoal& goal) {
    walletGoal_ = goal;
    writeWalletGoal(AppPaths::file(WALLET_GOAL_FILE), goal);
}

void MinerGUI::setWalletGoalShips(std::shared_ptr<const std::vector<GoalItem>> ships, const std::string& note) {
    walletGoalShips_ = std::move(ships);
    walletGoalShipsNote_ = note;
    if (walletGoalShips_ && refreshGoalPrice(walletGoal_, GoalKind::Ship, *walletGoalShips_)) keepWalletGoal(walletGoal_);
    if (walletPage_ && hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    walletWindowRepaint();
}

void MinerGUI::refreshWalletGoalGear() {
    if (!gearShops_ || gearShops_ == walletGoalGearFrom_) return;
    walletGoalGearFrom_ = gearShops_;
    if (refreshGoalPrice(walletGoal_, GoalKind::Gear, gearGoalItems(*gearShops_))) keepWalletGoal(walletGoal_);
}

bool MinerGUI::walletGoalPickerUp() const {
    return walletGoalOpen_ && !phonePainting_ && walletGoalShown(wallet_.channel) && walletCurrent() >= 0;
}

bool MinerGUI::walletGoalShipsWanted() const {
    return ((walletPage_ && railShown()) || walletWindowUp()) && walletGoalPickerUp() && walletGoalTab_ == 0;
}

bool MinerGUI::walletGoalTyping() const {
    return walletPage_ && railShown() && walletGoalPickerUp() &&
           !(keysOpen_ || aboutOpen_ || backupOpen_ || whatsNewOpen_ || uexWelcome_.step || loadoutOpen_);
}

float MinerGUI::walletGoalRowHeight() {
    if (!walletGoalShown(wallet_.channel)) return 0.0f;
    if (walletGoal_.set()) return scaleF(GOAL_ROW_H);
    return phonePainting_ ? 0.0f : scaleF(GOAL_NONE_H);   // (nothing to set one with on the phone)
}

void MinerGUI::drawWalletGoalRow(Gdiplus::Graphics& g, float cardX, float cardW, float top, long long balance) {
    const float px = scaleF(1.0f);
    const float x0 = cardX + K::PANEL_PAD * px, x1 = cardX + cardW - K::PANEL_PAD * px;
    K::rowRule(g, px, cardX, top, cardW);
    const Gdiplus::RectF row(cardX + 1.0f, top + 1.0f, cardW - 2.0f, walletGoalRowHeight() - 1.0f);
    const bool hot = !phonePainting_ && isHot(hoverMain_, row);
    if (!phonePainting_) walletHits_.push_back({row, HIT_GOAL, 0});
    const float base = top + scaleF(GOAL_BASE);
    const float named = K::groupLabel(g, px, x0, base, tr(L"GOAL"));
    if (!walletGoal_.set()) {
        K::button(g, px, x1, top + scaleF(GOAL_MID), tr(L"Set a goal"), {.hover = hot});
        return;
    }
    // how far: the share, and the hours left at the pace of the last 7 days
    const long long price = walletGoal_.price;
    const bool live = wallet_.mode == WalletView::Live && !walletDays_.empty();
    const long long perHour = goalPerHour(walletPeriodSums(WalletPeriod::Week, walletDays_, wallet_.now, live));
    const Gdiplus::Color ink = hot ? COL_TEXT : COL_TEXT_DIM;
    float from = x1;
    if (const long long hours = goalHours(balance, price, perHour); hours > 0) {
        const std::wstring left = fill(tr(L"about {0} h"), {formatNumber((std::min)(hours, GOAL_MOST))});
        from = x1 - K::iconValueWidth(g, px, left);
        K::iconValue(g, px, from, base, K::Icon::Hourglass, left, ink);
        from -= scaleF(16);
    }
    from = K::text(g, px, from, base, shareW(goalShare(balance, price)), K::Style::Small, ink, K::Align::Right);
    const float nameX = named + scaleF(8);
    K::text(g, px, nameX, base, K::cut(g, px, goalNameW(walletGoal_.name, price), K::Style::Body, from - scaleF(8) - nameX),
            K::Style::Body);
    // ...and the bar, amber as far as the balance goes
    K::segBar(g, px, x0, base + scaleF(GOAL_BAR), x1 - x0, (double)balance / (double)price, {.partial = true});
}

void MinerGUI::drawWalletGoalPicker(Gdiplus::Graphics& g, float cardX, float cardW, float top, int ch, long long balance) {
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY + 1), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const float px = scaleF(1.0f);
    const float x0 = cardX + K::PANEL_PAD * px, x1 = cardX + cardW - K::PANEL_PAD * px, wide = x1 - x0;
    const GoalKind kind = kindOfTab(walletGoalTab_);

    // the list of the tab: what is typed narrows it, the cheapest first; an
    // amount is the sum typed
    const std::string typed = Chars::toUtf8(Chars::fromWide(walletGoalTyped_));
    std::wstring status;   // in the list's place while there is none
    walletGoalRows_.clear();
    if (kind == GoalKind::Ship) {
        if (walletGoalShips_) walletGoalRows_ = goalItemsShown(*walletGoalShips_, typed);
        else status = walletGoalShipsNote_.empty() ? std::wstring(tr(L"Loading from UEX"))
                                                   : tr(L"UEX unreachable: ") + shownW(walletGoalShipsNote_);
    } else if (kind == GoalKind::Gear) {
        if (gearShops_) walletGoalRows_ = goalItemsShown(gearGoalItems(*gearShops_), typed);
        else status = gearShopsNote_.empty() ? std::wstring(tr(L"Loading from UEX"))
                                             : tr(L"UEX unreachable: ") + shownW(gearShopsNote_);
    } else if (const long long sum = parseGoalAmount(typed); sum > 0) {
        walletGoalRows_.push_back({std::string(), sum, 0});
    }
    if (status.empty() && walletGoalRows_.empty() && kind != GoalKind::Amount) status = tr(L"No match");
    const bool foot = kind != GoalKind::Amount && status.empty();

    // the panel as tall as its rows, to the window's foot at the most; the rows
    // under the field scroll (the page's wheel)
    const float rowsH = (float)walletGoalRows_.size() * scaleF(PICK_STEP) + (status.empty() ? 0.0f : scaleF(PICK_STEP));
    const float natural = scaleF(PICK_ROWS) + rowsH + (foot ? scaleF(PICK_FOOT_H) : 0.0f) + scaleF(PICK_END);
    const float most = (std::max)(scaleF(PICK_ROWS + PICK_STEP + PICK_END), (float)ch - scaleF(12) - top);
    const float height = (std::min)(natural, most);
    walletScroll_ = std::clamp(walletScroll_, 0.0f, (std::max)(0.0f, natural - height));
    K::panel(g, px, cardX, top, cardW, height);
    K::panelHead(g, px, cardX, top, cardW, K::Icon::Target, tr(L"GOAL"));

    // Remove goal at the head's right where there is one
    if (walletGoal_.set()) {
        const std::wstring remove = tr(L"Remove goal");
        const float w = K::textWidth(g, px, remove, K::Style::Small);
        const Gdiplus::RectF hitAt(x1 - w - scaleF(6), top + scaleF(6), w + scaleF(12), scaleF(22));
        K::text(g, px, x1, top + scaleF(21), remove, K::Style::Small,
                isHot(hoverMain_, hitAt) ? COL_TEXT : COL_TEXT_DIM, K::Align::Right);
        walletHits_.push_back({hitAt, HIT_REMOVE, 0});
    }
    // Ship | Gear | Amount
    {
        std::vector<Segment> segs(3);
        segs[0].text = tr(L"Ship");
        segs[1].text = tr(L"Gear");
        segs[2].text = tr(L"Amount");
        segs[(size_t)std::clamp(walletGoalTab_, 0, 2)].on = true;
        const std::vector<Gdiplus::RectF> places = drawSegmented(g, x0, std::round(top + scaleF(PICK_SEGS)),
                                                                 scaleF(PICK_SEGS_H), segs, buttonFont, figureFont,
                                                                 scaleF(10), px, hoverMain_);
        for (size_t k = 0; k < places.size(); k++) walletHits_.push_back({places[k], HIT_TAB, (int)k});
    }
    // the field: what is typed, else what it is for; the caret once typing has begun
    {
        const K::Field how{.hint = kind == GoalKind::Ship   ? tr(L"Search ships")
                                   : kind == GoalKind::Gear ? tr(L"Search gear")
                                                            : tr(L"Amount in aUEC"),
                           .focus = !walletGoalTyped_.empty(),
                           .hover = hoverMain_};
        const float y = std::round(top + scaleF(PICK_FIELD));
        if (kind == GoalKind::Amount) K::field(g, px, x0, y, wide, walletGoalTyped_, how);
        else K::searchField(g, px, x0, y, wide, walletGoalTyped_, how);
    }

    // the rows: the name, the share the balance holds of it under it, the
    // price at the right; the goal's on the picked look
    const float viewTop = std::round(top + scaleF(PICK_ROWS) - scaleF(4));
    const Gdiplus::RectF view(cardX, viewTop, cardW, (std::max)(0.0f, top + height - scaleF(PICK_END) - viewTop));
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(view);
    float y = top + scaleF(PICK_ROWS) - walletScroll_;
    // each line whole or not at all at the view's edges (wholeLineClip): a row's two lines and price together
    if (!status.empty()) {
        wholeLineClip(g, view, y + scaleF(PICK_PRICE - 11), y + scaleF(PICK_PRICE + 4));
        K::text(g, px, x0, y + scaleF(PICK_PRICE), K::cut(g, px, status, K::Style::Small, wide), K::Style::Small,
                COL_TEXT_FAINT);
    }
    for (size_t i = 0; i < walletGoalRows_.size(); i++, y += scaleF(PICK_STEP)) {
        const GoalItem& item = walletGoalRows_[i];
        const Gdiplus::RectF row(cardX, y, cardW, scaleF(PICK_STEP));
        if (row.GetBottom() < view.Y || row.Y > view.GetBottom()) continue;
        const bool picked = isGoalItem(walletGoal_, kind, item);
        const bool hot = isHot(hoverMain_, row) && view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
        g.SetClip(view);
        if (picked || hot) {
            K::rowGround(g, px, cardX, y + 1.0f, cardW, row.Height - 1.0f,
                         picked ? K::RowKind::Selected : K::RowKind::Hovered);
        }
        K::rowRule(g, px, cardX, y, cardW);
        wholeLineClip(g, view, y + scaleF(PICK_NAME - 13), y + scaleF(PICK_SHARE + 4));
        const std::wstring price = kind == GoalKind::Amount ? std::wstring() : formatNumber(item.price);
        const float priceW = price.empty() ? 0.0f : K::textWidth(g, px, price, K::Style::Number) + scaleF(8);
        K::text(g, px, x0, y + scaleF(PICK_NAME),
                K::cut(g, px, goalNameW(item.name, item.price), K::Style::Strong, wide - priceW), K::Style::Strong);
        K::text(g, px, x0, y + scaleF(PICK_SHARE), shareW(goalShare(balance, item.price)), K::Style::Small, COL_TEXT_FAINT);
        K::text(g, px, x1, y + scaleF(PICK_PRICE), price, K::Style::Number, picked ? COL_ACCENT : COL_TEXT, K::Align::Right);
        walletHit(row, view, HIT_PICK, (int)i);
    }
    if (foot) {
        const std::wstring words = std::wstring(tr(L"UEX prices")) + L"  \u00B7  " + tr(L"cheapest shop");
        wholeLineClip(g, view, y + scaleF(PICK_FOOT - 11), y + scaleF(PICK_FOOT + 4));
        K::text(g, px, x0, y + scaleF(PICK_FOOT), words, K::Style::Small, COL_TEXT_FAINT);
    }
    g.Restore(unclipped);
}

void MinerGUI::openWalletGoalPicker(bool open) {
    walletGoalOpen_ = open;
    walletGoalTab_ = walletGoal_.set() ? tabOfKind(walletGoal_.kind) : 0;
    walletGoalTyped_.clear();
    walletScroll_ = 0.0f;
}

void MinerGUI::pressWalletGoal(int kind, int value) {
    if (phoneTapping_) return;   // (the PC's: the phone's page has nothing to set one with)
    if (kind == HIT_GOAL) {
        openWalletGoalPicker(!walletGoalOpen_);
    } else if (kind == HIT_REMOVE) {
        keepWalletGoal(WalletGoal());
        openWalletGoalPicker(false);
    } else if (kind == HIT_TAB && value >= 0 && value <= 2 && value != walletGoalTab_) {
        walletGoalTab_ = value;
        walletGoalTyped_.clear();
        walletScroll_ = 0.0f;
    } else if (kind == HIT_PICK && value >= 0 && value < (int)walletGoalRows_.size()) {
        pickWalletGoal(walletGoalRows_[(size_t)value]);
    }
}

void MinerGUI::pickWalletGoal(const GoalItem& item) {
    WalletGoal goal;
    goal.kind = kindOfTab(walletGoalTab_);
    goal.name = goal.kind == GoalKind::Amount ? std::string() : item.name;
    goal.price = item.price;
    goal.uexId = goal.kind == GoalKind::Ship ? item.uexId : 0;
    keepWalletGoal(goal);
    openWalletGoalPicker(false);
}

void MinerGUI::walletGoalChar(HWND hwnd, wchar_t c) {
    if (c == VK_BACK) {
        if (!walletGoalTyped_.empty()) walletGoalTyped_.pop_back();
    } else if (c >= L' ' && walletGoalTyped_.size() < GOAL_TYPED_MOST) {
        walletGoalTyped_ += c;
    } else {
        return;   // (Enter and Esc are keys: walletGoalKey)
    }
    walletScroll_ = 0.0f;
    InvalidateRect(hwnd, nullptr, FALSE);
}

bool MinerGUI::walletGoalKey(HWND hwnd, WPARAM key) {
    if (key == VK_ESCAPE) {
        openWalletGoalPicker(false);
    } else if (key == VK_RETURN) {
        // a sum typed set; in a list, the first of what was typed for
        if (walletGoalRows_.empty() || (walletGoalTyped_.empty() && walletGoalTab_ != 2)) return true;
        pickWalletGoal(walletGoalRows_.front());
    } else {
        return false;
    }
    InvalidateRect(hwnd, nullptr, FALSE);
    return true;
}

void MinerGUI::walletGoalForShot(const WalletGoal& goal) {
    walletGoal_ = goal;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::walletGoalPickForShot(bool open, int tab, const std::wstring& typed) {
    openWalletGoalPicker(open);
    walletGoalTab_ = std::clamp(tab, 0, 2);
    walletGoalTyped_ = typed;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

}  // namespace SCMiner
