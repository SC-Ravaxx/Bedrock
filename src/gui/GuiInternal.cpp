// Helpers shared by the files of src/gui/: the colours, fonts and type
// steps, rounded shapes, buttons, segmented choices, fitting text, the
// rail icons and the frosted glass. Each page's own helpers stay in its file.
// Declared in GuiInternal.h.
#include "GuiInternal.h"

namespace SCMiner {

namespace gui_detail {

// Color palette (dark theme)
// Graphite, one amber accent, hairlines instead of frames. Colour only
// where it says something: amber for the value and the choice, green for a
// lock, red for the live dot, the rarity tints on the rarity word.
// Three steps of surface - the window, a card on it, something raised on
// the card - each a clear step apart, and a hairline that only just shows:
// the cards are told apart by their tone, not by their frames.
//
// These are Bedrock's own. Every one of them can be changed in the settings
// (the gear), and they are set from what the player picked when the app
// starts and whenever a colour changes (paintWith) - each window is painted
// with them as they stand at that moment.
Gdiplus::Color COL_BG(15, 16, 19);
Gdiplus::Color COL_RAIL(11, 12, 14);        // the rail down the window's left, a step below it
Gdiplus::Color COL_CARD(24, 26, 30);        // a surface
Gdiplus::Color COL_CARD_HI(34, 37, 43);     // a raised surface
Gdiplus::Color COL_BORDER(44, 47, 54);      // the hairline
Gdiplus::Color COL_HOVER(46, 50, 58);       // under the pointer
Gdiplus::Color COL_TEXT(238, 239, 241);
Gdiplus::Color COL_TEXT_DIM(160, 166, 176);
Gdiplus::Color COL_TEXT_FAINT(108, 115, 127);
Gdiplus::Color COL_ACCENT(238, 178, 70);
Gdiplus::Color COL_ACCENT_HI(250, 196, 98);  // the amber under the pointer
Gdiplus::Color COL_GREEN(96, 202, 132);      // good: it breaks, the best match, done
Gdiplus::Color COL_RED(234, 94, 86);         // bad: it will not hold, something went wrong
Gdiplus::Color COL_YELLOW(224, 186, 92);     // caution: only with help, slow, nearly full

Gdiplus::Color COL_ACCENT_INK(28, 20, 6);    // words on an amber face
// What is looked for, and what blinks with it: the ores ticked, the rows
// they are in, the live dot - red like bad until the player says otherwise
Gdiplus::Color COL_WANTED(234, 94, 86);

// Frosted glass: the body of a sheet lying over the window lets the blurred
// window show through it, and a rim of light runs round its edge
Gdiplus::Color COL_GLASS(172, 38, 42, 50);       // a sheet, over the frosted window
Gdiplus::Color COL_GLASS_PANE(196, 38, 42, 50);  // a dropped list, over the blurred window

std::wstring toW(const std::string& s) {
    // The game's own text is UTF-8 - the briefings are full of curly
    // apostrophes, which widening byte by byte turns into three pieces of
    // rubbish each. Anything that is not valid UTF-8 is widened byte by byte
    // rather than dropped.
    if (s.empty()) return {};
    const int need = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0);
    if (need <= 0) return std::wstring(s.begin(), s.end());
    std::wstring out;
    out.resize((size_t)need);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), out.data(), need);
    return out;
}

std::wstring formatNumber(int value) {
    std::wstring s = std::to_wstring(value);
    int insertPos = static_cast<int>(s.length()) - 3;
    while (insertPos > 0) {
        s.insert(insertPos, L",");
        insertPos -= 3;
    }
    return s;
}

void addRoundRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float radius) {
    float d = radius * 2.0f;
    path.AddArc(r.X, r.Y, d, d, 180, 90);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    path.CloseFigure();
}

}  // namespace gui_detail

namespace {

// The first of these that the system actually has. A FontFamily naming a face
// that is not installed is not an error you can see: it constructs fine, and
// then every DrawString with it silently draws nothing. Under Wine the whole
// window then comes up with its panels, borders and chevrons in place and
// not one word of text in it. So the last entry of every list below is one
// that cannot be missing.
const Gdiplus::FontFamily* firstAvailable(std::initializer_list<const wchar_t*> names) {
    for (const wchar_t* name : names) {
        auto* family = new Gdiplus::FontFamily(name);
        if (family->IsAvailable()) return family;
        delete family;
    }
    // GenericSansSerif is whatever the system calls its sans face, and there is
    // always one. GDI+ owns this instance and keeps it for as long as it is
    // running, which is precisely as long as the families above are held - so
    // it is handed on rather than copied (the copy constructor is private).
    return Gdiplus::FontFamily::GenericSansSerif();
}

}  // namespace

namespace gui_detail {

// Numbers in Bahnschrift, the DIN-like face Windows ships with: tabular,
// technical, quiet. Segoe UI when it is not there, and DejaVu Sans on a Linux
// box, where neither of the two exists.
const Gdiplus::FontFamily& numeralFamily() {
    static const Gdiplus::FontFamily* family =
        firstAvailable({L"Bahnschrift", L"Segoe UI", L"DejaVu Sans Condensed", L"DejaVu Sans"});
    return *family;
}

const Gdiplus::FontFamily& textFamily() {
    // Held by pointer and never given back, the way the two families above
    // are: a static held by value is destroyed in the static teardown, after
    // ~MinerGUI has called GdiplusShutdown, and calling into a GDI+ that is
    // gone ends every run with an access violation (0xC0000005).
    static const Gdiplus::FontFamily* family =
        firstAvailable({L"Segoe UI", L"DejaVu Sans", L"Liberation Sans"});
    return *family;
}

// The wordmark's face: Segoe UI Semibold where it exists
const Gdiplus::FontFamily& markFamily() {
    static const Gdiplus::FontFamily* family =
        firstAvailable({L"Segoe UI Semibold", L"Segoe UI", L"DejaVu Sans", L"Liberation Sans"});
    return *family;
}

// The one big figure on a card - the signature scanned, a rock's mass - in
// Bahnschrift's light weight: Bahnschrift is a variable face, and Windows
// lists its weights as families of their own
const Gdiplus::FontFamily& lightNumeralFamily() {
    static const Gdiplus::FontFamily* family = firstAvailable(
        {L"Bahnschrift Light", L"Bahnschrift", L"Segoe UI Light", L"DejaVu Sans Condensed", L"DejaVu Sans"});
    return *family;
}

// A one-pixel line lies on a row of pixels, not across two: pixel centres
// sit at the half (prepareGraphics), so the line is drawn half a pixel down
void hairline(Gdiplus::Graphics& g, float x1, float y, float x2) {
    Gdiplus::Pen pen(COL_BORDER, 1.0f);
    g.DrawLine(&pen, x1, y + 0.5f, x2, y + 0.5f);
}

// How far below the top of its line a font's baseline sits, to the face's
// own measure: what two sizes of two faces set on one line are placed by.
// GDI+ has the ascent as a share of the em, and the Linux build's shim
// answers the same questions with its font's. (The Grind Planner's rows are
// set by a rougher rule, grindAscent - 0.82 of the measured line. That puts
// Bahnschrift's baseline two pixels low and Segoe UI's one and a half, which
// is a pixel between them on one line.)
float fontAscent(const Gdiplus::Font& font) {
    Gdiplus::FontFamily family;
    if (font.GetFamily(&family) != Gdiplus::Ok) return font.GetSize();
    const INT style = font.GetStyle();
    const auto em = family.GetEmHeight(style);
    return em ? font.GetSize() * (float)family.GetCellAscent(style) / (float)em : font.GetSize();
}

void fillRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
                   const Gdiplus::Color& fill) {
    Gdiplus::GraphicsPath path;
    addRoundRect(path, r, radius);
    Gdiplus::SolidBrush brush(fill);
    g.FillPath(&brush, &path);
}

void strokeRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
                     const Gdiplus::Color& stroke, float width) {
    // A pen is centred on its path, and pixel centres sit at the half: a
    // one-pixel frame goes half a pixel inside the shape, onto its own row
    // of pixels; drawn on the edge it smears over two at half strength
    const float in = (width <= 1.01f) ? 0.5f : 0.0f;
    Gdiplus::GraphicsPath path;
    addRoundRect(path, Gdiplus::RectF(r.X + in, r.Y + in, r.Width - 2 * in, r.Height - 2 * in),
                 (std::max)(0.5f, radius - in));
    Gdiplus::Pen pen(stroke, width);
    g.DrawPath(&pen, &path);
}

// Cards stand off the window by their tone alone. In the overlay, over the
// game, they keep the hairline round them (onPaint sets it).
bool g_cardHairline = false;

void cardEdge(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius) {
    if (g_cardHairline) strokeRoundRect(g, r, radius, COL_BORDER);
}

// A soft shadow under something that lies over the window - a sheet, an
// open list: a few widening rings of black, each fainter than the last,
// so the thing floats rather than being cut out of the page
void dropShadow(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float spread) {
    const int steps = 6;
    for (int i = steps; i >= 1; i--) {
        const float grow = spread * (float)i / steps;
        Gdiplus::RectF ring(r.X - grow, r.Y - grow + spread * 0.35f, r.Width + 2 * grow, r.Height + 2 * grow);
        fillRoundRect(g, ring, radius + grow, Gdiplus::Color((BYTE)(10 + 4 * (steps - i)), 0, 0, 0));
    }
}

// A tint of a colour: the colour at the given alpha, for washes and frames
Gdiplus::Color tint(const Gdiplus::Color& c, int alpha) {
    return Gdiplus::Color((BYTE)alpha, c.GetR(), c.GetG(), c.GetB());
}

// What words or a tick are drawn in on a face of colour: the background's
// near-black on a light one, as on Bedrock's own, and the text's white on a
// face somebody made dark
Gdiplus::Color inkOn(const Gdiplus::Color& face) {
    return Colours::luminance(Colours::rgb(face.GetR(), face.GetG(), face.GetB())) >= 0.18 ? COL_BG : COL_TEXT;
}

// The picked one of several: a wash of the colour under it and a 1 px line
// of it round it
void selectionFrame(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
                    const Gdiplus::Color& colour) {
    fillRoundRect(g, r, radius, tint(colour, 30));
    strokeRoundRect(g, r, radius, tint(colour, 200));
}

// A bar of colour down the inside of a surface's left edge, `width` wide and
// bent round its corners: what marks the best match, a looked-for ore, the
// answer for a rock. One figure - the outer edge down, the inner edge up -
// as the Linux build's paths join every arc to the one before.
void edgeBar(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float width,
             const Gdiplus::Color& colour) {
    const float d = radius * 2.0f;
    Gdiplus::GraphicsPath bar;
    bar.AddArc(r.X, r.Y, d, d, 270, -90);
    bar.AddArc(r.X, r.Y + r.Height - d, d, d, 180, -90);
    bar.AddArc(r.X + width, r.Y + r.Height - d, d, d, 90, 90);
    bar.AddArc(r.X + width, r.Y, d, d, 180, 90);
    bar.CloseFigure();
    Gdiplus::SolidBrush brush(colour);
    g.FillPath(&brush, &bar);
}

// The best of several, or the answer: a wash of the colour and the bar of it
// down the left edge, where a frame used to be
void markedSurface(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float s,
                   const Gdiplus::Color& colour) {
    fillRoundRect(g, r, radius, tint(colour, 26));
    edgeBar(g, r, radius, 3.0f * s, colour);
}

void drawButton(Gdiplus::Graphics& g, const Gdiplus::RectF& r, const wchar_t* label,
                const Gdiplus::Font& font, ButtonKind kind, bool hot, float radius) {
    Gdiplus::Color fill = COL_CARD, line = COL_BORDER, ink = COL_TEXT_DIM;
    bool framed = true, filled = true;
    switch (kind) {
        case ButtonKind::Primary:
            fill = hot ? COL_ACCENT_HI : COL_ACCENT;
            ink = COL_ACCENT_INK;
            framed = false;
            break;
        case ButtonKind::Secondary:
            fill = hot ? COL_HOVER : COL_CARD_HI;
            framed = g_cardHairline;   // framed in the overlay only
            ink = hot ? COL_TEXT : tint(COL_TEXT, 215);
            break;
        case ButtonKind::Ghost:
            filled = hot;
            fill = COL_HOVER;
            framed = false;
            ink = hot ? COL_TEXT : COL_TEXT_DIM;
            break;
        case ButtonKind::Selected:
            fill = tint(COL_ACCENT, hot ? 44 : 30);
            line = tint(COL_ACCENT, 200);
            ink = COL_ACCENT;
            break;
        case ButtonKind::Danger:
            fill = tint(COL_RED, hot ? 44 : 28);
            line = tint(COL_RED, 190);
            ink = COL_RED;
            break;
    }
    if (filled) fillRoundRect(g, r, radius, fill);
    if (framed) strokeRoundRect(g, r, radius, line);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush brush(ink);
    g.DrawString(label, -1, &font, r, &centred, &brush);
}

}  // namespace gui_detail

namespace {

constexpr float SEGMENT_ARROW = 14.0f;   // what the arrow adds to a segment

float segmentWidth(Gdiplus::Graphics& g, const Segment& seg, const Gdiplus::Font& words,
                   const Gdiplus::Font& figures, float pad, float s) {
    Gdiplus::RectF w;
    g.MeasureString(seg.text.c_str(), -1, seg.figure ? &figures : &words, Gdiplus::PointF(0, 0), &w);
    return w.Width + 2.0f * (seg.figure ? pad - s : pad) + (seg.chevron ? SEGMENT_ARROW * s : 0.0f);
}

}  // namespace

namespace gui_detail {

float segmentedWidth(Gdiplus::Graphics& g, const std::vector<Segment>& segs, const Gdiplus::Font& words,
                     const Gdiplus::Font& figures, float pad, float s) {
    float total = 2.0f * SEGMENT_INSET * s;
    for (const Segment& seg : segs) total += segmentWidth(g, seg, words, figures, pad, s);
    return total;
}

// A choice's face: picked, an amber wash and a 1 px amber line inside its
// edge; under the pointer, or while what it opens is showing, a step up;
// otherwise nothing of its own. Gives back the ink for its words.
Gdiplus::Color choiceFace(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, bool on, bool hot,
                          bool open) {
    if (on) {
        fillRoundRect(g, r, radius, tint(COL_ACCENT, hot ? 52 : 40));
        strokeRoundRect(g, r, radius, tint(COL_ACCENT, 115));
        return COL_ACCENT;
    }
    if (hot || open) {
        fillRoundRect(g, r, radius, COL_HOVER);
        return COL_TEXT;
    }
    return COL_TEXT_DIM;
}

// A small open arrow, pointing down (a list to open) or up (it is open)
void drawChevron(Gdiplus::Graphics& g, float cx, float cy, float s, bool up, const Gdiplus::Color& ink) {
    Gdiplus::Pen pen(ink, 1.5f * s);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    const float hw = 3.5f * s, hh = (up ? -2.0f : 2.0f) * s;
    const Gdiplus::PointF arrow[3] = {Gdiplus::PointF(cx - hw, cy - hh), Gdiplus::PointF(cx, cy + hh),
                                      Gdiplus::PointF(cx + hw, cy - hh)};
    g.DrawLines(&pen, arrow, 3);
}

std::vector<Gdiplus::RectF> drawSegmented(Gdiplus::Graphics& g, float x, float y, float h,
                                          const std::vector<Segment>& segs, const Gdiplus::Font& words,
                                          const Gdiplus::Font& figures, float pad, float s, const POINT& hover) {
    const float inset = SEGMENT_INSET * s;
    fillRoundRect(g, Gdiplus::RectF(x, y, segmentedWidth(g, segs, words, figures, pad, s), h), R_CONTROL * s,
                  COL_CARD_HI);
    Gdiplus::StringFormat centre;
    centre.SetAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    std::vector<Gdiplus::RectF> places;
    float sx = x + inset;
    for (const Segment& seg : segs) {
        const float sw = segmentWidth(g, seg, words, figures, pad, s);
        const Gdiplus::RectF r(sx, y + inset, sw, h - 2.0f * inset);
        const bool hot = hover.x >= 0 && r.Contains((float)hover.x, (float)hover.y);
        const Gdiplus::Color ink = choiceFace(g, r, (R_CONTROL - SEGMENT_INSET) * s, seg.on, hot, seg.open);
        Gdiplus::SolidBrush brush(ink);
        const float arrow = seg.chevron ? SEGMENT_ARROW * s : 0.0f;
        // the words centred in what the arrow leaves, the arrow just after them
        g.DrawString(seg.text.c_str(), -1, seg.figure ? &figures : &words,
                     Gdiplus::RectF(r.X, r.Y, sw - arrow, r.Height), &centre, &brush);
        if (seg.chevron) {
            const float side = seg.figure ? pad - s : pad;
            drawChevron(g, r.GetRight() - side - arrow + 6.0f * s, r.Y + r.Height / 2.0f, s, seg.open, ink);
        }
        places.push_back(r);
        sx += sw;
    }
    return places;
}

// A line's width as GDI+ lays it out with the default StringFormat, the one
// Bedrock draws with. The Linux build's shim measures at the font's
// advances, and GDI+ sets a line 3 % wider (GdiplusShim.h): a choice made
// on the narrower width - whether a text fits, where it breaks - would keep
// on one line in a shot what Windows cuts. Windows answers as it measures.
float lineWidth(Gdiplus::Graphics& g, const std::wstring& t, const Gdiplus::Font& f) {
    Gdiplus::RectF w;
    g.MeasureString(t.c_str(), (INT)t.size(), &f, Gdiplus::PointF(0, 0), &w);
#ifdef _WIN32
    return w.Width;
#else
    return w.Width * 1.03f;
#endif
}

// Where the last part of a line starts when it is drawn in a colour of its
// own right after the rest (a place's suit after its small words): the whole
// line's width less the part's, each measured with GDI+'s padding
float tailOffset(Gdiplus::Graphics& g, const std::wstring& lead, const std::wstring& tail, const Gdiplus::Font& f) {
    const std::wstring line = lead + tail;
    Gdiplus::RectF whole, part;
    g.MeasureString(line.c_str(), (INT)line.size(), &f, Gdiplus::PointF(0, 0), &whole);
    g.MeasureString(tail.c_str(), (INT)tail.size(), &f, Gdiplus::PointF(0, 0), &part);
    return whole.Width - part.Width;
}

Fitted fitLines(Gdiplus::Graphics& g, const std::wstring& t, const Gdiplus::Font& f, float room,
                const std::wstring& sep, bool keepMark) {
    Fitted out{t, 0.0f, 0.0f};
    if (t.empty()) return out;
    auto measured = [&](const std::wstring& s) {
        Gdiplus::RectF w;
        g.MeasureString(s.c_str(), (INT)s.size(), &f, Gdiplus::PointF(0, 0), &w);
        return w.Width;
    };
    out.width = measured(t);
    if (room <= 0 || lineWidth(g, t, f) <= room) return out;
    // (a list's comma stays at the end of the line it breaks: `keepMark`)
    std::wstring mark;
    if (keepMark) {
        mark = sep;
        while (!mark.empty() && mark.back() == L' ') mark.pop_back();
    }
    std::wstring line;
    out.text.clear();
    out.width = 0;
    auto keep = [&](const std::wstring& done) {
        if (!out.text.empty()) out.text += L"\n";
        out.text += done;
        out.width = (std::max)(out.width, (std::min)(room, measured(done)));
    };
    // a part on lines of its own, broken between its words; the last of
    // them stays open for what follows
    auto startWith = [&](const std::wstring& part) {
        line.clear();
        for (size_t from = 0;;) {
            const size_t space = part.find(L' ', from);
            const std::wstring word = part.substr(from, space == std::wstring::npos ? std::wstring::npos : space - from);
            if (line.empty()) {
                line = word;
            } else if (lineWidth(g, line + L" " + word + mark, f) <= room) {
                line += L" " + word;
            } else {
                keep(line);
                line = word;
            }
            if (space == std::wstring::npos) break;
            from = space + 1;
        }
    };
    for (size_t from = 0;;) {
        const size_t at = t.find(sep, from);
        const std::wstring part = t.substr(from, at == std::wstring::npos ? std::wstring::npos : at - from);
        if (line.empty()) {
            startWith(part);
        } else if (lineWidth(g, line + sep + part + mark, f) <= room) {
            line += sep + part;
        } else {
            keep(line + mark);
            startWith(part);
        }
        if (at == std::wstring::npos) break;
        from = at + sep.size();
    }
    keep(line);
    // (measured in a box, not from a point: the Linux build measures one
    // line from a point)
    Gdiplus::RectF one, all;
    g.MeasureString(t.c_str(), -1, &f, Gdiplus::PointF(0, 0), &one);
    g.MeasureString(out.text.c_str(), -1, &f, Gdiplus::RectF(0, 0, 100000.0f, 100000.0f), &all);
    out.more = (std::max)(0.0f, all.Height - one.Height);
    return out;
}

// Where a text's letters are, up and down, against the top of its line: the
// middle of their outline. GDI+ places a line's box, not its letters, and
// how much room a box keeps above and below them differs from font to font -
// so a figure and a pill put in one band by their boxes do not stand at one
// height. Set the line's top at (wanted middle - this) to centre the letters.
float inkMiddle(const std::wstring& t, const Gdiplus::FontFamily& family, int style, float size) {
    Gdiplus::GraphicsPath outline;
    outline.AddString(t.c_str(), -1, &family, style, size, Gdiplus::PointF(0, 0), nullptr);
    Gdiplus::RectF ink;
    outline.GetBounds(&ink);
    return ink.Y + ink.Height / 2;
}

// ---- frosted glass --------------------------------------------------------
// Everything the app paints with is set up alike: shapes smoothed, words in
// ClearType, and pixel centres at the half. GDI+ on its own puts them on the
// whole number, which smears a one-pixel line of light over two rows at half
// strength; the half is where the Qt build puts them too, so both builds
// draw alike.
void prepareGraphics(Gdiplus::Graphics& g) {
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
}

}  // namespace gui_detail

namespace {

// The grain of frosted glass: a tile of faint specks, light and dark, laid
// over the glass. Without it the glass is a smooth dark sheet and its blurred
// colours fall into bands; with it, it reads as a surface. Made once, from a
// hash rather than a random generator, so every run and every picture has
// the same grain; held by pointer and never given back, as the font
// families are, because GDI+ is shut down before static objects are.
Gdiplus::Bitmap* grainTile() {
    static Gdiplus::Bitmap* tile = [] {
        const int n = 128;
        auto* bmp = new Gdiplus::Bitmap(n, n, PixelFormat32bppPARGB);
        Gdiplus::Rect all(0, 0, n, n);
        Gdiplus::BitmapData data;
        if (bmp->LockBits(&all, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB, &data) == Gdiplus::Ok) {
            for (int y = 0; y < n; y++) {
                BYTE* p = static_cast<BYTE*>(data.Scan0) + (ptrdiff_t)y * data.Stride;
                for (int x = 0; x < n; x++, p += 4) {
                    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u;
                    h ^= h >> 13;
                    h *= 0x5bd1e995u;
                    h ^= h >> 15;
                    const BYTE alpha = (BYTE)(h % 5);            // 0..4 of 255: felt, not seen
                    const BYTE ink = (h & 0x100) ? alpha : 0;     // white or black, premultiplied
                    p[0] = p[1] = p[2] = ink;
                    p[3] = alpha;
                }
            }
            bmp->UnlockBits(&data);
        }
        return bmp;
    }();
    return tile;
}

}  // namespace

namespace gui_detail {

// The light a piece of glass catches: a glow down from its top edge, a rim
// that is brightest along the top and fades towards the bottom - a ring of
// two rounded rectangles, one inside the other, filled with a gradient - and
// along the top edge itself a thin line of light that fades out towards
// both corners, where a real pane's edge turns away from the light.
void glassEdges(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius) {
    const float sheen = (std::min)(r.Height, radius * 6.0f);
    {
        Gdiplus::LinearGradientBrush light(Gdiplus::RectF(r.X, r.Y - 1, r.Width, sheen + 2),
                                           Gdiplus::Color(18, 255, 255, 255), Gdiplus::Color(0, 255, 255, 255),
                                           Gdiplus::LinearGradientModeVertical);
        Gdiplus::GraphicsPath path;
        addRoundRect(path, Gdiplus::RectF(r.X, r.Y, r.Width, sheen), radius);
        g.FillPath(&light, &path);
    }
    {
        Gdiplus::GraphicsPath ring;
        addRoundRect(ring, r, radius);
        addRoundRect(ring, Gdiplus::RectF(r.X + 1, r.Y + 1, r.Width - 2, r.Height - 2), (std::max)(0.5f, radius - 1));
        Gdiplus::LinearGradientBrush rim(Gdiplus::RectF(r.X, r.Y - 1, r.Width, r.Height + 2),
                                         Gdiplus::Color(58, 255, 255, 255), Gdiplus::Color(14, 255, 255, 255),
                                         Gdiplus::LinearGradientModeVertical);
        g.FillPath(&rim, &ring);
    }
    {
        const float x0 = r.X + radius, x1 = r.GetRight() - radius, mid = (x0 + x1) / 2;
        if (x1 - x0 > 8) {
            Gdiplus::LinearGradientBrush left(Gdiplus::RectF(x0 - 1, r.Y, mid - x0 + 2, 1),
                                              Gdiplus::Color(0, 255, 255, 255), Gdiplus::Color(70, 255, 255, 255),
                                              Gdiplus::LinearGradientModeHorizontal);
            Gdiplus::LinearGradientBrush right(Gdiplus::RectF(mid - 1, r.Y, x1 - mid + 2, 1),
                                               Gdiplus::Color(70, 255, 255, 255), Gdiplus::Color(0, 255, 255, 255),
                                               Gdiplus::LinearGradientModeHorizontal);
            g.FillRectangle(&left, Gdiplus::RectF(x0, r.Y, mid - x0, 1));
            g.FillRectangle(&right, Gdiplus::RectF(mid, r.Y, x1 - mid, 1));
        }
    }
}

// The light a card catches along its top edge: the glass's, fainter. Every
// card on every window carries it, so a card reads the same wherever it is.
// The brush reaches past the band it fills - GDI+ tiles a gradient beyond its
// own rectangle, and the band's last row would come back at full strength.
void cardLight(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float height) {
    const float sheen = (std::min)(r.Height, height);
    Gdiplus::LinearGradientBrush light(Gdiplus::RectF(r.X, r.Y - 1, r.Width, sheen + 3), tint(COL_TEXT, 10),
                                       tint(COL_TEXT, 0), Gdiplus::LinearGradientModeVertical);
    Gdiplus::GraphicsPath band;
    addRoundRect(band, Gdiplus::RectF(r.X, r.Y, r.Width, sheen), radius);
    g.FillPath(&light, &band);
}

}  // namespace gui_detail

namespace {

// The grain laid into a piece of glass
void glassGrain(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius) {
    Gdiplus::GraphicsPath shape;
    addRoundRect(shape, r, radius);
    Gdiplus::TextureBrush grain(grainTile());
    g.FillPath(&grain, &shape);
}

}  // namespace

namespace gui_detail {

// A pane of frosted glass lying over a window that is NOT frosted as a
// whole - a list dropping out of its field: the blurred window fills the
// pane's own shape and nothing outside it, so what is under the list shows
// through it as colour, and the window around it stays sharp. Without a
// blurred picture (a list drawn under a sheet) it is the raised surface.
void glassPane(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float shadow,
               const Gdiplus::Brush* frosted) {
    dropShadow(g, r, radius, shadow);
    if (frosted) {
        Gdiplus::GraphicsPath shape;
        addRoundRect(shape, r, radius);
        g.FillPath(frosted, &shape);
        fillRoundRect(g, r, radius, COL_GLASS_PANE);
    } else {
        fillRoundRect(g, r, radius, COL_CARD_HI);
    }
    glassGrain(g, r, radius);
    glassEdges(g, r, radius);
}

// A sheet of that glass, over a window frosted as a whole: a shadow under
// it, a milky body the blurred window shows through, light along its top
// edge and a rim round it
void glassSheet(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float shadow) {
    dropShadow(g, r, radius, shadow);
    fillRoundRect(g, r, radius, COL_GLASS);
    glassGrain(g, r, radius);
    glassEdges(g, r, radius);
}

// The chevron of a field that drops a list, `half` wide to each side of
// (cx, cy): pointing down while the list is closed, up while it is open.
// Drawn, not typed, so no font has to carry the glyph.
void chevron(Gdiplus::Graphics& g, float cx, float cy, float half, float width,
             const Gdiplus::Color& colour, bool open) {
    Gdiplus::Pen pen(colour, width);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    const float dy = (open ? -0.55f : 0.55f) * half;
    const Gdiplus::PointF pts[3] = {
        Gdiplus::PointF(cx - half, cy - dy), Gdiplus::PointF(cx, cy + dy), Gdiplus::PointF(cx + half, cy - dy)};
    g.DrawLines(&pen, pts, 3);
}

// How much of the rock a part is, in SCU: the rock's SCU off the panel times
// the part's share, to two places as the game puts its own figures. Empty
// while the panel has not said the rock's SCU.
std::wstring partScu(float rockScu, float percent) {
    if (rockScu <= 0 || percent <= 0) return L"";
    const float amount = rockScu * percent / 100.0f;
    if (amount < 0.005f) return L"<0.01";
    wchar_t text[32];
    std::swprintf(text, 32, L"%.2f", amount);
    return text;
}

// A part's quality in the colour of a rarity: by the band of the game's own
// it rolled into (QUALITY_BAND_EDGES - every material's qualities are made
// with them), as rare among a rock's parts as that rarity is. A common rock's
// part comes in under 600 half the time (Common), at 600 to 699 a third of it
// (Uncommon), at 700 to 799 one time in eight (Rare), at 800 to 899 one in
// thirty (Epic) and at 900 and over one in two hundred (Legendary); a
// legendary rock rolls wider, in the same order. The colours are the ore
// list's rarities, Common in its grey too.
Rarity qualityRarity(int quality) {
    if (quality >= QUALITY_BAND_EDGES[5]) return Rarity::Legendary;
    if (quality >= QUALITY_BAND_EDGES[4]) return Rarity::Epic;
    if (quality >= QUALITY_BAND_EDGES[3]) return Rarity::Rare;
    if (quality >= QUALITY_BAND_EDGES[2]) return Rarity::Uncommon;
    return Rarity::Common;
}

// A rock's parts in the order the view lists them: ore by ore, the one there
// is most of first - in a whole rock its own - and of an ore's parts the
// better first. The panel's own order is no order: it lists Silicon over a
// Hephaestanite rock's Hephaestanite. The inert rest is not among them.
std::vector<const RockPartRead*> rockPartsInOrder(const RockContents& contents) {
    std::vector<const RockPartRead*> parts;
    for (const RockPartRead& part : contents.parts) {
        if (!part.inert) parts.push_back(&part);
    }
    const auto total = [&](const std::string& ore) {
        float sum = 0;
        for (const RockPartRead* p : parts) {
            if (p->ore == ore) sum += p->percent;
        }
        return sum;
    };
    std::stable_sort(parts.begin(), parts.end(), [&](const RockPartRead* a, const RockPartRead* b) {
        if (a->ore != b->ore) {
            const float ta = total(a->ore), tb = total(b->ore);
            return ta != tb ? ta > tb : a->ore < b->ore;
        }
        return a->quality > b->quality;
    });
    return parts;
}

// ---- the scan view's own pieces --------------------------------------------
// Each takes `s`, what one pixel is at the window's scale, since they are not
// members and cannot ask for it.

// A card lying on the window. The glass sheets catch light along their top
// edge; a card catches a little of the same, fainter, and that is what lifts
// it off the page without a frame any heavier than the hairline. The brush
// reaches past the band it fills, because GDI+ tiles a gradient beyond its
// own rectangle and the band's last row would come back at full strength.
void mainscanCard(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float s) {
    const float radius = R_CARD * s;
    fillRoundRect(g, r, radius, COL_CARD);
    cardLight(g, r, radius, 44.0f * s);
    cardEdge(g, r, radius);
}

// A field that drops a list - the place, the ship, the ores - in one look for
// all three: a surface and a hairline that brightens under the pointer and
// turns amber while the list is open, or while the field holds something set
// by hand, and the chevron at its right end saying which way the list goes.
void mainscanField(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float s, bool hot, bool open,
                          bool handSet) {
    const float radius = R_CONTROL * s;
    if (open) {
        fillRoundRect(g, r, radius, COL_CARD_HI);
        strokeRoundRect(g, r, radius, tint(COL_ACCENT, 200));
    } else if (handSet) {
        fillRoundRect(g, r, radius, hot ? COL_HOVER : COL_CARD_HI);
        selectionFrame(g, r, radius);
    } else {
        fillRoundRect(g, r, radius, hot ? COL_HOVER : COL_CARD_HI);
    }
    chevron(g, r.X + r.Width - 16 * s, r.Y + r.Height / 2, 4.5f * s, 1.6f * s,
            (open || handSet) ? COL_ACCENT : (hot ? COL_TEXT : COL_TEXT_DIM), open);
}

// A list that drops out of a field and lies over the window: a pane of
// frosted glass (glassPane) - the window under it shows through, blurred
void mainscanDropList(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float s, const Gdiplus::Brush* frosted) {
    glassPane(g, r, R_CARD * s, 12 * s, frosted);
}

// The loadout window. Everything that decides what the ship puts out, on one
// card: the head, what a crafted one prints on itself, the modules it has room
// for, and the gadget that goes on the rock.
// "Rieger-C3 Module" -> "Rieger-C3". Every one of them ends in the same
// word, and in a three-column list that word is the difference between the
// figure fitting and not.
std::string moduleShortName(const MiningModule& m) {
    std::string name = m.name;
    static const std::string TAIL = " Module";
    if (name.size() > TAIL.size() && name.compare(name.size() - TAIL.size(), TAIL.size(), TAIL) == 0) {
        name.resize(name.size() - TAIL.size());
    }
    return name;
}

// The one figure a module is worth fitting for: the biggest thing it moves,
// with the word for what that is. Power is a factor, the rest are per cent;
// inert material goes down by what the filter takes out, and is signed so,
// as the game prints it (FLTR: -20% inert).
// Power alone says nothing about a Focus III (0.95 power, +40 window), nor
// about the eleven modules that leave power where it is. Empty means it
// moves nothing, and then it is not a module worth a row. The Gear page's
// rows print it; Edit ship's list says all of it (moduleListWords).
std::wstring moduleEffect(const MiningModule& m) {
    struct Moved { float by; const wchar_t* what; };
    const Moved all[] = {
        {(m.power - 1.0f) * 100.0f, L"pwr"},
        {m.window, L"win"},
        {m.rate, L"rate"},
        {-m.filter, L"inert"},
        {m.resistance, L"res"},
        {m.instability, L"inst"},
        {m.shatter, L"shat"},
        {m.danger, L"dngr"},
    };
    const Moved* best = nullptr;
    for (const Moved& one : all) {
        if (one.by == 0) continue;
        if (!best || std::fabs(one.by) > std::fabs(best->by)) best = &one;
    }
    if (!best) return std::wstring();
    wchar_t out[32];
    std::swprintf(out, 32, L"%+.0f%% %s", best->by, best->what);
    return out;
}

// The modules worth a row, as Edit ship and the Gear page list them: by
// their names, case folded away, so FLTR reads beside Focus instead of
// above every lower-case letter, and each family falls into place on its
// own - the plain name is a prefix of the rest: Focus, Focus II, Focus III.
// Only a module that moves NOTHING is left out. Power, window and rate alone
// would miss five real ones: the three FLTR heads, which draw less inert
// rock in, and Forel and Lifeline, which trade resistance against how fast
// the danger band fills.
std::vector<int> modulesByName() {
    auto sortName = [](const MiningModule& m) {
        std::string name = moduleShortName(m);
        for (char& c : name) c = (char)::tolower((unsigned char)c);
        return name;
    };
    std::vector<int> order;
    for (int i = 0; i < MINING_MODULE_COUNT; i++) {
        if (moduleEffect(MINING_MODULES[i]).empty()) continue;
        order.push_back(i);
    }
    std::sort(order.begin(), order.end(), [&sortName](int a, int b) {
        return sortName(MINING_MODULES[a]) < sortName(MINING_MODULES[b]);
    });
    return order;
}

// "Helix I  ·  2× Rieger-C3": what a fit flies. A MOLE's three heads by their
// lasers alone; their modules would not fit on the line.
std::wstring fitCarries(const std::vector<MiningLoadout>& heads) {
    if (heads.size() == 1) {
        if (!heads[0].laser) return std::wstring();
        return laserShortName(*heads[0].laser) + moduleWords(heads[0].modules);
    }
    std::wstring lasers;
    for (const MiningLoadout& h : heads) {
        if (!h.laser) continue;
        if (!lasers.empty()) lasers += L", ";
        lasers += laserShortName(*h.laser);
    }
    return lasers;
}

// Every laser's name ends in " Mining Laser"; the name is what comes before
std::wstring laserShortName(const MiningLaser& l) {
    std::string name = l.name;
    static const std::string TAIL = " Mining Laser";
    if (name.size() > TAIL.size() && name.compare(name.size() - TAIL.size(), TAIL.size(), TAIL) == 0) {
        name.resize(name.size() - TAIL.size());
    }
    return toW(name);
}

// "  ·  3× Rieger-C3  ·  Focus III": the modules on a head, the same one
// counted rather than repeated, without the " Module" every name ends in
std::wstring moduleWords(const std::vector<const MiningModule*>& modules) {
    std::vector<std::pair<const MiningModule*, int>> counted;
    for (const MiningModule* m : modules) {
        if (!m) continue;
        bool seen = false;
        for (auto& c : counted) {
            if (c.first == m) { c.second++; seen = true; break; }
        }
        if (!seen) counted.push_back({m, 1});
    }
    std::wstring out;
    for (const auto& c : counted) {
        std::wstring name = toW(c.first->name);
        static const std::wstring MOD = L" Module";
        if (name.size() > MOD.size() && name.compare(name.size() - MOD.size(), MOD.size(), MOD) == 0) {
            name.resize(name.size() - MOD.size());
        }
        out += L"  ·  ";
        if (c.second > 1) out += std::to_wstring(c.second) + L"× ";
        out += name;
    }
    return out;
}

// A name in the capitals of the line it stands in: "NOT AT ABERDEEN"
std::wstring upperWords(std::wstring text) {
    std::transform(text.begin(), text.end(), text.begin(), ::towupper);
    return text;
}

}  // namespace gui_detail

}  // namespace SCMiner
