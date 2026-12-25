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
// As a head's row on the Gear page: closed, and its own lines once unfolded
constexpr float SHOPS_ROW_PITCH = 66.0f;
constexpr float SHOPS_ROW_OWN = 56.0f;

// "Blueprint" behind a small sheet, on a pill: Bedrock has a blueprint of the
// entry, which a click opens. `lit` under the pointer; `s` the window's scale.
void drawBlueprintPill(Gdiplus::Graphics& g, const Gdiplus::RectF& pill, const wchar_t* word, const Gdiplus::Font& font,
                       bool lit, float s) {
    fillRoundRect(g, pill, pill.Height / 2.0f, lit ? COL_HOVER : COL_CARD_HI);
    Gdiplus::Pen pen(lit ? COL_TEXT : COL_TEXT_DIM, 1.2f * s);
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
    Gdiplus::SolidBrush ink(lit ? COL_TEXT : COL_TEXT_DIM);
    g.DrawString(word, -1, &font, Gdiplus::RectF(pill.X + 21 * s, pill.Y, pill.Width - 21 * s, pill.Height), &middle,
                 &ink);
}

}  // namespace

// ---- the Shops page --------------------------------------------------------
// A page of the main window, right of the rail (RailItem::Shops). One card:
// the search field, which has the caret while the page is up, the four lists
// under it, and the entries found, each as a head's row on the Gear page; a
// click on one unfolds every shop of it.

void MinerGUI::showShopsPage() {
    closeOtherSheets(shopsPage_);   // the scan page's lists and cards go
    endPluginTyping(false);
    pluginPage_ = false;
    gearPage_ = false;   // (one page at a time)
    leaveCommunityPage();
    leaveWalletPage();
    if (!shopsPage_) shopsFromTheTop();   // a fresh look
    shopsPage_ = true;
    shopsPageOpened_ = true;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::leaveShopsPage() {
    if (!shopsPage_) return;
    shopsPage_ = false;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

// A new search or list starts at its top, nothing unfolded
void MinerGUI::shopsFromTheTop() {
    shopsScroll_ = 0.0f;
    shopsOpen_.clear();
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
    shopsFromTheTop();
    InvalidateRect(hwnd, nullptr, FALSE);
}

// Esc empties the field (Bedrock stays: typingHere)
void MinerGUI::shopsKey(HWND hwnd, WPARAM key) {
    if (key != VK_ESCAPE) return;
    shopsTyped_.clear();
    shopsFromTheTop();
    InvalidateRect(hwnd, nullptr, FALSE);
}

void MinerGUI::scrollShops(int wheelDelta) {
    shopsScroll_ = (std::max)(0.0f, shopsScroll_ - wheelDelta / (float)WHEEL_DELTA * scaleF(56));
}

// What the page says of its lists, in the Gear page's words; "" when they are
// here and as fresh as asked for
std::wstring MinerGUI::shopsStatus() const {
    if (!uexEnabled_) return tr(L"UEX is off");
    if (!shopCatalogueNote_.empty()) return tr(L"UEX unreachable: ") + shownW(shopCatalogueNote_);
    return shopCatalogue_ ? std::wstring() : std::wstring(tr(L"Loading from UEX"));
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
    shopsHits_.clear();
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
    const auto shopsOf = [&](const ShopEntry& e) {
        return onePerPlace(nearestFirst(e.offers, whereSystem_, wherePlace_));
    };
    // the unfolded entry, if the search still holds it: taller than the rest
    // by its panel
    const float pitch = scaleF(SHOPS_ROW_PITCH), ownH = scaleF(SHOPS_ROW_OWN);
    size_t open = rows;
    std::vector<ShopInOrder> openShops;
    for (size_t i = 0; i < rows && !shopsOpen_.empty(); i++) {
        if (found[i]->name != shopsOpen_) continue;
        open = i;
        openShops = shopsOf(*found[i]);
        break;
    }
    const float openExtra = open < rows ? ownH + shopPanelHeight(openShops.size()) + scaleF(14) - pitch : 0.0f;

    // The card as tall as its rows, as far as the window's foot; what does
    // not fit is scrolled to (WM_MOUSEWHEEL), held to the list's length here
    const std::wstring status = shopsStatus();
    const float statusH = status.empty() ? 0.0f : scaleF(26);
    const float natural = rowsTop + statusH + pitch * (float)rows + openExtra + scaleF(2);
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

    // ---- the rows, clipped to the card under the lists: hits only where a
    // row shows, and only there does it light up under the pointer
    const float viewTop = std::round(segY + scaleF(32));
    const Gdiplus::RectF view(cardX, viewTop, cardW, (std::max)(0.0f, std::round(listBottom) - viewTop));
    const auto seen = [&](const Gdiplus::RectF& r) {
        return isHot(hoverMain_, r) && view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
    };
    const auto hit = [&](const Gdiplus::RectF& r, int blueprint, const std::string& item) {
        const float y0 = (std::max)(r.Y, view.Y), y1 = (std::min)(r.GetBottom(), view.GetBottom());
        if (y1 - y0 >= 1.0f) shopsHits_.push_back({Gdiplus::RectF(r.X, y0, r.Width, y1 - y0), blueprint, item});
    };
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(view);
    float y = rowsTop - shopsScroll_;
    if (!status.empty()) {
        g.DrawString(status.c_str(), -1, &smallFont, Gdiplus::RectF(left, y - scaleF(2), wide, scaleF(16)), &oneLine,
                     &faintBrush);
        y += statusH;
    }
    shopsOpenExtra_ = openExtra;
    for (size_t i = 0; i < rows; i++) {
        const float rowY = y;
        const float rowH = i == open ? pitch + openExtra : pitch;
        y += rowH;
        if (i == open) shopsOpenY_ = rowY;
        if (rowY + rowH < view.Y || rowY - scaleF(6) > view.GetBottom()) continue;
        const ShopEntry& e = *found[i];
        const std::vector<ShopInOrder> shops = i == open ? openShops : shopsOf(e);
        // the row's own lines, which a click unfolds and folds again
        const Gdiplus::RectF own(cardX + scaleF(6), rowY - scaleF(6), cardW - scaleF(12),
                                 i == open ? ownH : pitch - scaleF(6));
        // the Blueprint pill at the right of the category, a click of its own
        Gdiplus::RectF pill;
        const wchar_t* blueprintWord = tr(L"Blueprint");
        if (e.blueprint >= 0) {
            const float pillW = std::round(lineWidth(g, blueprintWord, pillFont) + scaleF(28));
            pill = Gdiplus::RectF(std::round(right - scaleF(2) - pillW), std::round(rowY + scaleF(18)), pillW,
                                  scaleF(18));
            hit(pill, e.blueprint, e.name);
        }
        const bool pillLit = e.blueprint >= 0 && seen(pill);
        const bool rowLit = !shops.empty() && !pillLit && seen(own);
        if (i == open && rowLit) strokeRoundRect(g, own, radius, COL_HOVER);
        // the name, the nearest shop's price at the right on its baseline
        float nameEnd = right;
        if (!shops.empty()) {
            nameEnd = drawShopPrice(g, shops.front().offer.price, right, rowY + fontAscent(nameFont), priceFont,
                                    smallFont);
            hit(own, -1, e.name);
        }
        g.DrawString(toW(e.name).c_str(), -1, &nameFont,
                     Gdiplus::RectF(left, rowY, (std::max)(scaleF(40), nameEnd - scaleF(10) - left), scaleF(20)),
                     &oneLine, &textBrush);
        // what it is, and whether Bedrock has a blueprint of it
        float categoryEnd = right;
        if (e.blueprint >= 0) {
            drawBlueprintPill(g, pill, blueprintWord, pillFont, pillLit, px);
            categoryEnd = pill.X - scaleF(8);
        }
        const std::wstring category = e.segment == ShopSegment::Ships ? std::wstring(tr(L"Ship")) : toW(e.category);
        g.DrawString(category.c_str(), -1, &smallFont,
                     Gdiplus::RectF(left, rowY + scaleF(19), categoryEnd - left, scaleF(16)), &oneLine, &dimBrush);
        // where it is sold, or that it is made and not bought; unfolded,
        // every shop of it
        const Gdiplus::RectF line(left, rowY + scaleF(34), wide, scaleF(16));
        if (shops.empty()) {
            g.DrawString(noShopWords(e.name), -1, &smallFont, line, &oneLine, &faintBrush);
        } else if (i == open) {
            const Gdiplus::RectF panel(left, rowY + ownH, wide, shopPanelHeight(shops.size()));
            hit(drawShopPanel(g, shops, panel, seen), -1, e.name);
        } else {
            drawShopLine(g, shops, line, smallFont, [&](const Gdiplus::RectF&) { return rowLit; });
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
            shopsFromTheTop();
            InvalidateRect(hwnd, nullptr, TRUE);
        }
        return;
    }
    // (a row's pill comes before the row it lies on)
    for (const ShopsHit& one : shopsHits_) {
        if (!one.rect.Contains(px, py)) continue;
        const ShopsHit hit = one;   // (the page is drawn anew under it)
        if (hit.blueprint >= 0) {
            showBlueprint(hit.blueprint);
            return;
        }
        // the row clicked stays where it is: what a panel above it took
        // comes off the scroll
        if (hit.rect.Y > shopsOpenY_ && hit.item != shopsOpen_) shopsScroll_ -= shopsOpenExtra_;
        shopsOpen_ = shopsOpen_ == hit.item ? std::string() : hit.item;
        InvalidateRect(hwnd, nullptr, TRUE);
        return;
    }
}

void MinerGUI::shopsForShot(const std::wstring& typed, int segment) {
    shopsTyped_ = typed;
    shopsSegment_ = std::clamp(segment, 0, 3);
    shopsFromTheTop();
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

bool MinerGUI::pointShopsForShot(const std::string& item, bool pill, bool click) {
    if (item.empty()) {
        hoverMain_ = {-1, -1};
        if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
        return true;
    }
    for (const ShopsHit& one : shopsHits_) {
        if (one.item != item || (one.blueprint >= 0) != pill) continue;
        // (the window's pixels: the page's, moved over by the rail)
        const int x = (int)std::lround(one.rect.X + one.rect.Width / 2) + railWidth();
        const int y = (int)std::lround(one.rect.Y + one.rect.Height / 2);
        if (click) {
            SendMessageW(hwnd_, WM_LBUTTONDOWN, 0, MAKELPARAM(x, y));
            SendMessageW(hwnd_, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
        } else {
            hoverMain_ = {(LONG)x, (LONG)y};
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return true;
    }
    return false;
}

}  // namespace SCMiner
