// The SPLIT panel under an income the log named (WalletSplit.h): among how many players, the refinery bill of its
// station taken off first, each one's share, and Copy - the share's digits for the game's transfer field. PC only.
#include "GuiInternal.h"
#include "Lang.h"
#include "TypedLine.h"
#include "WalletSplit.h"

#include <algorithm>
#include <cmath>

namespace SCMiner {

namespace {

// The page's hit kinds 40-44 (WalletHit): the stepper's minus and plus, the bill's tick, Copy
constexpr int HIT_FEWER = 40, HIT_MORE = 41, HIT_BILL = 42, HIT_COPY = 43;

// The panel's measures at 100 %, from the approved mockup (split_panel): label, stepper row, share; the bill's row,
// its box and what the row adds; Copy and the room under it
constexpr float SPLIT_BASE = 16.0f, STEP_TOP = 26.0f, STEP_H = 26.0f, STEP_BASE = 44.0f, SHARE_BASE = 46.0f;
constexpr float BILL_TOP = 64.0f, BILL_BOX = 12.0f, BILL_BASE = 75.0f, BILL_ROW = 22.0f, COPY_H = 26.0f,
                SPLIT_END = 6.0f;
// ...across: a stepper's button, the count between them, the gaps there and to the words, the bill's words after
// its box, "each" before the share
constexpr float STEP_W = 26.0f, COUNT_W = 34.0f, STEP_GAP = 4.0f, WORD_GAP = 10.0f, BILL_WORDS = 20.0f, EACH_GAP = 8.0f;

// A text's ink, as wide as GDI+ draws it: its measure less the sixth of an em kept clear either side
float inkWidth(Gdiplus::Graphics& g, const std::wstring& words, const Gdiplus::Font& font) {
    return lineWidth(g, words, font) - 2.0f * lineLead(font);
}

}  // namespace

float MinerGUI::walletSplitRoom(bool withBill) const {
    return scaleF(BILL_TOP + (withBill ? BILL_ROW : 0.0f) + COPY_H + SPLIT_END);
}

long long MinerGUI::walletShareOf(const Wallet::Change& income) const {
    const Wallet::Change* bill = walletSplitBill_ ? refineryBillFor(income, wallet_.sessions) : nullptr;
    return splitShare(income.delta, bill ? bill->delta : 0, walletSplitPlayers_);
}

// The SPLIT panel under the open income from `top`: the label; among how many, with the share each on the right; the
// refinery bill's tick where there is one; Copy. Its height (walletSplitRoom).
float MinerGUI::drawWalletSplit(Gdiplus::Graphics& g, const Wallet::Change& c, float left, float right, float top,
                                const Gdiplus::RectF& view) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font bodyFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font countFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY + 1), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font shareFont(&numeralFamily(), fontPixels(scaleF(24)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush faint(COL_TEXT_FAINT), dim(COL_TEXT_DIM), text(COL_TEXT), accent(COL_ACCENT), red(COL_RED);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    // each line whole or not at all at the view's edges (wholeLineClip), its clicks with it
    Gdiplus::RectF shown = view;
    const auto seen = [&](const Gdiplus::RectF& r) {
        return isHot(hoverMain_, r) && shown.Contains((float)hoverMain_.x, (float)hoverMain_.y);
    };
    const float inkX = left + scaleF(9);   // where the rows' words begin
    // (the share's figures end where the balances' above them do)
    const float inkRight = right - lineLead(figureFont);
    const float labelTop = std::round(top + scaleF(SPLIT_BASE) - fontAscent(labelFont));
    wholeLineClip(g, view, labelTop, labelTop + scaleF(14));
    drawOnBaseline(g, tr(L"SPLIT"), labelFont, faint, inkX, std::round(top + scaleF(SPLIT_BASE)));

    // among how many: - 2 +, players
    const float stepY = top + scaleF(STEP_TOP), stepBase = std::round(top + scaleF(STEP_BASE));
    shown = wholeLineClip(g, view, stepY, stepY + scaleF(STEP_H));
    const std::wstring among = tr(L"Among");
    drawOnBaseline(g, among, bodyFont, dim, inkX, stepBase);
    const Gdiplus::RectF fewer(inkX + inkWidth(g, among, bodyFont) + scaleF(WORD_GAP), stepY, scaleF(STEP_W),
                               scaleF(STEP_H));
    const Gdiplus::RectF count(fewer.GetRight() + scaleF(STEP_GAP), stepY, scaleF(COUNT_W), scaleF(STEP_H));
    const Gdiplus::RectF more(count.GetRight() + scaleF(STEP_GAP), stepY, scaleF(STEP_W), scaleF(STEP_H));
    const auto stepper = [&](const Gdiplus::RectF& r, const wchar_t* sign, int step, int hitKind) {
        if (splitPlayers(walletSplitPlayers_, step) != walletSplitPlayers_) {
            drawButton(g, r, sign, buttonFont, ButtonKind::Secondary, seen(r), scaleF(R_CONTROL));
            walletHit(r, shown, hitKind, 0);
            return;
        }
        // at the end of the range: the sign faint, no hit
        fillRoundRect(g, r, scaleF(R_CONTROL), COL_CARD_HI);
        Gdiplus::StringFormat middle;
        middle.SetAlignment(Gdiplus::StringAlignmentCenter);
        middle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        g.DrawString(sign, -1, &buttonFont, r, &middle, &faint);
    };
    stepper(fewer, L"\u2212", -1, HIT_FEWER);
    fillRoundRect(g, count, scaleF(R_CONTROL - 1.0f), COL_CARD_HI);
    g.DrawString(std::to_wstring(walletSplitPlayers_).c_str(), -1, &countFont,
                 Gdiplus::RectF(count.X, std::round(stepBase - fontAscent(countFont)), count.Width, count.Height),
                 &centred, &text);
    stepper(more, L"+", 1, HIT_MORE);
    drawOnBaseline(g, tr(L"players"), bodyFont, dim, more.GetRight() + scaleF(WORD_GAP), stepBase);

    // each one's share, amber, and what it is beside it
    const std::wstring figure = formatNumber(walletShareOf(c));
    drawOnBaselineRight(g, figure, shareFont, accent, left, inkRight, std::round(top + scaleF(SHARE_BASE)));
    drawOnBaselineRight(g, tr(L"each"), bodyFont, dim, left,
                        inkRight - inkWidth(g, figure, shareFont) - scaleF(EACH_GAP), stepBase);

    // the refinery bill of the income's station, taken off first while ticked: its time and amount, as the rows show it
    float copyY = top + scaleF(BILL_TOP);
    const Wallet::Change* bill = refineryBillFor(c, wallet_.sessions);
    if (bill) {
        const Gdiplus::RectF box(inkX, copyY, scaleF(BILL_BOX), scaleF(BILL_BOX));
        const float base = std::round(top + scaleF(BILL_BASE)), wordsX = inkX + scaleF(BILL_WORDS);
        const std::wstring words = fill(tr(L"Refinery order {0} first"), {clockOf(bill->at, c.at)}) + L"  \u00B7  ";
        const std::wstring amount = L"\u2212" + formatNumber(-bill->delta);
        const float amountX = wordsX + tailOffset(g, words, L"0", bodyFont);
        // (the whole row takes the click: the box, its words and the amount)
        const float rowX = box.X - scaleF(4);
        const Gdiplus::RectF row(rowX, box.Y - scaleF(5), amountX + inkWidth(g, amount, figureFont) + scaleF(4) - rowX,
                                 box.Height + scaleF(10));
        shown = wholeLineClip(g, view, row.Y, row.GetBottom());
        const bool hot = seen(row);
        const Gdiplus::PointF tick[3] = {
            {scaleF(2.7f), scaleF(6.0f)}, {scaleF(4.9f), scaleF(8.7f)}, {scaleF(9.3f), scaleF(3.3f)}};
        drawTickBox(g, box, scaleF(3), walletSplitBill_, hot, hot ? COL_ACCENT_HI : COL_ACCENT, scaleF(1.8f), tick);
        drawOnBaseline(g, words, bodyFont, hot ? text : dim, wordsX, base);
        drawOnBaseline(g, amount, figureFont, red, amountX, base);
        walletHit(row, shown, HIT_BILL, 0);
        copyY += scaleF(BILL_ROW);
    }

    // Copy: the share's digits onto the clipboard, then "Copied" a moment in its place (as wide as the words it keeps)
    const std::wstring copyWords = fill(tr(L"Copy {0}"), {figure});
    const float copyW = (std::max)(lineWidth(g, copyWords, buttonFont), lineWidth(g, tr(L"Copied"), buttonFont));
    const Gdiplus::RectF copy(left + scaleF(8), copyY, copyW + scaleF(28), scaleF(COPY_H));
    shown = wholeLineClip(g, view, copy.Y, copy.GetBottom());
    drawButton(g, copy, walletCopied_ ? tr(L"Copied") : copyWords.c_str(), buttonFont, ButtonKind::Secondary,
               seen(copy), scaleF(R_CONTROL));
    walletHit(copy, shown, HIT_COPY, 0);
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
