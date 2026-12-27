// The Cockpit kit's colours, text and elements (Cockpit.h); its icons are in CockpitIcons.cpp. The sizes are the
// approved drawings', in px at 100 %, each beside the element it belongs to.
#include "Cockpit.h"
#include "LineBreak.h"
#include "TypedLine.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace SCMiner {
namespace cockpit {

namespace {

// ---- grounds -----------------------------------------------------------------------------------------------------
// How much of an ink a tone is, of 255
constexpr int LINE_SHARE = 18;          // kit: LINE, .07 of white - here of the text's own white
constexpr int BOX_LINE_SHARE = 41;      // kit: BOX_LINE, .16
constexpr int CHOSEN_SHARE = 36;        // kit: AMBER_TINT, .14
constexpr int CHOSEN_HOT_SHARE = 48;    // ...under the pointer: as much more as choiceFace adds
constexpr int YOURS_SHARE = 23;         // kit: GREEN_TINT, .09
constexpr int STATE_SHARE = 170;        // kit: FIELD_GOOD, _WARN, _BAD - the Datarunner's outlines (DatarunnerPage.cpp)

// A box on whole pixels, so that its edges and its 1 px lines are sharp at every scale
Gdiplus::RectF onPixels(float x, float y, float w, float h) {
    const float left = std::round(x), top = std::round(y);
    return Gdiplus::RectF(left, top, std::round(x + w) - left, std::round(y + h) - top);
}

// px at 100 % as a whole number of pixels, one at the least
float wholePixels(float px, float s) { return (std::max)(1.0f, std::round(px * s)); }

void fillBox(Gdiplus::Graphics& g, const Gdiplus::RectF& r, const Gdiplus::Color& colour) {
    Gdiplus::SolidBrush brush(colour);
    g.FillRectangle(&brush, r);
}

void dot(Gdiplus::Graphics& g, float cx, float cy, float r, const Gdiplus::Color& colour) {
    Gdiplus::SolidBrush brush(colour);
    g.FillEllipse(&brush, cx - r, cy - r, 2 * r, 2 * r);
}

// A line through these points, round at its ends and corners
void stroke(Gdiplus::Graphics& g, const std::vector<Gdiplus::PointF>& points, float width,
            const Gdiplus::Color& colour) {
    Gdiplus::Pen pen(colour, width);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawLines(&pen, points.data(), (INT)points.size());
}

// ---- type --------------------------------------------------------------------------------------------------------
enum class Family { Words, StrongWords, Figures, StrongFigures };   // Segoe UI, its Semibold, Bahnschrift, its SemiBold
struct StyleRow {
    Family family;
    TypeSize size;
    bool bold;
    float tracking;   // px at 100 % after each letter
};
// kit: STYLE, in the order of Style
constexpr StyleRow STYLES[] = {
    {Family::StrongWords, Type::STRONG, false, 0.0f},     // Strong
    {Family::Words, Type::BODY, false, 0.0f},             // Body
    {Family::StrongWords, Type::BODY, false, 0.0f},       // Button
    {Family::Words, Type::SMALL, false, 0.0f},            // Small
    {Family::Words, Type::LABEL, true, 0.6f},             // Label
    {Family::StrongFigures, Type::SMALL, false, 0.0f},    // Count
    {Family::StrongFigures, Type::STRONG, false, 0.0f},   // Value
    {Family::Figures, Type::NUMBER, true, 0.0f},          // Number
    {Family::StrongFigures, Type::KEY, false, 0.0f},      // Key
    {Family::StrongFigures, Type::BALANCE, false, 0.0f},  // Hero
    {Family::Figures, Type::SMALL, false, 0.8f},          // Unit
    {Family::StrongFigures, Type::BODY, false, 1.2f},     // Head
    {Family::StrongFigures, Type::SMALL, false, 0.8f},    // Light
    {Family::StrongFigures, Type::BODY + 2, false, 0.0f}, // Ring
};
static_assert(std::size(STYLES) == STYLE_COUNT);
const StyleRow& rowOf(Style style) { return STYLES[(size_t)style]; }

struct TypeFace {
    const Gdiplus::FontFamily* family;
    int look;   // Gdiplus::FontStyle
};

// Bahnschrift's SemiBold is a family of its own in Windows, as its Light is (lightNumeralFamily). Where there is none -
// on Linux, with D-DIN in Bahnschrift's place - the figures' face in bold comes nearest.
const TypeFace& strongFigures() {
    static const TypeFace face = [] {
        auto* own = new Gdiplus::FontFamily(L"Bahnschrift SemiBold");   // (kept, as GuiInternal.cpp keeps its families)
        if (own->IsAvailable()) return TypeFace{own, Gdiplus::FontStyleRegular};
        delete own;
        return TypeFace{&numeralFamily(), Gdiplus::FontStyleBold};
    }();
    return face;
}

// The face of a style for these words: Bahnschrift has no Chinese, Japanese or Korean, so words in them take the
// language's own face (facesFor), as all other words do
TypeFace faceFor(const StyleRow& row, const std::wstring& words) {
    const bool cjk = std::any_of(words.begin(), words.end(), [](wchar_t c) { return LineBreak::cjk((char32_t)c); });
    const int look = row.bold ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular;
    switch (row.family) {
        case Family::Words:
            return {&textFamily(), look};
        case Family::StrongWords:
            return {&markFamily(), look};
        case Family::Figures:
            return {cjk ? &textFamily() : &numeralFamily(), look};
        default:
            return cjk ? TypeFace{&markFamily(), look} : strongFigures();
    }
}

Gdiplus::Font fontFor(Style style, float s, const std::wstring& words) {
    const StyleRow& row = rowOf(style);
    const TypeFace face = faceFor(row, words);
    return Gdiplus::Font(face.family, fontPixels(row.size.px * s), face.look, Gdiplus::UnitPixel);
}

// Where a face's capitals stand in a line, in whole pixels: how far under the line's top their foot is, and how high
// they are. GDI+ sets a line on whole pixels by the face's hinted ascent, which it says nowhere: the design's, rounded,
// in most sizes, and up to 2 px more in some (Segoe UI at 18 px: 19.4 by its design, 20 drawn); its capitals are as
// high as the hinting makes them. So an H is drawn once in each face and size, and its first and last row taken - of
// its left stem alone: the Linux text check passes a picture this narrow by.
struct Capitals {
    float under = 0, high = 0;
};
constexpr int STEM_STRIP = 12;   // px, up to a size of 100
Capitals capitalsOf(const TypeFace& face, float px) {
    struct Known {
        TypeFace face;
        float px;
        Capitals capitals;
    };
    thread_local std::vector<Known> known;   // (each style at each scale painted since the start: a few dozen)
    for (const Known& k : known) {
        if (k.face.family == face.family && k.face.look == face.look && k.px == px) return k.capitals;
    }
    const int height = (int)std::ceil(px * 2);
    Gdiplus::Bitmap picture(STEM_STRIP, height, PixelFormat32bppPARGB);
    {
        Gdiplus::Graphics g(&picture);
        prepareGraphics(g);
        g.Clear(Gdiplus::Color(255, 0, 0, 0));
        const Gdiplus::Font font(face.family, px, face.look, Gdiplus::UnitPixel);
        const Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
        g.DrawString(L"H", 1, &font, Gdiplus::PointF(-lineLead(font), 0), &white);
    }
    int first = -1, under = 0;
    Gdiplus::BitmapData data = {};
    const Gdiplus::Rect all(0, 0, STEM_STRIP, height);
    if (picture.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) == Gdiplus::Ok) {
        for (int y = 0; y < height; y++) {
            const BYTE* pixel = (const BYTE*)data.Scan0 + (ptrdiff_t)y * data.Stride;
            for (int x = 0; x < STEM_STRIP; x++, pixel += 4) {
                if ((std::max)({pixel[0], pixel[1], pixel[2]}) <= 127) continue;
                if (first < 0) first = y;
                under = y + 1;
            }
        }
        picture.UnlockBits(&data);
    }
    const Capitals capitals = {(float)under, first < 0 ? 0.0f : (float)(under - first)};
    known.push_back({face, px, capitals});
    return capitals;
}
float standsUnder(const TypeFace& face, float px) { return capitalsOf(face, px).under; }

// GDI+'s typographic format on one line: a letter at its advance, with nothing around it, a space as wide as it is
struct TightLine : Gdiplus::StringFormat {
    TightLine() : Gdiplus::StringFormat(Gdiplus::StringFormat::GenericTypographic()) {
        SetFormatFlags(GetFormatFlags() | Gdiplus::StringFormatFlagsNoWrap |
                       Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    }
};

// The words cut into what is drawn as one: a letter, a surrogate pair, each with the marks that belong to it
std::vector<std::wstring> lettersOf(const std::wstring& words) {
    std::vector<std::wstring> letters;
    size_t length = 0;
    for (size_t at = 0; at < words.size(); at += length) {
        const char32_t sign = LineBreak::signAt(words, at, &length);
        if (LineBreak::joins(sign) && !letters.empty()) letters.back() += words.substr(at, length);
        else letters.push_back(words.substr(at, length));
    }
    return letters;
}

// A tracked line. GDI+ has no letter spacing: each letter is drawn by itself, `from` the line's left edge.
struct TrackedLine {
    struct Letter {
        std::wstring letter;
        float from;
    };
    std::vector<Letter> letters;
    float width = 0;   // with the room after the last letter, as the kit counts it
};

constexpr float MEASURED_AT = 100.0f;   // kit: _UP - advances are taken at a size no pixel grid rounds, and scaled

TrackedLine trackedLine(Gdiplus::Graphics& g, float s, const std::wstring& words, Style style) {
    const StyleRow& row = rowOf(style);
    const TypeFace face = faceFor(row, words);
    const Gdiplus::Font measured(face.family, MEASURED_AT, face.look, Gdiplus::UnitPixel);
    const TightLine tight;
    TrackedLine line;
    for (const std::wstring& letter : lettersOf(words)) {
        Gdiplus::RectF box;
        g.MeasureString(letter.c_str(), (INT)letter.size(), &measured, Gdiplus::PointF(0, 0), &tight, &box);
        line.letters.push_back({letter, line.width});
        line.width += (box.Width / MEASURED_AT * row.size.px + row.tracking) * s;
    }
    return line;
}

// ---- controls ----------------------------------------------------------------------------------------------------
Style wordStyle(float h) { return h >= TALL_CONTROL ? Style::Strong : Style::Button; }

// A control's ground as it stands: raised, a step up under the pointer; the accent's wash and line while it is on;
// only its outline while there is nothing to do with it
void ground(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, bool on, bool off, bool hot) {
    if (off) {
        strokeRoundRect(g, r, radius, COL_BORDER);
    } else if (on) {
        fillRoundRect(g, r, radius, tint(COL_ACCENT, hot ? CHOSEN_HOT_SHARE : CHOSEN_SHARE));
        strokeRoundRect(g, r, radius, COL_ACCENT);
    } else {
        fillRoundRect(g, r, radius, hot ? COL_HOVER : COL_CARD_HI);
    }
}
// ...and the ink on it
Gdiplus::Color inkFor(bool on, bool off, bool hot) {
    return off ? COL_TEXT_FAINT : on ? COL_ACCENT : hot ? COL_TEXT : COL_TEXT_DIM;
}

}  // namespace

// ---- colours -----------------------------------------------------------------------------------------------------
Gdiplus::Color panelFace() {
    const auto between = [](BYTE a, BYTE b) { return (BYTE)((a + b) / 2); };
    const Gdiplus::Color &a = COL_CARD, &b = COL_CARD_HI;
    return Gdiplus::Color(255, between(a.GetR(), b.GetR()), between(a.GetG(), b.GetG()), between(a.GetB(), b.GetB()));
}
Gdiplus::Color lineInk() { return tint(COL_TEXT, LINE_SHARE); }
Gdiplus::Color boxInk() { return tint(COL_TEXT, BOX_LINE_SHARE); }
Gdiplus::Color chosenFace() { return tint(COL_ACCENT, CHOSEN_SHARE); }
Gdiplus::Color yoursFace() { return tint(COL_GREEN, YOURS_SHARE); }

// ---- text --------------------------------------------------------------------------------------------------------
Gdiplus::Font font(Style style, float s) { return fontFor(style, s, std::wstring()); }

std::wstring caps(std::wstring words) {
    // (the sharp s has no capital of its own in the tables)
    constexpr wchar_t SHARP_S = L'\u00DF';
    for (size_t at = words.find(SHARP_S); at != std::wstring::npos; at = words.find(SHARP_S)) {
        words.replace(at, 1, L"SS");
    }
    // CharUpperBuffW, not towupper: without a locale set that leaves every letter but a to z as it is
    CharUpperBuffW(words.data(), (DWORD)words.size());
    for (size_t at = words.find(L"AUEC"); at != std::wstring::npos; at = words.find(L"AUEC", at)) words[at] = L'a';
    return words;
}

float textWidth(Gdiplus::Graphics& g, float s, const std::wstring& words, Style style) {
    if (words.empty()) return 0.0f;
    if (rowOf(style).tracking > 0) return trackedLine(g, s, words, style).width;
    const Gdiplus::Font face = fontFor(style, s, words);
    const TightLine tight;
    Gdiplus::RectF box;
    g.MeasureString(words.c_str(), (INT)words.size(), &face, Gdiplus::PointF(0, 0), &tight, &box);
    return box.Width;
}

std::wstring cut(Gdiplus::Graphics& g, float s, const std::wstring& words, Style style, float room) {
    if (room <= 0) return {};
    room += 0.01f;   // (a room made of the words' own width holds them)
    if (textWidth(g, s, words, style) <= room) return words;
    const std::vector<std::wstring> letters = lettersOf(words);
    const auto first = [&](size_t count) {
        std::wstring part;
        for (size_t i = 0; i < count; i++) part += letters[i];
        while (!part.empty() && part.back() == L' ') part.pop_back();
        return part + L"\u2026";
    };
    size_t fits = 0, over = letters.size();   // as many letters fit, so many do not
    while (over - fits > 1) {
        const size_t half = (fits + over) / 2;
        if (textWidth(g, s, first(half), style) <= room) fits = half;
        else over = half;
    }
    return first(fits);
}

float text(Gdiplus::Graphics& g, float s, float x, float base, const std::wstring& words, Style style,
           const Gdiplus::Color& colour, Align align) {
    if (words.empty()) return x;
    const Gdiplus::Font face = fontFor(style, s, words);
    const Gdiplus::SolidBrush brush(colour);
    const StyleRow& row = rowOf(style);
    const float top = std::round(base) - standsUnder(faceFor(row, words), fontPixels(row.size.px * s));
    const float tracking = row.tracking * s;
    const float half = align == Align::Left ? 0.0f : align == Align::Centre ? 0.5f : 1.0f;   // of the width before x
    if (tracking > 0) {
        const TrackedLine line = trackedLine(g, s, words, style);
        const TightLine tight;
        // (the room after the last letter is none of a line's that ends at x)
        const float left = x - line.width * half, shift = tracking * half;
        for (const TrackedLine::Letter& l : line.letters) {
            // on whole pixels, as GDI+ sets a letter: none is more than half of one off its place
            const Gdiplus::PointF at(std::round(left + shift + l.from), top);
            if (l.letter != L" ") g.DrawString(l.letter.c_str(), (INT)l.letter.size(), &face, at, &tight, &brush);
        }
        return align == Align::Right ? left : left + line.width;
    }
    const float width = textWidth(g, s, words, style), left = x - width * half;
    // GDI+ keeps a sixth of an em clear at either end of a line (lineLead)
    const float lead = lineLead(face);
    Gdiplus::StringFormat line;
    line.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    if (align == Align::Left) {
        g.DrawString(words.c_str(), (INT)words.size(), &face, Gdiplus::PointF(x - lead, top), &line, &brush);
    } else {
        // in a box with room to spare: GDI+ sets the end or the middle itself, on the same pixel for a whole column
        const float spare = width + 6 * face.GetSize(), height = std::ceil(face.GetSize() * 1.5f);
        const Gdiplus::RectF box(align == Align::Right ? x + lead - spare : x - spare / 2, top, spare, height);
        line.SetAlignment(align == Align::Right ? Gdiplus::StringAlignmentFar : Gdiplus::StringAlignmentCenter);
        g.DrawString(words.c_str(), (INT)words.size(), &face, box, &line, &brush);
    }
    return align == Align::Right ? left : left + width;
}

// ---- panels ------------------------------------------------------------------------------------------------------
void addPanelShape(Gdiplus::GraphicsPath& path, float s, float x, float y, float w, float h) {
    // half a pixel inside, where a 1 px line lies on its own row of pixels
    const Gdiplus::RectF r = onPixels(x, y, w, h);
    const float left = r.X + 0.5f, top = r.Y + 0.5f, right = r.GetRight() - 0.5f, bottom = r.GetBottom() - 0.5f;
    const float cutBy = std::round(PANEL_CUT * s);
    const Gdiplus::PointF corners[] = {{left + cutBy, top}, {right, top}, {right, bottom - cutBy},
                                       {right - cutBy, bottom}, {left, bottom}, {left, top + cutBy}};
    path.StartFigure();
    for (size_t i = 0; i + 1 < std::size(corners); i++) {
        path.AddLine(corners[i].X, corners[i].Y, corners[i + 1].X, corners[i + 1].Y);
    }
    path.CloseFigure();
}

void panel(Gdiplus::Graphics& g, float s, float x, float y, float w, float h, const Gdiplus::Color& face,
           const Gdiplus::Color& line) {
    Gdiplus::GraphicsPath shape;
    addPanelShape(shape, s, x, y, w, h);
    Gdiplus::SolidBrush brush(face);
    g.FillPath(&brush, &shape);
    Gdiplus::Pen pen(line, 1.0f);
    g.DrawPath(&pen, &shape);
}

// kit: panel_head - down the band from its top, and across it
constexpr float HEAD_BASE = 21.0f;        // the words' baseline
constexpr float HEAD_ICON = 9.0f;         // the icon's top
constexpr float HEAD_WORDS = 22.0f;       // from the icon's left edge to the title
constexpr float HEAD_GAP = 12.0f;         // from the title to the second word; before what stands at the right
constexpr float HEAD_INFO = 14.0f;        // from the words to the info mark's middle, ...
constexpr float HEAD_MIDDLE = 16.0f;      // ...which is this far down
constexpr float HEAD_CHEVRON = 4.0f;      // a fold's chevron, its middle from the right, ...
constexpr float HEAD_CHEVRON_Y = 16.5f;   // ...and down
constexpr float HEAD_FOLD = 18.0f;        // what it takes of the band's right
constexpr float HEAD_DISCORD = 16.0f;     // Discord's mark, on the icon's middle
constexpr size_t SECOND_LEAST = 4;        // a second word cut to fewer letters, its ellipsis counted, says nothing
constexpr float INFO_ACROSS = 12.0f;      // kit: info_mark

Head panelHead(Gdiplus::Graphics& g, float s, float x, float y, float w, const Sign& sign, const std::wstring& title,
               const HeadParts& parts) {
    const float base = y + HEAD_BASE * s;
    Head head;
    head.band = onPixels(x, y, w, HEAD_H * s);
    // ---- at the right: a fold's chevron, before it a light or a value
    const float edge = x + w - PANEL_PAD * s;
    float right = edge;
    if (parts.fold != Fold::None) {
        chevron(g, s, right - HEAD_CHEVRON * s, y + HEAD_CHEVRON_Y * s,
                parts.fold == Fold::Open ? Direction::Down : Direction::Right);
        right -= HEAD_FOLD * s;
    }
    if (!parts.light.empty()) {
        right = stateLight(g, s, right, base, parts.light, parts.lightColour);
    } else if (!parts.right.empty()) {
        right = text(g, s, right, base, parts.right, parts.rightStyle, parts.rightColour, Align::Right);
    }
    const float end = right < edge ? right - HEAD_GAP * s : right;
    // ---- at the left: the icon, the title, the second word, the info mark
    float at = x + PANEL_PAD * s;
    if (sign.which == Icon::Discord) {
        const float more = (HEAD_DISCORD - ICON_SIZE) / 2;
        discordMark(g, at - more * s, y + (HEAD_ICON - more) * s, HEAD_DISCORD * s);
    } else {
        icon(g, s, sign, at, y + HEAD_ICON * s, COL_ACCENT);
    }
    if (sign) at += HEAD_WORDS * s;
    const float marked = parts.info ? (HEAD_INFO + INFO_ACROSS / 2) * s : 0.0f;
    const Style style = parts.keepCase ? Style::Strong : Style::Head;
    const std::wstring words = parts.keepCase ? title : caps(title), shown = cut(g, s, words, style, end - marked - at);
    at = text(g, s, at, base, shown, style, parts.keepCase ? COL_TEXT : COL_TEXT_DIM);
    if (!parts.sub.empty() && shown == words) {
        const float from = at + HEAD_GAP * s;
        const std::wstring second = caps(parts.sub), said = cut(g, s, second, Style::Head, end - marked - from);
        if (said == second || said.size() >= SECOND_LEAST) {
            at = text(g, s, from, base, said, Style::Head, COL_TEXT_FAINT);
        }
    }
    if (parts.info) {
        const float cx = at + HEAD_INFO * s, cy = y + HEAD_MIDDLE * s, half = INFO_ACROSS / 2 * s;
        const bool hot = parts.hover.over(Gdiplus::RectF(cx - half, cy - half, 2 * half, 2 * half));
        head.info = infoMark(g, s, cx, cy, hot ? COL_ACCENT : COL_TEXT_FAINT);
        at = head.info.GetRight();
    }
    const float after = at + HEAD_GAP * s;
    head.room = Gdiplus::RectF(after, head.band.Y, (std::max)(0.0f, end - after), head.band.Height);
    if (parts.rule) rowRule(g, s, x, y + HEAD_H * s, w);
    head.content = std::round(y + HEAD_H * s) + 1.0f;
    return head;
}

constexpr float TAB_LINE = 2.0f;     // kit: head_tabs - the shown tab's underline
constexpr float TAB_SIDES = 12.0f;   // ...what a tab's word leaves of it at the least, both sides together

TabPlaces headTabs(Gdiplus::Graphics& g, float s, float x, float y, float w, const std::vector<std::wstring>& words,
                   int active, const Hover& hover) {
    TabPlaces out;
    const float each = (w - 2.0f) / (float)(std::max)(size_t{1}, words.size());
    const float ruleY = std::round(y + HEAD_H * s), line = wholePixels(TAB_LINE, s);
    for (size_t i = 0; i < words.size(); i++) {
        const Gdiplus::RectF tab = onPixels(x + 1.0f + each * (float)i, y, each, HEAD_H * s);
        const bool shown = (int)i == active, hot = hover.over(tab);
        const float middle = x + 1.0f + each * ((float)i + 0.5f);
        const std::wstring word = cut(g, s, caps(words[i]), Style::Head, each - TAB_SIDES * s);
        text(g, s, middle, y + HEAD_BASE * s, word, Style::Head, shown ? COL_TEXT : hot ? COL_TEXT_DIM : COL_TEXT_FAINT,
             Align::Centre);
        if (shown) {
            const float wide = textWidth(g, s, word, Style::Head);
            fillBox(g, onPixels(middle - wide / 2, ruleY + 1.0f - line, wide, line), COL_ACCENT);
        }
        out.tabs.push_back(tab);
    }
    rowRule(g, s, x, y + HEAD_H * s, w);
    out.content = ruleY + 1.0f;
    return out;
}

// ---- lists -------------------------------------------------------------------------------------------------------
constexpr float LABEL_BASE = 15.0f;   // kit: column_labels - the baseline from the row's top
constexpr float ROW_MARK = 2.0f;      // kit: row_selected - the mark at the left edge
constexpr float COUNT_GAP = 6.0f;     // kit: group_label - from the word to its count

float columnLabels(Gdiplus::Graphics& g, float s, float y, const std::vector<Column>& columns) {
    const float base = y + LABEL_BASE * s;
    for (const Column& c : columns) text(g, s, c.x, base, caps(c.word), Style::Label, COL_TEXT_FAINT, c.align);
    return y + LABEL_ROW * s;
}

void rowRule(Gdiplus::Graphics& g, float, float x, float y, float w) {
    const Gdiplus::RectF across = onPixels(x, y, w, 1.0f);
    fillBox(g, Gdiplus::RectF(across.X + 1.0f, across.Y, across.Width - 2.0f, 1.0f), lineInk());
}

void rowGround(Gdiplus::Graphics& g, float s, float x, float y, float w, float h, RowKind kind) {
    // (inside the panel's outline)
    const Gdiplus::RectF row = onPixels(x, y, w, h), inside(row.X + 1.0f, row.Y, row.Width - 2.0f, row.Height);
    fillBox(g, inside, kind == RowKind::Yours ? yoursFace() : COL_CARD_HI);
    if (kind == RowKind::Hovered) return;
    fillBox(g, Gdiplus::RectF(inside.X, inside.Y, wholePixels(ROW_MARK, s), inside.Height),
            kind == RowKind::Yours ? COL_GREEN : COL_ACCENT);
}

float groupLabel(Gdiplus::Graphics& g, float s, float x, float base, const std::wstring& word, int count) {
    const float right = text(g, s, x, base, caps(word), Style::Label, COL_TEXT_FAINT);
    if (count < 0) return right;
    return text(g, s, right + COUNT_GAP * s, base, std::to_wstring(count), Style::Count, COL_TEXT_DIM);
}

// ---- figures and states ------------------------------------------------------------------------------------------
constexpr float UNIT_GAP = 4.0f;   // kit: key_value - from the value to its unit

float keyValueWidth(Gdiplus::Graphics& g, float s, const std::wstring& value, const std::wstring& unit, Style style) {
    const float width = textWidth(g, s, value, style);
    return unit.empty() ? width : width + UNIT_GAP * s + textWidth(g, s, caps(unit), Style::Unit);
}

float keyValue(Gdiplus::Graphics& g, float s, float x, float base, const std::wstring& value, const std::wstring& unit,
               const Gdiplus::Color& colour, Align align, Style style) {
    const std::wstring said = caps(unit);
    if (align == Align::Right) {   // the unit ends at x, the value before it
        if (!unit.empty()) x = text(g, s, x, base, said, Style::Unit, COL_TEXT_DIM, align) - UNIT_GAP * s;
        return text(g, s, x, base, value, style, colour, align);
    }
    const float left = align == Align::Centre ? x - keyValueWidth(g, s, value, unit, style) / 2 : x;
    const float right = text(g, s, left, base, value, style, colour);
    return unit.empty() ? right : text(g, s, right + UNIT_GAP * s, base, said, Style::Unit, COL_TEXT_DIM);
}

namespace {

constexpr double PART_DONE = 1e-4;   // a share kept as a float is a hair short of the part it has reached

// A bar's track, lit from one place to another, both counted in its parts
void drawParts(Gdiplus::Graphics& g, float s, float x, float y, float w, double from, double to, const Bar& look) {
    const float top = std::round(y), height = wholePixels(look.h, s), gap = wholePixels(look.gap, s);
    const float each = (w - gap * (float)(look.parts - 1)) / (float)look.parts;
    for (int i = 0; i < look.parts; i++) {
        const float start = x + (each + gap) * (float)i;
        const float left = std::round(start), wide = std::round(start + each) - left;
        fillBox(g, Gdiplus::RectF(left, top, wide, height), COL_CARD_HI);
        const float a = std::round(wide * (float)std::clamp(from - i, 0.0, 1.0));
        const float b = std::round(wide * (float)std::clamp(to - i, 0.0, 1.0));
        if (b > a) fillBox(g, Gdiplus::RectF(left + a, top, b - a, height), look.colour);
    }
}

}  // namespace

void segBar(Gdiplus::Graphics& g, float s, float x, float y, float w, double share, const Bar& look) {
    const double done = std::clamp(share, 0.0, 1.0) * look.parts;
    drawParts(g, s, x, y, w, 0.0, look.partial ? done : std::floor(done + PART_DONE), look);
}

void rangeBar(Gdiplus::Graphics& g, float s, float x, float y, float w, double from, double to, double whole,
              const Bar& look) {
    if (whole > 0) drawParts(g, s, x, y, w, from / whole * look.parts, to / whole * look.parts, look);
}

constexpr float RING_BASE = 5.0f;   // kit: ring - the word's baseline under its middle

void ring(Gdiplus::Graphics& g, float s, float cx, float cy, double share, const std::wstring& inside,
          const Ring& look) {
    const float r = look.r * s;
    Gdiplus::Pen track(COL_CARD_HI, look.pen * s);
    g.DrawEllipse(&track, cx - r, cy - r, 2 * r, 2 * r);
    const float sweep = 360.0f * (float)std::clamp(share, 0.0, 1.0);
    if (sweep > 0) {
        Gdiplus::GraphicsPath arc;
        arc.AddArc(cx - r, cy - r, 2 * r, 2 * r, -90.0f, sweep);
        Gdiplus::Pen lit(look.colour, look.pen * s);
        g.DrawPath(&lit, &arc);
    }
    text(g, s, cx, cy + RING_BASE * s, inside, Style::Ring, look.inside.value_or(look.colour), Align::Centre);
}

constexpr float LIGHT_DOT = 4.0f;       // kit: state_light - the dot's radius; its middle is as far over the baseline
constexpr float LIGHT_WORDS = 13.0f;    // ...from the dot's left edge to the word

float stateLightWidth(Gdiplus::Graphics& g, float s, const std::wstring& word) {
    return LIGHT_WORDS * s + textWidth(g, s, caps(word), Style::Light);
}

float stateLight(Gdiplus::Graphics& g, float s, float x, float base, const std::wstring& word,
                 const Gdiplus::Color& colour, Align align) {
    const float width = stateLightWidth(g, s, word);
    const float left = align == Align::Left ? x : align == Align::Right ? x - width : x - width / 2;
    if (align == Align::Right) text(g, s, x, base, caps(word), Style::Light, colour, align);
    else text(g, s, left + LIGHT_WORDS * s, base, caps(word), Style::Light, colour);
    dot(g, left + LIGHT_DOT * s, std::round(base) - LIGHT_DOT * s, LIGHT_DOT * s, colour);
    return align == Align::Right ? left : left + width;
}

constexpr float CHIP_H = 18.0f;           // kit: chip
constexpr float CHIP_UP = 13.0f;          // ...its top over the baseline
constexpr float CHIP_WORD = 7.0f;         // ...from the left edge to the word, ...
constexpr float CHIP_ICON_WORD = 23.0f;   // ...with an icon before it
constexpr float CHIP_SIDES = 14.0f;       // ...what the word leaves, both sides together, ...
constexpr float CHIP_ICON_SIDES = 29.0f;  // ...with an icon before it
constexpr float CHIP_ICON = 12.0f;        // ...its icon, 8 px in and 10 px over the baseline
constexpr float CHIP_ICON_X = 8.0f;
constexpr float CHIP_ICON_UP = 10.0f;

float chipWidth(Gdiplus::Graphics& g, float s, const std::wstring& words, const Chip& how) {
    return textWidth(g, s, words, how.style) + (how.icon ? CHIP_ICON_SIDES : CHIP_SIDES) * s;
}

Gdiplus::RectF chip(Gdiplus::Graphics& g, float s, float x, float base, const std::wstring& words, const Chip& how) {
    const float width = chipWidth(g, s, words, how);
    const float left = how.align == Align::Left ? x : how.align == Align::Right ? x - width : x - width / 2;
    const Gdiplus::RectF r = onPixels(left, std::round(base) - CHIP_UP * s, width, CHIP_H * s);
    const bool hot = how.hover.over(r);
    const Gdiplus::Color ink = hot ? COL_TEXT : how.colour;
    fillRoundRect(g, r, R_CONTROL * s, hot ? COL_HOVER : how.back);
    if (how.icon) icon(g, s, how.icon, r.X + CHIP_ICON_X * s, std::round(base) - CHIP_ICON_UP * s, ink, CHIP_ICON);
    text(g, s, r.X + (how.icon ? CHIP_ICON_WORD : CHIP_WORD) * s, base, words, how.style, ink);
    return r;
}

constexpr float FACT_ICON_UP = 11.0f;   // kit: icon_value - the icon's top over the baseline
constexpr float FACT_WORDS = 19.0f;     // ...from its left edge to the words

float iconValueWidth(Gdiplus::Graphics& g, float s, const std::wstring& words, Style style) {
    return FACT_WORDS * s + textWidth(g, s, words, style);
}

float iconValue(Gdiplus::Graphics& g, float s, float x, float base, const Sign& sign, const std::wstring& words,
                const Gdiplus::Color& colour, Style style, const Gdiplus::Color* iconColour) {
    icon(g, s, sign, x, std::round(base) - FACT_ICON_UP * s, iconColour ? *iconColour : colour);
    return text(g, s, x + FACT_WORDS * s, base, words, style, colour);
}

constexpr float CHEVRON_WIDE = 4.0f, CHEVRON_DEEP = 2.0f;   // kit: chevron - half of its 8 x 4 px
constexpr float CHEVRON_PEN = 1.5f;

void chevron(Gdiplus::Graphics& g, float s, float x, float y, Direction to, const Gdiplus::Color& colour) {
    const bool upright = to == Direction::Down || to == Direction::Up;
    const float tip = (to == Direction::Down || to == Direction::Right ? CHEVRON_DEEP : -CHEVRON_DEEP) * s;
    const float wide = CHEVRON_WIDE * s;
    stroke(g, upright ? std::vector<Gdiplus::PointF>{{x - wide, y - tip}, {x, y + tip}, {x + wide, y - tip}}
                      : std::vector<Gdiplus::PointF>{{x - tip, y - wide}, {x + tip, y}, {x - tip, y + wide}},
           CHEVRON_PEN * s, colour);
}

constexpr float INFO_R = 5.4f, INFO_PEN = 1.2f;                      // kit: info_mark - its ring
constexpr float INFO_STROKE = 1.6f;                                  // ...the i's, across
constexpr float INFO_DOT_Y = -3.4f, INFO_DOT_H = 1.4f;               // ...the i's dot and stem, from the middle
constexpr float INFO_STEM_Y = -1.0f, INFO_STEM_H = 4.4f;

Gdiplus::RectF infoMark(Gdiplus::Graphics& g, float s, float cx, float cy, const Gdiplus::Color& colour) {
    Gdiplus::Pen ring(colour, INFO_PEN * s);
    g.DrawEllipse(&ring, cx - INFO_R * s, cy - INFO_R * s, 2 * INFO_R * s, 2 * INFO_R * s);
    const float left = cx - INFO_STROKE / 2 * s, wide = INFO_STROKE * s;
    fillBox(g, Gdiplus::RectF(left, cy + INFO_DOT_Y * s, wide, INFO_DOT_H * s), colour);
    fillBox(g, Gdiplus::RectF(left, cy + INFO_STEM_Y * s, wide, INFO_STEM_H * s), colour);
    const float half = INFO_ACROSS / 2 * s;
    return Gdiplus::RectF(cx - half, cy - half, 2 * half, 2 * half);
}

// ---- controls ----------------------------------------------------------------------------------------------------
namespace {

// A word's capitals in the middle of a control on the rows `r` covers: as many rows over them as under them, or one
// fewer. A fixed step under the middle (the drawings': 4.5 px) stood them a pixel off on GDI+'s whole pixels at one
// scale or another
float wordBaseIn(const Gdiplus::RectF& r, float s, float h) {
    const StyleRow& row = rowOf(wordStyle(h));
    const float high = capitalsOf(faceFor(row, {}), fontPixels(row.size.px * s)).high;
    return std::floor((r.Y + r.GetBottom() + high) / 2);
}

}  // namespace

float wordBase(float mid, float s, float h) { return wordBaseIn(onPixels(0, mid - h * s / 2, 0, h * s), s, h); }

constexpr float BOX_SIZE = 12.0f;        // kit: checkbox
constexpr float BOX_RADIUS = 3.0f;
constexpr float TICK_PEN = 1.6f;
constexpr Gdiplus::REAL TICK[3][2] = {{2.6f, 6.2f}, {5.0f, 8.6f}, {9.4f, 4.0f}};   // ...its tick, from the corner

constexpr float WORD_SIDES = 28.0f;      // kit: button - what the word leaves, both sides together
constexpr float MARK_LEFT = 10.0f;       // ...a mark before it, from the left edge
constexpr float MARK_GAP = 6.0f;         // ...from the mark to the word
constexpr float MARK_RIGHT = 12.0f;      // ...after the word, where there is a mark
constexpr float COUNT_ROOM = 22.0f;      // ...what a count adds
constexpr float COUNT_X = 14.0f;         // ...its disc's middle after the word
constexpr float COUNT_R = 8.0f;
constexpr float COUNT_BASE = 4.0f;       // ...its figures' baseline under the middle
constexpr float WORD_LEAST_SIDE = 6.0f;  // a word cut into a button of a given width keeps this much clear at its side

namespace {

float markWidth(const Button& how) { return how.icon ? ICON_SIZE : how.check ? BOX_SIZE : 0.0f; }

// What a button is wide without its word
float aroundWord(const Button& how) {
    const float mark = markWidth(how);
    return (mark > 0 ? MARK_LEFT + mark + MARK_GAP + MARK_RIGHT : WORD_SIDES) + (how.count >= 0 ? COUNT_ROOM : 0.0f);
}

}  // namespace

float buttonWidth(Gdiplus::Graphics& g, float s, const std::wstring& word, const Button& how) {
    return textWidth(g, s, word, wordStyle(how.h)) + aroundWord(how) * s;
}

Gdiplus::RectF button(Gdiplus::Graphics& g, float s, float xr, float mid, const std::wstring& word, const Button& how) {
    const float width = how.w > 0 ? how.w : buttonWidth(g, s, word, how);
    const Gdiplus::RectF r = onPixels(xr - width, mid - how.h * s / 2, width, how.h * s);
    const bool on = how.on || how.count >= 0, hot = !how.off && how.hover.over(r);
    ground(g, r, R_CONTROL * s, on, how.off, hot);
    // a page's own choice, taller than a control, is said in the text's ink: dim reads as off there
    const Gdiplus::Color ink = inkFor(on, how.off, hot || how.h > CONTROL_H);
    const Style style = wordStyle(how.h);
    const float mark = markWidth(how) * s, base = wordBaseIn(r, s, how.h);
    const float sides = mark > 0 ? WORD_SIDES - MARK_RIGHT + WORD_LEAST_SIDE : 2 * WORD_LEAST_SIDE;
    std::wstring shown = word;
    if (how.w > 0) shown = cut(g, s, word, style, width - mark - (sides + (how.count >= 0 ? COUNT_ROOM : 0.0f)) * s);
    if (mark <= 0 && how.count < 0) {
        text(g, s, r.X + r.Width / 2, base, shown, style, ink, Align::Centre);
        return r;
    }
    float at = r.X + MARK_LEFT * s;
    if (how.icon) {
        icon(g, s, how.icon, at, mid - ICON_SIZE / 2 * s, ink);
    } else if (how.check) {
        checkbox(g, s, at, mid - BOX_SIZE / 2 * s, *how.check, COL_ACCENT, {.off = how.off, .hover = hot});
    }
    if (mark > 0) at += mark + MARK_GAP * s;
    else at = r.X + (r.Width - textWidth(g, s, shown, style) - COUNT_ROOM * s) / 2;
    at = text(g, s, at, base, shown, style, ink);
    if (how.count >= 0) {
        dot(g, at + COUNT_X * s, mid, COUNT_R * s, ink);
        text(g, s, at + COUNT_X * s, mid + COUNT_BASE * s, std::to_wstring(how.count), Style::Count, inkOn(ink),
             Align::Centre);
    }
    return r;
}

Gdiplus::RectF primaryButton(Gdiplus::Graphics& g, float s, float xr, float mid, const std::wstring& word,
                             const Button& how) {
    const Style style = wordStyle(how.h);
    const float width = how.w > 0 ? how.w : textWidth(g, s, word, style) + WORD_SIDES * s;
    const Gdiplus::RectF r = onPixels(xr - width, mid - how.h * s / 2, width, how.h * s);
    const Gdiplus::Color face = how.hover.over(r) ? COL_ACCENT_HI : COL_ACCENT;
    if (how.off) ground(g, r, R_CONTROL * s, false, true, false);
    else fillRoundRect(g, r, R_CONTROL * s, face);
    const std::wstring shown = how.w > 0 ? cut(g, s, word, style, width - 2 * WORD_LEAST_SIDE * s) : word;
    text(g, s, r.X + r.Width / 2, wordBaseIn(r, s, how.h), shown, style, how.off ? COL_TEXT_FAINT : inkOn(face),
         Align::Centre);
    return r;
}

constexpr float ICON_BUTTON_W = 28.0f, MENU_BUTTON_W = 40.0f;   // kit: icon_button
constexpr float ICON_BUTTON_X = 7.0f;                           // ...its icon, from the left edge
constexpr float MENU_CHEVRON_X = 29.0f;                         // ...its chevron's middle

Gdiplus::RectF iconButton(Gdiplus::Graphics& g, float s, float xr, float mid, const Sign& sign, const IconButton& how) {
    const float width = (how.menu ? MENU_BUTTON_W : ICON_BUTTON_W) * s;
    const Gdiplus::RectF r = onPixels(xr - width, mid - CONTROL_H / 2 * s, width, CONTROL_H * s);
    const bool hot = !how.off && how.hover.over(r);
    ground(g, r, R_CONTROL * s, how.on, how.off, hot);
    const Gdiplus::Color ink = inkFor(how.on, how.off, hot);
    icon(g, s, sign, r.X + ICON_BUTTON_X * s, mid - ICON_SIZE / 2 * s, ink);
    if (how.menu) chevron(g, s, r.X + MENU_CHEVRON_X * s, mid, how.on ? Direction::Up : Direction::Down, ink);
    return r;
}

constexpr float SEGMENT_PAD = 8.0f;              // kit: segmented - either side of a segment's word
constexpr float SEGMENT_LEAST = 20.0f;           // ...a segment's width at the least
constexpr float SEGMENT_CHEVRON = 14.0f;         // ...what a chevron adds
constexpr float SEGMENT_CHEVRON_X = 11.0f;       // ...its middle from the segment's right edge
constexpr float SEGMENT_IN = 2.0f;               // ...from the box's edge to its segments
constexpr float SEGMENT_RADIUS = 6.0f;

namespace {

float segmentWidth(Gdiplus::Graphics& g, float s, const std::wstring& word, bool chevron) {
    return (std::max)(SEGMENT_LEAST * s, textWidth(g, s, word, Style::Button) + 2 * SEGMENT_PAD * s) +
           (chevron ? SEGMENT_CHEVRON * s : 0.0f);
}

}  // namespace

float segmentedWidth(Gdiplus::Graphics& g, float s, const std::vector<std::wstring>& words, int chevronAt) {
    float width = 2 * SEGMENT_IN * s;
    for (size_t i = 0; i < words.size(); i++) width += segmentWidth(g, s, words[i], (int)i == chevronAt);
    return width;
}

SegmentPlaces segmented(Gdiplus::Graphics& g, float s, float x, float mid, const std::vector<std::wstring>& words,
                        const Segments& how) {
    const float width = segmentedWidth(g, s, words, how.chevronAt);
    const float left = how.align == Align::Left ? x : how.align == Align::Right ? x - width : x - width / 2;
    SegmentPlaces out;
    out.box = onPixels(left, mid - CONTROL_H / 2 * s, width, CONTROL_H * s);
    fillRoundRect(g, out.box, R_CONTROL * s, COL_CARD_HI);
    const float pillH = (CONTROL_H - 2 * SEGMENT_IN) * s;
    float at = left + SEGMENT_IN * s;
    for (size_t i = 0; i < words.size(); i++) {
        const bool opens = (int)i == how.chevronAt, shows = opens && how.open;
        const bool on = std::find(how.on.begin(), how.on.end(), (int)i) != how.on.end();
        const float wide = segmentWidth(g, s, words[i], opens), arrow = opens ? SEGMENT_CHEVRON * s : 0.0f;
        const Gdiplus::RectF pill = onPixels(at, mid - pillH / 2, wide, pillH);
        const Gdiplus::RectF place(pill.X, out.box.Y, pill.Width, out.box.Height);
        const bool hot = how.hover.over(place);
        if (on || hot || shows) ground(g, pill, SEGMENT_RADIUS * s, on, false, hot || shows);
        const Gdiplus::Color ink = inkFor(on, false, hot || shows);
        text(g, s, pill.X + (pill.Width - arrow) / 2, wordBaseIn(out.box, s, CONTROL_H), words[i], Style::Button, ink,
             Align::Centre);
        if (opens) {
            chevron(g, s, pill.GetRight() - SEGMENT_CHEVRON_X * s, mid, shows ? Direction::Up : Direction::Down, ink);
        }
        out.segments.push_back(place);
        at += wide;
    }
    return out;
}

constexpr float DROP_WORD_X = 10.0f;       // kit: dropdown - the word, from the left edge
constexpr float DROP_AFTER = 28.0f;        // ...after it
constexpr float DROP_CHEVRON_X = 14.0f;    // ...the chevron's middle from the right edge

float dropdownWidth(Gdiplus::Graphics& g, float s, const std::wstring& word) {
    return textWidth(g, s, word, Style::Body) + (DROP_WORD_X + DROP_AFTER) * s;
}

Gdiplus::RectF dropdown(Gdiplus::Graphics& g, float s, float x, float mid, const std::wstring& word,
                        const Dropdown& how) {
    const float width = how.w > 0 ? how.w : dropdownWidth(g, s, word);
    const Gdiplus::RectF r = onPixels(x, mid - CONTROL_H / 2 * s, width, CONTROL_H * s);
    const bool hot = !how.off && !how.open && how.hover.over(r);
    ground(g, r, R_CONTROL * s, false, how.off, hot);
    if (how.open && !how.off) strokeRoundRect(g, r, R_CONTROL * s, COL_ACCENT);
    const std::wstring shown = how.w > 0 ? cut(g, s, word, Style::Body, width - (DROP_WORD_X + DROP_AFTER) * s) : word;
    text(g, s, r.X + DROP_WORD_X * s, wordBaseIn(r, s, CONTROL_H), shown, Style::Body,
         how.off || how.empty ? COL_TEXT_FAINT : COL_TEXT);
    chevron(g, s, r.GetRight() - DROP_CHEVRON_X * s, mid, how.open ? Direction::Up : Direction::Down,
            inkFor(how.open, how.off, hot));
    return r;
}

constexpr float TOGGLE_W = 34.0f, TOGGLE_H = 18.0f;    // kit: switch
constexpr float KNOB_IN = 9.0f;                        // ...the knob's middle from its end of the track
constexpr float KNOB_ON_R = 6.0f, KNOB_OFF_R = 5.0f;

Gdiplus::RectF toggle(Gdiplus::Graphics& g, float s, float xr, float mid, bool on, const Setting& how) {
    const Gdiplus::RectF r = onPixels(xr - TOGGLE_W * s, mid - TOGGLE_H / 2 * s, TOGGLE_W * s, TOGGLE_H * s);
    const float radius = r.Height / 2, cy = r.Y + radius;
    const float cx = on ? r.GetRight() - KNOB_IN * s : r.X + KNOB_IN * s;
    const bool hot = !how.off && how.hover.over(r);
    if (how.off) {
        strokeRoundRect(g, r, radius, COL_BORDER);
        dot(g, cx, cy, KNOB_OFF_R * s, COL_TEXT_FAINT);
    } else if (on) {
        const Gdiplus::Color face = hot ? COL_ACCENT_HI : COL_ACCENT;
        fillRoundRect(g, r, radius, face);
        dot(g, cx, cy, KNOB_ON_R * s, inkOn(face));
    } else {
        fillRoundRect(g, r, radius, COL_CARD_HI);
        strokeRoundRect(g, r, radius, hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
        dot(g, cx, cy, KNOB_OFF_R * s, hot ? COL_TEXT : COL_TEXT_DIM);
    }
    return r;
}

Gdiplus::RectF checkbox(Gdiplus::Graphics& g, float s, float x, float y, bool on, const Gdiplus::Color& colour,
                        const Setting& how) {
    const Gdiplus::RectF r = onPixels(x, y, BOX_SIZE * s, BOX_SIZE * s);
    const bool hot = !how.off && how.hover.over(r);
    if (how.off) {
        strokeRoundRect(g, r, BOX_RADIUS * s, COL_BORDER);
    } else {
        fillRoundRect(g, r, BOX_RADIUS * s, on ? colour : COL_CARD_HI);
        if (!on) strokeRoundRect(g, r, BOX_RADIUS * s, hot ? COL_TEXT_DIM : boxInk());
    }
    if (on) {
        std::vector<Gdiplus::PointF> tick;
        for (const auto& p : TICK) tick.push_back({r.X + p[0] * s, r.Y + p[1] * s});
        stroke(g, tick, TICK_PEN * s, how.off ? COL_TEXT_FAINT : inkOn(colour));
    }
    return r;
}

constexpr float STEPPER_W = 88.0f;                      // kit: stepper
constexpr float STEP_R = 8.0f, STEP_SIGN = 3.5f;        // ...a button's disc, and half its sign
constexpr float STEP_PEN = 1.5f;

StepperPlaces stepper(Gdiplus::Graphics& g, float s, float xr, float mid, const std::wstring& value,
                      const std::wstring& unit, const Hover& hover) {
    StepperPlaces out;
    const float r = STEP_R * s, sign = STEP_SIGN * s, left = xr - STEPPER_W * s;
    out.box = Gdiplus::RectF(left, mid - r, xr - left, 2 * r);
    out.less = Gdiplus::RectF(left, mid - r, 2 * r, 2 * r);
    out.more = Gdiplus::RectF(xr - 2 * r, mid - r, 2 * r, 2 * r);
    out.value = Gdiplus::RectF(left + 2 * r, mid - r, xr - left - 4 * r, 2 * r);
    for (const bool plus : {false, true}) {
        const Gdiplus::RectF& place = plus ? out.more : out.less;
        const float cx = place.X + r;
        const Gdiplus::Color ink = hover.over(place) ? COL_ACCENT : COL_TEXT;
        dot(g, cx, mid, r, COL_BORDER);
        stroke(g, {{cx - sign, mid}, {cx + sign, mid}}, STEP_PEN * s, ink);
        if (plus) stroke(g, {{cx, mid - sign}, {cx, mid + sign}}, STEP_PEN * s, ink);
    }
    const float middle = xr - STEPPER_W / 2 * s, base = wordBase(mid, s);
    if (unit.empty()) {
        text(g, s, middle, base, value, Style::Value, COL_ACCENT, Align::Centre);
    } else {
        const float from = middle - keyValueWidth(g, s, value, unit, Style::Value) / 2;
        const float right = text(g, s, from, base, value, Style::Value, COL_ACCENT);
        text(g, s, right + UNIT_GAP * s, base, caps(unit), Style::Unit, COL_ACCENT);
    }
    return out;
}

constexpr float FIELD_PAD = 8.0f;           // kit: field - its words from its edges
constexpr float FIELD_ICON_WORDS = 28.0f;   // ...from its left edge after an icon
constexpr float FIELD_HINT = 3.0f;          // ...a hint's step aside for the caret
constexpr float CARET_IN = 4.0f;            // ...the caret, from the field's top and bottom

FieldPlaces field(Gdiplus::Graphics& g, float s, float x, float y, float w, const std::wstring& value,
                  const Field& how) {
    FieldPlaces out;
    out.box = onPixels(x, y, w, how.h * s);
    const float left = out.box.X + (how.icon ? FIELD_ICON_WORDS : FIELD_PAD) * s;
    const float right = out.box.GetRight() - FIELD_PAD * s;
    out.words = Gdiplus::RectF(left, out.box.Y, (std::max)(0.0f, right - left), out.box.Height);
    const bool hot = !how.focus && how.hover.over(out.box);
    ground(g, out.box, R_CONTROL * s, false, false, hot);
    if (how.focus) {
        strokeRoundRect(g, out.box, R_CONTROL * s, COL_ACCENT);
    } else if (how.state != FieldState::Plain) {
        const Gdiplus::Color tone = how.state == FieldState::Good ? COL_GREEN
                                    : how.state == FieldState::Warn ? COL_YELLOW : COL_RED;
        strokeRoundRect(g, out.box, R_CONTROL * s, tint(tone, hot ? 255 : STATE_SHARE));
    }
    const float mid = y + how.h / 2 * s, base = wordBaseIn(out.box, s, CONTROL_H);
    if (how.icon) icon(g, s, how.icon, out.box.X + FIELD_PAD * s, mid - ICON_SIZE / 2 * s);

    float caret = left;
    if (value.empty()) {
        text(g, s, left + (how.focus ? FIELD_HINT * s : 0.0f), base, cut(g, s, how.hint, Style::Body, out.words.Width),
             Style::Body, COL_TEXT_FAINT);
    } else if (how.figure) {
        text(g, s, right, base, cut(g, s, value, Style::Value, out.words.Width), Style::Value, COL_TEXT, Align::Right);
        caret = right;
    } else {
        // the caret and the mark stand where the window's typed fields have them (TypedLine.h)
        const Gdiplus::Font face = fontFor(Style::Body, s, value);
        Gdiplus::StringFormat line;
        line.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        const Gdiplus::PointF origin(left - lineLead(face), 0.0f);
        const float in = CARET_IN * s, high = out.box.Height - 2 * in;
        drawTypedMark(g, value, how.markFrom, how.markTo, face, origin, &line, out.box.Y + in, high, right);
        text(g, s, left, base, cut(g, s, value, Style::Body, out.words.Width), Style::Body);
        if (how.focus) caret = (std::min)(right, typedCaretX(g, value, how.caret, face, origin, &line));
    }
    if (how.focus) {
        const float in = CARET_IN * s, after = how.caret >= value.size() ? 1.0f : 0.0f;
        fillBox(g, onPixels(std::round(caret) + after, out.box.Y + in, wholePixels(1.0f, s), out.box.Height - 2 * in),
                COL_ACCENT);
    }
    return out;
}

FieldPlaces searchField(Gdiplus::Graphics& g, float s, float x, float y, float w, const std::wstring& value,
                        Field how) {
    how.icon = Icon::Search;
    return field(g, s, x, y, w, value, how);
}

constexpr float SLIDER_BAR = 8.0f;                         // kit: slider - its bar's height
constexpr float KNOB_WIDE = 6.0f, KNOB_HIGH = 8.0f;        // ...half its knob
constexpr float KNOB_CUT = 3.0f, KNOB_PEN = 2.5f;          // ...the panels' two cut corners, its outline

SliderPlaces slider(Gdiplus::Graphics& g, float s, float x, float mid, float w, double share, const Slider& how) {
    const float middle = x + w * (float)std::clamp(share, 0.0, 1.0);
    const float wide = KNOB_WIDE * s, high = KNOB_HIGH * s, corner = KNOB_CUT * s, line = KNOB_PEN / 2 * s;
    SliderPlaces out;
    out.track = Gdiplus::RectF(x, mid - high, w, 2 * high);
    out.knob = Gdiplus::RectF(middle - wide - line, mid - high - line, 2 * (wide + line), 2 * (high + line));
    const bool hot = how.held || (!how.off && (how.hover.over(out.track) || how.hover.over(out.knob)));
    const Gdiplus::Color ink = how.off ? COL_TEXT_FAINT : hot ? COL_ACCENT_HI : COL_ACCENT;
    segBar(g, s, x, mid - SLIDER_BAR / 2 * s, w, share,
           {.colour = how.off ? COL_TEXT_FAINT : COL_ACCENT, .h = SLIDER_BAR, .partial = true});
    const Gdiplus::PointF corners[] = {{middle - wide + corner, mid - high}, {middle + wide, mid - high},
                                       {middle + wide, mid + high - corner}, {middle + wide - corner, mid + high},
                                       {middle - wide, mid + high}, {middle - wide, mid - high + corner}};
    Gdiplus::GraphicsPath knob;
    for (size_t i = 0; i + 1 < std::size(corners); i++) {
        knob.AddLine(corners[i].X, corners[i].Y, corners[i + 1].X, corners[i + 1].Y);
    }
    knob.CloseFigure();
    Gdiplus::SolidBrush face(how.held ? ink : COL_BG);
    g.FillPath(&face, &knob);
    Gdiplus::Pen pen(ink, KNOB_PEN * s);
    g.DrawPath(&pen, &knob);
    return out;
}

}  // namespace cockpit
}  // namespace SCMiner
