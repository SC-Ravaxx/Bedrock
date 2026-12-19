// The Day tab's changes up close: the panel under a change (KIND here, SPLIT in WalletSplitPanel.cpp), the sale pills
// on label lines, Export CSV beside the tabs. Panels and export are the PC's; the phone's page shows the pills alone.
#include "GuiInternal.h"
#include "Lang.h"
#include "SaleCheck.h"
#include "WalletCsv.h"
#include "WalletKinds.h"
#include "WalletSplit.h"
#include "WholeFile.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>

namespace SCMiner {

namespace {

// The page's hit kinds 20-29 (WalletHit): a change's row, a kind's chip, Export CSV
constexpr int HIT_CHANGE = 20, HIT_KIND = 21, HIT_EXPORT = 22;

// The KIND panel's measures at 100 %, from the approved mockup: the label's baseline, the chips' first row, a
// chip's height, the gap and padding around one, the room under the last row
constexpr float KIND_BASE = 16.0f, KIND_CHIPS = 26.0f, CHIP_H = 26.0f, CHIP_GAP = 6.0f, CHIP_PAD = 18.0f,
                KIND_END = 12.0f;
constexpr int KINDS_FIRST_ROW = 4;   // the kinds in the panel's first row of chips

}  // namespace

void MinerGUI::drawWalletExport(Gdiplus::Graphics& g, float right, float y, float h, const Gdiplus::Font& font) {
    if (phonePainting_) return;   // the file is saved at the PC
    walletRowsAt_.clear();        // (the rows that take a click are found again below)
    const wchar_t* words = tr(L"Export CSV");
    const float w = lineWidth(g, words, font) + scaleF(28);
    const Gdiplus::RectF b(right - w, y, w, h);
    drawButton(g, b, words, font, ButtonKind::Secondary, isHot(hoverMain_, b), scaleF(R_CONTROL));
    walletHits_.push_back({b, HIT_EXPORT, 0});
}

// A hit on the page's scrolled view, the part of `r` inside it; false where none of it is
bool MinerGUI::walletHit(const Gdiplus::RectF& r, const Gdiplus::RectF& view, int kind, int value) {
    const float y0 = (std::max)(r.Y, view.Y), y1 = (std::min)(r.GetBottom(), view.GetBottom());
    if (y1 - y0 < 1.0f) return false;
    walletHits_.push_back({Gdiplus::RectF(r.X, y0, r.Width, y1 - y0), kind, value});
    return true;
}

// A change that opens a panel (changePanel): a step up under the pointer, on
// CARD_HI while its panel is open, and a click on it opens or closes the panel
void MinerGUI::drawWalletRow(Gdiplus::Graphics& g, const Wallet::Change& c, const Gdiplus::RectF& row,
                             const Gdiplus::RectF& view) {
    if (phonePainting_ || changePanel(c) == ChangePanel::None) return;
    const bool hot = isHot(hoverMain_, row) && view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
    if (hot || c.at == walletOpen_) fillRoundRect(g, row, scaleF(R_CONTROL), hot ? COL_HOVER : COL_CARD_HI);
    if (walletHit(row, view, HIT_CHANGE, (int)walletRowsAt_.size())) walletRowsAt_.push_back(c.at);
}

// Where the chips go under a panel's top: four in the first row, three under them, as the approved mockup; a chip
// that does not fit beside the one before it (a longer language) starts a row
std::vector<Gdiplus::RectF> MinerGUI::walletKindChips(Gdiplus::Graphics& g, const Gdiplus::Font& font, float left,
                                                      float right, float top) {
    std::vector<Gdiplus::RectF> chips;
    const float x0 = left + scaleF(10);
    float x = x0, y = top + scaleF(KIND_CHIPS);
    for (int k = 0; k < HAND_KIND_COUNT; k++) {
        const float w = lineWidth(g, shownW(HAND_KINDS[k]), font) + scaleF(CHIP_PAD);
        if (x > x0 && (k == KINDS_FIRST_ROW || x + w > right)) {
            x = x0;
            y += scaleF(CHIP_H + CHIP_GAP);
        }
        chips.emplace_back(x, y, w, scaleF(CHIP_H));
        x += w + scaleF(CHIP_GAP);
    }
    return chips;
}

// How much the open change's panel adds to the day's list: KIND's chips or SPLIT's rows (0 none, and on the phone)
float MinerGUI::walletPanelRoom(Gdiplus::Graphics& g, const WalletDay& day, float left, float right) {
    if (phonePainting_ || walletOpen_ == 0) return 0.0f;
    for (const Wallet::Change& c : day.changes) {
        if (c.at != walletOpen_) continue;
        if (changePanel(c) == ChangePanel::Split) {
            return walletSplitRoom(refineryBillFor(c, wallet_.sessions) != nullptr);
        }
        if (changePanel(c) != ChangePanel::Kind) return 0.0f;
        Gdiplus::Font chipFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        return walletKindChips(g, chipFont, left, right, 0.0f).back().GetBottom() + scaleF(KIND_END);
    }
    return 0.0f;
}

// The panel under the open change from `top`, by what the change is; its height (0 under any other change)
float MinerGUI::drawWalletPanel(Gdiplus::Graphics& g, const Wallet::Change& c, float left, float right, float top,
                                const Gdiplus::RectF& view) {
    if (phonePainting_ || c.at != walletOpen_) return 0.0f;
    if (changePanel(c) == ChangePanel::Split) return drawWalletSplit(g, c, left, right, top, view);
    return drawWalletKind(g, c, left, right, top, view);
}

// The KIND panel under the open change from `top`: the label and why it is asked on one baseline, then the chips;
// its height (0 under any other change)
float MinerGUI::drawWalletKind(Gdiplus::Graphics& g, const Wallet::Change& c, float left, float right, float top,
                               const Gdiplus::RectF& view) {
    if (phonePainting_ || c.at != walletOpen_ || !kindByHand(c.what)) return 0.0f;
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font chipFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat rightLine;
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat centre;
    centre.SetAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    const float base = std::round(top + scaleF(KIND_BASE));
    // its line and each chip whole or not at all at the view's edges (wholeLineClip), a chip's click with it
    const float lineTop = std::round(base - fontAscent(smallFont));
    wholeLineClip(g, view, lineTop, lineTop + scaleF(16));
    g.DrawString(tr(L"KIND"), -1, &labelFont, Gdiplus::PointF(left + scaleF(8), std::round(base - fontAscent(labelFont))),
                 &faintBrush);
    g.DrawString(tr(L"Not in the game's log"), -1, &smallFont,
                 Gdiplus::RectF(left, std::round(base - fontAscent(smallFont)), right - left, scaleF(16)), &rightLine,
                 &faintBrush);
    const std::vector<Gdiplus::RectF> chips = walletKindChips(g, chipFont, left, right, top);
    const float radius = scaleF(R_CONTROL - 1.0f);
    for (int k = 0; k < HAND_KIND_COUNT; k++) {
        const Gdiplus::RectF& r = chips[(size_t)k];
        const Gdiplus::RectF shown = wholeLineClip(g, view, r.Y, r.GetBottom());
        const bool hot = isHot(hoverMain_, r) && shown.Contains((float)hoverMain_.x, (float)hoverMain_.y);
        fillRoundRect(g, r, radius, COL_CARD_HI);
        Gdiplus::SolidBrush ink(choiceFace(g, r, radius, c.what == HAND_KINDS[k], hot, false));
        g.DrawString(shownW(HAND_KINDS[k]).c_str(), -1, &chipFont, r, &centre, &ink);
        walletHit(r, shown, HIT_KIND, k);
    }
    g.SetClip(view);
    return chips.back().GetBottom() - top + scaleF(KIND_END);
}

// A sale's check on its label line, at the line's right end: green at the
// best, yellow under it; how much of the line it takes (0 for none, and in
// another channel's wallet than LIVE's)
float MinerGUI::drawSalePill(Gdiplus::Graphics& g, const Wallet::Change& c, float right, float baseline) {
    const std::wstring words = salePillIn(wallet_.channel, c.sale);
    if (words.empty()) return 0.0f;
    Gdiplus::Font pillFont(&markFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const Gdiplus::Color colour = c.sale.under == 0 ? COL_GREEN : COL_YELLOW;
    const float w = lineWidth(g, words, pillFont) + scaleF(10), h = scaleF(16);
    // (its right end on the figures' ink above it: GDI+ keeps a little clear after a line)
    const Gdiplus::RectF pill(right - scaleF(3) - w, baseline - scaleF(12), w, h);
    fillRoundRect(g, pill, h / 2.0f, tint(colour, 33));
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush ink(colour);
    g.DrawString(words.c_str(), -1, &pillFont,
                 Gdiplus::RectF(pill.X, std::round(baseline - fontAscent(pillFont)), pill.Width, h), &centred, &ink);
    return w + scaleF(11);
}

void MinerGUI::pressWalletChange(int kind, int value) {
    if (phoneTapping_) return;   // (the PC's: the phone's page draws none of them)
    if (kind == HIT_EXPORT) {
        exportWalletCsv();
    } else if (kind == HIT_CHANGE && value >= 0 && value < (int)walletRowsAt_.size()) {
        const long long at = walletRowsAt_[(size_t)value];
        walletOpen_ = walletOpen_ == at ? 0 : at;
        walletSplitBill_ = true;   // (SPLIT opens with its bill ticked)
        walletCopied_ = false;
    } else if (kind == HIT_KIND && walletOpen_ != 0 && value >= 0 && value < HAND_KIND_COUNT) {
        setWalletKindHere(walletOpen_, HAND_KINDS[value]);
    } else {
        pressWalletSplit(kind);   // the SPLIT panel's (WalletSplitPanel.cpp)
    }
}

// The kind shown at once, and handed to the app to keep in the wallet file
void MinerGUI::setWalletKindHere(long long at, const std::string& kind) {
    for (Wallet::Session& s : wallet_.sessions) {
        for (Wallet::Change& c : s.changes) {
            if (c.at != at || !kindByHand(c.what) || c.what == kind) continue;
            c.what = kind;
            walletDays_ = walletDays(wallet_.sessions);
            if (onWalletKind_) onWalletKind_(at, kind);
            return;
        }
    }
}

// Every change of the wallet shown, all days, into a file the player names
void MinerGUI::exportWalletCsv() {
    if (headless_) return;
    std::wstring suggested = tr(L"Bedrock wallet");
    {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        if (localtime_s(&local, &now) == 0) {
            wchar_t when[16] = {};
            wcsftime(when, 16, L" %Y-%m-%d", &local);
            suggested += when;
        }
    }
    suggested += L".csv";
    const std::wstring path =
        askForDataFile(hwnd_, true, suggested,
                       dialogFilter({{tr(L"CSV file (*.csv)"), L"*.csv"}, {tr(L"All files"), L"*.*"}}).c_str(),
                       tr(L"Export CSV"), L"csv");
    if (path.empty()) return;   // thought better of it
    // (a write that fails says nothing, as before)
    WholeFile::write(std::filesystem::path(path), walletCsv(wallet_.sessions));
}

bool MinerGUI::closeWalletPanel() {
    if (walletOpen_ == 0 || !walletPage_ || !railShown()) return false;
    walletOpen_ = 0;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void MinerGUI::walletOpenForShot(long long at) {
    walletOpen_ = at;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

}  // namespace SCMiner
