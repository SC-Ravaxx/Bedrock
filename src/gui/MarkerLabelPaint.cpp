// The marker label's picture (MarkerLabel.h): a row of the compact overlay -
// its card at the overlay's opacity with the overlay's rounded corners, the
// ore's colour dot and the name in the overlay's face, opaque, and the red rim
// of a wanted ore - premultiplied for a layered window. On Linux the same code
// paints through the shim's GDI+ (QPainter on a QImage).
#include "GuiInternal.h"
#include "MarkerLabel.h"

#include <cmath>
#include <cstring>

namespace SCMiner {
namespace MarkerLabel {

Picture paint(const Words& words, const Paint& how) {
    Picture out;
    const float f = (std::max)(6.0f, how.fontPx);
    const float k = (std::max)(0.5f, how.scale);
    Gdiplus::Font font(&markFamily(), f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::StringFormat tight(Gdiplus::StringFormat::GenericTypographic());
    tight.SetFormatFlags(tight.GetFormatFlags() | Gdiplus::StringFormatFlagsNoWrap |
                         Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    Gdiplus::RectF measured;
    {
        Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
        Gdiplus::Graphics g(&scratch);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        g.MeasureString(words.text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &tight, &measured);
    }
    // In proportion to the type, as the overlay's row stands to its name:
    // the dot a little over a third of the letters' size, half a letter of
    // card either side, the card half again as tall as the type
    const float padX = std::round(f * 0.5f), dot = std::round(f * 0.38f), gap = std::round(f * 0.36f);
    const int width = static_cast<int>(std::ceil(padX + dot + gap + measured.Width + padX * 1.1f));
    const int height = static_cast<int>(std::ceil(f * 1.55f));
    if (width <= 0 || height <= 0) return out;

    Gdiplus::Bitmap bitmap(width, height, PixelFormat32bppPARGB);
    {
        Gdiplus::Graphics g(&bitmap);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        // grey edges, not ClearType's coloured ones: the picture is laid over
        // the game, not over a background ClearType could know
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));
        const float rim = 1.5f * k;
        const Gdiplus::RectF card(rim / 2, rim / 2, width - rim, height - rim);
        const float radius = R_CONTROL * k;
        fillRoundRect(g, card, radius,
                      Gdiplus::Color(static_cast<BYTE>(std::clamp(how.cardAlpha, 0, 255)), COL_CARD.GetR(),
                                     COL_CARD.GetG(), COL_CARD.GetB()));
        if (how.rim) strokeRoundRect(g, card, radius, COL_WANTED, rim);
        Gdiplus::SolidBrush dotBrush(Gdiplus::Color(255, (how.dot >> 16) & 0xFF, (how.dot >> 8) & 0xFF, how.dot & 0xFF));
        g.FillEllipse(&dotBrush, padX, (height - dot) / 2.0f, dot, dot);
        // the capitals' middle on the card's: the line's ascent less half a
        // capital above it
        const Gdiplus::FontFamily& family = markFamily();
        const float em = static_cast<float>(family.GetEmHeight(Gdiplus::FontStyleRegular));
        const float ascent = f * family.GetCellAscent(Gdiplus::FontStyleRegular) / (em > 0 ? em : 1.0f);
        const float capital = f * 0.70f;
        const float top = height / 2.0f + capital / 2.0f - ascent;
        Gdiplus::SolidBrush ink(Gdiplus::Color(255, COL_TEXT.GetR(), COL_TEXT.GetG(), COL_TEXT.GetB()));
        g.DrawString(words.text.c_str(), -1, &font, Gdiplus::PointF(padX + dot + gap, top), &tight, &ink);
    }
    Gdiplus::BitmapData data{};
    Gdiplus::Rect all(0, 0, width, height);
    if (bitmap.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) != Gdiplus::Ok) return out;
    out.width = width;
    out.height = height;
    out.pixels.resize(static_cast<size_t>(width) * height);
    for (int y = 0; y < height; y++) {
        std::memcpy(out.pixels.data() + static_cast<size_t>(y) * width,
                    static_cast<const unsigned char*>(data.Scan0) + static_cast<ptrdiff_t>(y) * data.Stride,
                    static_cast<size_t>(width) * 4);
    }
    bitmap.UnlockBits(&data);
    return out;
}

}  // namespace MarkerLabel

std::optional<MarkerLabel::Words> MinerGUI::markerLabelWords() const {
    return MarkerLabel::wordsFor(currentResults_, resultsOutOfPlace_);
}

bool MinerGUI::markerLabelWanted() const {
    return !currentResults_.empty() && blinkFor(currentResults_.front());
}

MarkerLabel::Picture MinerGUI::paintMarkerLabel(const MarkerLabel::Words& words, bool rim, unsigned dpi) {
    // the overlay's own sizes (scaleF, textF), at the DPI of the monitor the
    // game is on rather than the one this window is on
    MarkerLabel::Paint how;
    how.scale = static_cast<float>(dpi ? dpi : 96) * uiScale_ / 9600.0f;
    how.fontPx = overlayFontPixels(MarkerLabel::FONT_PX, overlayText_, dpi ? dpi : 96, uiScale_);
    how.cardAlpha = overlayAlpha();
    const Gdiplus::Color colour = getMineralColor(words.mineral);
    how.dot = (static_cast<std::uint32_t>(colour.GetR()) << 16) | (static_cast<std::uint32_t>(colour.GetG()) << 8) |
              colour.GetB();
    how.rim = rim;
    return MarkerLabel::paint(words, how);
}

}  // namespace SCMiner
