// The Cockpit kit's icons and Discord's mark (Cockpit.h). The icons are kept as the approved drawings have them:
// SVG path data, circles and rounded boxes on a grid of 16. readSvgPath makes lines and Bezier curves of the data.
#include "Cockpit.h"

#include <cmath>
#include <cstddef>
#include <iterator>

namespace SCMiner {
namespace cockpit {

namespace {

constexpr double PI = 3.14159265358979323846;

struct Circle { float x, y, r; };
struct Box { float x, y, w, h, r; };   // rounded by r
struct Drawing {
    const char* name;
    const char* path;       // SVG path data
    Circle circles[3];      // r 0: none
    Box box;                // w 0: none
};

// kit: ICONS - copied as they are, in the order of the names (Icon, Cockpit.h)
constexpr Drawing DRAWINGS[] = {
    {"bag", "M3.2 5.2h9.6l-.7 8.8H3.9ZM5.8 7V4.4a2.2 2.2 0 0 1 4.4 0V7"},
    {"calendar", "M2.2 6.6h11.6M5.4 1.8v2.8M10.6 1.8v2.8", {}, {2.2f, 3.2f, 11.6f, 10.8f, 1.6f}},
    {"cart", "M1.6 2.4h2l1.7 8h7l1.7-5.8H4.2", {{6.2f, 13.3f, 1.0f}, {11.6f, 13.3f, 1.0f}}},
    {"changes", "M5 13V3M2.4 5.6L5 3l2.6 2.6M11 3v10M8.4 10.4L11 13l2.6-2.6"},
    {"chart", "M2.2 2v12h11.8M2.2 11h3.6V7.4h3.8V4.2h4"},
    {"chat", "M2.2 3h11.6v8H7.4L4.2 13.8V11h-2Z"},
    {"check", "M2.8 8.6l3.4 3.4L13.2 4.6"},
    {"clock", "M8 4.6V8l2.4 1.5", {{8.0f, 8.0f, 6.0f}}},
    {"coin", "M10 6.1Q9.4 5 8 5Q6.2 5 6.2 6.5T8 8T9.8 9.5T8 11Q6.6 11 6 9.9M8 3.8V5M8 11v1.2", {{8.0f, 8.0f, 6.2f}}},
    {"cube", "M8 1.8l5.6 3.1v6.2L8 14.2l-5.6-3.1V4.9ZM2.4 4.9L8 8l5.6-3.1M8 8v6.2"},
    {"document", "M3.6 1.8h5.8l3 3v9.4H3.6ZM9.4 1.8v3h3M5.8 8.2h4.4M5.8 11h4.4"},
    {"earned", "M8 2v8M4.8 6.8L8 10l3.2-3.2M2.6 13.6h10.8"},
    {"filter", "M2.2 3h11.6L9.6 8.2v4.4l-3.2 1.6v-6Z"},
    {"flask", "M6 2h4M6.6 2v4.4L3.1 12.4Q2.4 14 4.2 14h7.6q1.8 0 1.1-1.6L9.4 6.4V2M5 10h6"},
    {"folder", "M1.8 3.6h4.4l1.6 1.8h6.4v7.6H1.8Z"},
    {"help", "M6.1 6.3a1.9 1.9 0 1 1 2.7 1.8Q8 8.5 8 9.6M8 11.6v.1", {{8.0f, 8.0f, 6.2f}}},
    {"hourglass",
     "M3.8 2h8.4M3.8 14h8.4M4.8 2c0 3.2 3.2 4 3.2 6s-3.2 2.8-3.2 6M11.2 2c0 3.2-3.2 4-3.2 6s3.2 2.8 3.2 6"},
    {"image", "M2.4 12l3.6-3.4 2.4 2.2 2.4-2.6 3 3.2", {{5.6f, 6.4f, 1.1f}}, {1.8f, 2.8f, 12.4f, 10.4f, 1.6f}},
    {"laser", "M8.2 8h3M13.4 8h.8M12.4 5.4l1.4-1.2M12.4 10.6l1.4 1.2", {}, {1.8f, 5.2f, 6.4f, 5.6f, 1.4f}},
    {"layers", "M8 2l6 3-6 3-6-3ZM2 8.2l6 3 6-3M2 11.2l6 3 6-3"},
    {"link",
     "M6.8 9.2a2.8 2.8 0 0 0 4 0l2-2a2.8 2.8 0 0 0-4-4l-1 1M9.2 6.8a2.8 2.8 0 0 0-4 0l-2 2a2.8 2.8 0 0 0 4"
     " 4l1-1"},
    {"lock", "M5.3 7V5a2.7 2.7 0 0 1 5.4 0v2", {}, {3.2f, 7.0f, 9.6f, 7.0f, 1.4f}},
    {"minus", "M3.4 8h9.2"},
    {"move", "M1.8 8h9.6M8 4.4L11.6 8 8 11.6M14.2 3v10"},
    {"pencil", "M2.6 13.4l.8-3.2 7.4-7.4 2.4 2.4-7.4 7.4ZM9.4 4.2l2.4 2.4"},
    {"person", "M2.8 14c0-3 2.3-4.6 5.2-4.6s5.2 1.6 5.2 4.6", {{8.0f, 5.0f, 2.8f}}},
    {"pin", "M8 14.4C5.2 11.4 3.4 9 3.4 6.5a4.6 4.6 0 0 1 9.2 0C12.6 9 10.8 11.4 8 14.4Z", {{8.0f, 6.5f, 1.6f}}},
    {"plus", "M8 3.4v9.2M3.4 8h9.2"},
    {"power", "M8 2v5.6M4.8 4.1a5.6 5.6 0 1 0 6.4 0"},
    {"pulse", "M1.6 8.4h3l1.9-4.8 3 9 1.9-4.2h3"},
    {"rank", "M3.2 7.8L8 3.6l4.8 4.2M3.2 12.4L8 8.2l4.8 4.2"},
    {"resize", "M9.4 2.4h4.2v4.2M13.6 2.4L9 7M6.6 13.6H2.4V9.4M2.4 13.6L7 9"},
    {"rock", "M2.4 11.6L4 5.6 8.4 2.4l4.4 3 1 5.4-3.4 3H5.2ZM8.4 2.4L7.6 7.4 2.4 11.6M7.6 7.4l6.2 3.4"},
    {"search", "M10.4 10.4L14 14", {{7.0f, 7.0f, 4.6f}}},
    {"share", "M5.8 7.1l4.4-2.4M5.8 8.9l4.4 2.4", {{4.0f, 8.0f, 2.0f}, {12.0f, 3.8f, 2.0f}, {12.0f, 12.2f, 2.0f}}},
    {"shield", "M8 1.8l5.2 2v4.1c0 3.3-2.2 5.2-5.2 6.3-3-1.1-5.2-3-5.2-6.3V3.8Z"},
    {"ship", "M8 1.8L10 7.6l4.2 3.6v1.9L9.8 11.9 9 14.2H7l-.8-2.3-4.4 1.2v-1.9L6 7.6Z"},
    {"sort", "M2.6 4h10.8M2.6 8h7.4M2.6 12h4"},
    {"spent", "M8 10V2M4.8 5.2L8 2l3.2 3.2M2.6 13.6h10.8"},
    {"tag", "M2.2 2.2h5.6l6 6-5.6 5.6-6-6ZM5.3 5.3v.1"},
    {"target", "M8 1.4v3.4M8 11.2v3.4M1.4 8h3.4M11.2 8h3.4", {{8.0f, 8.0f, 4.6f}}},
    {"terminal", "M8 11.6V14M5 14h6M4.6 4.9l2 1.9-2 1.9M8.4 8.8h2.8", {}, {1.8f, 2.2f, 12.4f, 9.4f, 1.6f}},
    {"terrain", "M1.6 13.2L6 5.4l2.8 4.8 1.8-2.8 3.8 5.8Z"},
    {"trash", "M2.6 4.2h10.8M6 4.2V2.4h4v1.8M4 4.2l.7 9.6h6.6l.7-9.6M6.6 6.8v4.4M9.4 6.8v4.4"},
};
static_assert(std::size(DRAWINGS) == ICON_COUNT);

// A point in the reader's arithmetic
struct Spot { double x = 0, y = 0; };

// Draws figures into an Outline: lines, curves, and arcs as curves
class OutlinePen {
public:
    explicit OutlinePen(Outline& out) : out_(out) {}

    const Spot& now() const { return now_; }
    bool drawing() const { return open_; }

    void moveTo(const Spot& to) {
        now_ = start_ = to;
        open_ = false;
        figure();
    }
    void lineTo(const Spot& to) {
        figure().steps.push_back({false, point(to), point(to), point(to)});
        now_ = to;
    }
    void curveTo(const Spot& a, const Spot& b, const Spot& to) {
        figure().steps.push_back({true, point(a), point(b), point(to)});
        now_ = to;
    }
    void quadTo(const Spot& q, const Spot& to) {
        curveTo({now_.x + (q.x - now_.x) * 2 / 3, now_.y + (q.y - now_.y) * 2 / 3},
                {to.x + (q.x - to.x) * 2 / 3, to.y + (q.y - to.y) * 2 / 3}, to);
    }
    // An elliptical arc as curves of a quarter turn at most: from its two ends to its centre (SVG 1.1, F.6.5)
    void arcTo(double rx, double ry, double turned, bool large, bool sweep, const Spot& to) {
        rx = std::fabs(rx);
        ry = std::fabs(ry);
        if (rx == 0 || ry == 0) {
            lineTo(to);
            return;
        }
        const double c = std::cos(turned * PI / 180), s = std::sin(turned * PI / 180);
        const double dx = (now_.x - to.x) / 2, dy = (now_.y - to.y) / 2;
        const double x = c * dx + s * dy, y = -s * dx + c * dy;
        const double grow = std::sqrt((std::max)(1.0, x * x / (rx * rx) + y * y / (ry * ry)));   // too small to reach
        rx *= grow;
        ry *= grow;
        const double off = rx * rx * y * y + ry * ry * x * x;
        if (off == 0) return;   // it ends where it starts
        const double k = (large == sweep ? -1 : 1) * std::sqrt((std::max)(0.0, rx * rx * ry * ry - off) / off);
        const double mx = k * rx * y / ry, my = -k * ry * x / rx;
        const double cx = c * mx - s * my + (now_.x + to.x) / 2, cy = s * mx + c * my + (now_.y + to.y) / 2;
        const double first = std::atan2((y - my) / ry, (x - mx) / rx);
        double turn = std::atan2((-y - my) / ry, (-x - mx) / rx) - first;
        if (sweep && turn < 0) turn += 2 * PI;
        if (!sweep && turn > 0) turn -= 2 * PI;
        const int parts = (std::max)(1, (int)std::ceil(std::fabs(turn) / (PI / 2) - 1e-9));
        const double each = turn / parts, reach = 4.0 / 3.0 * std::tan(each / 4);
        const auto on = [&](double px, double py) {
            return Spot{cx + c * rx * px - s * ry * py, cy + s * rx * px + c * ry * py};
        };
        for (int i = 0; i < parts; i++) {
            const double a = first + i * each, b = a + each;
            curveTo(on(std::cos(a) - reach * std::sin(a), std::sin(a) + reach * std::cos(a)),
                    on(std::cos(b) + reach * std::sin(b), std::sin(b) - reach * std::cos(b)),
                    i + 1 == parts ? to : on(std::cos(b), std::sin(b)));
        }
    }
    void close() {
        figure().closed = true;
        now_ = start_;
        open_ = false;
    }

private:
    static Gdiplus::PointF point(const Spot& p) { return Gdiplus::PointF((float)p.x, (float)p.y); }
    // (after a close the pen stands at the figure's start, and what comes next begins there)
    Outline::Figure& figure() {
        if (!open_) out_.figures.push_back({point(now_), {}, false});
        open_ = true;
        return out_.figures.back();
    }

    Outline& out_;
    Spot now_, start_;
    bool open_ = false;
};

// Reads SVG path data: M L H V C S Q T A Z, absolute (capitals) and relative. A command's letter may be left out
// where it repeats; after an M it repeats as an L.
class PathReader {
public:
    PathReader(const char* data, Outline& out) : at_(data), pen_(out) {}

    bool read() {
        char command = 0;
        for (skip(); *at_; skip()) {
            const char c = *at_;
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
                if (command == 0 && c != 'M' && c != 'm') return false;   // a path starts with a move
                command = c;
                at_++;
            } else if (command == 0 || command == 'z' || command == 'Z') {
                return false;   // numbers no command asks for
            }
            if (!step(command)) return false;
            if (command == 'm') command = 'l';
            if (command == 'M') command = 'L';
        }
        return command != 0;
    }

private:
    void skip() {
        while (*at_ == ' ' || *at_ == ',') at_++;
    }
    // "-.7", "3.3", "10": a second point or a sign begins the next number
    bool number(double& value) {
        skip();
        const bool minus = *at_ == '-';
        if (minus || *at_ == '+') at_++;
        double digits = 0, unit = 1;
        bool any = false, point = false;
        for (; (*at_ >= '0' && *at_ <= '9') || (*at_ == '.' && !point); at_++) {
            if (*at_ == '.') {
                point = true;
                continue;
            }
            any = true;
            digits = digits * 10 + (*at_ - '0');
            if (point) unit *= 10;
        }
        value = (minus ? -digits : digits) / unit;
        return any;
    }
    bool flag(bool& value) {
        skip();
        if (*at_ != '0' && *at_ != '1') return false;
        value = *at_++ == '1';
        return true;
    }
    // a point, counted from `from`
    bool spot(const Spot& from, Spot& p) {
        if (!number(p.x) || !number(p.y)) return false;
        p.x += from.x;
        p.y += from.y;
        return true;
    }

    bool step(char command) {
        const bool relative = command >= 'a';
        const char what = relative ? (char)(command - 'a' + 'A') : command;
        const Spot now = pen_.now(), from = relative ? now : Spot{};
        // a smooth curve's first handle: the last one of the same kind mirrored, or none
        const Spot kept = smoothAfter_ == (what == 'S' ? 'C' : what == 'T' ? 'Q' : what) ? handle_ : now;
        const Spot mirrored{2 * now.x - kept.x, 2 * now.y - kept.y};
        smoothAfter_ = what == 'S' ? 'C' : what == 'T' ? 'Q' : what;
        Spot a, b, to = now;
        switch (what) {
            case 'M':
                if (!spot(from, to)) return false;
                pen_.moveTo(to);
                return true;
            case 'L':
                if (!spot(from, to)) return false;
                pen_.lineTo(to);
                return true;
            case 'H':
                if (!number(to.x)) return false;
                to.x += from.x;
                pen_.lineTo(to);
                return true;
            case 'V':
                if (!number(to.y)) return false;
                to.y += from.y;
                pen_.lineTo(to);
                return true;
            case 'C':
            case 'S':
                a = mirrored;
                if ((what == 'C' && !spot(from, a)) || !spot(from, b) || !spot(from, to)) return false;
                handle_ = b;
                pen_.curveTo(a, b, to);
                return true;
            case 'Q':
            case 'T':
                a = mirrored;
                if ((what == 'Q' && !spot(from, a)) || !spot(from, to)) return false;
                handle_ = a;
                pen_.quadTo(a, to);
                return true;
            case 'A': {
                double rx = 0, ry = 0, turned = 0;
                bool large = false, sweep = false;
                if (!number(rx) || !number(ry) || !number(turned) || !flag(large) || !flag(sweep) || !spot(from, to)) {
                    return false;
                }
                pen_.arcTo(rx, ry, turned, large, sweep, to);
                return true;
            }
            case 'Z':
                if (!pen_.drawing()) return false;
                pen_.close();
                return true;
            default:
                return false;
        }
    }

    const char* at_;
    OutlinePen pen_;
    Spot handle_;            // the last curve's second handle, ...
    char smoothAfter_ = 0;   // ...and its command: C or Q
};

void addCircle(const Circle& c, Outline& out) {
    OutlinePen pen(out);
    pen.moveTo({c.x - c.r, c.y});
    pen.arcTo(c.r, c.r, 0, true, true, {c.x + c.r, c.y});
    pen.arcTo(c.r, c.r, 0, true, true, {c.x - c.r, c.y});
    pen.close();
}

void addBox(const Box& b, Outline& out) {
    const double r = b.r, right = b.x + b.w, bottom = b.y + b.h;
    OutlinePen pen(out);
    pen.moveTo({b.x + r, b.y});
    pen.lineTo({right - r, b.y});
    pen.arcTo(r, r, 0, false, true, {right, b.y + r});
    pen.lineTo({right, bottom - r});
    pen.arcTo(r, r, 0, false, true, {right - r, bottom});
    pen.lineTo({b.x + r, bottom});
    pen.arcTo(r, r, 0, false, true, {b.x, bottom - r});
    pen.lineTo({b.x, b.y + r});
    pen.arcTo(r, r, 0, false, true, {b.x + r, b.y});
    pen.close();
}

bool readDrawing(const Drawing& drawing, Outline& out) {
    if (drawing.box.w > 0) addBox(drawing.box, out);
    for (const Circle& c : drawing.circles) {
        if (c.r > 0) addCircle(c, out);
    }
    return !*drawing.path || PathReader(drawing.path, out).read();
}

const Drawing* drawingOf(Icon which) {
    const int i = (int)which - 1;
    return i >= 0 && i < ICON_COUNT ? &DRAWINGS[i] : nullptr;
}

// An outline on the icons' grid in a box of `size` from x, y: the kit's line, round at its ends and corners, no fill
void drawOutline(Gdiplus::Graphics& g, float s, const Outline& outline, float x, float y, const Gdiplus::Color& colour,
                 float size) {
    const float k = size * s / ICON_GRID;
    const auto at = [&](const Gdiplus::PointF& p) { return Gdiplus::PointF(x + p.X * k, y + p.Y * k); };
    Gdiplus::GraphicsPath path;
    for (const Outline::Figure& figure : outline.figures) {
        path.StartFigure();
        Gdiplus::PointF from = at(figure.from);
        for (const Outline::Step& step : figure.steps) {
            const Gdiplus::PointF a = at(step.a), b = at(step.b), to = at(step.to);
            if (step.curve) path.AddBezier(from.X, from.Y, a.X, a.Y, b.X, b.Y, to.X, to.Y);
            else path.AddLine(from.X, from.Y, to.X, to.Y);
            from = to;
        }
        if (figure.closed) path.CloseFigure();
    }
    Gdiplus::Pen pen(colour, ICON_PEN * s);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawPath(&pen, &path);
}

// Discord's mark (simple-icons, CC0) in its square of 24: the face's outline, the two eyes ellipses cut out of it
constexpr float DISCORD_FACE[] = {
    20.32f, 4.37f, 17.92f, 3.45f, 15.42f, 2.85f, 15.36f, 2.88f, 15.19f, 3.19f, 14.75f, 4.14f, 13.36f, 3.99f, 11.99f,
    3.93f, 10.62f, 3.99f, 9.26f, 4.14f, 8.80f, 3.19f, 8.64f, 2.89f, 8.57f, 2.85f, 6.07f, 3.45f, 3.67f, 4.37f, 2.67f,
    5.98f, 1.86f, 7.55f, 1.21f, 9.11f, 0.63f, 10.98f, 0.29f, 12.53f, 0.06f, 14.38f, 0.00f, 16.22f, 0.11f, 18.09f,
    1.35f, 18.95f, 2.87f, 19.82f, 4.36f, 20.51f, 6.15f, 21.15f, 6.21f, 21.12f, 6.77f, 20.29f, 7.44f, 19.09f, 7.40f,
    19.02f, 6.44f, 18.61f, 5.51f, 18.12f, 5.50f, 18.00f, 5.92f, 17.69f, 7.53f, 18.31f, 9.12f, 18.74f, 10.40f, 18.95f,
    12.01f, 19.04f, 13.62f, 18.95f, 14.89f, 18.74f, 16.47f, 18.31f, 18.08f, 17.69f, 18.48f, 18.00f, 18.48f, 18.12f,
    17.55f, 18.61f, 16.58f, 19.02f, 16.55f, 19.08f, 17.22f, 20.29f, 17.78f, 21.11f, 17.84f, 21.15f, 19.34f, 20.63f,
    20.53f, 20.11f, 22.03f, 19.32f, 23.25f, 18.55f, 23.89f, 18.08f, 23.97f, 17.01f, 24.00f, 15.98f, 23.96f, 14.63f,
    23.83f, 13.32f, 23.62f, 12.03f, 23.15f, 10.17f, 22.85f, 9.26f, 22.38f, 8.07f, 21.38f, 6.06f
};
constexpr float DISCORD_GRID = 24.0f;
constexpr float DISCORD_EYE_W = 4.314f, DISCORD_EYE_H = 4.838f, DISCORD_EYE_Y = 10.493f;
constexpr float DISCORD_EYES_X[] = {5.863f, 13.838f};

}  // namespace

bool readSvgPath(const char* data, Outline& out) { return PathReader(data, out).read(); }

const char* iconName(Icon which) {
    const Drawing* drawing = drawingOf(which);
    return drawing ? drawing->name : which == Icon::Discord ? "discord" : "";
}

bool readIcon(Icon which, Outline& out) {
    const Drawing* drawing = drawingOf(which);
    return drawing && readDrawing(*drawing, out);
}

void icon(Gdiplus::Graphics& g, float s, Icon which, float x, float y, const Gdiplus::Color& colour, float size) {
    if (which == Icon::Discord) {
        // filled, so it stands a little larger than a drawn one in the same box
        const float more = size * s / ICON_SIZE;
        discordMark(g, x - more, y - more, size * s + 2 * more, colour);
        return;
    }
    // each read once, at the first icon drawn
    static const std::vector<Outline> outlines = [] {
        std::vector<Outline> all(ICON_COUNT);
        for (int i = 0; i < ICON_COUNT; i++) readDrawing(DRAWINGS[i], all[(size_t)i]);
        return all;
    }();
    if (drawingOf(which)) drawOutline(g, s, outlines[(size_t)which - 1], x, y, colour, size);
}

void pathIcon(Gdiplus::Graphics& g, float s, const char* path, float x, float y, const Gdiplus::Color& colour,
              float size) {
    Outline outline;
    if (readSvgPath(path, outline)) drawOutline(g, s, outline, x, y, colour, size);
}

void discordMark(Gdiplus::Graphics& g, float x, float y, float size, const Gdiplus::Color& ink) {
    const float k = size / DISCORD_GRID;
    Gdiplus::GraphicsPath mark;   // (alternate filling: the eyes are holes)
    const size_t points = std::size(DISCORD_FACE) / 2;
    for (size_t i = 0; i + 1 < points; i++) {
        mark.AddLine(x + DISCORD_FACE[2 * i] * k, y + DISCORD_FACE[2 * i + 1] * k, x + DISCORD_FACE[2 * i + 2] * k,
                     y + DISCORD_FACE[2 * i + 3] * k);
    }
    mark.CloseFigure();
    for (float eyeX : DISCORD_EYES_X) {
        mark.AddEllipse(x + eyeX * k, y + DISCORD_EYE_Y * k, DISCORD_EYE_W * k, DISCORD_EYE_H * k);
    }
    Gdiplus::SolidBrush brush(ink);
    g.FillPath(&brush, &mark);
}

}  // namespace cockpit
}  // namespace SCMiner
