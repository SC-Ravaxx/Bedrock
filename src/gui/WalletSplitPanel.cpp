// The SPLIT panel under an income the log named (WalletSplit.h): among how many players, the refinery bill of its
// station taken off first, each one's share, and Copy - the share's digits for the game's transfer field. PC only.
#include "Cockpit.h"
#include "Lang.h"
#include "TypedLine.h"
#include "WalletSplit.h"

#include <algorithm>
#include <cmath>

namespace SCMiner {

namespace K = cockpit;

namespace {

// The page's hit kinds 40-44 (WalletHit): the stepper's minus and plus, the bill's tick, Copy
constexpr int HIT_FEWER = 40, HIT_MORE = 41, HIT_BILL = 42, HIT_COPY = 43;

// The panel's measures at 100 %: the label's baseline, the stepper's middle, the share's baseline, the bill's top
// and what its row adds, the room under Copy; the gap between a word and what follows it; the kit's stepper width
constexpr float SPLIT_BASE = 18.0f, STEP_MID = 40.0f, SHARE_BASE = 45.0f, BILL_TOP = 60.0f, BILL_ROW = 22.0f,
                SPLIT_END = 10.0f, WORD_GAP = 8.0f, STEPPER_WIDE = 88.0f;

}  // namespace

float MinerGUI::walletSplitRoom(bool withBill) const {
    return scaleF(BILL_TOP + (withBill ? BILL_ROW : 0.0f) + K::CONTROL_H + SPLIT_END);
}

long long MinerGUI::walletShareOf(const Wallet::Change& income) const {
    const Wallet::Change* bill = walletSplitBill_ ? refineryBillFor(income, wallet_.sessions) : nullptr;
    return splitShare(income.delta, bill ? bill->delta : 0, walletSplitPlayers_);
}

// The SPLIT panel under the open income from `top`: the label; among how many, with the share each on the right; the
// refinery bill's tick where there is one; Copy. Its height (walletSplitRoom).
float MinerGUI::drawWalletSplit(Gdiplus::Graphics& g, const Wallet::Change& c, float left, float right, float top,
                                const Gdiplus::RectF& view) {
    const float px = scaleF(1.0f);
    // each line whole or not at all at the view's edges (wholeLineClip), its clicks with it
    Gdiplus::RectF shown = view;
    const auto seen = [&](const Gdiplus::RectF& r) {
        return isHot(hoverMain_, r) && shown.Contains((float)hoverMain_.x, (float)hoverMain_.y);
    };
    wholeLineClip(g, view, top + scaleF(SPLIT_BASE - 11), top + scaleF(SPLIT_BASE + 4));
    K::groupLabel(g, px, left, top + scaleF(SPLIT_BASE), tr(L"SPLIT"));

    // among how many: (-) 2 (+) players
    const float mid = std::round(top + scaleF(STEP_MID)), wordBase = mid + scaleF(4.5f);
    shown = wholeLineClip(g, view, mid - scaleF(K::CONTROL_H / 2), mid + scaleF(K::CONTROL_H / 2));
    const float among = K::text(g, px, left, wordBase, tr(L"Among"), K::Style::Body, COL_TEXT_DIM);
    const K::StepperPlaces step = K::stepper(g, px, among + scaleF(WORD_GAP + STEPPER_WIDE), mid,
                                             std::to_wstring(walletSplitPlayers_), {}, hoverMain_);
    const auto button = [&](const Gdiplus::RectF& r, const wchar_t* sign, int by, int hitKind) {
        if (splitPlayers(walletSplitPlayers_, by) != walletSplitPlayers_) {
            walletHit(r, shown, hitKind, 0);
            return;
        }
        // at the end of the range: the sign faint, no click
        Gdiplus::SolidBrush disc(COL_CARD_HI);
        g.FillEllipse(&disc, r);
        K::text(g, px, r.X + r.Width / 2, wordBase, sign, K::Style::Button, COL_TEXT_FAINT, K::Align::Centre);
    };
    button(step.less, L"\u2212", -1, HIT_FEWER);
    button(step.more, L"+", 1, HIT_MORE);
    K::text(g, px, step.box.GetRight() + scaleF(WORD_GAP), wordBase, tr(L"players"), K::Style::Body, COL_TEXT_DIM);

    // each one's share, amber, and what it is beside it
    const std::wstring figure = formatNumber(walletShareOf(c));
    wholeLineClip(g, view, top + scaleF(SHARE_BASE - 26), top + scaleF(SHARE_BASE + 8));
    const float from = K::keyValue(g, px, right, top + scaleF(SHARE_BASE), figure, {}, COL_ACCENT, K::Align::Right);
    K::text(g, px, from - scaleF(WORD_GAP), wordBase, tr(L"each"), K::Style::Body, COL_TEXT_DIM, K::Align::Right);

    // the refinery bill of the income's station, taken off first while ticked: its time and amount, as the rows show it
    float copyY = top + scaleF(BILL_TOP);
    const Wallet::Change* bill = refineryBillFor(c, wallet_.sessions);
    if (bill) {
        const float base = copyY + scaleF(10), wordsX = left + scaleF(20);
        const std::wstring words = fill(tr(L"Refinery order {0} first"), {clockOf(bill->at, c.at)});
        const std::wstring amount = L"\u2212" + formatNumber(-bill->delta);
        const float amountX = wordsX + K::textWidth(g, px, words, K::Style::Body) + scaleF(WORD_GAP);
        // (the whole row takes the click: the box, its words and the amount)
        const float rowX = left - scaleF(4);
        const Gdiplus::RectF row(rowX, copyY - scaleF(5),
                                 amountX + K::textWidth(g, px, amount, K::Style::Value) + scaleF(4) - rowX, scaleF(22));
        shown = wholeLineClip(g, view, row.Y, row.GetBottom());
        const bool hot = seen(row);
        K::checkbox(g, px, left, copyY, walletSplitBill_, COL_ACCENT, {.hover = hot});
        K::text(g, px, wordsX, base, words, K::Style::Body, hot ? COL_TEXT : COL_TEXT_DIM);
        K::text(g, px, amountX, base, amount, K::Style::Value, COL_RED);
        walletHit(row, shown, HIT_BILL, 0);
        copyY += scaleF(BILL_ROW);
    }

    // Copy: the share's digits onto the clipboard, then "Copied" a moment in its place (as wide as the words it keeps)
    const std::wstring copyWords = fill(tr(L"Copy {0}"), {figure});
    const float copyW = (std::max)(K::buttonWidth(g, px, copyWords), K::buttonWidth(g, px, tr(L"Copied")));
    const Gdiplus::RectF copy(left, copyY, std::round(copyW), scaleF(K::CONTROL_H));
    shown = wholeLineClip(g, view, copy.Y, copy.GetBottom());
    walletHit(K::button(g, px, copy.GetRight(), copy.Y + copy.Height / 2,
                        walletCopied_ ? std::wstring(tr(L"Copied")) : copyWords, {.w = copy.Width, .hover = seen(copy)}),
              shown, HIT_COPY, 0);
    g.SetClip(view);
    return walletSplitRoom(bill != nullptr);
}

void MinerGUI::pressWalletSplit(int kind) {
    if (kind == HIT_FEWER || kind == HIT_MORE) {
        walletSplitPlayers_ = splitPlayers(walletSplitPlayers_, kind == HIT_MORE ? 1 : -1);
        walletCopied_ = false;   // (another share: Copy it again)
    } else if (kind == HIT_BILL) {
        walletSplitBill_ = !walletSplitBill_;
        walletCopied_ = false;
    } else if (kind == HIT_COPY) {
        const Wallet::Change* open = nullptr;
        for (const Wallet::Session& s : wallet_.sessions) {
            for (const Wallet::Change& c : s.changes) {
                if (c.at == walletOpen_) open = &c;
            }
        }
        if (!open || !putOnClipboard(hwnd_, splitDigits(walletShareOf(*open)))) return;
        walletCopied_ = true;
        if (hwnd_ && !headless_) SetTimer(hwnd_, TIMER_WALLET_COPIED, COPIED_MS, nullptr);
    }
}

void MinerGUI::walletCopiedEnd() {
    if (hwnd_) KillTimer(hwnd_, TIMER_WALLET_COPIED);
    walletCopied_ = false;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    walletWindowRepaint();
}

void MinerGUI::walletSplitForShot(int players, bool copied) {
    walletSplitPlayers_ = splitPlayers(players, 0);
    walletSplitBill_ = true;
    walletCopied_ = copied;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

}  // namespace SCMiner
