// What a row of a shop list shows on the Gear page and the Shops page alike:
// the nearest shop's price, the line of the nearest places, and the fades
// where the list scrolls on.
#include "GuiInternal.h"
#include "Lang.h"

namespace SCMiner {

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
