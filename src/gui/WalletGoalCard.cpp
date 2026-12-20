// The Wallet's savings goal on the page (WalletGoal.h): its row in the balance
// card - GOAL, the goal's name, how much of it the balance holds and the hours
// left at the last 7 days' pace, a bar; without a goal "Set a goal" - and the
// picker a click on the row opens in the page's place under the card: Ship
// (UEX's prices), Gear (the Gear page's items) or an Amount typed. The row
// shows with LIVE's wallet alone; the picker is the PC's, the phone's page
// shows a goal's row and nothing to set one with.
#include "GuiInternal.h"
#include "Lang.h"
#include "TextField.h"
#include "WalletGoal.h"
#include "WalletPeriods.h"
#include "WhereToBuy.h"

#include <algorithm>
#include <cmath>

namespace SCMiner {

namespace {

// The page's hit kinds 45-49 (WalletHit): the goal's row, Remove goal, a
// segment of the picker, a row of its list
constexpr int HIT_GOAL = 45, HIT_REMOVE = 46, HIT_TAB = 47, HIT_PICK = 48;

// The goal's row at 100 %, from the approved mockup: its line under the
// card's row above, the words' baseline, the bar's top under the baseline
// and its height; the row with the bar, and the row without a goal - one line
// as tall as the refinery orders' row
constexpr float GOAL_LINE = 1.0f, GOAL_BASE = 20.0f, GOAL_BAR = 7.0f, GOAL_BAR_H = 4.0f, GOAL_ROW_H = 39.0f,
                GOAL_NONE_H = 30.0f;
// ...the room between GOAL and the name past GDI+'s own
constexpr float GOAL_NAME_GAP = 4.0f;

// The picker at 100 %, from the mockup: the label's baseline, the segments'
// and the field's tops and heights, the first row, a row's step, its two
// baselines and the price's, the foot's baseline under the rows and the room
// under it
constexpr float PICK_LABEL = 23.0f, PICK_SEGS = 36.0f, PICK_SEGS_H = 28.0f, PICK_FIELD = 74.0f, PICK_FIELD_H = 30.0f,
                PICK_ROWS = 118.0f, PICK_STEP = 44.0f, PICK_NAME = 15.0f, PICK_SHARE = 30.0f, PICK_PRICE = 17.0f,
                PICK_FOOT = 14.0f, PICK_END = 24.0f;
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

void MinerGUI::drawWalletGoalRow(Gdiplus::Graphics& g, float left, float right, float top, long long balance) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font bodyFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat rightLine;
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    const float height = walletGoalRowHeight();
    hairline(g, left, std::round(top + scaleF(GOAL_LINE)) + 0.5f, right);
    const Gdiplus::RectF row(left - scaleF(6), top + scaleF(GOAL_LINE) + 1.0f, right - left + scaleF(12),
                             height - scaleF(GOAL_LINE) - 1.0f);
    const bool hot = !phonePainting_ && isHot(hoverMain_, row);
    if (!phonePainting_) walletHits_.push_back({row, HIT_GOAL, 0});
    const float base = std::round(top + scaleF(GOAL_BASE));
    const wchar_t* goalWord = tr(L"GOAL");
    g.DrawString(goalWord, -1, &labelFont, Gdiplus::PointF(left, std::round(base - fontAscent(labelFont))), &faintBrush);
    const float smallY = std::round(base - fontAscent(smallFont));
    if (!walletGoal_.set()) {
        g.DrawString(tr(L"Set a goal"), -1, &smallFont, Gdiplus::RectF(left, smallY, right - left, scaleF(16)), &rightLine,
                     hot ? &textBrush : &faintBrush);
        return;
    }
    // how far: the share, and the hours left at the pace of the last 7 days
    const long long price = walletGoal_.price;
    const bool live = wallet_.mode == WalletView::Live && !walletDays_.empty();
    const long long perHour = goalPerHour(walletPeriodSums(WalletPeriod::Week, walletDays_, wallet_.now, live));
    std::wstring howFar = shareW(goalShare(balance, price));
    if (const long long hours = goalHours(balance, price, perHour); hours > 0) {
        howFar += L"  \u00B7  " + fill(tr(L"about {0} h"), {formatNumber((std::min)(hours, GOAL_MOST))});
    }
    const float howFarW = lineWidth(g, howFar, smallFont);
    g.DrawString(howFar.c_str(), -1, &smallFont, Gdiplus::RectF(left, smallY, right - left, scaleF(16)), &rightLine,
                 hot ? &textBrush : &dimBrush);
    const float nameX = left + lineWidth(g, goalWord, labelFont) + scaleF(GOAL_NAME_GAP);
    g.DrawString(goalNameW(walletGoal_.name, price).c_str(), -1, &bodyFont,
                 Gdiplus::RectF(nameX, std::round(base - fontAscent(bodyFont)), (std::max)(0.0f, right - howFarW - nameX),
                                scaleF(18)),
                 &oneLine, &textBrush);
    // ...and the bar, amber as far as the balance goes
    const Gdiplus::RectF bar(left, std::round(base + scaleF(GOAL_BAR)), right - left, scaleF(GOAL_BAR_H));
    fillRoundRect(g, bar, bar.Height / 2.0f, COL_CARD_HI);
    const double part = std::clamp((double)balance / (double)price, 0.0, 1.0);
    const float filled = std::round(bar.Width * (float)part);
    if (filled >= bar.Height) {
        fillRoundRect(g, Gdiplus::RectF(bar.X, bar.Y, filled, bar.Height), bar.Height / 2.0f, COL_ACCENT);
    }
}

void MinerGUI::drawWalletGoalPicker(Gdiplus::Graphics& g, float cardX, float cardW, float top, int ch, long long balance) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font bodyFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY + 1), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font priceFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), faintBrush(COL_TEXT_FAINT), accentBrush(COL_ACCENT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat rightLine;
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    const float px = scaleF(1.0f);
    const float left = cardX + scaleF(12), right = cardX + cardW - scaleF(12), wide = right - left;   // (the page's)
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

    // the card as tall as its rows, to the window's foot at the most; the rows
    // under the field scroll (the page's wheel)
    const float rowsH = (float)walletGoalRows_.size() * scaleF(PICK_STEP) + (status.empty() ? 0.0f : scaleF(PICK_STEP));
    const float natural = scaleF(PICK_ROWS) + rowsH + (foot ? scaleF(PICK_FOOT) : 0.0f) + scaleF(PICK_END);
    const float most = (std::max)(scaleF(PICK_ROWS + PICK_STEP + PICK_END), (float)ch - scaleF(12) - top);
    const Gdiplus::RectF card(cardX, top, cardW, (std::min)(natural, most));
    walletScroll_ = std::clamp(walletScroll_, 0.0f, (std::max)(0.0f, natural - card.Height));
    mainscanCard(g, card, px);

    // GOAL, and Remove goal at the right where there is one
    const float labelBase = std::round(top + scaleF(PICK_LABEL));
    g.DrawString(tr(L"GOAL"), -1, &labelFont, Gdiplus::PointF(left, std::round(labelBase - fontAscent(labelFont))),
                 &faintBrush);
    if (walletGoal_.set()) {
        const wchar_t* remove = tr(L"Remove goal");
        const float w = lineWidth(g, remove, smallFont);
        const Gdiplus::RectF at(right - w, std::round(labelBase - fontAscent(smallFont)), w, scaleF(16));
        const Gdiplus::RectF hitAt(at.X - scaleF(6), at.Y - scaleF(4), at.Width + scaleF(12), at.Height + scaleF(8));
        g.DrawString(remove, -1, &smallFont, at, &rightLine, isHot(hoverMain_, hitAt) ? &textBrush : &faintBrush);
        walletHits_.push_back({hitAt, HIT_REMOVE, 0});
    }
    // Ship | Gear | Amount
    {
        std::vector<Segment> segs(3);
        segs[0].text = tr(L"Ship");
        segs[1].text = tr(L"Gear");
        segs[2].text = tr(L"Amount");
        segs[(size_t)std::clamp(walletGoalTab_, 0, 2)].on = true;
        const std::vector<Gdiplus::RectF> places = drawSegmented(g, left, std::round(top + scaleF(PICK_SEGS)),
                                                                 scaleF(PICK_SEGS_H), segs, buttonFont, figureFont,
                                                                 scaleF(10), px, hoverMain_);
        for (size_t k = 0; k < places.size(); k++) walletHits_.push_back({places[k], HIT_TAB, (int)k});
    }
    // the field: what is typed, else what it is for; the caret once typing has begun
    {
        const Gdiplus::RectF box(left, std::round(top + scaleF(PICK_FIELD)), wide, scaleF(PICK_FIELD_H));
        fillRoundRect(g, box, scaleF(R_CONTROL), COL_CARD_HI);
        Gdiplus::StringFormat middle;
        middle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        middle.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        middle.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        const Gdiplus::RectF words(box.X + scaleF(10), box.Y, box.Width - scaleF(20), box.Height);
        if (walletGoalTyped_.empty()) {
            const wchar_t* hint = kind == GoalKind::Ship   ? tr(L"Search ships")
                                  : kind == GoalKind::Gear ? tr(L"Search gear")
                                                           : tr(L"Amount in aUEC");
            g.DrawString(hint, -1, &bodyFont, words, &middle, &faintBrush);
        } else {
            g.DrawString(walletGoalTyped_.c_str(), -1, &bodyFont, words, &middle, &textBrush);
            drawSearchCaret(g, walletGoalTyped_, bodyFont, words, middle, box, px);
        }
    }

    // the rows: the name, the share the balance holds of it under it, the
    // price at the right; the goal's on the picked look
    const float viewTop = std::round(top + scaleF(PICK_FIELD + PICK_FIELD_H) + scaleF(6));
    const Gdiplus::RectF view(cardX, viewTop, cardW, (std::max)(0.0f, card.GetBottom() - scaleF(6) - viewTop));
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(view);
    float y = top + scaleF(PICK_ROWS) - walletScroll_;
    // each line whole or not at all at the view's edges (wholeLineClip): a row's two lines and price together
    if (!status.empty()) {
        const float statusTop = std::round(y + scaleF(PICK_NAME) - fontAscent(smallFont));
        wholeLineClip(g, view, statusTop, statusTop + scaleF(16));
        g.DrawString(status.c_str(), -1, &smallFont, Gdiplus::RectF(left, statusTop, wide, scaleF(16)), &oneLine,
                     &faintBrush);
    }
    for (size_t i = 0; i < walletGoalRows_.size(); i++, y += scaleF(PICK_STEP)) {
        const GoalItem& item = walletGoalRows_[i];
        const Gdiplus::RectF row(cardX + scaleF(6), y - scaleF(4), cardW - scaleF(12), scaleF(PICK_STEP - 4.0f));
        if (row.GetBottom() < view.Y || row.Y > view.GetBottom()) continue;
        const bool picked = isGoalItem(walletGoal_, kind, item);
        const bool hot = isHot(hoverMain_, row) && view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
        g.SetClip(view);
        choiceFace(g, row, scaleF(R_CONTROL), picked, hot, false);
        wholeLineClip(g, view, row.Y, row.GetBottom());
        Gdiplus::SolidBrush& ink = picked ? accentBrush : textBrush;
        const float nameBase = std::round(y + scaleF(PICK_NAME)), priceBase = std::round(y + scaleF(PICK_PRICE));
        const std::wstring price = kind == GoalKind::Amount ? std::wstring() : formatNumber(item.price);
        const float priceW = price.empty() ? 0.0f : lineWidth(g, price, priceFont);
        g.DrawString(goalNameW(item.name, item.price).c_str(), -1, &bodyFont,
                     Gdiplus::RectF(left + scaleF(8), nameBase - fontAscent(bodyFont), wide - scaleF(16) - priceW,
                                    scaleF(18)),
                     &oneLine, &ink);
        g.DrawString(shareW(goalShare(balance, item.price)).c_str(), -1, &smallFont,
                     Gdiplus::PointF(left + scaleF(8), std::round(y + scaleF(PICK_SHARE) - fontAscent(smallFont))),
                     &faintBrush);
        if (!price.empty()) {
            g.DrawString(price.c_str(), -1, &priceFont,
                         Gdiplus::RectF(left, priceBase - fontAscent(priceFont), wide, scaleF(20)), &rightLine, &ink);
        }
        const float y0 = (std::max)(row.Y, view.Y), y1 = (std::min)(row.GetBottom(), view.GetBottom());
        if (y1 - y0 >= 1.0f) walletHits_.push_back({Gdiplus::RectF(row.X, y0, row.Width, y1 - y0), HIT_PICK, (int)i});
    }
    if (foot) {
        const std::wstring words = std::wstring(tr(L"UEX prices")) + L"  \u00B7  " + tr(L"cheapest shop");
        const float footTop = std::round(y + scaleF(PICK_FOOT) - fontAscent(smallFont));
        wholeLineClip(g, view, footTop, footTop + scaleF(16));
        g.DrawString(words.c_str(), -1, &smallFont, Gdiplus::PointF(left, footTop), &faintBrush);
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
