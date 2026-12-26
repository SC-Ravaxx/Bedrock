// The Shops page: a search over every item and ship UEX lists a shop for, and
// the blueprints no shop sells (ShopSearch.h), each with its nearest shop.
#include "Cockpit.h"
#include "Lang.h"
#include "ShopSearch.h"
#include "TextField.h"
#include "TextTools.h"

namespace SCMiner {

namespace K = cockpit;

namespace {

// The longest name UEX listed on 25 December 2026 has 56 letters
constexpr size_t SHOPS_TYPED_MOST = 64;
// The page's places, px at 100 % (gear_shops_cockpit): rows as a head's on the Gear page
constexpr float FIELD_DOWN = 4.0f;       // the search field under the header
constexpr float TABS_DOWN = 40.0f;       // ...the tabs, today's row
constexpr float TABS_H = 28.0f;
constexpr float LIST_DOWN = 76.0f;       // ...the list's panel
constexpr float ROWS_TOP = K::HEAD_H + 2.0f + K::LABEL_ROW;
constexpr float ROW_TWO = 48.0f;         // a name's line and the shop line
constexpr float ROW_ONE = 30.0f;         // a name's line alone
constexpr float NAME_BASE = 20.0f, LINE_BASE = 39.0f;
constexpr float TABLE_TOP = 32.0f, TABLE_UNDER = 6.0f, TABLE_SIDE = 8.0f;
constexpr float PANEL_FOOT = 4.0f;       // under the last row
constexpr float CATEGORY_AT = 202.0f;    // the category's left edge in the panel
constexpr float NAME_GAP = 8.0f;
constexpr float DRAWN_WIDER = 1.04f;     // a long name is drawn up to this much wider than textWidth (KIT_API)
constexpr float CATEGORY_LEAST = 24.0f;  // less room than this says nothing

}  // namespace

// ---- the Shops page --------------------------------------------------------
// A page of the main window, right of the rail (RailItem::Shops): the search
// field, which has the caret while the page is up, the four lists under it,
// and the panel of the entries found, each as a head's row on the Gear page; a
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
    Gdiplus::Font segmentFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

    shopsSegmentHits_.clear();
    shopsHits_.clear();
    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = cardX + K::PANEL_PAD * px, right = cardX + cardW - K::PANEL_PAD * px;

    const float top = (float)scale(LY_CONTEXT);
    const float tabsY = top + TABS_DOWN * px;
    const float listTop = top + LIST_DOWN * px;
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
    const float pitch = ROW_TWO * px;
    size_t open = rows;
    std::vector<ShopInOrder> openShops;
    for (size_t i = 0; i < rows && !shopsOpen_.empty(); i++) {
        if (found[i]->name != shopsOpen_) continue;
        open = i;
        openShops = shopsOf(*found[i]);
        break;
    }
    const float openExtra =
        open < rows ? (TABLE_TOP + TABLE_UNDER) * px + shopPanelHeight(openShops.size()) - pitch : 0.0f;

    // ---- the field, outlined while it has the caret
    K::searchField(g, px, cardX, top + FIELD_DOWN * px, cardW, shopsTyped_,
                   {.hint = tr(L"Search items and ships"), .focus = shopsTyping(), .hover = hoverMain_});

    // ---- the four lists
    {
        std::vector<Segment> segs(4);
        segs[0].text = tr(L"All");
        segs[1].text = tr(L"Personal");
        segs[2].text = tr(L"Ship parts");
        segs[3].text = tr(L"Ships");
        segs[(size_t)shopsSegment_].on = true;
        shopsSegmentHits_ =
            drawSegmented(g, cardX, tabsY, TABS_H * px, segs, segmentFont, figureFont, scaleF(10), px, hoverMain_);
    }

    // The panel as tall as its rows, as far as the window's foot; what does
    // not fit is scrolled to (WM_MOUSEWHEEL), held to the list's length here
    const std::wstring status = shopsStatus();
    const float statusH = status.empty() ? 0.0f : scaleF(26);
    // (with nothing listed and nothing to say the panel is its head alone)
    const bool bare = !rows && status.empty();
    const float rowsTop = listTop + (rows ? ROWS_TOP : K::HEAD_H + 8.0f) * px;
    const float natural = bare ? listTop + K::HEAD_H * px
                               : rowsTop + statusH + pitch * (float)rows + openExtra + PANEL_FOOT * px;
    const float listBottom = (std::min)(natural, (float)ch - scaleF(12));
    const float scrollMost = (std::max)(0.0f, natural - listBottom);
    shopsScroll_ = std::clamp(shopsScroll_, 0.0f, scrollMost);
    K::panel(g, px, cardX, listTop, cardW, listBottom - listTop);
    // the head: how many and whose
    {
        std::wstring title = tr(L"UEX");
        std::wstring source;
        if (shopCatalogue_) {
            source = title;
            title = fill(searching ? tr(L"{0} FOUND") : tr(L"{0} ITEMS"), {formatNumber((long long)found.size())});
        }
        const float content = K::panelHead(g, px, cardX, listTop, cardW, K::Icon::Bag, title,
                                           {.sub = source, .rule = !bare})
                                  .content;
        if (rows) K::columnLabels(g, px, content + px, {{right, tr(L"aUEC"), K::Align::Right}});
    }
    if (bare) return;

    // ---- the rows, clipped to the panel under its labels: hits only where a
    // row shows, and only there does it light up under the pointer
    const float viewTop = std::round(rowsTop - px);
    const Gdiplus::RectF view(cardX, viewTop, cardW, (std::max)(0.0f, std::round(listBottom) - 1.0f - viewTop));
    const auto seen = [&](const Gdiplus::RectF& r) {
        return isHot(hoverMain_, r) && view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
    };
    const bool pointerInView = view.Contains((float)hoverMain_.x, (float)hoverMain_.y);
    const auto hit = [&](const Gdiplus::RectF& r, int blueprint, const std::string& item) {
        const float y0 = (std::max)(r.Y, view.Y), y1 = (std::min)(r.GetBottom(), view.GetBottom());
        if (y1 - y0 >= 1.0f) shopsHits_.push_back({Gdiplus::RectF(r.X, y0, r.Width, y1 - y0), blueprint, item});
    };
    const Gdiplus::GraphicsState unclipped = g.Save();
    g.SetClip(view);
    float y = rowsTop - shopsScroll_;
    if (!status.empty()) {
        K::text(g, px, left, y + scaleF(16), K::cut(g, px, status, K::Style::Small, right - left), K::Style::Small,
                COL_TEXT_FAINT);
        y += statusH;
    }
    shopsOpenExtra_ = openExtra;
    for (size_t i = 0; i < rows; i++) {
        const float rowY = std::round(y);
        const float rowH = i == open ? pitch + openExtra : pitch;
        y += rowH;
        if (i == open) shopsOpenY_ = rowY;
        if (rowY + rowH < view.Y || rowY > view.GetBottom()) continue;
        const ShopEntry& e = *found[i];
        const std::vector<ShopInOrder> shops = i == open ? openShops : shopsOf(e);
        if (i) K::rowRule(g, px, cardX, rowY - 1.0f, cardW);
        const float base = rowY + NAME_BASE * px;
        // the row's own lines, which a click unfolds and folds again
        const Gdiplus::RectF own(cardX + 1.0f, rowY, cardW - 2.0f, i == open ? ROW_ONE * px : pitch - 1.0f);
        // the Blueprint chip, a click of its own, left of the price's column
        // (or of a price wider than that)
        const wchar_t* blueprintWord = tr(L"Blueprint");
        float chipRight = right - SHOP_PRICE_COLUMN * px;
        if (!shops.empty()) {
            const std::wstring price = formatNumber((int)std::lround(shops.front().offer.price));
            chipRight = (std::min)(chipRight,
                                   right - K::textWidth(g, px, price, K::Style::Number) - NAME_GAP * px);
        }
        const POINT pointer = pointerInView ? hoverMain_ : POINT{-1, -1};
        const K::Chip how{.icon = K::Icon::Document, .align = K::Align::Right, .hover = pointer};
        Gdiplus::RectF pill;
        float chipLeft = chipRight;
        bool pillLit = false;
        if (e.blueprint >= 0) {
            chipLeft = chipRight - K::chipWidth(g, px, blueprintWord, how);
            // (as the chip covers it, for the light of the row under it)
            pillLit = seen(Gdiplus::RectF(chipLeft, base - scaleF(13), chipRight - chipLeft, scaleF(18)));
        }
        const bool rowLit = !shops.empty() && !pillLit && seen(own);
        if (i == open && rowLit) K::rowGround(g, px, cardX, rowY, cardW, ROW_ONE * px, K::RowKind::Hovered);
        if (e.blueprint >= 0) {
            pill = K::chip(g, px, chipRight, base, blueprintWord, how);
            hit(pill, e.blueprint, e.name);
        }
        if (!shops.empty()) {
            drawShopPrice(g, shops.front().offer.price, right, base);
            hit(own, -1, e.name);
        }
        // the name, and what it is: in its column, or behind a longer name
        const float end = (e.blueprint >= 0 ? chipLeft : chipRight) - NAME_GAP * px;
        const std::wstring name = K::cut(g, px, toW(e.name), K::Style::Strong, (end - left) / DRAWN_WIDER);
        K::text(g, px, left, base, name, K::Style::Strong);
        const std::wstring category = e.segment == ShopSegment::Ships ? std::wstring(tr(L"Ship")) : toW(e.category);
        const float nameEnd = left + K::textWidth(g, px, name, K::Style::Strong) * DRAWN_WIDER;
        const float from = (std::max)(cardX + CATEGORY_AT * px, nameEnd + NAME_GAP * px);
        const float room = end - from;
        if (room >= CATEGORY_LEAST * px) {
            K::text(g, px, from, base, K::cut(g, px, category, K::Style::Small, room), K::Style::Small, COL_TEXT_DIM);
        }
        // where it is sold, or that it is made and not bought; unfolded,
        // every shop of it
        if (i == open) {
            const Gdiplus::RectF table(cardX + TABLE_SIDE * px, rowY + TABLE_TOP * px, cardW - 2 * TABLE_SIDE * px,
                                       shopPanelHeight(shops.size()));
            hit(drawShopPanel(g, shops, table, seen), -1, e.name);
        } else {
            drawShopLine(g, shops, e.name, left, rowY + LINE_BASE * px, right - left,
                         [&](const Gdiplus::RectF&) { return rowLit; });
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
