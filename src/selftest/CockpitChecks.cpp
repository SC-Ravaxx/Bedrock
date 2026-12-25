// The self-test of the Cockpit kit (src/gui/Cockpit.h): its icons, its words in capitals, the numbers its elements
// are laid out by, its colours in every colour set, and what it draws against the places it gives back.
#include "SelfTestSupport.h"
#include "../gui/Cockpit.h"

namespace selftest_detail {

namespace {

namespace K = SCMiner::cockpit;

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

}  // namespace selftest_detail
