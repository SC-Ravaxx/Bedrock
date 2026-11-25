// Where the caret stands in a line of typed text as DrawString draws it
// (TypedLine.h). Windows measures it inside the whole line; the Linux build,
// whose shim lays a line out at its letters' widths, measures the text before
// the caret.
#include "TypedLine.h"
#include "TypeSetting.h"

#include <algorithm>
#include <optional>

namespace SCMiner {

namespace {

#ifdef _WIN32
// Where the first `count` letters of `text` (`length` long) end, laid out as
// DrawString lays the whole text from `origin`: the glyphs land on whole
// pixels from there. False where GDI+ gives them no place. `measure` is the
// caller's own copy of the format; the range measured is set on it here.
bool endOfFirst(Gdiplus::Graphics& g, const wchar_t* text, size_t length, size_t count, const Gdiplus::Font& font,
                const Gdiplus::PointF& origin, Gdiplus::StringFormat& measure, float& x) {
    const Gdiplus::CharacterRange first(0, (INT)count);
    Gdiplus::Region region;
    Gdiplus::RectF box;
    if (measure.SetMeasurableCharacterRanges(1, &first) != Gdiplus::Ok ||
        g.MeasureCharacterRanges(text, (INT)length, &font, Gdiplus::RectF(origin.X, origin.Y, 100000.0f, 10000.0f),
                                 &measure, 1, &region) != Gdiplus::Ok ||
        region.GetBounds(&box, &g) != Gdiplus::Ok || box.Width <= 0) {
        return false;
    }
    x = box.GetRight();
    return true;
}
#endif

}  // namespace

float typedPieceWidth(Gdiplus::Graphics& g, const wchar_t* text, size_t count, const Gdiplus::Font& font) {
    if (count == 0) return 0.0f;
    Gdiplus::StringFormat typed;
    typed.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    Gdiplus::RectF w;
    g.MeasureString(text, (INT)count, &font, Gdiplus::PointF(0, 0), &typed, &w);
    return (std::max)(0.0f, w.Width - 2 * lineLead(font));
}

float typedCaretX(Gdiplus::Graphics& g, const std::wstring& line, size_t at, const Gdiplus::Font& font,
                  const Gdiplus::PointF& origin, const Gdiplus::StringFormat* format) {
    at = (std::min)(at, line.size());
    if (at == 0) return origin.X + lineLead(font);   // the first letter's place
#ifdef _WIN32
    // A font made at a size fontPixels steers clear of all the same:
    // DrawString lays its letters out as at the size just below,
    // MeasureCharacterRanges as at the one just above, a line apart by more
    // than a letter. Measured at fontPixels' size, they agree.
    std::optional<Gdiplus::Font> below;
    const float size = font.GetSize(), even = fontPixels(size);
    if (font.GetUnit() == Gdiplus::UnitPixel && even != size) {
        Gdiplus::FontFamily family;
        if (font.GetFamily(&family) == Gdiplus::Ok) {
            below.emplace(&family, even, font.GetStyle(), Gdiplus::UnitPixel);
            if (below->GetLastStatus() != Gdiplus::Ok) below.reset();
        }
    }
    const Gdiplus::Font& measured = below ? *below : font;
    Gdiplus::StringFormat measure(format ? format : Gdiplus::StringFormat::GenericDefault());
    measure.SetFormatFlags(measure.GetFormatFlags() | Gdiplus::StringFormatFlagsNoWrap |
                           Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    measure.SetAlignment(Gdiplus::StringAlignmentNear);
    measure.SetTrimming(Gdiplus::StringTrimmingNone);
    // The spaces at the line's end have no place of their own there: GDI+
    // gives their width to the letter before them. So the letters are
    // measured without them (they are drawn the same), and a caret among
    // them goes on from the last letter by an even share of that width.
    size_t letters = line.size();
    while (letters > 0 && line[letters - 1] == L' ') letters--;
    float x = 0;
    if (letters > 0 && endOfFirst(g, line.c_str(), letters, (std::min)(at, letters), measured, origin, measure, x)) {
        if (at <= letters) return x;
        float end = 0;
        if (!endOfFirst(g, line.c_str(), line.size(), line.size(), measured, origin, measure, end) || end <= x) {
            // (or the spaces measured on their own)
            end = x + typedPieceWidth(g, line.c_str() + letters, line.size() - letters, measured);
        }
        return x + (end - x) * (float)(at - letters) / (float)(line.size() - letters);
    }
#else
    (void)format;
#endif
    // the text before the caret measured on its own
    return origin.X + lineLead(font) + typedPieceWidth(g, line.c_str(), at, font);
}

}  // namespace SCMiner
