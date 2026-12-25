// The Shops page: a search over every item and ship UEX lists a shop for, and
// the blueprints no shop sells (ShopSearch.h), each with its nearest shop.
#include "GuiInternal.h"
#include "Lang.h"
#include "ShopSearch.h"
#include "TextField.h"
#include "TextTools.h"

namespace SCMiner {

namespace {

// The longest name UEX listed on 25 December 2026 has 56 letters
constexpr size_t SHOPS_TYPED_MOST = 64;
constexpr float SHOPS_ROW_PITCH = 66.0f;   // as a head's row on the Gear page

// "Blueprint" behind a small sheet, on a pill: Bedrock has a blueprint of the
// entry. `s` the window's scale.
void drawBlueprintPill(Gdiplus::Graphics& g, const Gdiplus::RectF& pill, const wchar_t* word, const Gdiplus::Font& font,
                       float s) {
    fillRoundRect(g, pill, pill.Height / 2.0f, COL_CARD_HI);
    Gdiplus::Pen pen(COL_TEXT_DIM, 1.2f * s);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    const float x = pill.X + 8 * s, y = pill.Y + 3 * s;
    Gdiplus::GraphicsPath sheet;
    addRoundRect(sheet, Gdiplus::RectF(x + 1 * s, y + 0.8f * s, 8 * s, 10.4f * s), 1.6f * s);
    g.DrawPath(&pen, &sheet);
    g.DrawLine(&pen, x + 3.4f * s, y + 4.4f * s, x + 6.6f * s, y + 4.4f * s);
    g.DrawLine(&pen, x + 3.4f * s, y + 7.2f * s, x + 6.6f * s, y + 7.2f * s);
    Gdiplus::StringFormat middle;
    middle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    middle.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush ink(COL_TEXT_DIM);
    g.DrawString(word, -1, &font, Gdiplus::RectF(pill.X + 21 * s, pill.Y, pill.Width - 21 * s, pill.Height), &middle,
                 &ink);
}

}  // namespace

// ---- the Shops page --------------------------------------------------------
// A page of the main window, right of the rail (RailItem::Shops). One card:
// the search field, which has the caret while the page is up, the four lists
// under it, and the entries found, each as a head's row on the Gear page.

void MinerGUI::showShopsPage() {
    closeOtherSheets(shopsPage_);   // the scan page's lists and cards go
    endPluginTyping(false);
    pluginPage_ = false;
    gearPage_ = false;   // (one page at a time)
    leaveCommunityPage();
    leaveWalletPage();
    if (!shopsPage_) shopsScroll_ = 0.0f;   // a fresh look: the list at its top
    shopsPage_ = true;
    shopsPageOpened_ = true;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::leaveShopsPage() {
    if (!shopsPage_) return;
    shopsPage_ = false;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool MinerGUI::shopsTyping() const {
    return shopsPageUp() && !(keysOpen_ || aboutOpen_ || backupOpen_ || whatsNewOpen_ || uexWelcome_.step ||
                              loadoutOpen_ || datarunnerOpen_);
}

void MinerGUI::shopsChar(HWND hwnd, wchar_t c) {
    if (c == VK_BACK) {
        if (!shopsTyped_.empty()) shopsTyped_.pop_back();
    } else if (c >= L' ' && shopsTyped_.size() < SHOPS_TYPED_MOST) {
        shopsTyped_ += c;
    } else {
        return;
    }
    shopsScroll_ = 0.0f;
    InvalidateRect(hwnd, nullptr, FALSE);
}

// Esc empties the field (Bedrock stays: typingHere)
void MinerGUI::shopsKey(HWND hwnd, WPARAM key) {
    if (key != VK_ESCAPE) return;
    shopsTyped_.clear();
    shopsScroll_ = 0.0f;
    InvalidateRect(hwnd, nullptr, FALSE);
}

void MinerGUI::scrollShops(int wheelDelta) {
    shopsScroll_ = (std::max)(0.0f, shopsScroll_ - wheelDelta / (float)WHEEL_DELTA * scaleF(56));
}

void MinerGUI::drawShopsPage(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font bodyFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font segmentFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font pillFont(&markFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font priceFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat middle;
    middle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    middle.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat rightMiddle;
    rightMiddle.SetAlignment(Gdiplus::StringAlignmentFar);
    rightMiddle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightMiddle.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    shopsSegmentHits_.clear();
    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = M + scaleF(6), right = (float)cw - M - scaleF(6), wide = right - left;
    const float radius = scaleF(R_CONTROL);

    const float top = (float)scale(LY_CONTEXT);
    const float fieldY = top + scaleF(12), fieldH = scaleF(32);
    const float segY = fieldY + fieldH + scaleF(10), segH = scaleF(28);
    const float rowsTop = segY + scaleF(38);
    const ShopSegment segment = static_cast<ShopSegment>(shopsSegment_);
    const std::string typed = Chars::toUtf8(Chars::fromWide(shopsTyped_));
    // nothing typed: no rows, only how many entries the list holds
    const bool searching = !TextTools::typedWords(typed).empty();
    std::vector<const ShopEntry*> found;
    if (shopCatalogue_) found = shopSearch(*shopCatalogue_, typed, segment);
    const size_t rows = searching ? found.size() : 0;

    // The card as tall as its rows, as far as the window's foot; what does
    // not fit is scrolled to (WM_MOUSEWHEEL), held to the list's length here
    const float pitch = scaleF(SHOPS_ROW_PITCH);
    const float natural = rowsTop + pitch * (float)rows + scaleF(2);
    const float listBottom = (std::min)(natural, (float)ch - scaleF(12));
    const float scrollMost = (std::max)(0.0f, natural - listBottom);
    shopsScroll_ = std::clamp(shopsScroll_, 0.0f, scrollMost);
    mainscanCard(g, Gdiplus::RectF(cardX, top, cardW, listBottom - top), px);

    // ---- the field, the amber ring while it has the caret
    const Gdiplus::RectF box(left - scaleF(2), fieldY, wide + scaleF(4), fieldH);
    fillRoundRect(g, box, radius, COL_CARD_HI);
    const Gdiplus::RectF words(box.X + scaleF(10), box.Y, box.Width - scaleF(20), box.Height);
    if (shopsTyped_.empty()) {
        g.DrawString(tr(L"Search items and ships"), -1, &bodyFont, words, &middle, &faintBrush);
    } else {
        g.DrawString(shopsTyped_.c_str(), -1, &bodyFont, words, &middle, &textBrush);
    }
    if (shopsTyping()) {
        strokeRoundRect(g, box, radius, tint(COL_ACCENT, 200));
        drawSearchCaret(g, shopsTyped_, bodyFont, words, middle, box, px);
    }

    // ---- the four lists, and at the right how many and whose
    {
        std::vector<Segment> segs(4);
        segs[0].text = tr(L"All");
        segs[1].text = tr(L"Personal");
        segs[2].text = tr(L"Ship parts");
        segs[3].text = tr(L"Ships");
        segs[(size_t)shopsSegment_].on = true;
        shopsSegmentHits_ = drawSegmented(g, box.X, segY, segH, segs, segmentFont, figureFont, scaleF(10), px,
                                          hoverMain_);
        if (shopCatalogue_) {
            const std::wstring count = fill(searching ? tr(L"{0} FOUND  \u00B7  UEX") : tr(L"{0} ITEMS  \u00B7  UEX"),
                                            {formatNumber((long long)found.size())});
            g.DrawString(count.c_str(), -1, &labelFont, Gdiplus::RectF(left, segY, wide, segH), &rightMiddle,
                         &faintBrush);
        }
    }

    // ---- the rows, clipped to the card under the lists
    const float viewTop = std::round(segY + scaleF(32));
    const Gdiplus::RectF view(cardX, viewTop, cardW, (std::max)(0.0f, std::round(listBottom) - viewTop));
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(view);
    for (size_t i = 0; i < rows; i++) {
        const float rowY = rowsTop - shopsScroll_ + pitch * (float)i;
        if (rowY + pitch < view.Y) continue;
        if (rowY - scaleF(6) > view.GetBottom()) break;
        const ShopEntry& e = *found[i];
        const std::vector<ShopInOrder> shops = onePerPlace(nearestFirst(e.offers, whereSystem_, wherePlace_));
        // the name, the nearest shop's price at the right on its baseline
        float nameEnd = right;
        if (!shops.empty()) {
            nameEnd = drawShopPrice(g, shops.front().offer.price, right, rowY + fontAscent(nameFont), priceFont,
                                    smallFont);
        }
        g.DrawString(toW(e.name).c_str(), -1, &nameFont,
                     Gdiplus::RectF(left, rowY, (std::max)(scaleF(40), nameEnd - scaleF(10) - left), scaleF(20)),
                     &oneLine, &textBrush);
        // what it is, and at the right whether Bedrock has a blueprint of it
        float categoryEnd = right;
        if (e.blueprint) {
            const wchar_t* word = tr(L"Blueprint");
            const float pillW = std::round(lineWidth(g, word, pillFont) + scaleF(28));
            const Gdiplus::RectF pill(std::round(right - scaleF(2) - pillW), std::round(rowY + scaleF(18)), pillW,
                                      scaleF(18));
            drawBlueprintPill(g, pill, word, pillFont, px);
            categoryEnd = pill.X - scaleF(8);
        }
        const std::wstring category = e.segment == ShopSegment::Ships ? std::wstring(tr(L"Ship")) : toW(e.category);
        g.DrawString(category.c_str(), -1, &smallFont,
                     Gdiplus::RectF(left, rowY + scaleF(19), categoryEnd - left, scaleF(16)), &oneLine, &dimBrush);
        // where it is sold, or that it is made and not bought
        const Gdiplus::RectF line(left, rowY + scaleF(34), wide, scaleF(16));
        if (shops.empty()) {
            g.DrawString(noShopWords(e.name), -1, &smallFont, line, &oneLine, &faintBrush);
        } else {
            drawShopLine(g, shops, line, smallFont, [](const Gdiplus::RectF&) { return false; });
        }
    }
    g.Restore(unclipped);
    drawListFades(g, view, listBottom, shopsScroll_ > 0.5f, shopsScroll_ < scrollMost - 0.5f);
}

void MinerGUI::pressShops(HWND hwnd, float px, float py) {
    for (size_t i = 0; i < shopsSegmentHits_.size(); i++) {
        if (!shopsSegmentHits_[i].Contains(px, py)) continue;
        if ((int)i != shopsSegment_) {
            shopsSegment_ = (int)i;
            shopsScroll_ = 0.0f;
            InvalidateRect(hwnd, nullptr, TRUE);
        }
        return;
    }
}

void MinerGUI::shopsForShot(const std::wstring& typed, int segment) {
    shopsTyped_ = typed;
    shopsSegment_ = std::clamp(segment, 0, 3);
    shopsScroll_ = 0.0f;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool MinerGUI::clickShopsForShot(int segment) {
    if (segment < 0 || segment >= (int)shopsSegmentHits_.size()) return false;
    const Gdiplus::RectF& at = shopsSegmentHits_[(size_t)segment];
    const int x = (int)std::lround(at.X + at.Width / 2) + railWidth();
    const int y = (int)std::lround(at.Y + at.Height / 2);
    SendMessageW(hwnd_, WM_LBUTTONDOWN, 0, MAKELPARAM(x, y));
    SendMessageW(hwnd_, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
    return true;
}

}  // namespace SCMiner
