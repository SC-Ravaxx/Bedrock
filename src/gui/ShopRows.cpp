// What a row of a shop list shows on the Gear page and the Shops page alike:
// the nearest shop's price, the line of the nearest places, the table of every
// shop once unfolded, and the fades where the list scrolls on.
#include "Cockpit.h"
#include "CraftedOnly.h"
#include "Lang.h"

namespace SCMiner {

namespace K = cockpit;

namespace {

// The shop line, in px at 100 % (gear_shops_cockpit): a pin, then a place and how far it is, pair by pair
constexpr float PIN_SIZE = 13.0f;
constexpr float PIN_OUT = 2.0f;     // the pin's left edge before the row's words
constexpr float PIN_UP = 11.0f;     // its top over the baseline
constexpr float PIN_WORDS = 16.0f;  // from the row's words to the first place
constexpr float SHOP_GAP = 12.0f;   // between two places
constexpr float AWAY_GAP = 5.0f;    // between a place and its distance
constexpr float LINE_UP = 12.0f, LINE_H = 16.0f;   // what the line takes a click on, round its baseline

// The table of an unfolded row: a line a shop, Less in its foot
constexpr float TABLE_PAD = 4.0f;    // over the first line, and under the last
constexpr float TABLE_STEP = 17.0f;
constexpr float TABLE_BASE = 13.0f;  // a line's baseline from its top
constexpr float TABLE_FOOT = 26.0f;  // Less
constexpr float TABLE_IN = 8.0f;     // the words from the table's edges
constexpr float TABLE_ROUND = 8.0f;
constexpr float SYSTEM_GAP = 8.0f;
constexpr float PRICE_GAP = 14.0f;   // left of a price wider than its column

std::wstring moreWords(size_t more) { return fill(tr(L"{0} more"), {std::to_wstring(more)}); }

// How wide the line is that names the first `take` of the shops and counts the rest
float shopLineWidth(Gdiplus::Graphics& g, float px, const std::vector<ShopInOrder>& shops, size_t take) {
    float width = PIN_WORDS * px;
    for (size_t i = 0; i < take; i++) {
        const std::wstring away = toW(gigametres(shops[i].metres));
        width += (i ? SHOP_GAP * px : 0.0f) + K::textWidth(g, px, toW(shopPlace(shops[i].offer)), K::Style::Small);
        if (!away.empty()) width += AWAY_GAP * px + K::textWidth(g, px, away, K::Style::Count);
    }
    if (take < shops.size()) {
        width += SHOP_GAP * px + K::textWidth(g, px, moreWords(shops.size() - take), K::Style::Small);
    }
    return width;
}

}  // namespace

float MinerGUI::drawShopPrice(Gdiplus::Graphics& g, double price, float right, float baseline) {
    return K::text(g, scaleF(1.0f), right, baseline, formatNumber((int)std::lround(price)), K::Style::Number, COL_TEXT,
                   K::Align::Right);
}

// Where it is sold: as many places as `room` holds, a step brighter under the pointer. With no shop known, that it is
// made and not bought, or that UEX knows none
Gdiplus::RectF MinerGUI::drawShopLine(Gdiplus::Graphics& g, const std::vector<ShopInOrder>& shops,
                                      const std::string& item, float x, float base, float room,
                                      const std::function<bool(const Gdiplus::RectF&)>& lit) {
    const float px = scaleF(1.0f);
    if (shops.empty()) {
        if (hasBlueprint(item)) {
            K::iconValue(g, px, x - PIN_OUT * px, base, K::Icon::Hourglass, noShopWords(item), COL_TEXT_FAINT);
        } else {
            K::text(g, px, x, base, noShopWords(item), K::Style::Small, COL_TEXT_FAINT);
        }
        return Gdiplus::RectF();
    }
    const size_t take = shopsNamed(shops.size(), [&](size_t n) { return shopLineWidth(g, px, shops, n) <= room; });
    const Gdiplus::RectF words(x - PIN_OUT * px, base - LINE_UP * px,
                               (std::min)(room, shopLineWidth(g, px, shops, take)) + PIN_OUT * px, LINE_H * px);
    const bool hot = lit(words);
    const Gdiplus::Color ink = hot ? COL_TEXT : COL_TEXT_DIM, faint = hot ? COL_TEXT_DIM : COL_TEXT_FAINT;
    K::icon(g, px, K::Icon::Pin, x - PIN_OUT * px, base - PIN_UP * px, faint, PIN_SIZE);
    float at = x + PIN_WORDS * px;
    for (size_t i = 0; i < take; i++) {
        const std::wstring away = toW(gigametres(shops[i].metres));
        if (i) at += SHOP_GAP * px;
        // (the nearest is named however narrow the line: it is cut to it)
        const float awayW = away.empty() ? 0.0f : AWAY_GAP * px + K::textWidth(g, px, away, K::Style::Count);
        const std::wstring place =
            K::cut(g, px, toW(shopPlace(shops[i].offer)), K::Style::Small, x + room - at - awayW);
        at = K::text(g, px, at, base, place, K::Style::Small, ink);
        if (!away.empty()) at = K::text(g, px, at + AWAY_GAP * px, base, away, K::Style::Count, faint);
    }
    if (take < shops.size()) {
        K::text(g, px, at + SHOP_GAP * px, base, moreWords(shops.size() - take), K::Style::Small, faint);
    }
    return words;
}

float MinerGUI::shopPanelHeight(size_t shops) const {
    return scaleF(TABLE_PAD + TABLE_STEP * (float)shops + TABLE_PAD + TABLE_FOOT);
}

// Every shop in a table of its own, a tone under the panel - a line a shop,
// nearest first: the place, its system after it where that is not the player's
// (a gateway's name carries its own), how far, what it asks
Gdiplus::RectF MinerGUI::drawShopPanel(Gdiplus::Graphics& g, const std::vector<ShopInOrder>& shops,
                                       const Gdiplus::RectF& table,
                                       const std::function<bool(const Gdiplus::RectF&)>& lit) {
    const float px = scaleF(1.0f);
    fillRoundRect(g, table, TABLE_ROUND * px, COL_BG);
    const float textX = table.X + TABLE_IN * px, right = table.GetRight() - TABLE_IN * px;
    float priceW = 0;
    for (const ShopInOrder& s : shops) {
        const std::wstring price = formatNumber((int)std::lround(s.offer.price));
        priceW = (std::max)(priceW, K::textWidth(g, px, price, K::Style::Count));
    }
    const float awayRight = right - (std::max)(SHOP_PRICE_COLUMN * px, priceW + PRICE_GAP * px);
    float y = table.Y + TABLE_PAD * px;
    for (const ShopInOrder& s : shops) {
        const float base = y + TABLE_BASE * px;
        const std::wstring away = toW(gigametres(s.metres));
        const float placeRight = awayRight - K::textWidth(g, px, away, K::Style::Count) - SHOP_GAP * px;
        const std::wstring place = toW(shopPlace(s.offer));
        const float end = K::text(g, px, textX, base, K::cut(g, px, place, K::Style::Small, placeRight - textX),
                                  K::Style::Small);
        if (!s.home && !s.offer.system.empty() && place.find(L'(') == std::wstring::npos) {
            const float from = end + SYSTEM_GAP * px;
            K::text(g, px, from, base, K::cut(g, px, toW(s.offer.system), K::Style::Small, placeRight - from),
                    K::Style::Small, COL_TEXT_FAINT);
        }
        K::text(g, px, awayRight, base, away, K::Style::Count, COL_TEXT_DIM, K::Align::Right);
        K::text(g, px, right, base, formatNumber((int)std::lround(s.offer.price)), K::Style::Count, COL_TEXT,
                K::Align::Right);
        y += TABLE_STEP * px;
    }
    // Less, behind a chevron pointing back up; its click reaches down to the
    // table's foot
    const std::wstring less = K::caps(tr(L"LESS"));
    const Gdiplus::RectF lessHit(table.X, y + TABLE_PAD * px,
                                 K::textWidth(g, px, less, K::Style::Label) + 30.0f * px,
                                 table.GetBottom() - y - TABLE_PAD * px);
    const Gdiplus::Color ink = lit(lessHit) ? COL_TEXT : COL_TEXT_DIM;
    K::chevron(g, px, textX + 4.0f * px, y + 14.5f * px, K::Direction::Up, ink);
    K::text(g, px, textX + 12.0f * px, y + 18.0f * px, less, K::Style::Label, ink);
    return lessHit;
}

// Where a list goes on, its rows fade into the panel instead of ending at a hard edge: under the head above `view`,
// and at the panel's foot at `bottom`, round its cut corner
void MinerGUI::drawListFades(Gdiplus::Graphics& g, const Gdiplus::RectF& view, float bottom, bool above, bool below) {
    const float px = scaleF(1.0f);
    const Gdiplus::Color face = K::panelFace();
    const float left = view.X + 1.0f, wide = view.Width - 2.0f;   // inside the panel's outline
    if (above) {
        const float fadeH = (std::min)(scaleF(28), view.Height);
        Gdiplus::LinearGradientBrush shade(Gdiplus::RectF(left, view.Y - 2, wide, fadeH + 3), face, tint(face, 0),
                                           Gdiplus::LinearGradientModeVertical);
        g.FillRectangle(&shade, Gdiplus::RectF(left, view.Y, wide, fadeH));
    }
    if (below) {
        const float fadeH = (std::min)(scaleF(40), view.Height);
        const float foot = std::round(bottom) - 1.0f, top = foot - fadeH, right = left + wide, cut = K::PANEL_CUT * px;
        Gdiplus::LinearGradientBrush shade(Gdiplus::RectF(left, top - 1, wide, fadeH + 3), tint(face, 0), face,
                                           Gdiplus::LinearGradientModeVertical);
        Gdiplus::GraphicsPath shape;
        shape.AddLine(left, top, right, top);
        shape.AddLine(right, top, right, foot - cut);
        shape.AddLine(right, foot - cut, right - cut, foot);
        shape.AddLine(right - cut, foot, left, foot);
        shape.CloseFigure();
        g.FillPath(&shade, &shape);
    }
}

}  // namespace SCMiner
