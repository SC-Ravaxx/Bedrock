// Where the caret stands in a line of typed text as DrawString draws it
// (TypedLine.h). Windows measures it inside the whole line; the Linux build,
// whose shim lays a line out at its letters' widths, measures the text before
// the caret.
#include "TypedLine.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace SCMiner {

namespace {

// The text before the caret measured on its own, less GDI+'s room before and
// after a line (a sixth of the em each)
float caretByPiece(Gdiplus::Graphics& g, const std::wstring& line, size_t at, const Gdiplus::Font& font,
                   const Gdiplus::PointF& origin) {
    const float pad = font.GetSize() / 6.0f;
    Gdiplus::StringFormat typed;
    typed.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    Gdiplus::RectF w;
    g.MeasureString(line.c_str(), (INT)at, &font, Gdiplus::PointF(0, 0), &typed, &w);
    return origin.X + pad + (std::max)(0.0f, w.Width - 2 * pad);
}

#ifdef _WIN32
// Where the first `count` letters of `line` end, laid out as DrawString lays
// the whole line from `origin`: the glyphs land on whole pixels from there.
// False where GDI+ gives them no place.
bool endOfFirst(Gdiplus::Graphics& g, const std::wstring& line, size_t count, const Gdiplus::Font& font,
                const Gdiplus::PointF& origin, const Gdiplus::StringFormat& format, float& x) {
    Gdiplus::StringFormat measure(&format);
    const Gdiplus::CharacterRange first(0, (INT)count);
    measure.SetMeasurableCharacterRanges(1, &first);
    Gdiplus::Region region;
    Gdiplus::RectF box;
    if (g.MeasureCharacterRanges(line.c_str(), (INT)line.size(), &font,
                                 Gdiplus::RectF(origin.X, origin.Y, 100000.0f, 10000.0f), &measure, 1,
                                 &region) != Gdiplus::Ok ||
        region.GetBounds(&box, &g) != Gdiplus::Ok || box.Width <= 0) {
        return false;
    }
    x = box.GetRight();
    return true;
}
#endif

}  // namespace

float typedCaretX(Gdiplus::Graphics& g, const std::wstring& line, size_t at, const Gdiplus::Font& font,
                  const Gdiplus::PointF& origin, const Gdiplus::StringFormat* format) {
    at = (std::min)(at, line.size());
    if (at == 0) return origin.X + font.GetSize() / 6.0f;   // the first letter's place
#ifdef _WIN32
    // A size of exactly half a pixel past a whole one (11 px at 150 %, 10 at
    // 125 %): DrawString lays the letters out as at the size just below it,
    // MeasureCharacterRanges as at the one just above, a line apart by more
    // than a letter. Measured a hair smaller, they agree.
    std::optional<Gdiplus::Font> below;
    const float size = font.GetSize();
    if (font.GetUnit() == Gdiplus::UnitPixel && std::fabs(size - std::floor(size) - 0.5f) < 0.0005f) {
        Gdiplus::FontFamily family;
        if (font.GetFamily(&family) == Gdiplus::Ok) {
            below.emplace(&family, size - 0.001f, font.GetStyle(), Gdiplus::UnitPixel);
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
    if (letters > 0 && endOfFirst(g, line.substr(0, letters), (std::min)(at, letters), measured, origin, measure, x)) {
        if (at <= letters) return x;
        float end = 0;
        if (!endOfFirst(g, line, line.size(), measured, origin, measure, end) || end <= x) {
            // (or the spaces measured on their own)
            end = x + caretByPiece(g, line.substr(letters), line.size() - letters, measured, Gdiplus::PointF(0, 0)) -
                  size / 6.0f;
        }
        return x + (end - x) * (float)(at - letters) / (float)(line.size() - letters);
    }
#else
    (void)format;
#endif
    return caretByPiece(g, line, at, font, origin);
}

}  // namespace SCMiner
