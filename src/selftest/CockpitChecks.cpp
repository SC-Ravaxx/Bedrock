// The self-test of the Cockpit kit (src/gui/Cockpit.h): its icons, its words in capitals, the numbers its elements
// are laid out by, its colours in every colour set, and what it draws against the places it gives back.
#include "SelfTestSupport.h"
#include "../gui/Cockpit.h"

namespace selftest_detail {

namespace {

namespace K = SCMiner::cockpit;
using namespace SCMiner::gui_detail;

// The box round an outline's lines and curves, without the pen's width
Gdiplus::RectF boundsOf(const K::Outline& outline) {
    float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
    const auto take = [&](float x, float y) {
        left = (std::min)(left, x);
        right = (std::max)(right, x);
        top = (std::min)(top, y);
        bottom = (std::max)(bottom, y);
    };
    constexpr int PARTS = 32;   // a quarter circle of 6 is met to 0.002 between them
    for (const K::Outline::Figure& figure : outline.figures) {
        Gdiplus::PointF from = figure.from;
        take(from.X, from.Y);
        for (const K::Outline::Step& step : figure.steps) {
            for (int i = 1; i <= PARTS; i++) {
                const float t = (float)i / PARTS, u = 1 - t;
                const float a = 3 * u * u * t, b = 3 * u * t * t;   // how much of each handle, where it is a curve
                const float start = step.curve ? u * u * u : u, end = step.curve ? t * t * t : t;
                const bool curve = step.curve;
                take(start * from.X + (curve ? a * step.a.X + b * step.b.X : 0) + end * step.to.X,
                     start * from.Y + (curve ? a * step.a.Y + b * step.b.Y : 0) + end * step.to.Y);
            }
            from = step.to;
        }
    }
    return Gdiplus::RectF(left, top, right - left, bottom - top);
}

bool sameBox(const Gdiplus::RectF& r, float x, float y, float w, float h) {
    return std::fabs(r.X - x) < 0.02f && std::fabs(r.Y - y) < 0.02f && std::fabs(r.Width - w) < 0.02f &&
           std::fabs(r.Height - h) < 0.02f;
}

}  // namespace

void checkCockpitIcons(bool& allPassed) {
    // ---- the path data's reader: each command, absolute and relative ----
    {
        const auto reads = [](const char* data, float x, float y, float w, float h, size_t figures) {
            K::Outline outline;
            return K::readSvgPath(data, outline) && outline.figures.size() == figures &&
                   sameBox(boundsOf(outline), x, y, w, h);
        };
        const bool lines = reads("M1 2h3v4L2 9H1V2Z", 1, 2, 3, 7, 1) && reads("m1 2 3 0 0 4", 1, 2, 3, 4, 1) &&
                           reads("M1 1l-.5.5.5.5", 0.5f, 1, 0.5f, 1, 1);
        // a circle of two half arcs, one of a large arc and the rest, a turned ellipse, an arc too small to reach
        const bool arcs = reads("M2 8a6 6 0 1 1 12 0a6 6 0 1 1-12 0Z", 2, 2, 12, 12, 1) &&
                          reads("M8 2A6 6 0 1 0 14 8A6 6 0 0 0 8 2", 2, 2, 12, 12, 1) &&
                          reads("M8 4a2 4 90 1 1 0 4a2 4 90 1 1 0-4", 4, 4, 8, 4, 1) &&
                          reads("M2 5a1 1 0 0 1 8 0", 2, 1, 8, 4, 1);
        // a smooth curve goes on from the one before as if it said its handle itself
        K::Outline smooth, said;
        const bool both = K::readSvgPath("M0 0C1 2 3 4 5 5s4 3 6 3M0 0Q2 4 4 0T8 0", smooth) &&
                          K::readSvgPath("M0 0C1 2 3 4 5 5C7 6 9 8 11 8M0 0Q2 4 4 0Q6-4 8 0", said);
        const Gdiplus::RectF whole = boundsOf(said);
        const bool curves = both && sameBox(boundsOf(smooth), whole.X, whole.Y, whole.Width, whole.Height);
        // after a Z what comes next begins at the figure's start
        const bool again = reads("M4 4h2v2Zl-3-3", 1, 1, 5, 5, 2);
        bool refused = true;
        for (const char* bad : {"", "5 5", "L1 1", "M1", "M1 1 2", "M1 1X2 2", "M1 1Z3 3", "M1 1a2 2 0 2 1 3 3"}) {
            K::Outline outline;
            refused &= !K::readSvgPath(bad, outline);
        }
        allPassed &= check(lines && arcs && curves && again && refused,
                           std::string("Cockpit kit: path data is read command by command - lines, arcs as curves, smooth "
                                       "curves, figures after a close - and data that is none is refused") +
                               (lines ? "" : " (lines)") + (arcs ? "" : " (arcs)") + (curves ? "" : " (curves)") +
                               (again ? "" : " (figures)") + (refused ? "" : " (refused)"));
    }
    // ---- the icons: all there, each inside its grid with its pen at the size it stands in a line of text ----
    {
        const float half = K::ICON_PEN * K::ICON_GRID / K::ICON_SIZE / 2;
        std::string bad;
        std::set<std::string> names;
        for (int i = 1; i <= K::ICON_COUNT; i++) {
            const K::Icon which = (K::Icon)i;
            K::Outline outline;
            const bool read = K::readIcon(which, outline);
            const Gdiplus::RectF r = boundsOf(outline);
            const bool inside = r.X >= half && r.Y >= half && r.GetRight() <= K::ICON_GRID - half &&
                                r.GetBottom() <= K::ICON_GRID - half;
            if (!read || !inside) bad += std::string(" ") + K::iconName(which);
            names.insert(K::iconName(which));
        }
        const bool named = names.size() == 44 && !names.count("") && std::string(K::iconName(K::Icon::Bag)) == "bag" &&
                           std::string(K::iconName(K::Icon::Trash)) == "trash" &&
                           std::string(K::iconName(K::Icon::Discord)) == "discord";
        allPassed &= check(bad.empty() && named && K::ICON_COUNT == 44,
                           "Cockpit kit: the 44 icons are read and stay inside their grid with their line's width" +
                               (bad.empty() ? std::string() : " (not:" + bad + ")"));
    }
}

// ---- words -------------------------------------------------------------------------------------------------------
void checkCockpitWords(bool& allPassed) {
    const bool currency = K::caps(L"194 aUEC") == L"194 aUEC" && K::caps(L"aUEC") == L"aUEC" &&
                          K::caps(L"Price in auec, all aUEC") == L"PRICE IN aUEC, ALL aUEC";
    const bool rest = K::caps(L"Work order 2") == L"WORK ORDER 2" && K::caps(L"SCU") == L"SCU" && K::caps(L"").empty();
    const bool letters = K::caps(L"Gr\u00F6\u00DFe f\u00FCr \u00E9 \u00F1 \u0444") == L"GR\u00D6SSE F\u00DCR \u00C9 \u00D1 \u0424" &&
                         K::caps(L"\u7CBE\u70BC 2") == L"\u7CBE\u70BC 2";
    allPassed &= check(currency && rest && letters,
                       std::string("Cockpit kit: words in capitals keep \"aUEC\"; every other letter is a capital, those "
                                   "beyond a to z too") +
                           (currency ? "" : " (aUEC)") + (rest ? "" : " (words)") + (letters ? "" : " (letters)"));
}

// ---- colours -----------------------------------------------------------------------------------------------------
void checkCockpitColours(bool& allPassed) {
    namespace C = SCMiner::Colours;
    const auto rgb = [](const Gdiplus::Color& c) { return C::rgb(c.GetR(), c.GetG(), c.GetB()); };
    // a tone as it is seen: laid over its ground by its alpha
    const auto over = [&](const Gdiplus::Color& c, const Gdiplus::Color& ground) {
        const auto mix = [&](int top, int under) { return (top * c.GetA() + under * (255 - c.GetA()) + 127) / 255; };
        return C::rgb(mix(c.GetR(), ground.GetR()), mix(c.GetG(), ground.GetG()), mix(c.GetB(), ground.GetB()));
    };
    paintColours(C::preset(C::Set::Bedrock));
    // the kit's own tones, by its tokens (PANEL, AMBER_TINT over FIELD): what the scheme's roles give for them
    const bool tokens = rgb(K::panelFace()) == C::rgb(29, 31, 36) &&
                        C::difference(over(K::chosenFace(), COL_CARD_HI), C::rgb(63, 57, 47)) < 1.0;
    std::string tooNear, seen;
    for (int set = 0; set <= (int)C::Set::Tritanopia; set++) {
        paintColours(C::preset((C::Set)set));
        const Gdiplus::Color panel = K::panelFace(), field = COL_CARD_HI;
        // each tone against what it lies on, by CIEDE2000; Bedrock's own set gives the figures in brackets
        const struct { const char* name; C::Rgb a, b; double least; } pairs[] = {
            {"panel/window", rgb(panel), rgb(COL_BG), 4.0},
            {"field/panel", rgb(field), rgb(panel), 1.5},
            {"line/panel", over(K::lineInk(), panel), rgb(panel), 3.0},
            {"box/field", over(K::boxInk(), field), rgb(field), 6.0},
            {"chosen/field", over(K::chosenFace(), field), rgb(field), 6.0},
            {"yours/panel", over(K::yoursFace(), panel), rgb(panel), 3.0},
        };
        for (const auto& p : pairs) {
            const double apart = C::difference(p.a, p.b);
            char line[64];
            std::snprintf(line, sizeof(line), " %s %.1f", p.name, apart);
            if (set == 0) seen += line;
            if (apart < p.least) tooNear += std::string(" ") + C::setKey((C::Set)set) + line;
        }
    }
    paintColours(C::preset(C::Set::Bedrock));
    allPassed &= check(tokens && tooNear.empty(),
                       "Cockpit kit: its tones come from the scheme and stand off what they lie on in every set (Bedrock's:" +
                           seen + ")" + (tokens ? "" : " (not the kit's own tones)") +
                           (tooNear.empty() ? "" : " (too near:" + tooNear + ")"));
}

// ---- drawing -----------------------------------------------------------------------------------------------------
namespace {

constexpr float SCALES[] = {1.0f, 1.1f, 1.25f, 1.5f};

// The box round every pixel `draw` leaves on a picture of the window's ground that is `least` from it in some channel
Gdiplus::RectF inkOf(const std::function<void(Gdiplus::Graphics&)>& draw, int least = 3) {
    constexpr int W = 640, H = 120;
    Gdiplus::Bitmap picture(W, H, PixelFormat32bppPARGB);
    const Gdiplus::Color ground = COL_BG;
    {
        Gdiplus::Graphics g(&picture);
        prepareGraphics(g);
        g.Clear(ground);
        draw(g);
    }
    Gdiplus::BitmapData data = {};
    const Gdiplus::Rect all(0, 0, W, H);
    if (picture.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) != Gdiplus::Ok) return {};
    int left = W, top = H, right = 0, bottom = 0;
    for (int y = 0; y < H; y++) {
        const uint8_t* row = (const uint8_t*)data.Scan0 + (ptrdiff_t)y * data.Stride;
        for (int x = 0; x < W; x++) {
            const int off = (std::max)({std::abs(row[x * 4] - ground.GetB()), std::abs(row[x * 4 + 1] - ground.GetG()),
                                        std::abs(row[x * 4 + 2] - ground.GetR())});
            if (off < least) continue;
            left = (std::min)(left, x);
            right = (std::max)(right, x + 1);
            top = (std::min)(top, y);
            bottom = (std::max)(bottom, y + 1);
        }
    }
    picture.UnlockBits(&data);
    if (right <= left) return {};
    return Gdiplus::RectF((float)left, (float)top, (float)(right - left), (float)(bottom - top));
}

std::string said(const Gdiplus::RectF& r) {
    char line[80];
    std::snprintf(line, sizeof(line), "%g,%g %gx%g", r.X, r.Y, r.Width, r.Height);
    return line;
}

// Every control gives back the pixels it covers, at places between two pixels as well
std::string controlsOff() {
    using K::Icon;
    std::string wrong;
    for (float s : SCALES) {
        const auto is = [&](const char* name, const std::function<Gdiplus::RectF(Gdiplus::Graphics&)>& draw) {
            Gdiplus::RectF given;
            const Gdiplus::RectF ink = inkOf([&](Gdiplus::Graphics& g) { given = draw(g); });
            if (!sameBox(ink, given.X, given.Y, given.Width, given.Height)) {
                char at[32];
                std::snprintf(at, sizeof(at), " at %g: ", s);
                wrong += std::string(" ") + name + at + said(ink) + " drawn, " + said(given) + " given;";
            }
        };
        const float xr = 400.3f, mid = 50.0f;
        is("button", [&](auto& g) { return K::button(g, s, xr, mid, L"Collected"); });
        is("button, icon", [&](auto& g) { return K::button(g, s, xr, mid, L"Shopping list", {.icon = Icon::Cart}); });
        is("button, count", [&](auto& g) { return K::button(g, s, xr, mid, L"Shopping list", {.icon = Icon::Cart, .count = 6}); });
        is("button, check", [&](auto& g) { return K::button(g, s, xr, mid, L"Has contract", {.check = false}); });
        is("button, off", [&](auto& g) { return K::button(g, s, xr, mid, L"Edit ship", {.off = true}); });
        is("button, tall", [&](auto& g) { return K::button(g, s, xr, mid, L"Restore", {.w = 180.0f, .h = 34.0f}); });
        is("primary", [&](auto& g) { return K::primaryButton(g, s, xr, mid, L"New note"); });
        is("icon button", [&](auto& g) { return K::iconButton(g, s, xr, mid, Icon::Calendar, {.menu = true}); });
        is("segmented", [&](auto& g) { return K::segmented(g, s, 30.4f, mid, {L"Any", L"Stanton"}, {.chevronAt = 1}).box; });
        is("dropdown", [&](auto& g) { return K::dropdown(g, s, 30.4f, mid, L"Levski"); });
        is("switch on", [&](auto& g) { return K::toggle(g, s, xr, mid, true); });
        is("switch off", [&](auto& g) { return K::toggle(g, s, xr, mid, false); });
        is("checkbox on", [&](auto& g) { return K::checkbox(g, s, 30.4f, 40.0f, true); });
        is("checkbox off", [&](auto& g) { return K::checkbox(g, s, 30.4f, 40.0f, false); });
        is("chip", [&](auto& g) { return K::chip(g, s, 30.4f, mid, L"Blueprint", {.icon = Icon::Document}); });
        is("field", [&](auto& g) { return K::field(g, s, 30.4f, 30.0f, 180.0f, L"MEDIUM", {.state = K::FieldState::Warn}).box; });
    }
    return wrong;
}

// The kit's own numbers (cockpit_kit.py: button_w, segmented_w, chip, key_value, dropdown), over the words' width
std::string widthsOff(Gdiplus::Graphics& g) {
    using K::Icon;
    using K::Style;
    std::string wrong;
    for (float s : SCALES) {
        const auto is = [&](const char* name, float width, float words, float more) {
            if (std::fabs(width - words - more * s) > 0.01f) {
                char line[96];
                std::snprintf(line, sizeof(line), " %s at %g: %.2f, not %.2f;", name, s, width, words + more * s);
                wrong += line;
            }
        };
        const auto wide = [&](const wchar_t* words, Style style) { return K::textWidth(g, s, words, style); };
        const float list = wide(L"Shopping list", Style::Button);
        is("button", K::buttonWidth(g, s, L"Shopping list"), list, 28);
        is("button with an icon", K::buttonWidth(g, s, L"Shopping list", {.icon = Icon::Cart}), list, 42);
        is("button with a checkbox", K::buttonWidth(g, s, L"Shopping list", {.check = true}), list, 40);
        is("button with a count", K::buttonWidth(g, s, L"Shopping list", {.icon = Icon::Cart, .count = 6}), list, 64);
        is("tall button", K::buttonWidth(g, s, L"Restore", {.h = 34.0f}), wide(L"Restore", Style::Strong), 28);
        is("segment", K::segmentedWidth(g, s, {L"Stanton"}), wide(L"Stanton", Style::Button), 16 + 4);
        is("short segment", K::segmentedWidth(g, s, {L"i"}), 0, 20 + 4);
        is("segment with a chevron", K::segmentedWidth(g, s, {L"Stanton"}, 0), wide(L"Stanton", Style::Button), 16 + 4 + 14);
        is("dropdown", K::dropdownWidth(g, s, L"Levski"), wide(L"Levski", Style::Body), 38);
        is("chip", K::chipWidth(g, s, L"#help"), wide(L"#help", Style::Small), 14);
        is("chip with an icon", K::chipWidth(g, s, L"#help", {.icon = Icon::Tag}), wide(L"#help", Style::Small), 29);
        is("light", K::stateLightWidth(g, s, L"Ready"), wide(L"READY", Style::Light), 13);
        is("icon and value", K::iconValueWidth(g, s, L"17:26"), wide(L"17:26", Style::Small), 19);
        is("key value", K::keyValueWidth(g, s, L"194", L"aUEC"), wide(L"194", Style::Key) + wide(L"aUEC", Style::Unit), 4);
    }
    return wrong;
}

// Every style's words stand on their baseline to the pixel, a column of them ends on one pixel, and a line is as wide
// as it is said to be
std::string wordsOff() {
    std::string wrong;
    constexpr int INK = 90;   // a letter's own strokes, not the grey at their edges
    constexpr float BASE = 80, LEFT = 100, RIGHT = 500;
    const std::wstring one = L"H", many = L"HHHHHH";
    for (float s : SCALES) {
        for (int i = 0; i < K::STYLE_COUNT; i++) {
            const K::Style style = (K::Style)i;
            const auto drawn = [&](const std::wstring& words, float x, K::Align align) {
                return inkOf([&](auto& g) { K::text(g, s, x, BASE, words, style, COL_TEXT, align); }, INK);
            };
            float width = 0;
            inkOf([&](auto& g) { width = K::textWidth(g, s, many, style); });
            const Gdiplus::RectF first = drawn(one, RIGHT, K::Align::Right), last = drawn(many, RIGHT, K::Align::Right);
            const Gdiplus::RectF line = drawn(many, LEFT, K::Align::Left);
            const float side = RIGHT - last.GetRight();   // the letter's own clear side
            const bool stands = first.GetBottom() == BASE && last.GetBottom() == BASE && line.GetBottom() == BASE;
            const bool ends = std::fabs(first.GetRight() - last.GetRight()) <= 1.0f && side >= -0.5f && side < 6.5f;
            // (the most measured in GDI+, ten texts at four scales: 4 % off)
            const bool wide = std::fabs(line.GetRight() + side - (LEFT + width)) <= 0.04f * width + 1.5f;
            if (!stands || !ends || !wide) {
                char at[64];
                std::snprintf(at, sizeof(at), " style %d at %g, %.1f wide: ", i, s, width);
                wrong += at + said(first) + ", " + said(last) + ", " + said(line) + ";";
            }
        }
    }
    return wrong;
}

// The rows a control's word takes inside it: in the control's middle part (`inset` clear of either end), every row
// with a pixel at least half as far from the control's face (left end, middle row) as the farthest one is. The rows
// over and under them, of the control's own, count out how it stands: `wrong` gets them where they differ by more
// than one
void wordStands(std::string& wrong, const char* name, float s,
                const std::function<Gdiplus::RectF(Gdiplus::Graphics&)>& draw, float inset = 8.0f) {
    constexpr int W = 640, H = 120;
    Gdiplus::Bitmap picture(W, H, PixelFormat32bppPARGB);
    Gdiplus::RectF r;
    {
        Gdiplus::Graphics g(&picture);
        prepareGraphics(g);
        g.Clear(COL_BG);
        r = draw(g);
    }
    Gdiplus::BitmapData data = {};
    const Gdiplus::Rect all(0, 0, W, H);
    if (picture.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) != Gdiplus::Ok) return;
    const auto at = [&](int x, int y) { return (const uint8_t*)data.Scan0 + (ptrdiff_t)y * data.Stride + x * 4; };
    const int top = (int)r.Y, bottom = (int)r.GetBottom(), middle = (top + bottom) / 2;
    const int from = (int)(r.X + inset * s), to = (int)(r.GetRight() - inset * s);
    const uint8_t* face = at((int)r.X + 3, middle);
    const auto off = [&](int x, int y) {
        const uint8_t* p = at(x, y);
        return (std::max)({std::abs(p[0] - face[0]), std::abs(p[1] - face[1]), std::abs(p[2] - face[2])});
    };
    int most = 0;
    for (int y = top; y < bottom; y++) {
        for (int x = from; x < to; x++) most = (std::max)(most, off(x, y));
    }
    int first = -1, last = -1;
    for (int y = top; y < bottom && most > 0; y++) {
        for (int x = from; x < to; x++) {
            if (2 * off(x, y) < most) continue;
            if (first < 0) first = y;
            last = y;
            break;
        }
    }
    picture.UnlockBits(&data);
    const int over = first - top, under = bottom - 1 - last;
    if (first < 0 || std::abs(over - under) > 1) {
        char line[96];
        std::snprintf(line, sizeof(line), " %s at %g: %d over, %d under;", name, s, over, under);
        wrong += line;
    }
}

// Every control's word stands in its middle, at a middle on a pixel and between two
std::string wordsCentredOff() {
    std::string wrong;
    for (float s : SCALES) {
        for (const float mid : {50.0f, 50.5f}) {
            const float xr = 400.3f;
            wordStands(wrong, "button", s, [&](auto& g) { return K::button(g, s, xr, mid, L"HHH"); });
            wordStands(wrong, "tall button", s,
                       [&](auto& g) { return K::button(g, s, xr, mid, L"HHH", {.h = 34.0f}); });
            wordStands(wrong, "primary", s, [&](auto& g) { return K::primaryButton(g, s, xr, mid, L"HHH"); });
            wordStands(wrong, "segmented", s,
                       [&](auto& g) { return K::segmented(g, s, 30.4f, mid, {L"HHH", L"HH"}, {.on = {}}).box; });
            wordStands(wrong, "dropdown", s, [&](auto& g) { return K::dropdown(g, s, 30.4f, mid, L"HHH"); }, 24.0f);
            wordStands(wrong, "field", s,
                       [&](auto& g) { return K::field(g, s, 30.4f, mid - 12.0f * s, 180.0f, L"HHH").box; });
            wordStands(wrong, "chip", s, [&](auto& g) { return K::chip(g, s, 30.4f, mid, L"HHH"); }, 4.0f);
        }
    }
    return wrong;
}

// The box round every pixel `over` changes on a picture of the window's ground with `under` on it
Gdiplus::RectF addedBy(const std::function<void(Gdiplus::Graphics&)>& under,
                       const std::function<void(Gdiplus::Graphics&)>& over) {
    constexpr int W = 640, H = 160;
    Gdiplus::Bitmap before(W, H, PixelFormat32bppPARGB), after(W, H, PixelFormat32bppPARGB);
    for (Gdiplus::Bitmap* picture : {&before, &after}) {
        Gdiplus::Graphics g(picture);
        prepareGraphics(g);
        g.Clear(COL_BG);
        under(g);
        if (picture == &after) over(g);
    }
    Gdiplus::BitmapData a = {}, b = {};
    const Gdiplus::Rect all(0, 0, W, H);
    if (before.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &a) != Gdiplus::Ok) return {};
    if (after.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &b) != Gdiplus::Ok) {
        before.UnlockBits(&a);
        return {};
    }
    int left = W, top = H, right = 0, bottom = 0;
    for (int y = 0; y < H; y++) {
        const uint8_t* p = (const uint8_t*)a.Scan0 + (ptrdiff_t)y * a.Stride;
        const uint8_t* q = (const uint8_t*)b.Scan0 + (ptrdiff_t)y * b.Stride;
        for (int x = 0; x < W; x++) {
            if ((std::max)({std::abs(p[x * 4] - q[x * 4]), std::abs(p[x * 4 + 1] - q[x * 4 + 1]),
                            std::abs(p[x * 4 + 2] - q[x * 4 + 2])}) < 3) {
                continue;
            }
            left = (std::min)(left, x);
            right = (std::max)(right, x + 1);
            top = (std::min)(top, y);
            bottom = (std::max)(bottom, y + 1);
        }
    }
    before.UnlockBits(&a);
    after.UnlockBits(&b);
    if (right <= left) return {};
    return Gdiplus::RectF((float)left, (float)top, (float)(right - left), (float)(bottom - top));
}

// A panel's first line of key values leaves 4 px of its ground at least under the head's rule
std::string keyLineOff() {
    std::string wrong;
    for (float s : SCALES) {
        const float x = 10.3f, y = 4.0f, w = 400.0f;
        const auto panel = [&](Gdiplus::Graphics& g) { K::panel(g, s, x, y, w, 120.0f * s); };
        const auto head = [&](Gdiplus::Graphics& g) { K::panelHead(g, s, x, y, w, K::Icon::Cube, L"Frame"); };
        const Gdiplus::RectF band = addedBy(panel, head);
        const Gdiplus::RectF value = addedBy(
            [&](Gdiplus::Graphics& g) {
                panel(g);
                head(g);
            },
            [&](Gdiplus::Graphics& g) {
                K::keyValue(g, s, x + K::PANEL_PAD * s, y + K::KEY_LINE * s, L"+18.26 %", L"Impact force", COL_GREEN);
            });
        const float clear = value.Y - band.GetBottom();   // (the rule is the band's last row)
        if (band.Height <= 0 || value.Height <= 0 || clear < 4.0f) {
            char line[64];
            std::snprintf(line, sizeof(line), " at %g: %g px;", s, clear);
            wrong += line;
        }
    }
    return wrong;
}

// The Blueprints title ends where typedCaretX says, as drawCraftName draws it - from the margin and 84 px in, a whole
// pixel or not: its quality ring stands 10 px after that, so the letters may not run more than 2 px past it
std::string titleEndOff() {
    std::string wrong;
    const std::wstring title = L"Parallax Energy Assault Rifle";
    for (float s : SCALES) {
        const Gdiplus::Font font(&markFamily(), SCMiner::fontPixels(Type::TITLE.px * s), Gdiplus::FontStyleRegular,
                                 Gdiplus::UnitPixel);
        const Gdiplus::PointF at(std::round(16.0f * s) + 84.0f * s, std::round(9.0f * s));
        float said = 0;
        const Gdiplus::RectF ink = inkOf([&](Gdiplus::Graphics& g) {
            said = SCMiner::typedCaretX(g, title, title.size(), font, at);
            const Gdiplus::SolidBrush brush(COL_TEXT);
            g.DrawString(title.c_str(), -1, &font, at, &brush);
        });
        const float past = ink.GetRight() - said;
        if (ink.Width <= 0 || past > 2.0f || past < -6.0f) {
            char line[64];
            std::snprintf(line, sizeof(line), " at %g: %+.1f px;", s, past);
            wrong += line;
        }
    }
    return wrong;
}

}  // namespace

void checkCockpitDrawing(bool& allPassed) {
    const std::string controls = controlsOff();
    allPassed &= check(controls.empty(), "Cockpit kit: a control gives back exactly the pixels it covers, at 100, 110, "
                                         "125 and 150 %" + (controls.empty() ? "" : " (" + controls + ")"));
    const std::string words = wordsOff();
    allPassed &= check(words.empty(), "Cockpit kit: every style's words stand on their baseline, end on one pixel where "
                                      "they end at x, and are as wide as they are said to be" +
                                          (words.empty() ? "" : " (" + words + ")"));
    const std::string centred = wordsCentredOff();
    allPassed &= check(centred.empty(), "Cockpit kit: a control's word stands in its middle, the pixels over its "
                                        "capitals and under them one apart at the most, at 100, 110, 125 and 150 %" +
                                            (centred.empty() ? "" : " (" + centred + ")"));
    const std::string keyLine = keyLineOff();
    allPassed &= check(keyLine.empty(), "Cockpit kit: a panel's first line of key values stands 4 px or more under the "
                                        "head's rule" +
                                            (keyLine.empty() ? "" : " (" + keyLine + ")"));
    const std::string title = titleEndOff();
    allPassed &= check(title.empty(), "Blueprints: the title ends where typedCaretX says, 2 px past it at the most - "
                                      "its quality ring stands after that" +
                                          (title.empty() ? "" : " (" + title + ")"));
    Gdiplus::Bitmap picture(400, 100, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&picture);
    prepareGraphics(g);
    const std::string widths = widthsOff(g);
    allPassed &= check(widths.empty(), "Cockpit kit: controls, chips and values are as wide as the kit's numbers say" +
                                           (widths.empty() ? "" : " (" + widths + ")"));
    // ---- words that do not fit
    {
        const std::wstring place = L"Aaron Halo, working outwards from the gap";
        bool ok = K::cut(g, 1.0f, place, K::Style::Small, 400.0f) == place && K::cut(g, 1.0f, place, K::Style::Small, 0.0f).empty();
        for (float room : {150.0f, 60.0f, 30.0f}) {
            const std::wstring part = K::cut(g, 1.0f, place, K::Style::Small, room);
            const std::wstring kept = part.substr(0, part.size() - 1);
            ok &= part.back() == L'\u2026' && place.rfind(kept, 0) == 0 && !kept.empty() && kept.back() != L' ' &&
                  K::textWidth(g, 1.0f, part, K::Style::Small) <= room &&
                  K::textWidth(g, 1.0f, place.substr(0, kept.size() + 2) + L"\u2026", K::Style::Small) > room;
        }
        // a head keeps what stands at its right, and says how much is free before it
        const K::HeadParts parts = {.sub = L"Work order 2", .light = L"Complete", .info = true};
        const K::Head wide = K::panelHead(g, 1.0f, 10, 10, 376, K::Icon::Pin, L"Levski", parts);
        const K::Head narrow = K::panelHead(g, 1.0f, 10, 10, 190, K::Icon::Pin, L"Refinery deck of the whole station", parts);
        const float light = 376 - 16 - K::stateLightWidth(g, 1.0f, L"Complete");
        const bool heads = wide.content == 43 && sameBox(wide.band, 10, 10, 376, 32) && wide.info.Width == 12 &&
                           wide.room.X > wide.info.GetRight() && std::fabs(wide.room.GetRight() - (10 + light - 12)) < 0.02f &&
                           narrow.info.GetRight() <= 10 + 190 - 16 - K::stateLightWidth(g, 1.0f, L"Complete") - 11.9f;
        allPassed &= check(ok && heads, std::string("Cockpit kit: words too long for their room end in an ellipsis inside it, a "
                                                    "head's before what stands at its right") +
                                            (ok ? "" : " (cut)") + (heads ? "" : " (head)"));
    }
}

}  // namespace selftest_detail
