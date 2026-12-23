// The FABRICATION KIOSK read off the screen - see FabricatorKiosk.h.
#include "FabricatorKiosk.h"

#include "BlueprintLibrary.h"
#include "CraftingData.h"
#include "DevSwitch.h"
#include "TextLineReader.h"
#include "TextTools.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <utility>

namespace SCMiner {

namespace {

bool tracing() {
    static const bool on = DEV_ENV("SCMINER_FABRICATOR_TRACE") != nullptr;
    return on;
}

// The picture in three channels: a BGRA one turned, a BGR one as it is
cv::Mat bgrOf(const cv::Mat& input) {
    if (input.channels() != 4) return input;
    cv::Mat bgr;
    cv::cvtColor(input, bgr, cv::COLOR_BGRA2BGR);
    return bgr;
}

// The middle of values (the upper one of an even count); `v` not empty
template <class T>
T middleOf(std::vector<T>& v) {
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return v[v.size() / 2];
}

// --------------------------------------------------------------------------
// Colours
// --------------------------------------------------------------------------

// The kiosk's teal: the tooltip's box (RGB 1,58,54 on the PTU's tone-mapped
// pictures, 13,67,66 on LIVE's SDR ones), the sections' bars (0,49,46 and
// 3,50,49) and the Owned chip while it is on. Green and blue stand 45-57 over
// red there, the list's ground (22,35,31 and 20,40,38) 13-20 - but a tile's
// ground in the PTU's light up to 39 (4,43,39 round the helmet), where a
// tooltip over it has to stand apart. Levels of the kiosk's light at 17:22:
// a kiosk in another light is brought to it first (kioskInLight); its bars
// are found by how they stand out of their ground (tealOverGround).
constexpr int TEAL_BAR = 30;       // green over red at a section's bar's level
constexpr int TEAL_TOOLTIP = 42;   // ...and for a tooltip's box
cv::Mat tealOf(const cv::Mat& bgr, int greenOverRedMin) {
    std::vector<cv::Mat> ch;
    cv::split(bgr, ch);
    cv::Mat greenOverRed, blueOverRed;
    cv::subtract(ch[1], ch[2], greenOverRed);
    cv::subtract(ch[0], ch[2], blueOverRed);
    return (greenOverRed >= greenOverRedMin) & (blueOverRed >= greenOverRedMin - 5);
}

// The least of a picture's three channels at each pixel
cv::Mat leastChannel(const cv::Mat& bgr) {
    std::vector<cv::Mat> ch;
    cv::split(bgr, ch);
    return cv::min(cv::min(ch[0], ch[1]), ch[2]);
}

// ...and the lettering on the teal, near white (175,221,225 and brighter)
cv::Mat paleOf(const cv::Mat& bgr) {
    return leastChannel(bgr) >= 140;
}

// Where lettering stands out of a patch: its middle is the ground, its
// brightest few pixels the lettering, and ink what stands more than nine
// twentieths of the way up from one to the other; 256 for a patch with no
// lettering in it
int letterLevel(const cv::Mat& grey) {
    int hist[256] = {0};
    for (int y = 0; y < grey.rows; y++) {
        const uchar* row = grey.ptr<uchar>(y);
        for (int x = 0; x < grey.cols; x++) hist[row[x]]++;
    }
    const long total = static_cast<long>(grey.total());
    int ground = 0;
    long seen = 0;
    for (int v = 0; v < 256; v++) {
        seen += hist[v];
        if (seen * 2 <= total) ground = v + 1;
    }
    const long few = std::clamp(total / 200, 6L, 400L);
    int letters = 255;
    for (long brighter = 0; letters > 0; letters--) {
        brighter += hist[letters];
        if (brighter >= few) break;
    }
    if (letters - ground < 40) return 256;
    return ground + (letters - ground) * 9 / 20;
}

// --------------------------------------------------------------------------
// Solid teal shapes
// --------------------------------------------------------------------------

// The largest rectangle wholly inside a mask, by the heights of its columns'
// runs row by row (the histogram's largest rectangle, once a row)
cv::Rect largestRectangle(const cv::Mat& mask) {
    std::vector<int> height(mask.cols, 0), stack;
    cv::Rect best;
    long bestArea = 0;
    for (int y = 0; y < mask.rows; y++) {
        const uchar* row = mask.ptr<uchar>(y);
        for (int x = 0; x < mask.cols; x++) height[x] = row[x] ? height[x] + 1 : 0;
        stack.clear();
        for (int x = 0; x <= mask.cols; x++) {
            const int here = x < mask.cols ? height[x] : 0;
            while (!stack.empty() && height[stack.back()] >= here) {
                const int h = height[stack.back()];
                stack.pop_back();
                const int left = stack.empty() ? 0 : stack.back() + 1;
                const long area = static_cast<long>(h) * (x - left);
                if (area > bestArea) {
                    bestArea = area;
                    best = cv::Rect(left, y - h + 1, x - left, h);
                }
            }
            stack.push_back(x);
        }
    }
    return best;
}

struct Solid {
    cv::Rect rect;   // in the picture
    double fill = 0;
};

// A rectangle grown while the next column (along) or row (across) is filled
// over most of it: the largest rectangle in a bar trades a little of its
// length for a row more where the bar's ends are a pixel lower, the one in a
// tooltip a few rows where a rendering's light lies over its edge. A
// tooltip's box only grows across - beside it a tile's rendering can be as
// high as the box.
cv::Rect grown(const cv::Rect& r, const cv::Mat& whole, bool along) {
    cv::Rect g = r;
    auto column = [&](int x) {
        return x >= 0 && x < whole.cols && cv::countNonZero(whole(cv::Rect(x, g.y, 1, g.height))) >= 0.8 * g.height;
    };
    auto row = [&](int y) {
        return y >= 0 && y < whole.rows && cv::countNonZero(whole(cv::Rect(g.x, y, g.width, 1))) >= 0.8 * g.width;
    };
    if (along) {
        while (column(g.x - 1)) {
            g.x--;
            g.width++;
        }
        while (column(g.x + g.width)) g.width++;
    } else {
        while (row(g.y - 1)) {
            g.y--;
            g.height++;
        }
        while (row(g.y + g.height)) g.height++;
    }
    return g;
}

// A box grown along to the width it is known to have, while the next column
// is filled over half its height: the pointer's arrow over a tooltip's corner
// costs the largest rectangle the columns under it, the first letter with
// them (Demeco's D on the Greycat MFC, 331 of 353 wide)
cv::Rect grownTo(const cv::Rect& r, const cv::Mat& whole, int wide) {
    cv::Rect g = r;
    auto column = [&](int x) {
        return x >= 0 && x < whole.cols && cv::countNonZero(whole(cv::Rect(x, g.y, 1, g.height))) >= 0.5 * g.height;
    };
    while (g.width < wide && column(g.x - 1)) {
        g.x--;
        g.width++;
    }
    while (g.width < wide && column(g.x + g.width)) g.width++;
    return g;
}

// A measure of the picture standing out of what lies above and below it:
// half as much again as the ground a vertical opening `tallest` high leaves
// there (a band thinner than that is taken away), and 4 at least
constexpr int TEAL_OVER_GROUND_LEAST = 4;
cv::Mat standsOutOfGround(const cv::Mat& measure, int tallest) {
    // the ground worked out at half the size: as good for a level, a quarter
    // of the work
    cv::Mat half, ground;
    cv::resize(measure, half, cv::Size(), 0.5, 0.5, cv::INTER_AREA);
    cv::morphologyEx(half, half, cv::MORPH_OPEN,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, (tallest / 2) | 1)));
    cv::resize(half, ground, measure.size(), 0, 0, cv::INTER_LINEAR);
    cv::Mat twice, ground3;
    measure.convertTo(twice, CV_16S, 2.0);
    ground.convertTo(ground3, CV_16S, 3.0, 2.0);
    return (twice >= ground3) & (measure >= TEAL_OVER_GROUND_LEAST);
}

// Teal standing out of what lies above and below it, whatever the picture's
// light (standsOutOfGround): green and blue over red. The kiosk's bar is 21
// over a ground of 9 in the dark room of the 22:54 snapshots, 46 over 23 on
// the 17:22 ones - an absolute level finds it on the one and not the other.
cv::Mat tealOverGround(const cv::Mat& bgr, int tallest) {
    std::vector<cv::Mat> ch;
    cv::split(bgr, ch);
    cv::Mat teal;
    cv::subtract(cv::min(ch[0], ch[1]), ch[2], teal);
    return standsOutOfGround(teal, tallest);
}

// A shape's mask with its holes filled: its outline drawn filled, closed by
// `close` pixels
cv::Mat filledOutline(const cv::Mat& own, int close) {
    std::vector<std::vector<cv::Point>> outline;
    cv::findContours(own.clone(), outline, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
    cv::Mat whole = cv::Mat::zeros(own.size(), CV_8U);
    cv::drawContours(whole, outline, -1, cv::Scalar(255), cv::FILLED);
    cv::morphologyEx(whole, whole, cv::MORPH_CLOSE, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(close, close)));
    return whole;
}

// The solid teal shapes of a part of the picture, lettering counted in, each
// as the largest rectangle it holds. An opening first takes away what is a
// few pixels thin - tiles' edges, frames. Teal is green and blue `teal` over
// red; where `teal` is 0, `also` alone - a mask as large as the area. `wide`:
// the width each is grown to (grownTo), 0 for none.
std::vector<Solid> solidShapes(const cv::Mat& bgr, const cv::Rect& area, int teal, int open, int minW, int minH,
                               bool along = false, const cv::Mat& also = cv::Mat(), int wide = 0) {
    std::vector<Solid> found;
    if (area.width < minW || area.height < minH) return found;
    cv::Mat mask = paleOf(bgr(area));
    if (teal > 0) mask |= tealOf(bgr(area), teal);
    if (!also.empty() && also.size() == mask.size()) mask |= also;
    cv::morphologyEx(mask, mask, cv::MORPH_OPEN, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(open, open)));
    cv::Mat labels, stats, centroids;
    const int n = cv::connectedComponentsWithStats(mask, labels, stats, centroids, 8, CV_32S);
    for (int i = 1; i < n; i++) {
        const cv::Rect bbox(stats.at<int>(i, cv::CC_STAT_LEFT), stats.at<int>(i, cv::CC_STAT_TOP),
                            stats.at<int>(i, cv::CC_STAT_WIDTH), stats.at<int>(i, cv::CC_STAT_HEIGHT));
        if (bbox.width < minW || bbox.height < minH) continue;
        // its holes filled: the lettering's anti-aliased edges and a
        // rendering's light through a tooltip are neither teal nor pale
        const cv::Mat own = labels(bbox) == i;
        cv::Mat whole = filledOutline(own, open);
        // the largest rectangle in it: what hangs on to the box - the pointer
        // at its corner, a tile's rendering beside it - falls away
        const cv::Rect core = grownTo(grown(largestRectangle(whole), whole, along), whole, wide);
        if (core.width < minW || core.height < minH) continue;
        Solid s;
        s.fill = cv::countNonZero(own(core)) / static_cast<double>(core.area());
        s.rect = core + bbox.tl() + area.tl();
        found.push_back(s);
    }
    return found;
}

// --------------------------------------------------------------------------
// The tooltip
// --------------------------------------------------------------------------

// The tooltip's box is as wide as the game makes it - 351 to 364 pixels on
// the kiosks of the pictures, 1440 lines high, whatever its name - and a line
// higher for each line of its name: 0.126 to 0.132 of its width for one line,
// 0.206 to 0.215 for two. So the lines a box holds follow from its shape.
constexpr double BOX_MARGINS = 0.045;   // of the width: above and below the lines
constexpr double BOX_LINE = 0.08;       // of the width: one line more
int linesForBox(const cv::Rect& box) {
    return static_cast<int>(std::lround((box.height / static_cast<double>(box.width) - BOX_MARGINS) / BOX_LINE));
}

// The game sets a tooltip right below the pointer, its top left corner 17-19
// pixels on in both ways from the pointer's tip where the box is 358 wide.
// Near the screen's edge it may turn, so every corner counts, the pointer
// outside the box at it: how far, in box widths; large for none.
double cornerGap(const cv::Rect& box, const cv::Point& p) {
    const double w = box.width;
    double best = 1e9;
    for (int right = 0; right < 2; right++) {
        for (int below = 0; below < 2; below++) {
            const double cx = right ? box.x + box.width : box.x;
            const double cy = below ? box.y + box.height : box.y;
            // how far the box lies away from the pointer at this corner
            const double dx = right ? p.x - cx : cx - p.x;
            const double dy = below ? p.y - cy : cy - p.y;
            if (dx < -0.05 * w || dy < -0.05 * w) continue;
            best = (std::min)(best, std::hypot((std::max)(0.0, dx), (std::max)(0.0, dy)) / w);
        }
    }
    return best;
}
constexpr double MAX_CORNER_GAP = 0.2;

// The lines of lettering in a tooltip's box, top to bottom, each as the box
// of its ink in the picture: the runs of rows with ink where they come to the
// lines the box has room for, else the box cut into that many bands - a
// rendering's light through the box can join two lines (BR-2's drum) - each
// band's ink. Empty where a band has none.
std::vector<cv::Rect> inkLines(const cv::Mat& bgr, const cv::Rect& box, int expected) {
    std::vector<cv::Rect> lines;
    // inside the border; the lettering keeps 0.04 of the width off the sides,
    // where a rendering's light can come through the box (BR-2's drum)
    const int edge = (std::max)(2, static_cast<int>(std::lround(box.width * 0.012)));
    const int side = (std::max)(3, static_cast<int>(std::lround(box.width * 0.025)));
    const cv::Rect inner =
        cv::Rect(box.x + side, box.y + edge, box.width - 2 * side, box.height - 2 * edge) & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (inner.width < 8 || inner.height < 8 || expected < 1) return lines;
    // the least of the three channels: the box's teal has next to no red, the
    // lettering is near white, a rendering's orange light through the box has
    // next to no blue
    const cv::Mat least = leastChannel(bgr(inner));
    const int level = letterLevel(least);
    if (level > 255) return lines;
    const cv::Mat ink = least >= level;
    auto inkOf = [&](int top, int end) {
        std::vector<cv::Point> points;
        cv::findNonZero(ink.rowRange(top, end), points);
        if (points.empty()) return cv::Rect();
        const cv::Rect r = cv::boundingRect(points);
        return cv::Rect(inner.x + r.x, inner.y + top, r.width, end - top);
    };
    const int minRun = (std::max)(4, static_cast<int>(std::lround(box.width * 0.025)));
    int start = -1, gap = 0;
    for (int y = 0; y <= ink.rows; y++) {
        const bool lit = y < ink.rows && cv::countNonZero(ink.row(y)) >= 2;
        if (lit) {
            if (start < 0) start = y;
            gap = 0;
            continue;
        }
        if (start < 0) continue;
        // one dark row inside a line (between a letter and its dot) is the line's
        if (y < ink.rows && ++gap <= 1) continue;
        const int end = y - gap + (y < ink.rows ? 1 : 0);   // one past the line's last lit row
        if (end - start >= minRun) {
            const cv::Rect r = inkOf(start, end);
            if (r.area() > 0) lines.push_back(r);
        }
        start = -1;
        gap = 0;
    }
    if (static_cast<int>(lines.size()) == expected) return lines;
    // the bands: the box's margins are a little over a quarter of a line each
    lines.clear();
    const double margin = box.width * 0.0225 - edge;
    const double band = (inner.height - 2 * margin) / expected;
    for (int i = 0; i < expected; i++) {
        const int top = std::clamp(static_cast<int>(std::lround(margin + i * band)), 0, inner.height - 1);
        const int end = std::clamp(static_cast<int>(std::lround(margin + (i + 1) * band)), top + 1, inner.height);
        lines.push_back(inkOf(top, end));
    }
    return lines;
}

// How far a piece's crop may reach, -1 for no bound: inside the box's
// border, half way to the next line, the middle of the gap to the next word
// read apart
struct Room {
    int left = -1, right = -1, top = -1, bottom = -1;
};

// A line or a group of its words read as one piece, with room round its ink
std::string readPiece(const cv::Mat& bgr, const cv::Rect& ink, double roomX, double roomY, TextLineReader& reader,
                      const char* what, double* least = nullptr, const Room& room = Room(),
                      std::vector<KioskPiece>* pieces = nullptr) {
    const int h = ink.height;
    const int rx = (std::max)(3, static_cast<int>(std::lround(h * roomX)));
    const int ry = (std::max)(2, static_cast<int>(std::lround(h * roomY)));
    const int x0 = room.left >= 0 ? (std::max)(ink.x - rx, room.left) : ink.x - rx;
    const int x1 = room.right >= 0 ? (std::min)(ink.x + ink.width + rx, room.right) : ink.x + ink.width + rx;
    const int y0 = room.top >= 0 ? (std::max)(ink.y - ry, room.top) : ink.y - ry;
    const int y1 = room.bottom >= 0 ? (std::min)(ink.y + ink.height + ry, room.bottom) : ink.y + ink.height + ry;
    const cv::Rect where = cv::Rect(x0, y0, x1 - x0, y1 - y0) & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (where.width < 4 || where.height < 4) return "";
    const TextLineReader::Line line = reader.read(bgr(where));
    if (pieces) pieces->push_back({where, 0, line.text});
    if (least) *least = (std::min)(*least, line.least);
    if (tracing()) {
        std::printf("      %s at %d,%d %dx%d: '%s' mean %.2f least %.2f\n", what, where.x, where.y, where.width,
                    where.height, line.text.c_str(), line.mean, line.least);
    }
    return TextTools::trimmedLine(line.text);
}

// The words of a line: its ink cut where a gap of a fifth of the line's
// height or more stands between letters (a word's space is a quarter)
std::vector<cv::Rect> wordsOf(const cv::Mat& bgr, const cv::Rect& lineInk) {
    std::vector<cv::Rect> words;
    const cv::Mat least = leastChannel(bgr(lineInk));
    const int level = letterLevel(least);
    if (level > 255) return {lineInk};
    const cv::Mat ink = least >= level;
    const int space = (std::max)(3, lineInk.height / 5);
    int start = -1, dark = 0;
    for (int x = 0; x <= ink.cols; x++) {
        const bool lit = x < ink.cols && cv::countNonZero(ink.col(x)) > 0;
        if (lit) {
            if (start < 0) start = x;
            dark = 0;
            continue;
        }
        if (start < 0) continue;
        if (x < ink.cols && ++dark < space) continue;
        const int end = x < ink.cols ? x - dark + 1 : x - dark;
        words.push_back(cv::Rect(lineInk.x + start, lineInk.y, end - start, lineInk.height));
        start = -1;
        dark = 0;
    }
    if (words.empty()) words.push_back(lineInk);
    return words;
}

// The second reading of a line: its words in groups no wider than the
// reader's line holds without squeezing them (it brings every line to 48
// pixels high and at most 320 wide), each group read on its own. A line is
// cut at its widest gap, then each part again where it is still too wide; a
// line short enough is read whole with more room round it.
void readGroups(const cv::Mat& bgr, const std::vector<cv::Rect>& words, size_t from, size_t to, double most,
                TextLineReader& reader, double* least, const Room& line, std::string& text,
                std::vector<KioskPiece>* pieces = nullptr) {
    cv::Rect group = words[from];
    for (size_t i = from + 1; i < to; i++) group |= words[i];
    if (group.width <= most || to - from == 1) {
        Room room = line;
        if (from > 0) room.left = (words[from - 1].x + words[from - 1].width + words[from].x) / 2;
        if (to < words.size()) room.right = (words[to - 1].x + words[to - 1].width + words[to].x) / 2;
        const std::string piece = readPiece(bgr, group, 1.2, 0.6, reader, "words", least, room, pieces);
        if (!piece.empty()) {
            if (!text.empty()) text += ' ';
            text += piece;
        }
        return;
    }
    size_t cut = from + 1;
    double widest = -1e9;
    const double middle = group.x + group.width / 2.0;
    for (size_t i = from + 1; i < to; i++) {
        const int gap = words[i].x - (words[i - 1].x + words[i - 1].width);
        // the widest gap, the one nearer the middle where two are alike
        const double score = gap - std::abs(words[i].x - middle) / (4.0 * group.height);
        if (score > widest) {
            widest = score;
            cut = i;
        }
    }
    readGroups(bgr, words, from, cut, most, reader, least, line, text, pieces);
    readGroups(bgr, words, cut, to, most, reader, least, line, text, pieces);
}

std::string readByWords(const cv::Mat& bgr, const cv::Rect& lineInk, TextLineReader& reader, double* least,
                        const Room& line, std::vector<KioskPiece>* pieces = nullptr) {
    const std::vector<cv::Rect> words = wordsOf(bgr, lineInk);
    std::string text;
    readGroups(bgr, words, 0, words.size(), lineInk.height * 6.5, reader, least, line, text, pieces);
    return text;
}

// --------------------------------------------------------------------------
// Names
// --------------------------------------------------------------------------

// Characters the line reader takes for one another, folded together: O and
// 0, l, I and 1, S and 5, B and 8 (after normalise, which keeps letters and
// digits in lower case) - and no spaces: the reader drops one now and then
// ("S-38Pistol") or puts one in ("TrueDef- Pro Core")
std::string folded(const std::string& s) {
    std::string out;
    for (char c : s) {
        switch (c) {
            case ' ': continue;
            case '0': c = 'o'; break;
            case '1': case 'i': c = 'l'; break;
            case '5': c = 's'; break;
            case '8': c = 'b'; break;
            default: break;
        }
        out += c;
    }
    return out;
}

// Every blueprint's name as it is compared: normalised and folded, with the
// first row of each (two rows may share a name) and whether two different
// names fold to it
struct NameIndex {
    std::map<std::string, int> first;
    std::map<std::string, bool> mixed;
    std::vector<std::string> forms;
};

const NameIndex& nameIndex() {
    static const NameIndex index = [] {
        NameIndex built;
        for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
            const std::string form = folded(BlueprintLibrary::normalise(CRAFT_BLUEPRINTS[b].name));
            if (form.empty()) continue;
            const auto [at, fresh] = built.first.emplace(form, b);
            if (fresh) {
                built.forms.push_back(form);
                built.mixed[form] = false;
            } else if (std::string(CRAFT_BLUEPRINTS[at->second].name) != CRAFT_BLUEPRINTS[b].name) {
                built.mixed[form] = true;
            }
        }
        return built;
    }();
    return index;
}

// Whether another name lies within `most` letters of a form
bool nameNear(const std::string& form, int most) {
    for (const std::string& other : nameIndex().forms) {
        if (other == form) continue;
        if (std::abs(static_cast<int>(other.size()) - static_cast<int>(form.size())) > most) continue;
        if (TextTools::editDistance(form, other) <= most) return true;
    }
    return false;
}

// The rows of the names a letter away from a form, each name once
std::vector<int> namesNear(const std::string& form) {
    static const std::vector<std::pair<std::string, int>> rows = [] {
        std::vector<std::pair<std::string, int>> all;
        std::map<std::string, bool> seen;
        for (int b = 0; b < CRAFT_BLUEPRINT_COUNT; b++) {
            if (seen.emplace(CRAFT_BLUEPRINTS[b].name, true).second) {
                all.emplace_back(folded(BlueprintLibrary::normalise(CRAFT_BLUEPRINTS[b].name)), b);
            }
        }
        return all;
    }();
    std::vector<int> found;
    for (const auto& [other, row] : rows) {
        if (other == form || std::abs(static_cast<int>(other.size()) - static_cast<int>(form.size())) > 1) continue;
        if (TextTools::editDistance(form, other) == 1) found.push_back(row);
    }
    return found;
}

// Every letter a capital, three or more: a heading, never a tooltip's name
bool inCapitals(const std::string& text) {
    int letters = 0;
    for (unsigned char c : text) {
        if (c >= 'a' && c <= 'z') return false;
        if (c >= 'A' && c <= 'Z') letters++;
    }
    return letters >= 3;
}

// A ship part's tag at the end of its name - "(Ind/2/B)": class, size, grade
// - taken off the text; whether it agrees with the blueprint's size and grade
// is said where there is one. "" where there is no tag.
std::string tagOff(std::string& text) {
    const size_t close = text.find_last_not_of(' ');
    if (close == std::string::npos || text[close] != ')') return "";
    const size_t open = text.rfind('(', close);
    if (open == std::string::npos) return "";
    const std::string tag = text.substr(open + 1, close - open - 1);
    if (tag.find('/') == std::string::npos) return "";
    text.erase(open);
    return tag;
}

bool tagAgrees(const std::string& tag, int blueprint) {
    const CraftBlueprint& b = CRAFT_BLUEPRINTS[blueprint];
    std::vector<std::string> parts;
    size_t start = 0;
    for (size_t at; (at = tag.find('/', start)) != std::string::npos; start = at + 1) parts.push_back(tag.substr(start, at - start));
    parts.push_back(tag.substr(start));
    if (parts.size() != 3) return false;
    const std::string size = TextTools::trimmedLine(parts[1]), grade = TextTools::trimmedLine(parts[2]);
    if (size.size() != 1 || grade.size() != 1) return false;
    const bool sizeOk = b.size < 0 || (size[0] >= '0' && size[0] <= '9' && size[0] - '0' == b.size);
    const bool gradeOk = b.grade == 0 || std::toupper(static_cast<unsigned char>(grade[0])) == b.grade;
    return sizeOk && gradeOk;
}

}  // namespace

// --------------------------------------------------------------------------
// The name
// --------------------------------------------------------------------------

KioskName kioskNameOf(const std::vector<std::string>& lines) {
    KioskName out;
    std::string joined;
    for (const std::string& line : lines) {
        if (line.empty()) continue;
        if (!joined.empty()) joined += ' ';
        joined += line;
    }
    const std::string tag = tagOff(joined);
    const std::string form = folded(BlueprintLibrary::normalise(joined));
    if (form.size() < 3) {
        out.why = "nothing read";
        return out;
    }
    const NameIndex& index = nameIndex();
    if (const auto at = index.first.find(form); at != index.first.end()) {
        if (index.mixed.at(form)) {
            out.why = "two names read alike";
            return out;
        }
        out.blueprint = at->second;
        out.certainty = KioskCertainty::Sure;
        out.why = "whole name";
        if (nameNear(form, 1)) {
            out.certainty = KioskCertainty::Likely;
            out.why = "whole name, another a letter away";
            // ...weighed on the picture where the rest would make it sure
            if (!inCapitals(joined) && (tag.empty() || tagAgrees(tag, out.blueprint))) out.aLetterAway = namesNear(form);
        } else if (inCapitals(joined)) {
            out.certainty = KioskCertainty::Likely;
            out.why = "whole name in capitals";
        } else if (!tag.empty() && !tagAgrees(tag, out.blueprint)) {
            out.certainty = KioskCertainty::Likely;
            out.why = "whole name, its tag off";
        }
        return out;
    }
    // The nearest name, a letter or two off and clearly nearer than any other
    if (form.size() < 6) {
        out.why = "too short to be near";
        return out;
    }
    int best = 1 << 20, second = 1 << 20;
    const std::string* bestForm = nullptr;
    for (const std::string& other : index.forms) {
        const int most = (std::max)(1, static_cast<int>(std::lround(other.size() * 0.15)));
        if (std::abs(static_cast<int>(other.size()) - static_cast<int>(form.size())) > most + 1) continue;
        const int d = TextTools::editDistance(form, other);
        if (d < best) {
            second = best;
            best = d;
            bestForm = &other;
        } else if (d < second) {
            second = d;
        }
    }
    if (!bestForm) {
        out.why = "no name near";
        return out;
    }
    const int most = (std::max)(1, static_cast<int>(std::lround(bestForm->size() * 0.15)));
    if (best > most) {
        out.why = "no name near";
        return out;
    }
    if (second - best < 2 || index.mixed.at(*bestForm)) {
        out.why = "two names near";
        return out;
    }
    out.blueprint = index.first.at(*bestForm);
    out.certainty = KioskCertainty::Likely;
    out.why = std::to_string(best) + (best == 1 ? " letter off" : " letters off");
    return out;
}

bool parseKioskPage(const std::string& raw, int& page, int& pages) {
    std::string t;
    for (size_t i = 0; i < raw.size(); i++) {
        char c = raw[i];
        // the reader's alphabet has a full-width solidus as well
        if (raw.compare(i, 3, "\xEF\xBC\x8F") == 0) {
            c = '/';
            i += 2;
        }
        if (c == 'O' || c == 'o') c = '0';
        else if (c == 'l' || c == 'I' || c == '|' || c == 'i') c = '1';
        if (c != ' ') t += c;
    }
    // a stray mark at either end - the box's edge read as a stop or a bar
    while (!t.empty() && (t.front() == '.' || t.front() == ',' || t.front() == '[' || t.front() == '(')) t.erase(0, 1);
    while (!t.empty() && (t.back() == '.' || t.back() == ',' || t.back() == ']' || t.back() == ')')) t.pop_back();
    const size_t slash = t.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= t.size() || slash > 3 || t.size() - slash - 1 > 3)
        return false;
    for (size_t i = 0; i < t.size(); i++) {
        if (i != slash && (t[i] < '0' || t[i] > '9')) return false;
    }
    const int a = std::stoi(t.substr(0, slash)), b = std::stoi(t.substr(slash + 1));
    if (a < 1 || b < a) return false;
    page = a;
    pages = b;
    return true;
}

// --------------------------------------------------------------------------
// Names a letter apart
// --------------------------------------------------------------------------

namespace {

bool letterOrFigure(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// A letter or figure as names are compared: lower case, folded
char foldedOne(char c) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return folded(std::string(1, c))[0];
}

// How much less likely, in ln P, the line reader has to find every name a
// letter away than the name it read whole, in both readings, for that name to
// be sure. Measured on the kiosk's pictures (fabricator_1129/round3): where it
// read a letter as another - on shrunk, blurred, JPEG-damaged and noisy
// tooltips, 82 times - what it read was at most 6.2 more likely than the
// truth, so 10 leaves 3.8 of room. A true letter against any other on
// the 14 tooltips was at least 4.3 more likely (l against f), for half the
// pairs of letters 16 and more: names seen clearly still come out sure.
constexpr double NEIGHBOUR_MARGIN = 10.0;

// The letters and figures the kiosk's tooltips have shown, as the names write
// them, where the line reader keeps each apart from the others the names set
// against it: those of the 14 pictures the margin was measured on (PTU 5.0
// and LIVE 4.10, 29 November 2026), and X - ORC-mkX Core Woodland on the PTU
// in a dark room, X against S and T 12.4 and more less likely, S and T
// against X 13.7 and more, at five sizes and seven lights (round 4). What the
// line reader makes of a glyph of this font it was never shown is not known -
// 6, 7, 9, V and a capital I were in none - so a name is weighed only against
// names it differs from in these. 5 was shown too (F55 LMG Magazine) but
// stays out: against 3 and 8 it was only 8.4-10.6 less likely, under the
// margin - JS-500 stays likely beside JS-300.
constexpr const char* KIOSK_LETTERS_SEEN = "012348ABCDFGHLMNPRSTXacdefghiklmnoprstuvyz";

// ln P(as read) - ln P(as other) on the piece where the two differ; the
// pieces' probabilities are worked out once, when first asked
double weighed(const cv::Mat& bgr, const std::vector<KioskPiece>& pieces, int read, int other, TextLineReader& reader,
               std::vector<cv::Mat>& probabilities) {
    const double none = std::numeric_limits<double>::quiet_NaN();
    KioskVariant variant;
    if (!kioskVariant(pieces, read, other, variant)) return none;
    const KioskPiece& piece = pieces[variant.piece];
    std::vector<int> asRead, asOther;
    if (!reader.classesOf(piece.text, asRead) || !reader.classesOf(variant.text, asOther)) return none;
    if (probabilities.size() < pieces.size()) probabilities.resize(pieces.size());
    cv::Mat& p = probabilities[variant.piece];
    if (p.empty()) {
        const cv::Rect where = piece.where & cv::Rect(0, 0, bgr.cols, bgr.rows);
        if (where.area() <= 0) return none;
        p = reader.probabilities(bgr(where));
    }
    const double asReadP = TextLineReader::logLikelihood(p, asRead);
    const double asOtherP = TextLineReader::logLikelihood(p, asOther);
    // a text that cannot be laid on the net's steps is not weighed
    if (!std::isfinite(asReadP) || !std::isfinite(asOtherP)) return none;
    return asReadP - asOtherP;
}

// A whole name read so both ways, with others a letter away: sure where the
// line reader finds every other at least NEIGHBOUR_MARGIN less likely in both
// readings, else likely as before. `why` names the nearest other.
void weighNeighbours(const cv::Mat& bgr, const std::vector<int>& others, TextLineReader& reader, KioskTooltip& tip) {
    std::vector<cv::Mat> firstProbabilities, secondProbabilities;
    double least = std::numeric_limits<double>::infinity();
    int nearest = -1, unweighed = -1, unseen = -1;
    for (const int other : others) {
        KioskNeighbour n;
        n.blueprint = other;
        if (!kioskLettersSeen(tip.blueprint, other)) {
            tip.neighbours.push_back(n);
            if (unseen < 0) unseen = other;
            continue;
        }
        n.first = weighed(bgr, tip.firstPieces, tip.blueprint, other, reader, firstProbabilities);
        n.second = weighed(bgr, tip.secondPieces, tip.blueprint, other, reader, secondProbabilities);
        tip.neighbours.push_back(n);
        for (const double m : {n.first, n.second}) {
            if (std::isnan(m)) {
                if (unweighed < 0) unweighed = other;
            } else if (m < least) {
                least = m;
                nearest = other;
            }
        }
    }
    char text[200];
    if (unseen >= 0) {
        std::snprintf(text, sizeof text, "whole name both ways, %s a letter away in a glyph the kiosk has not shown",
                      CRAFT_BLUEPRINTS[unseen].name);
    } else if (unweighed >= 0) {
        std::snprintf(text, sizeof text, "whole name both ways, %s a letter away not weighed",
                      CRAFT_BLUEPRINTS[unweighed].name);
    } else if (least >= kioskNeighbourMargin()) {
        tip.certainty = KioskCertainty::Sure;
        std::snprintf(text, sizeof text, "both readings name it whole, %s %.1f less likely",
                      CRAFT_BLUEPRINTS[nearest].name, least);
    } else {
        std::snprintf(text, sizeof text, "whole name both ways, %s only %.1f less likely",
                      CRAFT_BLUEPRINTS[nearest].name, least);
    }
    tip.why = text;
}

// What two names write alike at the start (`head` letters) and at the end
// (`tail`), the end not reaching into the start
void sharedEnds(const std::string& x, const std::string& y, size_t& head, size_t& tail) {
    head = 0;
    while (head < x.size() && head < y.size() && x[head] == y[head]) head++;
    tail = 0;
    while (tail < x.size() - head && tail < y.size() - head && x[x.size() - 1 - tail] == y[y.size() - 1 - tail]) tail++;
}

}  // namespace

bool kioskVariant(const std::vector<KioskPiece>& pieces, int read, int other, KioskVariant& out) {
    out = KioskVariant();
    if (read < 0 || other < 0 || read >= CRAFT_BLUEPRINT_COUNT || other >= CRAFT_BLUEPRINT_COUNT) return false;
    const std::string x = CRAFT_BLUEPRINTS[read].name, y = CRAFT_BLUEPRINTS[other].name;
    // The pieces' letters and figures in order, and where each stands
    struct At {
        int piece = -1;
        size_t byte = 0;
    };
    std::vector<At> at;
    std::string readForm;
    for (size_t p = 0; p < pieces.size(); p++) {
        const std::string& t = pieces[p].text;
        for (size_t i = 0; i < t.size(); i++) {
            if (!letterOrFigure(t[i])) continue;
            at.push_back({static_cast<int>(p), i});
            readForm += foldedOne(t[i]);
        }
    }
    std::vector<size_t> xAt;   // where read's name has its letters and figures
    std::string xForm;
    for (size_t i = 0; i < x.size(); i++) {
        if (!letterOrFigure(x[i])) continue;
        xAt.push_back(i);
        xForm += foldedOne(x[i]);
    }
    // The pieces read the name whole (a tag may follow)
    if (xForm.empty() || readForm.compare(0, xForm.size(), xForm) != 0) return false;
    // What the two names write alike at the start and at the end; between
    // lie read's own letters [p, xEnd) and the other's way of writing them
    size_t p = 0, s = 0;
    sharedEnds(x, y, p, s);
    const size_t xEnd = x.size() - s;
    const std::string theirs = y.substr(p, y.size() - s - p);
    const size_t k0 = static_cast<size_t>(std::lower_bound(xAt.begin(), xAt.end(), p) - xAt.begin());
    const size_t k1 = static_cast<size_t>(std::lower_bound(xAt.begin(), xAt.end(), xEnd) - xAt.begin());
    auto after = [&](size_t k) { return At{at[k].piece, at[k].byte + 1}; };
    // In the pieces, from read's own first differing letter, or right after
    // the letter before...
    At start, end;
    if (p < xEnd && letterOrFigure(x[p])) start = at[k0];
    else if (p > 0 && letterOrFigure(x[p - 1])) start = after(k0 - 1);
    else if (p == xEnd && s > 0 && letterOrFigure(x[xEnd])) start = at[k1];
    // ...to right after its own last, or the letter after
    if (xEnd > p && letterOrFigure(x[xEnd - 1])) end = after(k1 - 1);
    else if (s > 0 && letterOrFigure(x[xEnd])) end = at[k1];
    else if (xEnd == p) end = start;
    if (start.piece < 0 || start.piece != end.piece || end.byte < start.byte) return false;
    const std::string& t = pieces[start.piece].text;
    out.piece = start.piece;
    out.text = t.substr(0, start.byte) + theirs + t.substr(end.byte);
    // Only a letter changed is weighed, never a letter more or less: the net
    // loses a letter at a word's edge or in a doubled stroke and stays sure -
    // on degraded and transplanted pictures a letter lost ("Ballstic",
    // "rclight Pistol", "Attrition-", "Riifle" read "Rifle") came with ln P up
    // to 28 above the truth, a letter read as another at most 6.2
    auto lettersOf = [](const std::string& s) {
        size_t n = 0;
        for (char c : s) n += letterOrFigure(c) ? 1 : 0;
        return n;
    };
    if (lettersOf(t) != lettersOf(out.text)) {
        out = KioskVariant();
        return false;
    }
    return true;
}

bool kioskLettersSeen(int read, int other) {
    if (read < 0 || other < 0 || read >= CRAFT_BLUEPRINT_COUNT || other >= CRAFT_BLUEPRINT_COUNT) return false;
    const std::string x = CRAFT_BLUEPRINTS[read].name, y = CRAFT_BLUEPRINTS[other].name;
    // what the two write alike at the start and at the end
    size_t p = 0, s = 0;
    sharedEnds(x, y, p, s);
    for (const std::string& part : {x.substr(p, x.size() - s - p), y.substr(p, y.size() - s - p)}) {
        for (const char c : part) {
            if (letterOrFigure(c) && !std::strchr(KIOSK_LETTERS_SEEN, c)) return false;
        }
    }
    return true;
}

double kioskNeighbourMargin() {
    static const double margin = DEV_ENV("SCMINER_FABRICATOR_MARGIN") ? std::atof(DEV_ENV("SCMINER_FABRICATOR_MARGIN"))
                                                                      : NEIGHBOUR_MARGIN;
    return margin;
}

double weighKioskNeighbour(const cv::Mat& bgr, const std::vector<KioskPiece>& pieces, int read, int other,
                           TextLineReader& reader) {
    std::vector<cv::Mat> probabilities;
    return weighed(bgr, pieces, read, other, reader, probabilities);
}

// --------------------------------------------------------------------------
// The tooltip
// --------------------------------------------------------------------------

namespace {

// The box like a tooltip nearest the pointer with a corner, in one level of
// teal; empty for none. `grownWide`: the width a box is grown to, 0 for none.
cv::Rect tooltipAt(const cv::Mat& bgr, const cv::Rect& area, const cv::Point& p, int teal, int grownWide) {
    cv::Rect best;
    double bestGap = MAX_CORNER_GAP;
    for (const Solid& s : solidShapes(bgr, area, teal, 5, 60, 18, false, cv::Mat(), grownWide)) {
        const cv::Rect& r = s.rect;
        const double aspect = r.width / static_cast<double>(r.height);
        const int lines = linesForBox(r);
        const double gap = cornerGap(r, p);
        if (tracing()) {
            std::printf("    box? %d,%d %dx%d fill %.2f aspect %.1f lines %d gap %.2f (teal %d)\n", r.x, r.y, r.width,
                        r.height, s.fill, aspect, lines, gap, teal);
        }
        // one to four lines; a section's bar is twice as long for its height
        if (s.fill < 0.75 || aspect < 2.4 || aspect > 10.5 || lines < 1 || lines > 4) continue;
        if (gap <= bestGap) {
            bestGap = gap;
            best = r;
        }
    }
    return best;
}

// A box this much short of the width its list gives it has been cut: 331 to
// 333 of 354 on the MFC with the first letter lost, 338 whole on the Ironclad
constexpr double SHORT_OF_WIDTH = 0.05;

}  // namespace

cv::Rect findKioskTooltip(const cv::Mat& bgr, const cv::Point& p, int wide) {
    if (bgr.empty() || bgr.channels() != 3) return cv::Rect();
    const int rows = bgr.rows;
    // a box at most 0.6 of the screen's height wide, on any side of the pointer
    const cv::Rect area = cv::Rect(p.x - static_cast<int>(rows * 0.8), p.y - static_cast<int>(rows * 0.35),
                                   static_cast<int>(rows * 1.6), static_cast<int>(rows * 0.7)) &
                          cv::Rect(0, 0, bgr.cols, bgr.rows);
    // the box's own teal first; where a tile's ground in the same light comes
    // near it (and the box with it), once more with less
    if (wide <= 0) {
        const cv::Rect box = tooltipAt(bgr, area, p, TEAL_TOOLTIP, 0);
        return box.empty() ? tooltipAt(bgr, area, p, TEAL_BAR, 0) : box;
    }
    // Where its width is known, the box nearest it of these and a level
    // between: a fill hardly more teal than asked for (44 on the Greycat
    // MFC's view) is cut short where its noise falls under it
    auto off = [&](const cv::Rect& box) { return box.empty() ? wide : std::abs(box.width - wide); };
    cv::Rect nearest;
    for (const int teal : {TEAL_TOOLTIP, TEAL_BAR, (TEAL_TOOLTIP + TEAL_BAR) / 2}) {
        const cv::Rect box = tooltipAt(bgr, area, p, teal, 0);
        if (off(box) < off(nearest)) nearest = box;
    }
    if (nearest.width >= (1 - SHORT_OF_WIDTH) * wide) return nearest;
    const cv::Rect box = tooltipAt(bgr, area, p, TEAL_BAR, wide);
    return off(box) < off(nearest) ? box : nearest;
}

KioskTooltip readKioskTooltip(const cv::Mat& input, const cv::Point& pointer, TextLineReader& reader,
                              const cv::Mat& shapes, int wide) {
    KioskTooltip tip;
    if (input.empty() || !reader.ready()) return tip;
    const cv::Mat bgr = bgrOf(input);
    const bool own = shapes.size() == bgr.size() && shapes.type() == bgr.type();
    tip.box = findKioskTooltip(own ? shapes : bgr, pointer, wide);
    if (tip.box.empty()) {
        tip.why = "no tooltip at the pointer";
        return tip;
    }
    tip.found = true;
    const int expected = linesForBox(tip.box);
    const std::vector<cv::Rect> lines = inkLines(bgr, tip.box, expected);
    if (tracing()) {
        std::printf("    tooltip %d,%d %dx%d: %zu lines of ink, %d by its height\n", tip.box.x, tip.box.y,
                    tip.box.width, tip.box.height, lines.size(), expected);
    }
    // Every line the box has room for is read, or none: a name with its last
    // line lost can be another blueprint's whole name
    bool every = static_cast<int>(lines.size()) == expected;
    for (const cv::Rect& line : lines) every &= line.width >= 4 && line.height >= 4;
    if (!every) {
        tip.why = "a line of the box without ink";
        return tip;
    }
    double least = 1.0, leastSecond = 1.0;
    for (size_t i = 0; i < lines.size(); i++) {
        // inside the box's border, and half way to the lines above and below
        // at most: read with the border, a line can begin with an F or an l
        const int border = (std::max)(3, static_cast<int>(std::lround(tip.box.width * 0.02)));
        Room room{tip.box.x + border, tip.box.x + tip.box.width - border, tip.box.y + border,
                  tip.box.y + tip.box.height - border};
        if (i > 0) room.top = (lines[i - 1].y + lines[i - 1].height + lines[i].y) / 2;
        if (i + 1 < lines.size()) room.bottom = (lines[i].y + lines[i].height + lines[i + 1].y) / 2;
        const size_t firstHad = tip.firstPieces.size(), secondHad = tip.secondPieces.size();
        tip.lines.push_back(readPiece(bgr, lines[i], 0.6, 0.35, reader, "line", &least, room, &tip.firstPieces));
        tip.second.push_back(readByWords(bgr, lines[i], reader, &leastSecond, room, &tip.secondPieces));
        for (size_t k = firstHad; k < tip.firstPieces.size(); k++) tip.firstPieces[k].line = static_cast<int>(i);
        for (size_t k = secondHad; k < tip.secondPieces.size(); k++) tip.secondPieces[k].line = static_cast<int>(i);
    }
    // A line's lettering is as wide as its letters: a reading that lost words
    // has too few letters for its ink. The game's letters are 0.026 to 0.04
    // of the box's width apart on the pictures.
    auto lettersFit = [&](const std::vector<std::string>& texts) {
        for (size_t i = 0; i < texts.size(); i++) {
            int letters = 0;
            for (unsigned char c : texts[i]) {
                if (c != ' ') letters++;
            }
            const double each = lines[i].width / static_cast<double>((std::max)(1, letters)) / tip.box.width;
            if (tracing()) std::printf("      line %zu: %d letters, %.4f of the width each\n", i, letters, each);
            if (letters == 0 || each < 0.018 || each > 0.05) return false;
        }
        return true;
    };
    const KioskName first = kioskNameOf(tip.lines);
    const KioskName second = kioskNameOf(tip.second);
    const bool firstFits = lettersFit(tip.lines), secondFits = lettersFit(tip.second);
    if (tracing()) {
        std::printf("    first: %d %s (%s)%s; second: %d %s (%s)%s\n", first.blueprint,
                    first.blueprint >= 0 ? CRAFT_BLUEPRINTS[first.blueprint].name : "-", first.why.c_str(),
                    firstFits ? "" : " letters do not fit", second.blueprint,
                    second.blueprint >= 0 ? CRAFT_BLUEPRINTS[second.blueprint].name : "-", second.why.c_str(),
                    secondFits ? "" : " letters do not fit");
    }
    // Both readings have to say the same: sure where both are sure, likely
    // where one names it and the other names nothing else; two names, none
    const int a = firstFits ? first.blueprint : -1, b = secondFits ? second.blueprint : -1;
    if (a >= 0 && b >= 0 && a != b) {
        tip.why = "the readings name two blueprints";
        return tip;
    }
    if (a < 0 && b < 0) {
        tip.why = first.why;
        return tip;
    }
    tip.blueprint = a >= 0 ? a : b;
    tip.name = CRAFT_BLUEPRINTS[tip.blueprint].name;
    const bool bothSure = a == b && first.certainty == KioskCertainty::Sure && second.certainty == KioskCertainty::Sure;
    tip.certainty = bothSure ? KioskCertainty::Sure : KioskCertainty::Likely;
    tip.why = bothSure ? "both readings name it whole"
                       : (a >= 0 ? "first: " + first.why : "") + (a >= 0 && b >= 0 ? ", " : "") +
                             (b >= 0 ? "second: " + second.why : "");
    // A whole name both ways that only another a letter away keeps from sure
    if (!bothSure && a >= 0 && a == b && !first.aLetterAway.empty() && !second.aLetterAway.empty()) {
        weighNeighbours(bgr, first.aLetterAway, reader, tip);
    }
    return tip;
}

// --------------------------------------------------------------------------
// The list
// --------------------------------------------------------------------------

namespace {

// Where the list's parts stand, in widths of its first section's bar (616
// pixels on the PTU's pictures, 608 on LIVE's): the Owned chip above the bar's
// left part, the page counter under the list, the same on both
constexpr double OWNED_X0 = 0.335, OWNED_X1 = 0.475, OWNED_Y0 = -0.068, OWNED_Y1 = -0.040;
constexpr double FILTER_X0 = 0.0, FILTER_X1 = 0.62, FILTER_Y0 = -0.105, FILTER_Y1 = -0.012;
// ...its two chips, "Affordable" and "Owned x", close round their words
constexpr double CHIPS_X0 = 0.12, CHIPS_X1 = 0.51, CHIPS_Y0 = -0.080, CHIPS_Y1 = -0.028;
constexpr double PAGE_X0 = 0.40, PAGE_X1 = 0.60, PAGE_Y0 = 1.42, PAGE_Y1 = 1.60;
// The Owned chip is filled when on: its green 2.2-2.6 times the bar's then,
// 1.0-1.15 times as an outline only
constexpr double CHIP_ON = 1.6, CHIP_OFF = 1.35;
// The bars a look reads the filter row over, the highest first: above the
// first section's, the kiosk's title and its search field can stand out of
// their ground as a bar does (two on the 22:54 snapshots)
constexpr int MOST_TRIES = 6;
// A section's bar, in the picture's heights: at least half as long and high as
// the kiosk's on the snapshots, 0.43 and 0.022
constexpr double BAR_LONG_LEAST = 0.2, BAR_HIGH_LEAST = 0.011;
// ...and solid: its teal and its lettering at least this share of it
constexpr double BAR_FILL = 0.85;

// The share of a part that is its own colour (`mask`) or lettering: pale,
// or lighter in every channel than `level`
double shareWithLettering(const cv::Mat& part, const cv::Mat& mask, int level) {
    const cv::Mat counted = mask | (leastChannel(part) > level) | paleOf(part);
    return cv::countNonZero(counted) / static_cast<double>(part.total());
}

// A bar's share that is its teal or its lettering. The heading and its icon
// are pale on the bar - in a dark room too dark for paleOf's level (the 17:22
// kiosk made 0.3 times as light at three quarters of the size: 0.84), but in
// every channel lighter than the bar's own green: counted in with it.
double barShare(const cv::Mat& part, const cv::Mat& teal) {
    std::vector<uchar> greens;
    for (int y = 0; y < part.rows; y++) {
        const cv::Vec3b* px = part.ptr<cv::Vec3b>(y);
        const uchar* t = teal.ptr<uchar>(y);
        for (int x = 0; x < part.cols; x++) {
            if (t[x]) greens.push_back(px[x][1]);
        }
    }
    if (greens.empty() || part.empty()) return 0;
    return shareWithLettering(part, teal, middleOf(greens));
}

// The kiosk's light. Its bar's teal - the green right of its heading - is 49
// on the PTU's pictures of 17:22 and 50 on LIVE's, where every level the
// reader asks for was measured. In a dark room (the PTU's snapshots of 22:54)
// the game draws the whole kiosk darker, the darker parts more: the bar 21,
// the ground round it 11 for 34, the Owned chip 67 for 110, a tooltip's
// lettering 232 for 248. Its part of the picture is brought to that light
// first, each channel times the bar's 49 over its green: what is lighter than
// the bar comes out lighter than at 17:22, what is darker darker - the
// contrasts the reader asks for only grow.
constexpr double BAR_GREEN = 49.0;
// ...not where the bar is within a tenth of it, nor more than ten times
constexpr double LIGHT_SAME = 0.1, LIGHT_MOST = 10.0;
// ...the kiosk's part: from the bar, a quarter of its width left and above,
// twice it right and below - the filter row, the tiles, the page counter at
// 1.42-1.60 and a tooltip at most 1.75 bars right, 1.8 down
constexpr double LIGHT_X0 = -0.25, LIGHT_X1 = 2.0, LIGHT_Y0 = -0.25, LIGHT_Y1 = 2.0;

cv::Rect partOf(const cv::Rect& bar, double x0, double x1, double y0, double y1, const cv::Size& picture) {
    const double b = bar.width;
    const cv::Rect r(static_cast<int>(std::lround(bar.x + x0 * b)), static_cast<int>(std::lround(bar.y + y0 * b)),
                     static_cast<int>(std::lround((x1 - x0) * b)), static_cast<int>(std::lround((y1 - y0) * b)));
    return r & cv::Rect(0, 0, picture.width, picture.height);
}

// The bar's own teal: right of its heading, its middle rows
cv::Rect barFill(const cv::Rect& bar, const cv::Size& picture) {
    return cv::Rect(bar.x + bar.width / 2, bar.y + bar.height / 4, bar.width * 9 / 20, (std::max)(1, bar.height / 2)) &
           cv::Rect(0, 0, picture.width, picture.height);
}

// The middle green of what is not lettering in a part of the picture
double groundGreen(const cv::Mat& bgr, const cv::Rect& r) {
    if (r.area() <= 0) return 0;
    std::vector<uchar> greens;
    for (int y = r.y; y < r.y + r.height; y++) {
        const cv::Vec3b* row = bgr.ptr<cv::Vec3b>(y);
        for (int x = r.x; x < r.x + r.width; x++) {
            const cv::Vec3b& c = row[x];
            if ((std::min)({c[0], c[1], c[2]}) >= 120) continue;
            greens.push_back(c[1]);
        }
    }
    if (greens.empty()) return 0;
    return middleOf(greens);
}
double groundGreen(const cv::Mat& part) { return groundGreen(part, cv::Rect(0, 0, part.cols, part.rows)); }

// The gain that brings a bar's kiosk to the light the reader was measured in
double lightOf(const cv::Mat& bgr, const cv::Rect& bar) {
    const double green = groundGreen(bgr, barFill(bar, bgr.size()));
    if (green <= 0) return 1.0;
    const double gain = (std::min)(BAR_GREEN / green, LIGHT_MOST);
    return std::abs(gain - 1.0) <= LIGHT_SAME ? 1.0 : gain;
}

// A part of the picture in a kiosk's light
cv::Mat inLight(const cv::Mat& bgr, const cv::Rect& r, double gain) {
    if (gain == 1.0 || r.area() <= 0) return bgr(r);
    cv::Mat out;
    bgr(r).convertTo(out, -1, gain);
    return out;
}

// Letters only, in lower case: "Show: Affordable Owned X" -> "showaffordableownedx"
std::string lowLetters(const std::string& text) {
    std::string out;
    for (unsigned char c : text) {
        if (c >= 'A' && c <= 'Z') out += static_cast<char>(c + 32);
        else if (c >= 'a' && c <= 'z') out += static_cast<char>(c);
    }
    return out;
}

// Whether a word stands in letters, `off` letters off at most
bool hasWord(const std::string& letters, const std::string& word, size_t off = 1) {
    if (letters.find(word) != std::string::npos) return true;
    for (size_t len = word.size() - off; len <= word.size() + off; len++) {
        for (size_t at = 0; at + len <= letters.size(); at++) {
            if (TextTools::editDistance(letters.substr(at, len), word) <= static_cast<int>(off)) return true;
        }
    }
    return false;
}

// The page counter's lettering in its part of the list: the box round its
// letter-sized ink
cv::Rect counterInk(const cv::Mat& bgr, const cv::Rect& part, double barWidth) {
    if (part.width < 8 || part.height < 8) return cv::Rect();
    cv::Mat grey;
    cv::cvtColor(bgr(part), grey, cv::COLOR_BGR2GRAY);
    const int level = letterLevel(grey);
    if (level > 255) return cv::Rect();
    const cv::Mat ink = grey >= level;
    cv::Mat labels, stats, centroids;
    const int n = cv::connectedComponentsWithStats(ink, labels, stats, centroids, 8, CV_32S);
    cv::Rect box;
    for (int i = 1; i < n; i++) {
        const int w = stats.at<int>(i, cv::CC_STAT_WIDTH), h = stats.at<int>(i, cv::CC_STAT_HEIGHT);
        const cv::Rect r(stats.at<int>(i, cv::CC_STAT_LEFT), stats.at<int>(i, cv::CC_STAT_TOP), w, h);
        // letters: 0.025-0.05 of the bar high; the box's edges are long and
        // thin. On a small kiosk they run together, up to the whole "35/35":
        // over the middle of the part, unlike the buttons either side, and
        // clear of its edges, unlike the ship's housing below.
        const bool clear = r.x > 0 && r.y > 0 && r.x + w < part.width && r.y + h < part.height;
        const bool together = clear && w <= barWidth * 0.16 && r.x < part.width / 2 && r.x + w > part.width / 2;
        if (h < barWidth * 0.018 || h > barWidth * 0.06 || (w > barWidth * 0.06 && !together)) continue;
        box = box.area() > 0 ? (box | r) : r;
    }
    if (box.area() <= 0) return cv::Rect();
    return box + part.tl();
}

// The Owned chip - where the filter row says Owned - and the page counter of
// a list whose bar is found, read on the picture in the light of the list's
// gain (1 for a view in the station's colours)
void readChipAndCounter(const cv::Mat& picture, bool owned, TextLineReader& reader, KioskList& list) {
    const cv::Size size = picture.size();
    const cv::Rect& bar = list.bar;
    if (owned) {
        const cv::Rect chip = partOf(bar, OWNED_X0, OWNED_X1, OWNED_Y0, OWNED_Y1, size);
        const double barGreen = groundGreen(inLight(picture, barFill(bar, size), list.gain));
        const double chipGreen = groundGreen(inLight(picture, chip, list.gain));
        list.ownedFill = barGreen > 0 ? chipGreen / barGreen : 0;
        if (list.ownedFill >= CHIP_ON) list.owned = KioskFilter::On;
        else if (list.ownedFill > 0 && list.ownedFill <= CHIP_OFF) list.owned = KioskFilter::Off;
        if (tracing()) std::printf("    owned chip green %.0f, bar %.0f\n", chipGreen, barGreen);
    }
    const cv::Rect pagePart = partOf(bar, PAGE_X0, PAGE_X1, PAGE_Y0, PAGE_Y1, size);
    cv::Rect counter = counterInk(inLight(picture, pagePart, list.gain), cv::Rect(cv::Point(0, 0), pagePart.size()),
                                  bar.width);
    if (counter.area() <= 0) return;
    counter += pagePart.tl();
    const int h = counter.height;
    const cv::Rect where =
        cv::Rect(counter.x - h, counter.y - h / 3, counter.width + 2 * h, counter.height + 2 * (h / 3)) &
        cv::Rect(0, 0, size.width, size.height);
    const TextLineReader::Line read = reader.read(inLight(picture, where, list.gain));
    list.pageText = read.text;
    if (tracing()) {
        std::printf("    page counter at %d,%d %dx%d: '%s' mean %.2f\n", where.x, where.y, where.width,
                    where.height, read.text.c_str(), read.mean);
    }
    parseKioskPage(read.text, list.page, list.pages);
}

// Where the bar stood the last time first: the kiosk moves on the screen
// only as the player's head does, or grows as he steps nearer - half a bar
// to either side, a quarter above and below. Then the whole picture.
std::vector<cv::Rect> areasNear(const cv::Rect& lastBar, const cv::Size& size) {
    std::vector<cv::Rect> areas;
    if (lastBar.area() > 0) {
        const int b = lastBar.width;
        const cv::Rect around = cv::Rect(lastBar.x - b / 2, lastBar.y - b / 4, 2 * b, lastBar.height + b / 2) &
                                cv::Rect(0, 0, size.width, size.height);
        if (around.area() > 0) areas.push_back(around);
    }
    areas.push_back(cv::Rect());
    return areas;
}

// A part of the picture as the bars are looked for in it: at half size on a
// large picture; the sizes asked of a bar are the whole picture's, whatever
// part is looked at
struct BarLook {
    cv::Mat half;
    double s = 1.0;    // half's scale
    double rows = 0;   // the picture's height at that scale
    int minLong = 0, minHigh = 0, tallest = 0;
};
BarLook barLook(const cv::Mat& bgr, const cv::Rect& area) {
    BarLook look;
    look.half = bgr(area);
    if (bgr.rows > 900) {
        cv::resize(bgr(area), look.half, cv::Size(), 0.5, 0.5, cv::INTER_AREA);
        look.s = 0.5;
    }
    look.rows = bgr.rows * look.s;
    // a bar at least half as long and high as the kiosk's on the snapshots
    // (0.43 and 0.022 of the picture's height): a kiosk further away has
    // letters too small to read, and other screens' thin teal bands - a scan
    // panel's heading, the PTU's watermark - stay out
    look.minLong = static_cast<int>(look.rows * BAR_LONG_LEAST);
    look.minHigh = (std::max)(5, static_cast<int>(std::lround(look.rows * BAR_HIGH_LEAST)));
    // ...standing out of its ground in a band up to 0.045 of the picture
    // high, a bar 0.8 of it long (the kiosk's is 0.43 at the snapshots'
    // distance)
    look.tallest = static_cast<int>(look.rows * 0.045) | 1;
    return look;
}

}  // namespace

std::vector<cv::Rect> findKioskBars(const cv::Mat& bgr, const cv::Rect& within) {
    std::vector<cv::Rect> bars;
    const cv::Rect whole(0, 0, bgr.cols, bgr.rows);
    const cv::Rect area = within.area() > 0 ? (within & whole) : whole;
    if (bgr.empty() || bgr.channels() != 3 || area.area() <= 0) return bars;
    const auto [half, s, rows, minLong, minHigh, tallest] = barLook(bgr, area);
    // ...teal standing out of its ground as a bar does in any light. Not teal
    // over a level: on the 17:22 snapshots made 1.4 times as light the ground
    // round the bar is teal enough too (green 34 over red), and the bar is
    // lost in it.
    const cv::Mat overGround = tealOverGround(half, tallest);
    for (const Solid& solid :
         solidShapes(half, cv::Rect(0, 0, half.cols, half.rows), 0, 3, minLong, minHigh, true, overGround)) {
        const cv::Rect& r = solid.rect;
        const double aspect = r.width / static_cast<double>(r.height);
        const double fill = solid.fill >= BAR_FILL || aspect < 12 || aspect > 26
                                ? solid.fill
                                : (std::max)(solid.fill, barShare(half(r), overGround(r)));
        if (tracing() && aspect > 8) {
            std::printf("    bar? %d,%d %dx%d fill %.2f aspect %.1f\n", area.x + (int)std::lround(r.x / s),
                        area.y + (int)std::lround(r.y / s), (int)std::lround(r.width / s),
                        (int)std::lround(r.height / s), fill, aspect);
        }
        if (fill < BAR_FILL || aspect < 12 || aspect > 26 || r.width > rows * 1.6) continue;
        bars.push_back(cv::Rect(area.x + static_cast<int>(std::lround(r.x / s)),
                                area.y + static_cast<int>(std::lround(r.y / s)), static_cast<int>(std::lround(r.width / s)),
                                static_cast<int>(std::lround(r.height / s))));
    }
    std::sort(bars.begin(), bars.end(), [](const cv::Rect& a, const cv::Rect& b) { return a.y < b.y; });
    return bars;
}

namespace {

// Whether a bar found as a straight one is one, and all of it: turned less
// than LEAST_TILT degrees - at 1 the page counter stands 16 pixels aside of
// where a straight kiosk's does - and its own colour no further along than
// found, but for LEAST_CUT of its length (6 in 100 on a station's kiosk three
// quarters the size, whose chip is read right; 24 on a ship's, read wrong)
constexpr double LEAST_TILT = 1.0, LEAST_CUT = 0.1;
bool straightAndWhole(const cv::Mat& bgr, const cv::Rect& bar);

}  // namespace

KioskList readKioskList(const cv::Mat& input, TextLineReader& reader, const cv::Rect& lastBar) {
    KioskList list;
    if (input.empty() || !reader.ready()) return list;
    const cv::Mat bgr = bgrOf(input);
    const cv::Size size = bgr.size();
    std::vector<cv::Rect> tried;
    bool owned = false;   // the list's filter row says Owned
    for (const cv::Rect& area : areasNear(lastBar, size)) {
        // the first section's bar is the highest; the filter row above it says
        // it is the kiosk's. Near where it stood, the bar most like it first:
        // the search field above it can stand out of its ground as a bar does.
        std::vector<cv::Rect> bars = findKioskBars(bgr, area);
        if (area.area() > 0) {
            auto unlike = [&](const cv::Rect& r) {
                return std::abs(r.x - lastBar.x) + std::abs(r.y - lastBar.y) + std::abs(r.width - lastBar.width);
            };
            std::stable_sort(bars.begin(), bars.end(),
                             [&](const cv::Rect& a, const cv::Rect& b) { return unlike(a) < unlike(b); });
        }
        int tries = 0;
        for (const cv::Rect& bar : bars) {
            if (++tries > MOST_TRIES) break;
            // a bar the look near the last place read already
            const bool again = std::any_of(tried.begin(), tried.end(), [&](const cv::Rect& t) {
                return (t & bar).area() >= 0.8 * (std::min)(t.area(), bar.area());
            });
            if (again) continue;
            tried.push_back(bar);
            const cv::Rect filter = partOf(bar, FILTER_X0, FILTER_X1, FILTER_Y0, FILTER_Y1, size);
            if (filter.width < 8 || filter.height < 6) continue;
            // read in the light the bar says its kiosk is in
            const double gain = lightOf(bgr, bar);
            const TextLineReader::Line read = reader.read(inLight(bgr, filter, gain));
            const std::string letters = lowLetters(read.text);
            if (tracing()) {
                std::printf("    filter row over %d,%d %dx%d (light x%.2f): '%s' mean %.2f\n", bar.x, bar.y, bar.width,
                            bar.height, gain, read.text.c_str(), read.mean);
            }
            owned = hasWord(letters, "owned");
            if (!owned && !hasWord(letters, "affordable")) continue;
            list.bar = bar;
            list.filterText = read.text;
            list.gain = gain;
            break;
        }
        if (list.bar.area() > 0) break;
    }
    if (list.bar.area() <= 0) return readKioskListAnyColour(bgr, reader, lastBar);
    if (!straightAndWhole(bgr, list.bar)) {
        // its filter row can still be read; the chip and the counter are not
        // where they are looked for
        const KioskList turned = readKioskListAnyColour(bgr, reader, list.bar);
        if (turned.found) return turned;
    }
    readChipAndCounter(bgr, owned, reader, list);
    list.found = true;
    return list;
}

cv::Mat kioskInLight(const cv::Mat& input, const KioskList& list) {
    if (list.found && !list.view.empty()) return list.view;
    if (!list.found || list.gain == 1.0 || list.bar.width <= 0 || input.empty()) return input;
    cv::Mat out;
    if (input.channels() == 4) {
        cv::cvtColor(input, out, cv::COLOR_BGRA2BGR);
    } else {
        out = input.clone();
    }
    const cv::Rect part = partOf(list.bar, LIGHT_X0, LIGHT_X1, LIGHT_Y0, LIGHT_Y1, out.size());
    if (part.area() > 0) out(part).convertTo(out(part), -1, list.gain);
    return out;
}

void fitTooltipToList(KioskTooltip& tip, const KioskList& list) {
    if (!list.found || list.bar.width <= 0 || tip.certainty != KioskCertainty::Sure) return;
    const double share = tip.box.width / static_cast<double>(list.bar.width);
    if (share < 0.5 || share > 0.66) {
        tip.certainty = KioskCertainty::Likely;
        tip.why += ", a box not the list's size";
    }
}

// --------------------------------------------------------------------------
// A kiosk in a colour of its own, seen at an angle
// --------------------------------------------------------------------------

namespace {

// Aboard a ship the kiosk is a screen of its own colour - olive-grey on the
// Drake Ironclad Assault (its bar 19,28,25 on a ground of 16,18,15), a
// darker teal on the Anvil Carrack (14,44,46 on 11,26,26) - with the
// screen's pixel grid over it (stripes 5 to 9 pixels apart), and it can
// stand in a console seen from aside (turned 7.8 degrees on the Carrack) or
// further off (three fifths the station's size on the Greycat MFC, a blue
// veil over all of it). Its bar is found by the colour it has over its
// ground's, whatever the colour, along whatever line it runs; the kiosk's
// part of the picture is then turned straight and brought to the station
// kiosk's size and colours, and read there as the station's kiosk is.
constexpr double MOST_TILT = 12.0;     // degrees a bar may be turned
// The station kiosk's bar and ground (PTU, 17:22), BGR: the colours the
// reader's levels were measured in
const cv::Vec3d STATION_BAR(46, 49, 0), STATION_GROUND(32, 34, 10);
// ...where a kiosk's own ground is: right of the filter row, as high as the
// Owned chip
constexpr double GROUND_X0 = 0.62, GROUND_X1 = 0.95;
// ...and its bar as long as on those pictures
constexpr double STATION_BAR_LONG = 616;
// A bar in any colour, in the picture's heights: from a third of the
// station's length (0.43; the MFC's 0.25) to one whose list hardly fits
constexpr double ANY_BAR_LONG_LEAST = 0.15, ANY_BAR_LONG_MOST = 0.8;
// A bar this little apart from its ground in colour has none of its own
constexpr double LEAST_OWN_COLOUR = 3.0;
// A ship's screen draws its lettering softer and wider than the station's
// (on the Carrack a fifth of a tooltip's box is its lettering's soft edge,
// neither teal nor pale, at the station hardly any): on the view a pixel
// whose least channel stands this far over the teal is lettering's edge,
// brought towards white the more the higher it stands, all of it from the
// second level on
constexpr int LIFT_FROM = 40, LIFT_FULL = 110, LIFT_WHITE = 230;

// Where a pixel has more colour than the ground above and below it, or is
// lettering on such: each channel over what a vertical opening `tallest` high
// leaves of it, the largest of the three over the least. What lies on a bar
// and its ground alike - haze, the room's light on the glass - goes with the
// ground: the Greycat MFC's screen is veiled blue, its bar 28,62,73 on
// 26,46,61 (RGB) is 45 colourful on a ground of 35, but 14 over it. The
// others' bars: 15 over the ground at the station, 7 on the Ironclad, 17 on
// the Carrack, 9 in the Clipper. At least LIFT_LEAST, and LIFT_SHARE of the
// ground's own level: the lighter a part of the picture, the more colour in
// its noise and shades. Lettering stands LETTERS_OVER times that over the
// ground in every channel: half covered by a letter, a bar's pixel has the
// bar's colour and the letter's cancel out.
constexpr int LIFT_LEAST = 3;
constexpr double LIFT_SHARE = 0.1;
constexpr double LETTERS_OVER = 3.0;
cv::Mat colourOverGround(const cv::Mat& bgr, int tallest, cv::Mat& ground) {
    cv::Mat lift, least;
    cv::morphologyEx(bgr, ground, cv::MORPH_OPEN, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, tallest)));
    // ...an upright line above or below a bar (a tile's frame) keeps its own
    // level in that opening and would cut the bar where it meets it: the
    // ground is the least a line's width to either side
    cv::erode(ground, ground, cv::getStructuringElement(cv::MORPH_RECT, cv::Size((tallest / 4) | 1, 1)));
    cv::subtract(bgr, ground, lift);
    std::vector<cv::Mat> ch, under;
    cv::split(lift, ch);
    cv::split(ground, under);
    const cv::Mat level = cv::max(cv::max(under[0], under[1]), under[2]);
    level.convertTo(least, CV_8U, LIFT_SHARE);
    least = cv::max(least, LIFT_LEAST);
    const cv::Mat all = cv::min(cv::min(ch[0], ch[1]), ch[2]);
    const cv::Mat colour = cv::max(cv::max(ch[0], ch[1]), ch[2]) - all;
    return (colour >= least) | (all >= least * LETTERS_OVER);
}

// The middle colour (BGR) of what is not lettering in a part of the picture
cv::Vec3d middleColour(const cv::Mat& bgr, const cv::Rect& r) {
    std::vector<uchar> ch[3];
    for (int y = r.y; y < r.y + r.height; y++) {
        const cv::Vec3b* row = bgr.ptr<cv::Vec3b>(y);
        for (int x = r.x; x < r.x + r.width; x++) {
            const cv::Vec3b& c = row[x];
            if ((std::min)({c[0], c[1], c[2]}) >= 120) continue;
            for (int k = 0; k < 3; k++) ch[k].push_back(c[k]);
        }
    }
    cv::Vec3d out(-1, -1, -1);
    for (int k = 0; k < 3; k++) {
        if (ch[k].empty()) return cv::Vec3d(-1, -1, -1);
        out[k] = middleOf(ch[k]);
    }
    return out;
}

// A part of the picture in a bar's own frame: x along it from its left end,
// y across it from its upper edge, both in its lengths; `larger` times as
// large as it is seen
cv::Mat alongBar(const cv::Mat& bgr, const cv::RotatedRect& bar, double x0, double x1, double y0, double y1,
                 double larger = 1.0) {
    const double b = bar.size.width * larger;
    const cv::Size size((std::max)(1, cvRound((x1 - x0) * b)), (std::max)(1, cvRound((y1 - y0) * b)));
    cv::Mat M = cv::getRotationMatrix2D(bar.center, bar.angle, larger), out;
    M.at<double>(0, 2) += b / 2 - 0.5 - bar.center.x - x0 * b;
    M.at<double>(1, 2) += bar.size.height * larger / 2 - 0.5 - bar.center.y - y0 * b;
    cv::warpAffine(bgr, out, M, size, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar::all(0));
    return out;
}

// A kiosk seen as the station's: its part of the picture (as kioskInLight's)
// turned straight round its bar, drawn as large as the station's - the
// letters of one seen half as large, 7 pixels high on the Greycat MFC, are
// read as badly as they are cut - and brought from its own bar and ground to
// the station's: each channel less the kiosk's ground, times the station's
// bar-to-ground contrast over the kiosk's own, plus the station's ground. A
// kiosk of any colour keeps its colour, its contrast and level become the
// station's, its lettering stays the lightest.
struct StationView {
    cv::Mat toView;   // 2x3: the picture's points on the view
    cv::Size size;
    cv::Rect bar;     // on the view
    cv::Matx34d colours;
};

// A part of the view, taken off the picture
cv::Mat partOfView(const cv::Mat& bgr, const StationView& seen, const cv::Rect& r) {
    cv::Mat shifted = seen.toView.clone(), out;
    shifted.at<double>(0, 2) -= r.x;
    shifted.at<double>(1, 2) -= r.y;
    cv::warpAffine(bgr, out, shifted, r.size(), cv::INTER_CUBIC, cv::BORDER_CONSTANT, cv::Scalar::all(0));
    cv::transform(out, out, seen.colours);
    return out;
}

// False where the bar has no colour of its own
bool seenAsStations(const cv::Mat& bgr, const cv::RotatedRect& bar, StationView& seen) {
    const double b = STATION_BAR_LONG, larger = b / bar.size.width;
    seen.bar = cv::Rect(cvRound(-LIGHT_X0 * b), cvRound(-LIGHT_Y0 * b), cvRound(b), cvRound(bar.size.height * larger));
    seen.size = cv::Size(cvRound((LIGHT_X1 - LIGHT_X0) * b), cvRound((LIGHT_Y1 - LIGHT_Y0) * b));
    seen.toView = cv::getRotationMatrix2D(bar.center, bar.angle, larger);
    seen.toView.at<double>(0, 2) += seen.bar.x + (seen.bar.width - 1) / 2.0 - bar.center.x;
    seen.toView.at<double>(1, 2) += seen.bar.y + (seen.bar.height - 1) / 2.0 - bar.center.y;
    seen.colours = cv::Matx34d(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0);
    const cv::Mat fill = partOfView(bgr, seen, barFill(seen.bar, seen.size)),
                  beside = partOfView(bgr, seen, partOf(seen.bar, GROUND_X0, GROUND_X1, OWNED_Y0, OWNED_Y1, seen.size));
    const cv::Vec3d own = middleColour(fill, cv::Rect(cv::Point(), fill.size())),
                    ground = middleColour(beside, cv::Rect(cv::Point(), beside.size()));
    const double contrast = cv::norm(own - ground);
    if (own[0] < 0 || ground[0] < 0 || contrast < LEAST_OWN_COLOUR) return false;
    const double k = std::clamp(cv::norm(STATION_BAR - STATION_GROUND) / contrast, 1.0 / LIGHT_MOST, LIGHT_MOST);
    seen.colours = cv::Matx34d(k, 0, 0, STATION_GROUND[0] - k * ground[0], 0, k, 0, STATION_GROUND[1] - k * ground[1], 0,
                               0, k, STATION_GROUND[2] - k * ground[2]);
    if (tracing()) {
        std::printf("    view: turned %.2f degrees, bar %.0f,%.0f %.0fx%.0f drawn x%.2f, its colour %.0f,%.0f,%.0f on "
                    "%.0f,%.0f,%.0f (RGB), x%.2f\n",
                    bar.angle, bar.center.x, bar.center.y, bar.size.width, bar.size.height, larger, own[2], own[1], own[0],
                    ground[2], ground[1], ground[0], k);
    }
    return true;
}

// How wide a box smooths the screen's pixel grid away on the view
int gridBox(const cv::Rect& bar) { return (std::max)(3, static_cast<int>(std::lround(bar.width / 200.0)) | 1); }

// The view a tooltip is read on: the screen's pixel grid evened out - its
// stripes (pink and green on the Carrack's lettering) cut notches in a
// tooltip's box; a box of 3 for a bar of 600. `lift`: the view its box is
// looked for on, the lettering's soft edges brought towards white as the
// station's lettering is (read so, the lettering grows bolder and reads
// worse)
cv::Mat evenedView(const cv::Mat& sharp, const cv::Rect& bar, bool lift) {
    cv::Mat view = sharp.clone();
    const cv::Rect part = partOf(bar, LIGHT_X0, LIGHT_X1, LIGHT_Y0, LIGHT_Y1, view.size());
    if (part.area() <= 0) return view;
    const int grid = gridBox(bar);
    cv::Mat inPart = view(part);
    cv::blur(sharp(part), inPart, cv::Size(grid, grid));
    if (!lift) return view;
    int from = LIFT_FROM, full = LIFT_FULL;
    if (const char* lift = DEV_ENV("SCMINER_FABRICATOR_LIFT")) std::sscanf(lift, "%d,%d", &from, &full);
    if (full <= from) return view;
    for (int y = 0; y < inPart.rows; y++) {
        cv::Vec3b* row = inPart.ptr<cv::Vec3b>(y);
        for (int x = 0; x < inPart.cols; x++) {
            cv::Vec3b& c = row[x];
            const int least = (std::min)({c[0], c[1], c[2]});
            if (least <= from) continue;
            const double w = (std::min)(1.0, (least - from) / static_cast<double>(full - from));
            for (int k = 0; k < 3; k++) {
                c[k] = cv::saturate_cast<uchar>((1.0 - w) * c[k] + w * (std::max)(static_cast<int>(c[k]), LIFT_WHITE));
            }
        }
    }
    return view;
}

// Whether the filter row's two chips are both where they belong: "Affordable"
// from the first letters on, two letters off at most, "Owned" one - over a bar
// found in part only the first is cut
bool bothChips(const std::string& letters) {
    return hasWord(letters.substr(0, 13), "affordable", 2) && hasWord(letters, "owned");
}

// The two chips over the bar on a view, read close round their words: with
// the room round the whole row its letters come to the net at a quarter of
// its height, and those of a small kiosk are read as others ("AfordabeOomad"
// on the Greycat MFC, "AffordableOwned x" so). In the least of the three
// channels: the screen's pixel grid stripes a ship's kiosk in colours (green
// and violet on the Ironclad's), its lettering is light in all three. Once
// more with the grid smoothed away where that says something else, but not
// where it says next to nothing. Empty where the chips are not there.
constexpr size_t CHIPS_LETTERS_LEAST = 8;
std::string chipsOver(const cv::Mat& bgr, const StationView& seen, TextLineReader& reader) {
    const cv::Mat least = leastChannel(partOfView(bgr, seen, partOf(seen.bar, CHIPS_X0, CHIPS_X1, CHIPS_Y0, CHIPS_Y1, seen.size)));
    for (const bool smoothed : {false, true}) {
        cv::Mat chips = least;
        if (smoothed) cv::blur(least, chips, cv::Size(gridBox(seen.bar), gridBox(seen.bar)));
        cv::cvtColor(chips, chips, cv::COLOR_GRAY2BGR);
        const TextLineReader::Line read = reader.read(chips);
        const std::string letters = lowLetters(read.text);
        if (tracing()) {
            std::printf("    chips on the %s view: '%s' mean %.2f\n", smoothed ? "evened" : "sharp", read.text.c_str(), read.mean);
        }
        if (bothChips(letters)) return read.text;
        if (letters.size() < CHIPS_LETTERS_LEAST) break;
    }
    return std::string();
}

// The ends of a shape's columns, the upper and the lower ones
struct ColumnEnds {
    std::vector<cv::Point> upper, lower;
};
ColumnEnds columnEnds(const cv::Mat& shape) {
    ColumnEnds ends;
    for (int x = 0; x < shape.cols; x++) {
        int top = 0, bottom = shape.rows - 1;
        while (top < shape.rows && !shape.at<uchar>(top, x)) top++;
        if (top == shape.rows) continue;
        while (!shape.at<uchar>(bottom, x)) bottom--;
        ends.upper.push_back(cv::Point(x, top));
        ends.lower.push_back(cv::Point(x, bottom));
    }
    return ends;
}

// The line, turned MOST_TILT at most, that most of the points given lie on
// in a band two pixels high: how steep, where it meets x 0, how many
struct EdgeLine {
    double slope = 0, at = 0;
    int through = 0;
    double off(const cv::Point& p) const { return p.y - slope * p.x - at; }
    bool holds(const cv::Point& p) const { return std::abs(off(p)) <= 1.0; }
};
EdgeLine lineThrough(const std::vector<cv::Point>& points) {
    EdgeLine best;
    std::vector<int> count;
    for (int degrees = -static_cast<int>(MOST_TILT); degrees <= static_cast<int>(MOST_TILT); degrees++) {
        const double slope = std::tan(degrees * CV_PI / 180.0);
        double least = 1e9, most = -1e9;
        for (const cv::Point& p : points) {
            least = (std::min)(least, p.y - slope * p.x);
            most = (std::max)(most, p.y - slope * p.x);
        }
        if (most < least) return best;
        count.assign(static_cast<size_t>(most - least) + 3, 0);
        for (const cv::Point& p : points) count[static_cast<size_t>(p.y - slope * p.x - least)]++;
        for (size_t i = 0; i + 1 < count.size(); i++) {
            if (count[i] + count[i + 1] <= best.through) continue;
            best.through = count[i] + count[i + 1];
            best.slope = slope;
            best.at = least + static_cast<double>(i) + 1.0;
        }
    }
    return best;
}

// A strip of its own colour on the picture: a bar, for all that is known yet
struct Strip {
    cv::RotatedRect rect;   // angle in degrees, + for the right end lower
    cv::Vec3d ground;       // BGR, above and below it
};

// Of a shape in the small look the strip along one of its long edges: the
// edge on one line over half its width, the shape there - at its thinner
// columns, for a tile or a tooltip can run into a bar from below, a chip
// from above - long for how thick it is, and no hair
constexpr double STRIP_EDGE = 0.5, STRIP_THICK_MOST = 1.0 / 9, STRIP_THICK_LEAST = 1.0 / 36;
bool stripAlong(const cv::Mat& shape, const std::vector<cv::Point>& ends, bool upper, cv::RotatedRect& strip) {
    const EdgeLine line = lineThrough(ends);
    if (line.through < STRIP_EDGE * shape.cols) return false;
    std::vector<int> thick, across;
    for (const cv::Point& p : ends) {
        if (!line.holds(p)) continue;
        int y = p.y;
        while (y >= 0 && y < shape.rows && shape.at<uchar>(y, p.x)) y += upper ? 1 : -1;
        thick.push_back(std::abs(y - p.y));
        across.push_back(p.x);
    }
    std::nth_element(thick.begin(), thick.begin() + thick.size() / 4, thick.end());
    const double thin = thick[thick.size() / 4], along = across.back() - across.front() + 1;
    if (thin < along * STRIP_THICK_LEAST || thin > along * STRIP_THICK_MOST) return false;
    const double x = (across.front() + across.back()) / 2.0, y = line.slope * x + line.at + (upper ? thin - 1 : 1 - thin) / 2.0;
    strip = cv::RotatedRect(cv::Point2f(static_cast<float>(x), static_cast<float>(y)),
                            cv::Size2f(static_cast<float>(along), static_cast<float>(thin)),
                            static_cast<float>(std::atan(line.slope) * 180.0 / CV_PI));
    return true;
}

// The strips of a part of the picture, looked for with the picture 360 rows
// high - a quarter of the size at 1440 lines: the whole picture at half its
// size cost a look without a kiosk 35 ms
constexpr double STRIP_ROWS = 360;
std::vector<Strip> stripsIn(const cv::Mat& bgr, const cv::Rect& area) {
    std::vector<Strip> strips;
    const double s = (std::min)(1.0, STRIP_ROWS / bgr.rows), rows = bgr.rows * s;
    cv::Mat sized, smooth, ground, labels, stats, centroids;
    cv::resize(bgr(area), sized, cv::Size(), s, s, cv::INTER_AREA);
    cv::blur(sized, smooth, cv::Size(3, 1));
    cv::Mat mask = colourOverGround(smooth, static_cast<int>(rows * 0.045) | 1, ground);
    // what is two rows high over a run of nine: a bar turned MOST_TILT still,
    // no letter, icon or upright line
    const cv::Mat run = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(9, 2));
    cv::erode(mask, mask, run, cv::Point(4, 0));
    cv::dilate(mask, mask, run, cv::Point(4, 1));
    const int n = cv::connectedComponentsWithStats(mask, labels, stats, centroids, 4, CV_32S);
    for (int i = 1; i < n; i++) {
        const cv::Rect r(stats.at<int>(i, cv::CC_STAT_LEFT), stats.at<int>(i, cv::CC_STAT_TOP),
                         stats.at<int>(i, cv::CC_STAT_WIDTH), stats.at<int>(i, cv::CC_STAT_HEIGHT));
        // (a bar's end can stand apart from it here; a longer one's list does
        // not fit the picture's height)
        if (r.width < rows * ANY_BAR_LONG_LEAST * 0.8 || r.width > rows * ANY_BAR_LONG_MOST) continue;
        const cv::Mat shape = labels(r) == i;
        const ColumnEnds ends = columnEnds(shape);
        for (const bool upper : {true, false}) {
            Strip strip;
            if (!stripAlong(shape, upper ? ends.upper : ends.lower, upper, strip.rect)) continue;
            strip.rect.center += cv::Point2f(r.tl());
            const cv::Mat under = alongBar(ground, strip.rect, 0.5, 0.95, 0, strip.rect.size.height / strip.rect.size.width);
            strip.ground = middleColour(under, cv::Rect(cv::Point(), under.size()));
            if (strip.ground[0] < 0) continue;
            // back on the picture, pixel middles on pixel middles
            const cv::Point2f half(0.5f, 0.5f);
            strip.rect.center = (strip.rect.center + half) * (1.0 / s) - half + cv::Point2f(area.tl());
            strip.rect.size = strip.rect.size * static_cast<float>(1.0 / s);
            const bool again = std::any_of(strips.begin(), strips.end(), [&](const Strip& other) {
                const cv::Point2f d = other.rect.center - strip.rect.center;
                return std::abs(d.x) < 0.1 * strip.rect.size.width && std::abs(d.y) < 0.5 * strip.rect.size.height;
            });
            if (!again) strips.push_back(strip);
        }
    }
    return strips;
}

// How far a part of the picture lies from the ground (0) to a strip's own
// colour (1) - lettering beyond -, by the means of `size` cells of it
cv::Mat levelsOf(const cv::Mat& part, const cv::Size& size, const cv::Vec3d& ground, const cv::Vec3d& own) {
    cv::Mat exact, means, levels;
    part.convertTo(exact, CV_32F);
    cv::resize(exact, means, size, 0, 0, cv::INTER_AREA);
    const cv::Vec3d up = (own - ground) * (1.0 / (own - ground).dot(own - ground));
    cv::transform(means, levels, cv::Matx14d(up[0], up[1], up[2], -up.dot(ground)));
    return levels;
}

// In a column of such levels, from `from` on by `step`, where they fall under
// half: between two rows, as they lie to either side of it; -1 for nowhere
double fallFrom(const cv::Mat& levels, int column, int from, int step) {
    for (int y = from; y >= 0 && y < levels.rows; y += step) {
        const double here = levels.at<float>(y, column);
        if (here >= 0.5) continue;
        if (y == from) return -1;
        const double before = levels.at<float>(y - step, column);
        return y - step + step * (before - 0.5) / (before - here);
    }
    return -1;
}

// A strip measured on the picture itself, half a station's bar's pixels along
// it at most: its upper and lower edge in EDGE_PIECES pieces, its turn the
// middle one of the slopes from piece to piece - a chip or a tile's frame
// that touches it moves a few of them only. False where it has no colour of
// its own (`own`) or no edges.
constexpr int EDGE_PIECES = 24;
bool edgesMeasured(const cv::Mat& bgr, Strip& strip, cv::Vec3d& own) {
    cv::RotatedRect& bar = strip.rect;
    const double sized = (std::min)(1.0, STATION_BAR_LONG / 2 / bar.size.width), h = bar.size.height / bar.size.width;
    const cv::Mat part = alongBar(bgr, bar, 0, 1, -2 * h, 3 * h, sized);
    const int middle = part.rows / 2, some = (std::max)(1, part.rows / 20);
    own = middleColour(part, cv::Rect(part.cols / 2, middle - some, part.cols * 9 / 20, 2 * some));
    if (own[0] < 0 || cv::norm(own - strip.ground) < LEAST_OWN_COLOUR) return false;
    const cv::Mat levels = levelsOf(part, cv::Size(EDGE_PIECES, part.rows), strip.ground, own);
    std::vector<cv::Point2d> upper, lower;
    for (int i = 0; i < EDGE_PIECES; i++) {
        const double top = fallFrom(levels, i, middle, -1), bottom = fallFrom(levels, i, middle, 1);
        if (top >= 0) upper.push_back(cv::Point2d(i, top));
        if (bottom >= 0) lower.push_back(cv::Point2d(i, bottom));
    }
    if ((std::min)(upper.size(), lower.size()) < EDGE_PIECES / 2) return false;
    std::vector<double> slopes, tops, bottoms;
    for (const auto* edge : {&upper, &lower}) {
        for (size_t a = 0; a < edge->size(); a++) {
            for (size_t b = a + EDGE_PIECES / 4; b < edge->size(); b++) {
                slopes.push_back(((*edge)[b].y - (*edge)[a].y) / ((*edge)[b].x - (*edge)[a].x));
            }
        }
    }
    const double slope = middleOf(slopes), half = (EDGE_PIECES - 1) / 2.0;
    for (const cv::Point2d& p : upper) tops.push_back(p.y - slope * (p.x - half));
    for (const cv::Point2d& p : lower) bottoms.push_back(p.y - slope * (p.x - half));
    const double top = middleOf(tops), bottom = middleOf(bottoms), a = bar.angle * CV_PI / 180.0;
    const double off = ((top + bottom) / 2 - (part.rows - 1) / 2.0) / sized;
    bar.center += cv::Point2f(static_cast<float>(-off * std::sin(a)), static_cast<float>(off * std::cos(a)));
    bar.size.height = static_cast<float>((std::max)(1.0, bottom - top) / sized);
    bar.angle += static_cast<float>(std::atan(slope * EDGE_PIECES / part.cols) * 180.0 / CV_PI);
    return std::abs(bar.angle) <= MOST_TILT + 1;
}

// ...and its ends: from its middle out while it is nearer its own colour than
// its ground's, over gaps of a hundredth of its length
void endsMeasured(const cv::Mat& bgr, Strip& strip, const cv::Vec3d& own) {
    cv::RotatedRect& bar = strip.rect;
    const double h = bar.size.height / bar.size.width, sized = (std::min)(1.0, STATION_BAR_LONG / bar.size.width);
    const cv::Mat line = alongBar(bgr, bar, -1.0, 2.0, h * 0.2, h * 0.8, sized);
    const cv::Mat levels = levelsOf(line, cv::Size(line.cols, 1), strip.ground, own);
    const int most = (std::max)(2, cvRound(line.cols / 300.0));
    auto end = [&](int step) {
        int last = line.cols / 2, gap = 0;
        for (int x = last; x >= 0 && x < line.cols && gap <= most; x += step) {
            gap = levels.at<float>(0, x) >= 0.5 ? 0 : gap + 1;
            if (gap == 0) last = x;
        }
        return last;
    };
    const int left = end(-1), right = end(1);
    const double along = ((left + right) / 2.0 - (line.cols - 1) / 2.0) / sized, a = bar.angle * CV_PI / 180.0;
    bar.center += cv::Point2f(static_cast<float>(along * std::cos(a)), static_cast<float>(along * std::sin(a)));
    bar.size.width = static_cast<float>((right - left + 1) / sized);
}

bool straightAndWhole(const cv::Mat& bgr, const cv::Rect& bar) {
    Strip strip;
    strip.rect = cv::RotatedRect(cv::Point2f(bar.x + (bar.width - 1) / 2.f, bar.y + (bar.height - 1) / 2.f),
                                 cv::Size2f(static_cast<float>(bar.width), static_cast<float>(bar.height)), 0);
    strip.ground = middleColour(bgr, partOf(bar, GROUND_X0, GROUND_X1, OWNED_Y0, OWNED_Y1, bgr.size()));
    cv::Vec3d own;
    if (strip.ground[0] < 0 || !edgesMeasured(bgr, strip, own)) return true;
    endsMeasured(bgr, strip, own);
    if (tracing()) {
        std::printf("    the bar measured: %.0f long of %d, turned %.2f degrees\n", strip.rect.size.width, bar.width, strip.rect.angle);
    }
    return std::abs(strip.rect.angle) < LEAST_TILT && strip.rect.size.width < (1 + LEAST_CUT) * bar.width;
}

// Whether a strip is a section's bar with the filter row over it, told off
// the pixels before a word is read: lettering at its left end, the heading;
// one plain colour from its middle on; over it lettering where the two chips
// stand, and none right of them. A cockpit has many a strip of its colour,
// hardly one like this, and every one read costs a look 15 ms.
bool headedBar(const cv::Mat& bgr, const cv::RotatedRect& bar, const cv::Vec3d& own, const cv::Vec3d& ground) {
    const double k = std::clamp(cv::norm(STATION_BAR - STATION_GROUND) / cv::norm(own - ground), 1.0 / LIGHT_MOST, LIGHT_MOST);
    const double h = bar.size.height / bar.size.width;
    auto lettered = [&](double x0, double x1, double y0, double y1) {
        cv::Mat least = leastChannel(alongBar(bgr, bar, x0, x1, y0, y1));
        least.convertTo(least, CV_8U, k);
        return letterLevel(least) <= 255;
    };
    const bool heading = lettered(0.02, 0.3, h * 0.1, h * 0.9), plain = !lettered(0.5, 0.95, h * 0.25, h * 0.75);
    const bool first = lettered(CHIPS_X0, OWNED_X0, CHIPS_Y0, CHIPS_Y1), second = lettered(OWNED_X0, CHIPS_X1, CHIPS_Y0, CHIPS_Y1);
    const bool beside = !lettered(GROUND_X0, GROUND_X1, OWNED_Y0, OWNED_Y1);
    if (tracing()) {
        std::printf("    strip %.0f,%.0f %.0fx%.0f turned %.2f, its colour %.0f,%.0f,%.0f on %.0f,%.0f,%.0f (RGB):%s%s%s%s%s\n",
                    bar.center.x, bar.center.y, bar.size.width, bar.size.height, bar.angle, own[2], own[1], own[0], ground[2],
                    ground[1], ground[0], heading ? " headed" : "", plain ? " plain" : "", first ? " first chip" : "",
                    second ? " second chip" : "", beside ? " plain beside them" : "");
    }
    return heading && plain && first && second && beside;
}

}  // namespace

std::vector<cv::RotatedRect> findKioskBarsAnyColour(const cv::Mat& bgr, const cv::Rect& within) {
    std::vector<cv::RotatedRect> bars;
    const cv::Rect whole(0, 0, bgr.cols, bgr.rows);
    const cv::Rect area = within.area() > 0 ? (within & whole) : whole;
    if (bgr.empty() || bgr.channels() != 3 || area.width < 40 || area.height < 40) return bars;
    for (Strip& strip : stripsIn(bgr, area)) {
        const cv::RotatedRect seen = strip.rect;
        cv::Vec3d own;
        // (twice: the first time along the small look's line, a degree off)
        const bool edged = edgesMeasured(bgr, strip, own) && edgesMeasured(bgr, strip, own);
        if (edged) endsMeasured(bgr, strip, own);
        const cv::RotatedRect& bar = strip.rect;
        const double aspect = bar.size.width / bar.size.height;
        if (tracing()) {
            std::printf("    strip? %.0f,%.0f %.0fx%.0f turned %.1f, measured %.0f,%.0f %.0fx%.1f turned %.2f aspect %.1f%s\n",
                        seen.center.x, seen.center.y, seen.size.width, seen.size.height, seen.angle, bar.center.x, bar.center.y,
                        bar.size.width, bar.size.height, bar.angle, aspect, edged ? "" : " no edges");
        }
        if (!edged || aspect < 12 || aspect > 26 || bar.size.width < bgr.rows * ANY_BAR_LONG_LEAST) continue;
        const bool known = std::any_of(bars.begin(), bars.end(), [&](const cv::RotatedRect& b) {
            return std::abs(b.center.x - bar.center.x) + std::abs(b.center.y - bar.center.y) < 0.05 * bar.size.width;
        });
        if (!known && headedBar(bgr, bar, own, strip.ground)) bars.push_back(bar);
    }
    std::sort(bars.begin(), bars.end(), [](const cv::RotatedRect& a, const cv::RotatedRect& b) { return a.center.y < b.center.y; });
    return bars;
}

KioskList readKioskListAnyColour(const cv::Mat& input, TextLineReader& reader, const cv::Rect& lastBar) {
    KioskList list;
    if (input.empty() || !reader.ready() || DEV_ENV("SCMINER_FABRICATOR_STATION_ONLY")) return list;
    const cv::Mat bgr = bgrOf(input);
    const cv::Size size = bgr.size();
    std::vector<cv::Point2f> tried;
    for (const cv::Rect& area : areasNear(lastBar, size)) {
        std::vector<cv::RotatedRect> bars = findKioskBarsAnyColour(bgr, area);
        if (area.area() > 0) {
            const cv::Point2f last(lastBar.x + lastBar.width / 2.0f, lastBar.y + lastBar.height / 2.0f);
            auto unlike = [&](const cv::RotatedRect& r) {
                return std::abs(r.center.x - last.x) + std::abs(r.center.y - last.y) + std::abs(r.size.width - lastBar.width);
            };
            std::stable_sort(bars.begin(), bars.end(),
                             [&](const cv::RotatedRect& a, const cv::RotatedRect& b) { return unlike(a) < unlike(b); });
        }
        int tries = 0;
        for (const cv::RotatedRect& bar : bars) {
            if (++tries > MOST_TRIES) break;
            const bool again = std::any_of(tried.begin(), tried.end(), [&](const cv::Point2f& t) {
                return std::abs(t.x - bar.center.x) + std::abs(t.y - bar.center.y) < 0.05 * bar.size.width;
            });
            if (again) continue;
            tried.push_back(bar.center);
            StationView seen;
            if (!seenAsStations(bgr, bar, seen)) continue;
            list.filterText = chipsOver(bgr, seen, reader);
            if (list.filterText.empty()) continue;
            const cv::Mat view = partOfView(bgr, seen, cv::Rect(cv::Point(), seen.size));
            list.found = true;
            list.bar = seen.bar;
            list.gain = 1.0;
            list.tilt = bar.angle;
            list.toView = seen.toView;
            readChipAndCounter(view, true, reader, list);
            list.view = evenedView(view, seen.bar, false);
            list.shapes = evenedView(view, seen.bar, true);
            return list;
        }
    }
    return list;
}

namespace {

cv::Point2d mapped(const cv::Mat& m, const cv::Point2d& p) {
    return cv::Point2d(m.at<double>(0, 0) * p.x + m.at<double>(0, 1) * p.y + m.at<double>(0, 2),
                       m.at<double>(1, 0) * p.x + m.at<double>(1, 1) * p.y + m.at<double>(1, 2));
}

}  // namespace

cv::Point kioskPointOnView(const KioskList& list, const cv::Point& p) {
    if (list.toView.empty() || p.x < 0 || p.y < 0) return p;
    return cv::Point(mapped(list.toView, p));
}

cv::Point kioskPointOnPicture(const KioskList& list, const cv::Point& p) {
    if (list.toView.empty()) return p;
    cv::Mat back;
    cv::invertAffineTransform(list.toView, back);
    return cv::Point(mapped(back, p));
}

cv::Rect kioskBarOnPicture(const KioskList& list) {
    if (list.toView.empty()) return list.bar;
    const double larger = std::hypot(list.toView.at<double>(0, 0), list.toView.at<double>(0, 1));
    const cv::Point middle = kioskPointOnPicture(list, (list.bar.tl() + list.bar.br()) / 2);
    const cv::Size size(cvRound(list.bar.width / larger), cvRound(list.bar.height / larger));
    return cv::Rect(middle - cv::Point(size.width / 2, size.height / 2), size);
}

// --------------------------------------------------------------------------
// The tooltip without the pointer
// --------------------------------------------------------------------------

namespace {

// Where a list's tooltip stands, in widths of its first section's bar: the
// pointer on one of its tiles - under the bar, as wide as it, down to the
// page counter at 1.42 - and the box right below it, 0.58 of the bar wide,
// out past the list's right edge where the pointer is on its last column
constexpr double TIP_AREA_X0 = -0.1, TIP_AREA_X1 = 1.75, TIP_AREA_Y1 = 1.8;
// ...its top left corner over the tiles or a pointer's gap past them: the
// kiosk's pane right of the list has framed teal boxes with lettering too
// ("SELECT A BLUEPRINT TO FABRICATE", 1.68 bars right of the bar's start)
constexpr double TIP_CORNER_X0 = -0.05, TIP_CORNER_X1 = 1.04, TIP_CORNER_Y1 = 1.5;
// ...as wide as fitTooltipToList asks
constexpr double TIP_SHARE_MIN = 0.5, TIP_SHARE_MAX = 0.66;
// ...and on a list's view how wide exactly; 0 where the list stands on the
// picture as it is, whose tooltips are well over the levels asked for
constexpr double TIP_SHARE = 0.575;
int tooltipWidth(const KioskList& list) { return list.view.empty() ? 0 : cvRound(TIP_SHARE * list.bar.width); }
// The light lines down a tooltip's left and right sides: 31 to 72 greener
// than its fill on the pictures. The lines along its top and bottom fade
// into the fill on a kiosk seen from below (0 to 28) and are not asked for.
constexpr int FRAME_OVER_FILL = 15;

double middleGreen(const cv::Mat& bgr, const cv::Rect& r) {
    if (r.area() <= 0) return 0;
    std::vector<uchar> greens;
    greens.reserve(r.area());
    for (int y = r.y; y < r.y + r.height; y++) {
        const cv::Vec3b* row = bgr.ptr<cv::Vec3b>(y);
        for (int x = r.x; x < r.x + r.width; x++) greens.push_back(row[x][1]);
    }
    return middleOf(greens);
}

// The light line down each side of a box: the greenest column near its edge,
// over the middle three fifths of its height, against the box's fill with
// its lettering left out. Looked for further outside than in: the largest
// rectangle in a box can stop a few pixels short of its edge (7 of 270 on
// the Field Recon Suit Core's at 0.75 times the size).
bool framedBox(const cv::Mat& bgr, const cv::Rect& box, double* least = nullptr) {
    const cv::Rect whole(0, 0, bgr.cols, bgr.rows);
    const double fill =
        groundGreen(bgr, cv::Rect(box.x + box.width / 10, box.y + box.height / 4, box.width * 8 / 10,
                                  (std::max)(1, box.height / 2)) & whole);
    const int in = (std::max)(2, static_cast<int>(std::lround(box.width * 0.012)));
    const int out = (std::max)(3, static_cast<int>(std::lround(box.width * 0.04)));
    double weakest = 1e9;
    for (int side = 0; side < 2; side++) {
        const int edge = side == 0 ? box.x : box.x + box.width - 1;
        double best = -1;
        for (int x = edge - (side == 0 ? out : in); x <= edge + (side == 0 ? in : out); x++) {
            const cv::Rect column =
                cv::Rect(x, box.y + box.height / 5, 1, (std::max)(1, box.height * 3 / 5)) & whole;
            if (column.area() > 0) best = (std::max)(best, middleGreen(bgr, column));
        }
        weakest = (std::min)(weakest, best - fill);
    }
    if (least) *least = weakest;
    return fill > 0 && weakest >= FRAME_OVER_FILL;
}

bool sameBox(const cv::Rect& a, const cv::Rect& b) {
    return (a & b).area() >= 0.8 * (std::min)(a.area(), b.area());
}

}  // namespace

std::vector<cv::Rect> kioskTooltipBoxes(const cv::Mat& input, const cv::Rect& within, int barWidth) {
    std::vector<cv::Rect> boxes;
    if (input.empty() || barWidth <= 0) return boxes;
    const cv::Mat bgr = bgrOf(input);
    const cv::Rect area = within & cv::Rect(0, 0, bgr.cols, bgr.rows);
    const int minW = (std::max)(40, static_cast<int>(std::lround(barWidth * TIP_SHARE_MIN)));
    const int minH = (std::max)(10, static_cast<int>(std::lround(barWidth * 0.04)));
    // with the box's own teal and with less (findKioskTooltip): a box found
    // either way counts once
    for (const int teal : {TEAL_TOOLTIP, TEAL_BAR}) {
        for (const Solid& s : solidShapes(bgr, area, teal, 5, minW, minH)) {
            const cv::Rect& r = s.rect;
            const double aspect = r.width / static_cast<double>(r.height);
            const double share = r.width / static_cast<double>(barWidth);
            const int lines = linesForBox(r);
            double frame = 0;
            const bool shaped = s.fill >= 0.75 && aspect >= 2.4 && aspect <= 10.5 && lines >= 1 && lines <= 4 &&
                                share >= TIP_SHARE_MIN && share <= TIP_SHARE_MAX;
            const bool framed = shaped && framedBox(bgr, r, &frame);
            bool lettered = false;
            if (framed) {
                const std::vector<cv::Rect> ink = inkLines(bgr, r, lines);
                lettered = static_cast<int>(ink.size()) == lines;
                for (const cv::Rect& line : ink) lettered &= line.width >= 4 && line.height >= 4;
            }
            if (tracing()) {
                std::printf("    tooltip-like? %d,%d %dx%d fill %.2f aspect %.1f share %.2f lines %d frame %+.0f%s (teal %d)\n",
                            r.x, r.y, r.width, r.height, s.fill, aspect, share, lines, frame,
                            !shaped ? " shape off" : !framed ? " no frame" : !lettered ? " no lettering" : " - yes", teal);
            }
            if (!lettered) continue;
            const bool again =
                std::any_of(boxes.begin(), boxes.end(), [&](const cv::Rect& b) { return sameBox(b, r); });
            if (!again) boxes.push_back(r);
        }
    }
    return boxes;
}

std::vector<cv::Rect> kioskTooltipsBesideList(const cv::Mat& bgr, const cv::Rect& bar) {
    std::vector<cv::Rect> beside;
    const double b = bar.width;
    if (b <= 0) return beside;
    const cv::Rect area(static_cast<int>(std::lround(bar.x + TIP_AREA_X0 * b)), bar.y,
                        static_cast<int>(std::lround((TIP_AREA_X1 - TIP_AREA_X0) * b)),
                        static_cast<int>(std::lround(TIP_AREA_Y1 * b)));
    for (const cv::Rect& box : kioskTooltipBoxes(bgr, area, bar.width)) {
        // its top left corner on the tiles, where the game sets it right
        // below the pointer
        const double x = (box.x - bar.x) / b, y = (box.y - bar.y) / b;
        if (x < TIP_CORNER_X0 || x > TIP_CORNER_X1 || y <= 0 || y > TIP_CORNER_Y1) continue;
        beside.push_back(box);
    }
    return beside;
}

void readTooltipBesideList(const cv::Mat& input, const cv::Point& pointer, KioskReading& reading,
                           TextLineReader& reader) {
    const bool known = pointer.x >= 0 && pointer.y >= 0 && pointer.x < input.cols && pointer.y < input.rows;
    reading.pointer = known ? pointer : cv::Point(-1, -1);
    KioskTooltip& tip = reading.tooltip;
    reading.tooltipAt = tip.found ? KioskTooltipAt::Pointer : KioskTooltipAt::Nowhere;
    // a name off the tooltip at the pointer: that one
    if (tip.found && tip.blueprint >= 0) return;
    if (!reading.list.found || reading.list.bar.width <= 0 || input.empty() || !reader.ready()) return;
    const cv::Mat bgr = bgrOf(input);
    const cv::Mat& shapes = reading.list.shapes;
    const bool own = shapes.size() == bgr.size() && shapes.type() == bgr.type();
    const std::vector<cv::Rect> boxes = kioskTooltipsBesideList(own ? shapes : bgr, reading.list.bar);
    reading.boxesBesideList = static_cast<int>(boxes.size());
    // the one box only: of two, either could be the tooltip
    if (boxes.size() != 1) {
        if (!tip.found) {
            tip.why = boxes.empty() ? "no tooltip at the pointer or beside the list"
                                    : std::to_string(boxes.size()) + " boxes beside the list like its tooltip";
        }
        return;
    }
    const cv::Rect& box = boxes.front();
    // the box at the pointer, read already
    if (tip.found && sameBox(tip.box, box)) return;
    // read as the game shows it: the arrow's tip 0.05 of the box's width up
    // and left of its corner (18 pixels at 358 wide)
    const int arrow = static_cast<int>(std::lround(box.width * 0.05));
    KioskTooltip beside =
        readKioskTooltip(bgr, box.tl() - cv::Point(arrow, arrow), reader, own ? shapes : cv::Mat(), tooltipWidth(reading.list));
    if (!beside.found || !sameBox(beside.box, box)) {
        if (!tip.found) tip.why = "the box beside the list read as another";
        return;
    }
    tip = beside;
    reading.tooltipAt = KioskTooltipAt::BesideList;
}

KioskReading readFabricatorKiosk(const cv::Mat& bgr, const cv::Point& pointer, TextLineReader& reader) {
    KioskReading reading;
    const auto started = std::chrono::steady_clock::now();
    reading.list = readKioskList(bgr, reader);
    readKioskTooltipOf(bgr, pointer, reader, reading);
    reading.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    return reading;
}

void readKioskTooltipOf(const cv::Mat& bgr, const cv::Point& pointer, TextLineReader& reader, KioskReading& reading) {
    const bool onPicture = pointer.x >= 0 && pointer.y >= 0 && pointer.x < bgr.cols && pointer.y < bgr.rows;
    // in the light the list's bar says the kiosk is in
    const cv::Mat seen = kioskInLight(bgr, reading.list);
    const cv::Point at = kioskPointOnView(reading.list, pointer);
    if (onPicture) reading.tooltip = readKioskTooltip(seen, at, reader, reading.list.shapes, tooltipWidth(reading.list));
    // none at the pointer, or the pointer not known: the one beside the list
    readTooltipBesideList(seen, onPicture ? at : cv::Point(-1, -1), reading, reader);
    fitTooltipToList(reading.tooltip, reading.list);
}

}  // namespace SCMiner
