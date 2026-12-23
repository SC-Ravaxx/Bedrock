// Helpers shared by the files of src/gui/ (declared in GuiInternal.h):
// colours, font families, type steps, rounded shapes, buttons, segmented
// choices, fitting text, frosted glass and page helpers more than one file
// uses. Each page's own helpers stay in its file.
#include "GuiInternal.h"
#include "Lang.h"
#include "LineBreak.h"

#include <cctype>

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
Gdiplus::Color COL_ORANGE(229, 140, 89);     // between caution and bad: a refinery's heavy workload
Gdiplus::Color COL_ACCENT_INK(28, 20, 6);    // words on an amber face
// What is looked for, and what blinks with it: the ores ticked, the rows
// they are in, the live dot - red like bad until the player says otherwise
Gdiplus::Color COL_WANTED(234, 94, 86);
// The rarities (getRarityColor), and a part's quality by its band
Gdiplus::Color COL_LEGENDARY(238, 178, 70);
Gdiplus::Color COL_EPIC(171, 139, 214);
Gdiplus::Color COL_RARE(106, 166, 226);
Gdiplus::Color COL_UNCOMMON(96, 202, 132);
Gdiplus::Color COL_COMMON(160, 166, 176);

// Frosted glass: the body of a sheet lying over the window lets the blurred
// window show through it, and a rim of light runs round its edge
Gdiplus::Color COL_GLASS(172, 38, 42, 50);       // a sheet, over the frosted window
Gdiplus::Color COL_GLASS_PANE(196, 38, 42, 50);  // a dropped list, over the blurred window

Gdiplus::Color COL_FROST_TINT(70, 6, 7, 9);      // over the blurred window

COLORREF CR_BG = RGB(15, 16, 19);
COLORREF CR_EDIT_BG = RGB(34, 37, 43);
// The note is written on the darkest surface there is: it is the one
// place on the window where the eye should settle, and a page lighter
// than its own frame reads as a hole punched in the window.
COLORREF CR_NOTE_BG = RGB(17, 18, 21);
COLORREF CR_EDIT_TEXT = RGB(238, 239, 241);

std::wstring dialogFilter(std::initializer_list<std::pair<std::wstring, std::wstring>> kinds) {
    std::wstring filter;
    for (const auto& kind : kinds) {
        filter += kind.first;
        filter += L'\0';
        filter += kind.second;
        filter += L'\0';
    }
    return filter;   // (c_str() adds the second NUL that ends the list)
}

namespace {

std::wstring shownW(const std::string& english, int depth) {
    // a note englishNote() put together: its sentence looked up whole, its
    // values shown the same way (a value may be a note of its own)
    std::string sentence;
    std::vector<std::string> values;
    if (depth < 4 && Lang::noteParts(english, &sentence, &values)) {
        std::vector<std::wstring> shown;
        for (const std::string& value : values) shown.push_back(shownW(value, depth + 1));
        const std::wstring wide = toW(sentence);
        return fill(tr(wide.c_str()), shown);
    }
    // notes in a row, \u00B7 between them: each one on its own
    static const std::string DOT = "  \xC2\xB7  ";
    const size_t dot = depth < 4 ? english.find(DOT) : std::string::npos;
    if (dot != std::string::npos) {
        return shownW(english.substr(0, dot), depth + 1) + L"  \u00B7  " +
               shownW(english.substr(dot + DOT.size()), depth + 1);
    }
    const std::wstring wide = toW(english);
    return std::wstring(tr(wide.c_str()));
}

}  // namespace

std::wstring shownW(const std::string& english) {
    return shownW(english, 0);
}

std::wstring groupNameW(const std::string& name) {
    static const char* const OWN[] = {"ROC deposits", "Hand minables", "ROC Deposit", "FPS Minable", "Salvage"};
    for (const char* own : OWN) {
        if (name == own) return shownW(name);
    }
    return toW(name);
}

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

std::wstring datedFileName(const std::wstring& stem, const std::wstring& ending) {
    std::wstring name = stem;
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    if (localtime_s(&local, &now) == 0) {
        wchar_t when[16] = {};
        wcsftime(when, 16, L" %Y-%m-%d", &local);
        name += when;
    }
    return name + ending;
}

std::wstring formatNumber(long long value) {
    std::wstring digits = std::to_wstring(value);
    const bool negative = digits[0] == L'-';
    if (negative) digits.erase(0, 1);
    for (int at = (int)digits.size() - 3; at > 0; at -= 3) digits.insert((size_t)at, L",");
    return negative ? L"-" + digits : digits;
}

std::wstring spanText(long long low, long long high) {
    return formatNumber(low) + (high != low ? L"\u2013" + formatNumber(high) : std::wstring());
}

namespace {

// A wait is said in the unit it has: in hours from two of them on, in days
// from two. In minutes; wait_span in gen_game_texts.py says it the same way in
// the game's own texts
constexpr long long HOUR_OF_WAIT = 60, DAY_OF_WAIT = 24 * HOUR_OF_WAIT;
constexpr long long HOURS_FROM = 2 * HOUR_OF_WAIT, DAYS_FROM = 2 * DAY_OF_WAIT;

// "45 min", "2 h", "0–7 days": the least and the most of a wait, in the biggest
// unit both come out even in
std::wstring waitText(long long low, long long high) {
    const auto evenIn = [&](long long unit) { return low % unit == 0 && high % unit == 0; };
    if (high >= DAYS_FROM && evenIn(DAY_OF_WAIT)) return spanText(low / DAY_OF_WAIT, high / DAY_OF_WAIT) + tr(L" days");
    if (high >= HOURS_FROM && evenIn(HOUR_OF_WAIT)) return spanText(low / HOUR_OF_WAIT, high / HOUR_OF_WAIT) + tr(L" h");
    return spanText(low, high) + tr(L" min");
}

}  // namespace

std::wstring blockedText(int low, int high) { return tr(L"Blocked ") + waitText(low, high); }

std::wstring availableText(long long left) {
    if (left <= 45) return tr(L"Available shortly");
    const long long minutes = (left + 59) / 60;
    const long long unit = minutes >= DAYS_FROM ? DAY_OF_WAIT : minutes >= HOURS_FROM ? HOUR_OF_WAIT : 1;
    const long long said = (minutes + unit - 1) / unit * unit;
    return tr(L"Available in ~") + waitText(said, said);
}

std::wstring aUec(long long v) {
    std::wstring s = std::to_wstring(v < 0 ? -v : v);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert((size_t)i, L",");
    return (v < 0 ? L"\u2212" : L"") + s;
}

std::wstring signedUec(long long v) { return (v > 0 ? L"+" : L"") + aUec(v); }

void addRoundRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float radius) {
    float d = radius * 2.0f;
    path.AddArc(r.X, r.Y, d, d, 180, 90);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 90);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0, 90);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90, 90);
    path.CloseFigure();
}

std::vector<std::wstring> facesFor(const std::string& languageCode, Face face) {
    std::vector<std::wstring> faces;
    if (face == Face::Text || face == Face::Mark) {
        std::string code;
        // zh_CN and ZH-cn are zh-CN: a file may be named either way
        for (char c : languageCode) code += c == '_' ? '-' : (char)std::tolower((unsigned char)c);
        const auto is = [&](const char* start) { return code.rfind(start, 0) == 0; };
        if (is("zh-tw") || is("zh-hk") || is("zh-mo") || is("zh-hant")) {
            faces = {L"Microsoft JhengHei UI", L"Microsoft JhengHei", L"Noto Sans CJK TC", L"Noto Sans TC"};
        } else if (code == "zh" || is("zh-")) {
            faces = {L"Microsoft YaHei UI", L"Microsoft YaHei", L"Noto Sans CJK SC", L"Noto Sans SC"};
        } else if (code == "ja" || is("ja-")) {
            faces = {L"Yu Gothic UI", L"Meiryo UI", L"Meiryo", L"Noto Sans CJK JP", L"Noto Sans JP"};
        } else if (code == "ko" || is("ko-")) {
            faces = {L"Malgun Gothic", L"Noto Sans CJK KR", L"Noto Sans KR"};
        }
    }
    // the lists English has always had: last, so that a machine without the
    // language's faces draws as before
    switch (face) {
        case Face::Numeral:
            faces.insert(faces.end(), {L"Bahnschrift", L"Segoe UI", L"DejaVu Sans Condensed", L"DejaVu Sans"});
            break;
        case Face::Text:
            faces.insert(faces.end(), {L"Segoe UI", L"DejaVu Sans", L"Liberation Sans"});
            break;
        case Face::Mark:
            faces.insert(faces.end(), {L"Segoe UI Semibold", L"Segoe UI", L"DejaVu Sans", L"Liberation Sans"});
            break;
        case Face::LightNumeral:
            faces.insert(faces.end(),
                         {L"Bahnschrift Light", L"Bahnschrift", L"Segoe UI Light", L"DejaVu Sans Condensed", L"DejaVu Sans"});
            break;
    }
    return faces;
}

}  // namespace gui_detail

namespace {

using gui_detail::Face;
using gui_detail::facesFor;

// The first of these that the system actually has. A FontFamily naming a face
// that is not installed is not an error you can see: it constructs fine, and
// then every DrawString with it silently draws nothing. Under Wine the whole
// window then comes up with its panels, borders and chevrons in place and
// not one word of text in it. So the last entry of every list below is one
// that cannot be missing.
const Gdiplus::FontFamily* firstAvailable(const std::vector<std::wstring>& names) {
    for (const std::wstring& name : names) {
        auto* family = new Gdiplus::FontFamily(name.c_str());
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
        firstAvailable(facesFor(Lang::code(), Face::Numeral));
    return *family;
}

const Gdiplus::FontFamily& textFamily() {
    // Held by pointer and never given back, the way the two families above
    // are: a static held by value is destroyed in the static teardown, after
    // ~MinerGUI has called GdiplusShutdown, and calling into a GDI+ that is
    // gone ends every run with an access violation (0xC0000005).
    static const Gdiplus::FontFamily* family =
        firstAvailable(facesFor(Lang::code(), Face::Text));
    return *family;
}

// The wordmark's face: Segoe UI Semibold where it exists
const Gdiplus::FontFamily& markFamily() {
    static const Gdiplus::FontFamily* family =
        firstAvailable(facesFor(Lang::code(), Face::Mark));
    return *family;
}

// The one big figure on a card - the signature scanned, a rock's mass - in
// Bahnschrift's light weight: Bahnschrift is a variable face, and Windows
// lists its weights as families of their own
const Gdiplus::FontFamily& lightNumeralFamily() {
    static const Gdiplus::FontFamily* family = firstAvailable(facesFor(Lang::code(), Face::LightNumeral));
    return *family;
}

// A one-pixel line lies on a row of pixels, not across two: pixel centres
// sit at the half (prepareGraphics), so the line is drawn half a pixel down
void hairline(Gdiplus::Graphics& g, float x1, float y, float x2, float share) {
    Gdiplus::Pen pen(fadedBy(COL_BORDER, share), 1.0f);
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

void drawTickBox(Gdiplus::Graphics& g, const Gdiplus::RectF& box, float radius, bool ticked, bool hot,
                 const Gdiplus::Color& fill, float pen, const Gdiplus::PointF (&tick)[3]) {
    if (!ticked) {
        strokeRoundRect(g, box, radius, hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
        return;
    }
    fillRoundRect(g, box, radius, fill);
    Gdiplus::Pen ink(COL_ACCENT_INK, pen);
    g.DrawLine(&ink, box.X + tick[0].X, box.Y + tick[0].Y, box.X + tick[1].X, box.Y + tick[1].Y);
    g.DrawLine(&ink, box.X + tick[1].X, box.Y + tick[1].Y, box.X + tick[2].X, box.Y + tick[2].Y);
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

void scrollBar(Gdiplus::Graphics& g, const Gdiplus::RectF& track, float thumbAt, float thumbH, bool held) {
    const float radius = track.Width / 2.0f;
    fillRoundRect(g, track, radius, tint(COL_TEXT, 18));
    fillRoundRect(g, Gdiplus::RectF(track.X, track.Y + thumbAt, track.Width, thumbH), radius,
                  tint(COL_TEXT, held ? 130 : 80));
}

float edgeFade(float top, float height, float viewTop, float viewBottom, bool moreAbove, bool moreBelow, float run) {
    float k = 1.0f;
    if (moreAbove) k = (std::min)(k, (top - viewTop) / run);
    if (moreBelow) k = (std::min)(k, (viewBottom - (top + height)) / run);
    return std::clamp(k, 0.0f, 1.0f);
}

Gdiplus::Color fadedBy(const Gdiplus::Color& c, float share) { return tint(c, (int)((float)c.GetA() * share)); }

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

void drawSearchCaret(Gdiplus::Graphics& g, const std::wstring& words, const Gdiplus::Font& font,
                     const Gdiplus::RectF& typed, const Gdiplus::StringFormat& format, const Gdiplus::RectF& box,
                     float s, size_t at) {
    const float end = words.empty() ? typed.X + 2 * s
                                    : (std::min)(typedCaretX(g, words, (std::min)(at, words.size()), font,
                                                             Gdiplus::PointF(typed.X, typed.Y), &format),
                                                 typed.GetRight());
    Gdiplus::Pen caret(COL_ACCENT, 1.2f * s);
    g.DrawLine(&caret, end, box.Y + 5 * s, end, box.GetBottom() - 5 * s);
}

void drawTypedMark(Gdiplus::Graphics& g, const std::wstring& words, size_t from, size_t to,
                   const Gdiplus::Font& font, const Gdiplus::PointF& origin, const Gdiplus::StringFormat* format,
                   float top, float height, float right) {
    if (from >= to || words.empty()) return;
    const auto xAt = [&](size_t at) {
        return std::round((std::min)(typedCaretX(g, words, (std::min)(at, words.size()), font, origin, format), right));
    };
    const float x1 = xAt(from), x2 = xAt(to);
    if (x2 <= x1) return;
    // the tint the Feedback page marks with
    Gdiplus::SolidBrush mark(tint(COL_ACCENT, 77));
    g.FillRectangle(&mark, Gdiplus::RectF(x1, top, x2 - x1, height));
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
    // a part on lines of its own, broken between its words - and inside a
    // word between CJK signs (LineBreak.h), with no space put in; the last
    // of them stays open for what follows
    auto startWith = [&](const std::wstring& part) {
        line.clear();
        for (size_t from = 0;;) {
            const size_t space = part.find(L' ', from);
            const std::wstring word = part.substr(from, space == std::wstring::npos ? std::wstring::npos : space - from);
            const wchar_t* glue = L" ";
            for (const std::wstring& piece : LineBreak::pieces(word)) {
                if (line.empty()) {
                    line = piece;
                } else if (lineWidth(g, line + glue + piece + mark, f) <= room) {
                    line += glue + piece;
                } else {
                    keep(line);
                    line = piece;
                }
                glue = L"";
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
void drawOnBaseline(Gdiplus::Graphics& g, const std::wstring& words, const Gdiplus::Font& font,
                    const Gdiplus::Brush& brush, float x, float base) {
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    // GDI+ keeps a sixth of an em clear before a line's first letter
    g.DrawString(words.c_str(), -1, &font, Gdiplus::PointF(x - lineLead(font), std::round(base - fontAscent(font))),
                 &oneLine, &brush);
}

void drawOnBaselineRight(Gdiplus::Graphics& g, const std::wstring& words, const Gdiplus::Font& font,
                         const Gdiplus::Brush& brush, float left, float right, float base) {
    Gdiplus::StringFormat rightLine;
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    const float lead = lineLead(font);
    g.DrawString(words.c_str(), -1, &font,
                 Gdiplus::RectF(left - lead, std::round(base - fontAscent(font)), right - left + 2 * lead,
                                std::ceil(font.GetSize() * 1.4f)),
                 &rightLine, &brush);
}

std::vector<std::wstring> fittedRows(const Fitted& fit) {
    std::vector<std::wstring> rows;
    size_t from = 0;
    for (size_t at = fit.text.find(L'\n'); at != std::wstring::npos; at = fit.text.find(L'\n', from)) {
        rows.push_back(fit.text.substr(from, at - from));
        from = at + 1;
    }
    rows.push_back(fit.text.substr(from));
    return rows;
}

float typedWidth(Gdiplus::Graphics& g, const Gdiplus::Font& font, const std::u32string& text, size_t from, size_t to) {
    to = (std::min)(to, text.size());
    if (to <= from) return 0.0f;
    const std::wstring part = Chars::toWide(text.substr(from, to - from));
    return typedPieceWidth(g, part.c_str(), part.size(), font);
}

float typedRoom(float width) {
#ifdef _WIN32
    return width;
#else
    return width * 1.03f;
#endif
}

float typedAcross(Gdiplus::Graphics& g, const Gdiplus::Font& font, const std::u32string& text, const TextLine& line,
                  size_t at, float x) {
    at = std::clamp(at, line.from, line.to);
    const std::wstring shown = Chars::toWide(text.substr(line.from, line.to - line.from));
    // (a letter beyond the Basic Multilingual Plane is two of the line's)
    const size_t before = Chars::toWide(text.substr(line.from, at - line.from)).size();
    // drawn less GDI+'s room before a line's first letter, as the page draws it
    return typedCaretX(g, shown, before, font, Gdiplus::PointF(x - lineLead(font), 0.0f)) - x;
}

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

float valueColumn(Gdiplus::Graphics& g, const std::vector<std::wstring>& names, const Gdiplus::Font& font, float least,
                  float gap) {
    float widest = 0.0f;
    for (const std::wstring& name : names) widest = (std::max)(widest, lineWidth(g, name, font));
    return (std::max)(least, widest + gap);
}

// A popup window with rounded corners, where Windows 11 rounds them
// (DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUNDSMALL = 3): the one list
// that is a window of its own, the notes' link suggestions, then has the
// corners every list drawn inside a window has. Windows 10 ignores it.
void roundPopupCorners(HWND popup) {
    const DWORD roundSmall = 3;
    DwmSetWindowAttribute(popup, 33, &roundSmall, sizeof(roundSmall));
}

// One picture stretched or shrunk into a rectangle, the way the blur below
// needs it: pixel centres where they belong, or every step shifts the picture
// half a pixel, and the picture's edge mirrored rather than faded into
// nothing, or every step darkens the rim. The Graphics' own modes are put
// back as they were - it may be the window's.
void resample(Gdiplus::Graphics& g, Gdiplus::Bitmap* from, int fw, int fh, const Gdiplus::RectF& into,
              Gdiplus::InterpolationMode mode) {
    const Gdiplus::InterpolationMode wasMode = g.GetInterpolationMode();
    const Gdiplus::PixelOffsetMode wasOffset = g.GetPixelOffsetMode();
    Gdiplus::ImageAttributes edge;
    edge.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
    g.SetInterpolationMode(mode);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    g.DrawImage(from, into, 0, 0, (Gdiplus::REAL)fw, (Gdiplus::REAL)fh, Gdiplus::UnitPixel, &edge);
    g.SetPixelOffsetMode(wasOffset);
    g.SetInterpolationMode(wasMode);
}

}  // namespace gui_detail

namespace {

// Three passes of a box blur across and three down, over a picture's own
// pixels: three boxes one after the other are as near to a Gaussian as an eye
// can tell, and each costs the same whatever its size - a running sum, one
// pixel in and one out. Across and down commute, so all three across go
// first; the picture is then turned on its side and the three down run along
// rows as well, where memory lies in order, and it is turned back. The edge
// repeats its last pixel.
void boxBlur(Gdiplus::Bitmap& picture, int w, int h, int radius) {
    if (w < 1 || h < 1 || radius < 1) return;
    Gdiplus::Rect all(0, 0, w, h);
    Gdiplus::BitmapData data;
    if (picture.LockBits(&all, Gdiplus::ImageLockModeRead | Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB,
                         &data) != Gdiplus::Ok) {
        return;
    }
    std::vector<BYTE> a((size_t)w * h * 4), b((size_t)w * h * 4);
    for (int y = 0; y < h; y++) {
        std::memcpy(&a[(size_t)y * w * 4], static_cast<BYTE*>(data.Scan0) + (ptrdiff_t)y * data.Stride,
                    (size_t)w * 4);
    }
    const int span = 2 * radius + 1;
    const int inv = (65536 + span / 2) / span;   // a divide by span, as a multiply
    std::vector<int> line;
    // three passes along every row of a `width` x `height` picture
    auto rows = [&](std::vector<BYTE>& img, int width, int height) {
        line.assign((size_t)(width + span) * 4, 0);
        int* const ln = line.data();
        for (int y = 0; y < height; y++) {
            BYTE* const row = &img[(size_t)y * width * 4];
            for (int pass = 0; pass < 3; pass++) {
                // the row with `radius` copies of each end pixel beyond it
                // (one more at the far end, read by the last step of the sum)
                for (int i = 0; i < width * 4; i++) ln[radius * 4 + i] = row[i];
                for (int i = 0; i < radius; i++)
                    for (int c = 0; c < 4; c++) ln[i * 4 + c] = row[c];
                for (int i = radius + width; i < width + span; i++)
                    for (int c = 0; c < 4; c++) ln[i * 4 + c] = row[(width - 1) * 4 + c];
                int s0 = 0, s1 = 0, s2 = 0, s3 = 0;
                for (int i = 0; i < span; i++) {
                    s0 += ln[i * 4];
                    s1 += ln[i * 4 + 1];
                    s2 += ln[i * 4 + 2];
                    s3 += ln[i * 4 + 3];
                }
                const int* out = ln;                 // leaves the box
                const int* in = ln + span * 4;       // comes into it
                BYTE* p = row;
                for (int x = 0; x < width; x++, p += 4, out += 4, in += 4) {
                    p[0] = (BYTE)((s0 * inv + 32768) >> 16);
                    p[1] = (BYTE)((s1 * inv + 32768) >> 16);
                    p[2] = (BYTE)((s2 * inv + 32768) >> 16);
                    p[3] = (BYTE)((s3 * inv + 32768) >> 16);
                    s0 += in[0] - out[0];
                    s1 += in[1] - out[1];
                    s2 += in[2] - out[2];
                    s3 += in[3] - out[3];
                }
            }
        }
    };
    // turned on its side: `from` is width x height, `to` height x width
    auto turn = [](const std::vector<BYTE>& from, std::vector<BYTE>& to, int width, int height) {
        const uint32_t* src = reinterpret_cast<const uint32_t*>(from.data());
        uint32_t* dst = reinterpret_cast<uint32_t*>(to.data());
        for (int y = 0; y < height; y++)
            for (int x = 0; x < width; x++) dst[(size_t)x * height + y] = src[(size_t)y * width + x];
    };
    rows(a, w, h);
    turn(a, b, w, h);
    rows(b, h, w);
    turn(b, a, h, w);
    for (int y = 0; y < h; y++) {
        std::memcpy(static_cast<BYTE*>(data.Scan0) + (ptrdiff_t)y * data.Stride, &a[(size_t)y * w * 4],
                    (size_t)w * 4);
    }
    picture.UnlockBits(&data);
}

// More colour in a picture: each pixel pushed away from its own grey by
// `factor`. Frosting mutes what is under the glass to a grey haze; glass
// that is any good lets the colours through it glowing - the amber of a
// value, the green of a best match - and this is what does that.
void saturate(Gdiplus::Bitmap& picture, int w, int h, float factor) {
    Gdiplus::Rect all(0, 0, w, h);
    Gdiplus::BitmapData data;
    if (picture.LockBits(&all, Gdiplus::ImageLockModeRead | Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB,
                         &data) != Gdiplus::Ok) {
        return;
    }
    const int k = (int)(factor * 256.0f);
    for (int y = 0; y < h; y++) {
        BYTE* p = static_cast<BYTE*>(data.Scan0) + (ptrdiff_t)y * data.Stride;
        for (int x = 0; x < w; x++, p += 4) {
            // premultiplied: a channel may not rise above the pixel's alpha
            const int grey = (p[0] * 29 + p[1] * 150 + p[2] * 77) >> 8;
            for (int c = 0; c < 3; c++) {
                const int v = grey + (((p[c] - grey) * k) >> 8);
                p[c] = (BYTE)(std::min)((std::max)(v, 0), (int)p[3]);
            }
        }
    }
    picture.UnlockBits(&data);
}

// What lies under glass, blurred. The window as it stood is drawn into a
// picture of its own first (see onPaint); here it is halved, blurred for
// real (boxBlur), given its colour back (saturate) and doubled back.
// Shrinking and stretching alone leaves the grid of the small picture
// showing through as blocks however many steps it takes: pixelated rather
// than frosted. What the window said is still there behind the glass, as
// colour and shape, and nothing of it can be read.
std::unique_ptr<Gdiplus::Bitmap> frostedCopy(Gdiplus::Bitmap& base, int cw, int ch) {
    cw = (std::max)(1, cw);
    ch = (std::max)(1, ch);
    const int hw = (std::max)(1, cw / 2), hh = (std::max)(1, ch / 2);
    auto half = std::make_unique<Gdiplus::Bitmap>(hw, hh, PixelFormat32bppPARGB);
    {
        Gdiplus::Graphics shrink(half.get());
        resample(shrink, &base, cw, ch, Gdiplus::RectF(0, 0, (Gdiplus::REAL)hw, (Gdiplus::REAL)hh),
                 Gdiplus::InterpolationModeHighQualityBilinear);
    }
    // five half-pixels either side of each box: the three of them come to a
    // blur about eleven of the window's pixels wide - cards and colours stay
    // as soft shapes, words go (seven loses the shapes as well)
    boxBlur(*half, hw, hh, 5);
    saturate(*half, hw, hh, 1.6f);
    auto full = std::make_unique<Gdiplus::Bitmap>(cw, ch, PixelFormat32bppPARGB);
    {
        Gdiplus::Graphics grow(full.get());
        resample(grow, half.get(), hw, hh, Gdiplus::RectF(0, 0, (Gdiplus::REAL)cw, (Gdiplus::REAL)ch),
                 Gdiplus::InterpolationModeHighQualityBilinear);
    }
    return full;
}

// A fingerprint of a picture's pixels: the same for two pictures alike to
// the pixel, and all but certainly not otherwise
std::uint64_t pictureKey(Gdiplus::Bitmap& picture, int w, int h) {
    Gdiplus::Rect all(0, 0, w, h);
    Gdiplus::BitmapData data;
    if (picture.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) != Gdiplus::Ok) return 0;
    std::uint64_t key = 1469598103934665603ull ^ ((std::uint64_t)w << 32 | (std::uint32_t)h);
    for (int y = 0; y < h; y++) {
        const uint32_t* p = reinterpret_cast<const uint32_t*>(static_cast<const BYTE*>(data.Scan0) +
                                                              (ptrdiff_t)y * data.Stride);
        for (int x = 0; x < w; x++) key = (key ^ p[x]) * 1099511628211ull;
    }
    picture.UnlockBits(&data);
    return key;
}

}  // namespace

namespace gui_detail {

// The blurred page for a window, from its cache when the page has not
// changed since it was last blurred, made again - over the slot used less
// recently - when it has
FrostCache::Slot& frostOf(FrostCache& cache, Gdiplus::Bitmap& base, int cw, int ch) {
    const std::uint64_t key = pictureKey(base, cw, ch);
    for (int i = 0; i < 2; i++) {
        FrostCache::Slot& slot = cache.slot[i];
        if (key != 0 && slot.blur && slot.w == cw && slot.h == ch && slot.key == key) {
            cache.last = i;
            return slot;
        }
    }
    cache.last = 1 - cache.last;
    FrostCache::Slot& slot = cache.slot[cache.last];
    slot.brush.reset();
    slot.blur = frostedCopy(base, cw, ch);
    slot.w = cw;
    slot.h = ch;
    slot.key = key;
    return slot;
}

// ...and that blur as paint for a pane of glass, made the first time a pane
// asks for it (a sheet only ever draws the blur itself)
const Gdiplus::Brush* frostBrush(FrostCache::Slot& slot) {
    if (!slot.brush && slot.blur) slot.brush = std::make_unique<Gdiplus::TextureBrush>(slot.blur.get());
    return slot.brush.get();
}

// A picture drawn one to one: the window as it was drawn into it. No
// stretch, so nothing to mirror at the edge - the plain call, where GDI+
// takes its quick road.
void drawOneToOne(Gdiplus::Graphics& g, Gdiplus::Bitmap& picture, int cw, int ch) {
    const Gdiplus::InterpolationMode wasMode = g.GetInterpolationMode();
    g.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
    g.DrawImage(&picture, Gdiplus::RectF(0, 0, (Gdiplus::REAL)cw, (Gdiplus::REAL)ch));
    g.SetInterpolationMode(wasMode);
}

// Under a sheet the whole window is frosted, and dimmed a little, so the
// sheet on top stands off it
void frostBackdrop(Gdiplus::Graphics& g, Gdiplus::Bitmap& frosted, int cw, int ch) {
    drawOneToOne(g, frosted, cw, ch);
    Gdiplus::SolidBrush dim(COL_FROST_TINT);
    g.FillRectangle(&dim, 0.0f, 0.0f, (Gdiplus::REAL)cw, (Gdiplus::REAL)ch);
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

}  // namespace

namespace gui_detail {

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

// Which of the three systems a contract runs in, as bits: 1 Stanton,
// 2 Pyro, 4 Nyx. The field names every system the contract runs in -
// "Stanton, Pyro", "Pyro: Pyro I, Monox" - so a search inside the string is
// what reads them all. An empty field means the files do not say, and that
// matches nothing rather than everything - a filter that quietly keeps what
// it cannot place is worse than one that drops it.
unsigned craftSystemsOf(const CraftSource& src) {
    const std::string where = src.system;
    unsigned mask = 0;
    if (where.find("Stanton") != std::string::npos) mask |= 1;
    if (where.find("Pyro") != std::string::npos) mask |= 2;
    if (where.find("Nyx") != std::string::npos) mask |= 4;
    return mask;
}

// A handful of contracts carry their localisation key instead of a name -
// "[CONTRACTOR|BLACKBOXRECOVERTITLEINTRO]". The game resolves it at runtime
// and the files do not, so where a pool is fed by several missions the one
// with a name it can be searched for is the better thing to put in front of
// somebody. Not the same as a title with [LOCATION] in it: that placeholder
// is how the game itself writes a mission that happens in many places.
bool rawTitle(const char* title) {
    const std::string t = title ? title : "";
    if (t.size() < 3) return false;
    // The whole title one bracket, and nothing outside it: the hauling
    // templates ("[REPUTATIONRANK] | DIRECT ... Haul") are placeholders too
    // but they still say what the job is, so they stay as they are.
    if (t.front() == '[' && t.back() == ']' && t.find('|') != std::string::npos &&
        t.find(']') == t.size() - 1) {
        return true;
    }
    // ...and the other kind: the contract's internal name, left where the
    // template's title reads LOC_UNINITIALIZED (six contracts of 3,410), e.g.
    // "CFP_Pyro_RegionB_VH_CFPOutposts_XT_EliminateAll". It does not belong in
    // a mission list. A name with no space in it that runs words together with
    // underscores or capitals is one of those; every written title has spaces.
    if (t.find(' ') != std::string::npos) return false;
    if (t.find('_') != std::string::npos) return true;
    for (size_t i = 1; i < t.size(); i++) {
        if (std::islower((unsigned char)t[i - 1]) && std::isupper((unsigned char)t[i])) return true;
    }
    return false;
}

std::wstring contractTitle(const CraftSource& src) {
    if (rawTitle(src.title)) return toW(src.faction) + tr(L" contract");
    return fillSlots(toW(src.title));
}

// A name as the finders compare it: lower case, letters and digits only,
// so "Bit Zeros" matches "BitZeros" and "S-65" matches "s65". The query is
// folded the same way; one that folds to nothing asks for nothing and
// filters nothing out.
std::wstring foldForSearch(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size());
    for (wchar_t c : text) {
        if (::iswalnum(c)) out += (wchar_t)::towlower(c);
    }
    return out;
}

std::vector<std::wstring> searchWords(const std::wstring& typed) {
    std::vector<std::wstring> words;
    size_t from = 0;
    while (from < typed.size()) {
        while (from < typed.size() && ::iswspace(typed[from])) from++;
        size_t to = from;
        while (to < typed.size() && !::iswspace(typed[to])) to++;
        const std::wstring word = foldForSearch(typed.substr(from, to - from));
        if (!word.empty()) words.push_back(word);
        from = to;
    }
    return words;
}

bool hasEveryWord(const std::wstring& folded, const std::vector<std::wstring>& words) {
    for (const std::wstring& word : words) {
        if (folded.find(word) == std::wstring::npos) return false;
    }
    return true;
}

SetFind findInSet(const std::vector<int>& rungs, int poolFirst, int poolCount, const std::vector<std::wstring>& words) {
    SetFind found;
    // each mission as the finder reads it: its title, and its outfit apart
    // from it, so a word cannot run from one into the other
    std::vector<std::wstring> titles, missions;
    for (int r : rungs) {
        const CraftSource& src = CRAFT_SOURCES[r];
        titles.push_back(foldForSearch(contractTitle(src)));
        missions.push_back(titles.back() + L"|" + foldForSearch(toW(src.faction)));
    }
    std::vector<std::wstring> said;   // the words a mission holds
    for (const std::wstring& word : words) {
        bool inMission = false;
        for (size_t r = 0; r < missions.size() && !inMission; r++) {
            inMission = missions[r].find(word) != std::wstring::npos;
        }
        (inMission ? said : found.rest).push_back(word);
    }
    found.kept = true;
    for (const std::wstring& word : found.rest) {
        bool inPool = false;
        for (int k = 0; k < poolCount && !inPool; k++) {
            inPool = foldForSearch(toW(CRAFT_POOL_ITEMS[poolFirst + k])).find(word) != std::wstring::npos;
        }
        if (!inPool) {
            found.kept = false;
            break;
        }
    }
    if (said.empty()) return found;
    for (size_t r = 0; r < missions.size(); r++) {
        if (found.lead < 0 && hasEveryWord(missions[r], said)) found.lead = (int)r;
        found.named = found.named || hasEveryWord(titles[r], said);
    }
    return found;
}

// The same slots turn up in the briefing - "head over to [LOCATION|ADDRESS]"
// - and read the same way there
std::wstring fillSlots(std::wstring title) {
    static const struct { const wchar_t* slot; const wchar_t* shown; } SLOTS[] = {
        {L"[DEFENDLOCATIONWRAPPERLOCATION]", tr(L"[location]")},
        {L"[LOCATION|ADDRESS]", TR_NOOP(L"[location]")},
        {L"[LOCATION|NAME]", TR_NOOP(L"[location]")},
        {L"[DESTINATION|NAME]", TR_NOOP(L"[destination]")},
        {L"[TARGETNAME|LAST]", TR_NOOP(L"[target]")},
        {L"[TARGETNAME]", TR_NOOP(L"[target]")},
        {L"[LOCATION]", TR_NOOP(L"[location]")},
        {L"[OBJECTS]", TR_NOOP(L"[objects]")},
        {L"[SHIP]", TR_NOOP(L"[ship]")},
        {L"[REPUTATIONRANK]", TR_NOOP(L"[rank]")},
        {L"[CARGOGRADETOKEN]", TR_NOOP(L"[cargo grade]")},
    };
    for (const auto& s : SLOTS) {
        const std::wstring slot = s.slot;
        for (size_t at = title.find(slot); at != std::wstring::npos; at = title.find(slot, at)) {
            title.replace(at, slot.size(), tr(s.shown));
            at += std::wcslen(tr(s.shown));
        }
    }
    return title;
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

// A QR code to read off the screen: dark modules on a light square, a
// margin `quiet` modules wide round them, which a camera needs to find it,
// and whole pixels to a module, so the edges come out sharp. (x, y) is the
// square's top left, on whole pixels; it is (size + 2 * quiet) * m a side.
void drawQrCode(Gdiplus::Graphics& g, const std::vector<bool>& modules, int size, float x, float y, int m, int quiet,
                float radius) {
    const float side = (float)(m * (size + 2 * quiet));
    fillRoundRect(g, Gdiplus::RectF(x, y, side, side), radius, COL_TEXT);
    Gdiplus::SolidBrush dark(COL_BG);
    const Gdiplus::SmoothingMode was = g.GetSmoothingMode();
    g.SetSmoothingMode(Gdiplus::SmoothingModeNone);
    for (int r = 0; r < size; r++) {
        for (int c = 0; c < size; c++) {
            if (!modules[(size_t)r * (size_t)size + (size_t)c]) continue;
            g.FillRectangle(&dark, x + (float)((quiet + c) * m), y + (float)((quiet + r) * m), (float)m, (float)m);
        }
    }
    g.SetSmoothingMode(was);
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
        {(m.power - 1.0f) * 100.0f, tr(L"pwr")},
        {m.window, tr(L"win")},
        {m.rate, tr(L"rate")},
        {-m.filter, tr(L"inert")},
        {m.resistance, tr(L"res")},
        {m.instability, tr(L"inst")},
        {m.shatter, tr(L"shat")},
        {m.danger, tr(L"dngr")},
    };
    const Moved* best = nullptr;
    for (const Moved& one : all) {
        if (one.by == 0) continue;
        if (!best || std::fabs(one.by) > std::fabs(best->by)) best = &one;
    }
    if (!best) return std::wstring();
    wchar_t out[32];
    printInto(out, 32, L"%+.0f%% %s", best->by, best->what);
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

// Only letters and digits count as part of a name: that folds the quotes in
// Arclight "Stormfall" Pistol away on both sides of the comparison.
std::wstring normaliseName(const std::wstring& s) {
    std::wstring out;
    bool space = true;
    for (wchar_t c : s) {
        if (iswalnum(c)) {
            out += (wchar_t)towlower(c);
            space = false;
        } else if (!space) {
            out += L' ';
            space = true;
        }
    }
    while (!out.empty() && out.back() == L' ') out.pop_back();
    return out;
}

// The common dialog, with Documents under it. Returns "" when it was closed
// without a choice. `ending` goes on a name typed without one.
std::wstring askForDataFile(HWND owner, bool saving, const std::wstring& suggested,
                            const wchar_t* filter, const wchar_t* title,
                            const wchar_t* ending) {
    wchar_t path[MAX_PATH] = {};
    if (!suggested.empty()) {
        wcsncpy_s(path, suggested.c_str(), _TRUNCATE);
    }
    std::wstring documents;
    {
        PWSTR folder = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &folder)) && folder) {
            documents = folder;
        }
        if (folder) CoTaskMemFree(folder);
    }
    OPENFILENAMEW ofn = {};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = ending;
    ofn.lpstrInitialDir = documents.empty() ? nullptr : documents.c_str();
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR |
                (saving ? (OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST)
                        : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST));
    const BOOL ok = saving ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
    return ok ? std::wstring(path) : std::wstring();
}

// "17:42" for a time of today, "5 Oct, 17:42" for one before - on the
// player's own clock
std::wstring clockOf(long long utc, long long now) {
    static const wchar_t* const MONTHS[] = {TR_NOOP(L"Jan"), TR_NOOP(L"Feb"), TR_NOOP(L"Mar"), TR_NOOP(L"Apr"), TR_NOOP(L"May"), TR_NOOP(L"Jun"),
                                            TR_NOOP(L"Jul"), TR_NOOP(L"Aug"), TR_NOOP(L"Sep"), TR_NOOP(L"Oct"), TR_NOOP(L"Nov"), TR_NOOP(L"Dec")};
    const std::time_t then = (std::time_t)utc, today = (std::time_t)now;
    std::tm at{}, day{};
    if (localtime_s(&at, &then) != 0 || localtime_s(&day, &today) != 0) return L"";
    wchar_t text[48];
    if (at.tm_year == day.tm_year && at.tm_yday == day.tm_yday) {
        std::swprintf(text, 48, L"%02d:%02d", at.tm_hour, at.tm_min);
    } else {
        printInto(text, 48, L"%d %ls, %02d:%02d", at.tm_mday,
                      tr(MONTHS[(at.tm_mon < 0 || at.tm_mon > 11) ? 0 : at.tm_mon]), at.tm_hour, at.tm_min);
    }
    return text;
}

// How long ago a price was reported: "3 h ago", "1 day ago", "12 days ago"
std::wstring reportAge(long long reported, long long now) {
    const long long hours = (std::max)(0LL, (now - reported) / 3600);
    if (hours < 1) return tr(L"under an hour ago");
    if (hours < 24) return fill(tr(L"{0} h ago"), {std::to_wstring(hours)});
    const long long days = hours / 24;
    return days == 1 ? std::wstring(tr(L"1 day ago")) : fill(tr(L"{0} days ago"), {std::to_wstring(days)});
}

// glassSheet's glass on a body that does not let the window through: the
// news window's rock pane lies over nothing a blurred picture was taken of,
// and needs an opaque body - with the same shadow, and the same light and
// rim (glassEdges), so there is one kind of glass edge in the app
void refplanGlassPane(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float shadow,
                             const Gdiplus::Color& body) {
    dropShadow(g, r, radius, shadow);
    fillRoundRect(g, r, radius, body);
    glassEdges(g, r, radius);
}

// The clipboard's text, for a key copied off the player's UEX profile
std::string clipboardText(HWND owner) {
    std::wstring text;
    if (!OpenClipboard(owner)) return "";
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
            text = chars;
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    if (text.empty()) return "";
    const int need = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    if (need <= 0) return "";
    std::string out((size_t)need, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), need, nullptr, nullptr);
    return out;
}

// The gems of a ground family, as the places table lists them
std::vector<std::string> gemsOf(MiningFamily family) {
    std::vector<std::string> gems;
    for (const auto& place : ORE_LOCATIONS) {
        if (place.family == family && std::find(gems.begin(), gems.end(), place.mineral) == gems.end()) {
            gems.push_back(place.mineral);
        }
    }
    return gems;
}

// ...those of them found in a system ("ALL" for any), each with how many
// places there are of it there
std::vector<std::pair<std::string, int>> gemsIn(MiningFamily family, const std::string& system) {
    std::vector<std::pair<std::string, int>> out;
    for (const std::string& gem : gemsOf(family)) {
        int places = 0;
        for (const OreLocation& o : locationsFor(gem, family)) {
            if (system == "ALL" || _stricmp(o.system, system.c_str()) == 0) places++;
        }
        if (places) out.push_back({gem, places});
    }
    return out;
}

// ---- the grind planner ---------------------------------------------------
//
// A mission that pays out a blueprint does not pay out a chosen one: it draws
// from a pool, and every one of the 477 pool entries in the game files carries
// weight="1", so the draw is even. 3,410 contracts share 104 such pools. What
// a player is working through is therefore the POOL, not the mission - grind
// any contract that feeds it and the same set fills up - and that is what a
// row in this window is.
//
// How many runs it takes is the REPEATS column: one per missing recipe,
// divided by the contract's own chance of paying anything at all (see
// grindSets).

// Where a standing sits on its faction's ladder. Every outfit names its rungs
// differently, so this reads the words rather than a table. It decides nothing
// but which of several missions for the same pool is offered as the one to
// run, and there the lowest bar is the right offer.
int standingRank(const char* standing) {
    const std::string s = standing ? standing : "";
    if (s.empty() || s == "Neutral") return 0;
    if (s == "Applicant" || s == "Trainee" || s == "Rookie" ||
        s == "Prospective Associate" || s == "Probationary Guild Member") {
        return 1;
    }
    if (s == "Associate" || s.rfind("Jr.", 0) == 0) return 2;
    if (s == "Trusted Associate" || s == "Contractor") return 3;
    if (s.rfind("Sr.", 0) == 0) return 4;
    if (s.rfind("Veteran", 0) == 0) return 5;
    if (s.rfind("Head", 0) == 0) return 6;
    if (s.rfind("Elite", 0) == 0) return 7;
    return 8;   // Master, and whatever the files grow later
}

// A pool names its blueprints, and the library is kept by index, so the two
// have to be tied together once. Thirteen names in the game belong to two
// recipes each; owning either counts, because sending somebody to grind for a
// thing sitting in their library is the worse of the two mistakes.
const std::vector<int>* blueprintsNamed(const char* name) {
    static const std::map<std::string, std::vector<int>> index = [] {
        std::map<std::string, std::vector<int>> out;
        for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) out[CRAFT_BLUEPRINTS[b].name].push_back(b);
        return out;
    }();
    const auto at = index.find(name);
    return at == index.end() ? nullptr : &at->second;
}

// The contracts of the game, gathered by the pool they pay out of. Worked out
// once: the tables do not change while the app runs.
const std::vector<std::vector<int>>& poolGroups() {
    static const std::vector<std::vector<int>> groups = [] {
        std::map<std::string, std::vector<int>> byPool;
        for (int i = 0; i < CRAFT_SOURCE_COUNT; i++) {
            const CraftSource& src = CRAFT_SOURCES[i];
            std::string key;
            for (int k = 0; k < src.poolCount; k++) {
                key += CRAFT_POOL_ITEMS[src.poolFirst + k];
                key += '\n';
            }
            byPool[key].push_back(i);
        }
        std::vector<std::vector<int>> out;
        out.reserve(byPool.size());
        for (auto& entry : byPool) out.push_back(std::move(entry.second));
        return out;
    }();
    return groups;
}

// How far below the top of its line a font's baseline sits, for setting two
// sizes on one line. Bottom-aligning both in one box does not do it: the
// box's foot is the descent, a bigger font has a deeper one, and its words
// stand a pixel higher than the smaller ones beside them. GDI+ would give
// the ascent exactly (GetCellAscent), but the Linux build has no answer to
// that, so it comes from the measured line: every face the app sets words
// or figures in keeps about 0.82 of its line above the baseline (Segoe UI
// 0.81, DejaVu 0.80, D-DIN 0.83). That is a few tenths of a pixel off at
// the sizes used here, so words set on a baseline on a whole pixel all land
// on that pixel. fontAscent is exact and the shim answers it, but these
// rows keep the rule they were laid out by.
float grindAscent(Gdiplus::Graphics& g, const Gdiplus::Font& font) {
    Gdiplus::RectF line;
    g.MeasureString(L"0", -1, &font, Gdiplus::PointF(0, 0), &line);
    return 0.82f * line.Height;
}

// A line of text onto the clipboard; true where it went there
bool putOnClipboard(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    bool done = false;
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* p = GlobalLock(mem)) {
            memcpy(p, text.c_str(), bytes);
            GlobalUnlock(mem);
            done = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
            if (!done) GlobalFree(mem);
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
    return done;
}

}  // namespace gui_detail

}  // namespace SCMiner
