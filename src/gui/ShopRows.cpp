// What a row of a shop list shows on the Gear page and the Shops page alike:
// the nearest shop's price, the line of the nearest places, the panel of every
// shop once unfolded, and the fades where the list scrolls on.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

namespace {

// The panel of an unfolded row: a line a shop, Less in its foot
constexpr float SHOP_PANEL_PAD = 7.0f;
constexpr float SHOP_PANEL_STEP = 17.0f;
constexpr float SHOP_PANEL_LESS = 16.0f;

}  // namespace

float MinerGUI::drawShopPrice(Gdiplus::Graphics& g, double price, float right, float baseline,
                              const Gdiplus::Font& priceFont, const Gdiplus::Font& unitFont) {
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    const std::wstring figure = formatNumber((int)std::lround(price));
    const float unitW = lineWidth(g, tr(L"aUEC"), unitFont), priceW = lineWidth(g, figure, priceFont);
    const float unitX = right - unitW, priceX = unitX - priceW;
    g.DrawString(figure.c_str(), -1, &priceFont, Gdiplus::PointF(priceX, std::round(baseline - fontAscent(priceFont))),
                 &textBrush);
    g.DrawString(tr(L"aUEC"), -1, &unitFont, Gdiplus::PointF(unitX, std::round(baseline - fontAscent(unitFont))),
                 &dimBrush);
    return priceX;
}

Gdiplus::RectF MinerGUI::drawShopLine(Gdiplus::Graphics& g, const std::vector<ShopInOrder>& shops,
                                      const Gdiplus::RectF& box, const Gdiplus::Font& font,
                                      const std::function<bool(const Gdiplus::RectF&)>& lit) {
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    const std::wstring line =
        toW(shopLine(shops, [&](const std::string& t) { return lineWidth(g, toW(t), font) <= box.Width; }));
    const Gdiplus::RectF words(box.X, box.Y, (std::min)(box.Width, lineWidth(g, line, font) + scaleF(4)), box.Height);
    g.DrawString(line.c_str(), -1, &font, box, &oneLine, lit(words) ? &dimBrush : &faintBrush);
    return words;
}

float MinerGUI::shopPanelHeight(size_t shops) const {
    return scaleF(SHOP_PANEL_PAD) + scaleF(SHOP_PANEL_STEP) * (float)shops + scaleF(6) + scaleF(SHOP_PANEL_LESS) +
           scaleF(9);
}

// Every shop in a panel of its own, a tone under the card - a line a shop,
// nearest first: the place, its system after it where that is not the player's
// (a gateway's name carries its own), how far, what it asks
Gdiplus::RectF MinerGUI::drawShopPanel(Gdiplus::Graphics& g, const std::vector<ShopInOrder>& shops,
                                       const Gdiplus::RectF& panel,
                                       const std::function<bool(const Gdiplus::RectF&)>& lit) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush shopBrush(tint(COL_TEXT, 210));   // a shop: a step under the name's ink
    Gdiplus::StringFormat middle;
    middle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    middle.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    middle.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat rightMiddle;
    rightMiddle.SetAlignment(Gdiplus::StringAlignmentFar);
    rightMiddle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightMiddle.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    fillRoundRect(g, panel, scaleF(R_CONTROL), COL_BG);
    const float step = scaleF(SHOP_PANEL_STEP);
    const float textX = panel.X + scaleF(12);
    const float figuresRight = panel.GetRight() - scaleF(14);
    float priceW = 0, awayW = 0;
    for (const ShopInOrder& s : shops) {
        priceW = (std::max)(priceW, lineWidth(g, formatNumber((int)std::lround(s.offer.price)), figureFont));
        awayW = (std::max)(awayW, lineWidth(g, toW(gigametres(s.metres)), smallFont));
    }
    const float awayRight = figuresRight - priceW - scaleF(40);
    const float placeRight = (std::max)(textX + scaleF(60), awayRight - awayW - scaleF(12));
    float y = panel.Y + scaleF(SHOP_PANEL_PAD);
    for (const ShopInOrder& s : shops) {
        const std::wstring place = toW(shopPlace(s.offer));
        const Gdiplus::RectF line(textX, y, placeRight - textX, step);
        g.DrawString(place.c_str(), -1, &smallFont, line, &middle, &shopBrush);
        if (!s.home && !s.offer.system.empty() && place.find(L'(') == std::wstring::npos) {
            const float systemX = textX + lineWidth(g, place, smallFont);
            if (systemX < placeRight - scaleF(24)) {
                const std::wstring system = L"  \u00B7  " + toW(s.offer.system);
                g.DrawString(system.c_str(), -1, &smallFont, Gdiplus::RectF(systemX, y, placeRight - systemX, step),
                             &middle, &faintBrush);
            }
        }
        const std::wstring away = toW(gigametres(s.metres));
        g.DrawString(away.c_str(), -1, &smallFont, Gdiplus::RectF(placeRight, y, awayRight - placeRight, step),
                     &rightMiddle, &dimBrush);
        const std::wstring price = formatNumber((int)std::lround(s.offer.price));
        g.DrawString(price.c_str(), -1, &figureFont, Gdiplus::RectF(awayRight, y, figuresRight - awayRight, step),
                     &rightMiddle, &shopBrush);
        y += step;
    }
    // Less, behind a small triangle pointing up (drawn: the text faces have no
    // glyph for it), with room above it; its click reaches down to the panel's
    // foot
    const Gdiplus::RectF less(textX, y + scaleF(6), lineWidth(g, tr(L"LESS"), labelFont) + scaleF(14),
                              scaleF(SHOP_PANEL_LESS));
    const Gdiplus::RectF lessHit(panel.X, y + scaleF(2), less.GetRight() + scaleF(10) - panel.X,
                                 panel.GetBottom() - y - scaleF(2));
    Gdiplus::SolidBrush lessBrush(lit(lessHit) ? COL_TEXT : COL_TEXT_DIM);
    const float mid = less.Y + less.Height / 2;
    Gdiplus::GraphicsPath tip;
    tip.AddLine(textX + scaleF(1), mid + scaleF(2), textX + scaleF(7), mid + scaleF(2));
    tip.AddLine(textX + scaleF(7), mid + scaleF(2), textX + scaleF(4), mid - scaleF(2));
    tip.CloseFigure();
    g.FillPath(&lessBrush, &tip);
    g.DrawString(tr(L"LESS"), -1, &labelFont, Gdiplus::RectF(textX + scaleF(11), less.Y, less.Width, less.Height),
                 &middle, &lessBrush);
    return lessHit;
}

void MinerGUI::drawListFades(Gdiplus::Graphics& g, const Gdiplus::RectF& view, float bottom, bool above, bool below) {
    // more above: the rows come in under the card's head, as they go out at
    // its foot - no row cut off by a hard edge
    if (above) {
        const float fadeH = (std::min)(scaleF(28), view.Height);
        const Gdiplus::RectF fade(view.X, view.Y, view.Width, fadeH);
        Gdiplus::LinearGradientBrush shade(Gdiplus::RectF(fade.X, fade.Y - 2, fade.Width, fadeH + 3), COL_CARD,
                                           tint(COL_CARD, 0), Gdiplus::LinearGradientModeVertical);
        g.FillRectangle(&shade, fade);
    }
    // more below: the card's foot fades out over it
    if (below) {
        const float fadeH = (std::min)(scaleF(40), view.Height);
        const Gdiplus::RectF fade(view.X, bottom - fadeH, view.Width, fadeH);
        Gdiplus::LinearGradientBrush shade(Gdiplus::RectF(fade.X, fade.Y - 1, fade.Width, fadeH + 3), tint(COL_CARD, 0),
                                           COL_CARD, Gdiplus::LinearGradientModeVertical);
        Gdiplus::GraphicsPath shape;
        addRoundRect(shape, fade, scaleF(R_CARD));
        g.FillPath(&shade, &shape);
    }
}

}  // namespace SCMiner
