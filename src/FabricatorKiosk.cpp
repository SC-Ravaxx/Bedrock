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

// Teal standing out of what lies above and below it, whatever the picture's
// light: green and blue over red half as much again as the ground a vertical
// opening `tallest` high leaves there (a band thinner than that is taken
// away), and 4 at least. The kiosk's bar is 21 over a ground of 9 in the dark
// room of the 22:54 snapshots, 46 over 23 on the 17:22 ones - an absolute
// level finds it on the one and not the other.
constexpr int TEAL_OVER_GROUND_LEAST = 4;
cv::Mat tealOverGround(const cv::Mat& bgr, int tallest) {
    std::vector<cv::Mat> ch;
    cv::split(bgr, ch);
    cv::Mat teal, ground;
    cv::subtract(cv::min(ch[0], ch[1]), ch[2], teal);
    // the ground worked out at half the size: as good for a level, a quarter
    // of the work
    cv::Mat small;
    cv::resize(teal, small, cv::Size(), 0.5, 0.5, cv::INTER_AREA);
    cv::morphologyEx(small, small, cv::MORPH_OPEN,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, (tallest / 2) | 1)));
    cv::resize(small, ground, teal.size(), 0, 0, cv::INTER_LINEAR);
    cv::Mat twice, ground3;
    teal.convertTo(twice, CV_16S, 2.0);
    ground.convertTo(ground3, CV_16S, 3.0, 2.0);
    return (twice >= ground3) & (teal >= TEAL_OVER_GROUND_LEAST);
}

// The solid teal shapes of a part of the picture, lettering counted in, each
// as the largest rectangle it holds. An opening first takes away what is a
// few pixels thin - tiles' edges, frames. Teal is green and blue `teal` over
// red; where `teal` is 0, `also` alone - a mask as large as the area.
std::vector<Solid> solidShapes(const cv::Mat& bgr, const cv::Rect& area, int teal, int open, int minW, int minH,
                               bool along = false, const cv::Mat& also = cv::Mat()) {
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
        std::vector<std::vector<cv::Point>> outline;
        cv::findContours(own.clone(), outline, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
        cv::Mat whole = cv::Mat::zeros(own.size(), CV_8U);
        cv::drawContours(whole, outline, -1, cv::Scalar(255), cv::FILLED);
        cv::morphologyEx(whole, whole, cv::MORPH_CLOSE, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(open, open)));
        // the largest rectangle in it: what hangs on to the box - the pointer
        // at its corner, a tile's rendering beside it - falls away
        const cv::Rect core = grown(largestRectangle(whole), whole, along);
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
    size_t p = 0;
    while (p < x.size() && p < y.size() && x[p] == y[p]) p++;
    size_t s = 0;
    while (s < x.size() - p && s < y.size() - p && x[x.size() - 1 - s] == y[y.size() - 1 - s]) s++;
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
    // what the two write alike at the start and at the end, as kioskVariant
    size_t p = 0;
    while (p < x.size() && p < y.size() && x[p] == y[p]) p++;
    size_t s = 0;
    while (s < x.size() - p && s < y.size() - p && x[x.size() - 1 - s] == y[y.size() - 1 - s]) s++;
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

cv::Rect findKioskTooltip(const cv::Mat& bgr, const cv::Point& p) {
    if (bgr.empty() || bgr.channels() != 3) return cv::Rect();
    const int rows = bgr.rows;
    // a box at most 0.6 of the screen's height wide, on any side of the pointer
    const cv::Rect area = cv::Rect(p.x - static_cast<int>(rows * 0.8), p.y - static_cast<int>(rows * 0.35),
                                   static_cast<int>(rows * 1.6), static_cast<int>(rows * 0.7)) &
                          cv::Rect(0, 0, bgr.cols, bgr.rows);
    // the box's own teal first; where a tile's ground in the same light comes
    // near it (and the box with it), once more with less
    for (const int teal : {TEAL_TOOLTIP, TEAL_BAR}) {
        cv::Rect best;
        double bestGap = MAX_CORNER_GAP;
        for (const Solid& s : solidShapes(bgr, area, teal, 5, 60, 18)) {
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
        if (!best.empty()) return best;
    }
    return cv::Rect();
}

KioskTooltip readKioskTooltip(const cv::Mat& input, const cv::Point& pointer, TextLineReader& reader,
                              const cv::Mat& shapes) {
    KioskTooltip tip;
    if (input.empty() || !reader.ready()) return tip;
    cv::Mat bgr;
    if (input.channels() == 4) {
        cv::cvtColor(input, bgr, cv::COLOR_BGRA2BGR);
    } else {
        bgr = input;
    }
    const bool own = shapes.size() == bgr.size() && shapes.type() == bgr.type();
    tip.box = findKioskTooltip(own ? shapes : bgr, pointer);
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
    std::nth_element(greens.begin(), greens.begin() + greens.size() / 2, greens.end());
    const int green = greens[greens.size() / 2];
    const cv::Mat counted = teal | (leastChannel(part) > green) | paleOf(part);
    return cv::countNonZero(counted) / static_cast<double>(part.total());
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
    std::nth_element(greens.begin(), greens.begin() + greens.size() / 2, greens.end());
    return greens[greens.size() / 2];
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

// Whether a word stands in letters, a letter off at most
bool hasWord(const std::string& letters, const std::string& word) {
    if (letters.find(word) != std::string::npos) return true;
    for (size_t len : {word.size() - 1, word.size(), word.size() + 1}) {
        for (size_t at = 0; at + len <= letters.size(); at++) {
            if (TextTools::editDistance(letters.substr(at, len), word) <= 1) return true;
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
        // letters: 0.025-0.05 of the bar high; the box's edges are long and thin
        if (h < barWidth * 0.018 || h > barWidth * 0.06 || w > barWidth * 0.06) continue;
        const cv::Rect r(stats.at<int>(i, cv::CC_STAT_LEFT), stats.at<int>(i, cv::CC_STAT_TOP), w, h);
        box = box.area() > 0 ? (box | r) : r;
    }
    if (box.area() <= 0) return cv::Rect();
    return box + part.tl();
}

}  // namespace

std::vector<cv::Rect> findKioskBars(const cv::Mat& bgr, const cv::Rect& within) {
    std::vector<cv::Rect> bars;
    const cv::Rect whole(0, 0, bgr.cols, bgr.rows);
    const cv::Rect area = within.area() > 0 ? (within & whole) : whole;
    if (bgr.empty() || bgr.channels() != 3 || area.area() <= 0) return bars;
    // looked for at half size on a large picture; the sizes asked of a bar
    // are the whole picture's, whatever part is looked at
    cv::Mat half = bgr(area);
    double s = 1.0;
    if (bgr.rows > 900) {
        cv::resize(bgr(area), half, cv::Size(), 0.5, 0.5, cv::INTER_AREA);
        s = 0.5;
    }
    const double rows = bgr.rows * s;
    // a bar at least half as long and high as the kiosk's on the snapshots
    // (0.43 and 0.022 of the picture's height): a kiosk further away has
    // letters too small to read, and other screens' thin teal bands - a scan
    // panel's heading, the PTU's watermark - stay out
    const int minLong = static_cast<int>(rows * BAR_LONG_LEAST);
    const int minHigh = (std::max)(5, static_cast<int>(std::lround(rows * BAR_HIGH_LEAST)));
    // ...teal standing out of its ground as a bar does in any light - a band
    // up to 0.045 of the picture high, a bar 0.8 of it long (the kiosk's is
    // 0.43 at the snapshots' distance). Not teal over a level: on the 17:22
    // snapshots made 1.4 times as light the ground round the bar is teal
    // enough too (green 34 over red), and the bar is lost in it.
    const int tallest = static_cast<int>(rows * 0.045) | 1;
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

KioskList readKioskList(const cv::Mat& input, TextLineReader& reader, const cv::Rect& lastBar) {
    KioskList list;
    if (input.empty() || !reader.ready()) return list;
    cv::Mat bgr;
    if (input.channels() == 4) {
        cv::cvtColor(input, bgr, cv::COLOR_BGRA2BGR);
    } else {
        bgr = input;
    }
    const cv::Size size = bgr.size();
    // Where the bar stood the last time first: the kiosk moves on the screen
    // only as the player's head does, or grows as he steps nearer - half a bar
    // to either side, a quarter above and below. Then the whole picture.
    std::vector<cv::Rect> areas;
    if (lastBar.area() > 0) {
        const int b = lastBar.width;
        const cv::Rect around = cv::Rect(lastBar.x - b / 2, lastBar.y - b / 4, 2 * b, lastBar.height + b / 2) &
                                cv::Rect(0, 0, size.width, size.height);
        if (around.area() > 0) areas.push_back(around);
    }
    areas.push_back(cv::Rect());
    std::vector<cv::Rect> tried;
    for (const cv::Rect& area : areas) {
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
            const bool owned = hasWord(letters, "owned");
            if (!owned && !hasWord(letters, "affordable")) continue;
            list.bar = bar;
            list.filterText = read.text;
            list.gain = gain;
            if (owned) {
                const cv::Rect chip = partOf(bar, OWNED_X0, OWNED_X1, OWNED_Y0, OWNED_Y1, size);
                const double barGreen = groundGreen(inLight(bgr, barFill(bar, size), gain));
                const double chipGreen = groundGreen(inLight(bgr, chip, gain));
                list.ownedFill = barGreen > 0 ? chipGreen / barGreen : 0;
                if (list.ownedFill >= CHIP_ON) list.owned = KioskFilter::On;
                else if (list.ownedFill > 0 && list.ownedFill <= CHIP_OFF) list.owned = KioskFilter::Off;
                if (tracing()) std::printf("    owned chip green %.0f, bar %.0f\n", chipGreen, barGreen);
            }
            break;
        }
        if (list.bar.area() > 0) break;
    }
    if (list.bar.area() <= 0) return readKioskListAnyColour(bgr, reader, lastBar);
    const cv::Rect pagePart = partOf(list.bar, PAGE_X0, PAGE_X1, PAGE_Y0, PAGE_Y1, size);
    cv::Rect counter = counterInk(inLight(bgr, pagePart, list.gain), cv::Rect(cv::Point(0, 0), pagePart.size()),
                                  list.bar.width);
    if (counter.area() > 0) {
        counter += pagePart.tl();
        const int h = counter.height;
        const cv::Rect where =
            cv::Rect(counter.x - h, counter.y - h / 3, counter.width + 2 * h, counter.height + 2 * (h / 3)) &
            cv::Rect(0, 0, size.width, size.height);
        const TextLineReader::Line read = reader.read(inLight(bgr, where, list.gain));
        list.pageText = read.text;
        if (tracing()) {
            std::printf("    page counter at %d,%d %dx%d: '%s' mean %.2f\n", where.x, where.y, where.width,
                        where.height, read.text.c_str(), read.mean);
        }
        parseKioskPage(read.text, list.page, list.pages);
    }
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
// stand in a console seen from aside (turned 7.8 degrees on the Carrack).
// Its bar is found by how much more colourful it is than its ground,
// whatever the colour, along whatever line it runs; the kiosk's part of the
// picture is then turned straight and brought to the station kiosk's
// colours, and read there as the station's kiosk is.
constexpr double MOST_TILT = 12.0;     // degrees a bar may be turned
constexpr double LEAST_TILT = 0.4;     // ...less is straight
// The screen's pixel grid smoothed away first: a box this share of the
// picture's height wide (10 pixels at 1440 lines; the Ironclad's stripes
// stand 9 apart)
constexpr double GRID_SMOOTH = 0.007;
// The station kiosk's bar and ground (PTU, 17:22), BGR: the colours the
// reader's levels were measured in
const cv::Vec3d STATION_BAR(46, 49, 0), STATION_GROUND(32, 34, 10);
// ...where a kiosk's own ground is: right of the filter row, as high as the
// Owned chip
constexpr double GROUND_X0 = 0.62, GROUND_X1 = 0.95;
// A bar this little apart from its ground in colour has none of its own
constexpr double LEAST_OWN_COLOUR = 3.0;
// A ship's screen draws its lettering softer and wider than the station's
// (on the Carrack a fifth of a tooltip's box is its lettering's soft edge,
// neither teal nor pale, at the station hardly any): on the view a pixel
// whose least channel stands this far over the teal is lettering's edge,
// brought towards white the more the higher it stands, all of it from the
// second level on
constexpr int LIFT_FROM = 40, LIFT_FULL = 110, LIFT_WHITE = 230;

// How colourful a pixel is - its largest channel over its least - standing
// out of what lies above and below as a bar does: half as much again as the
// ground a vertical opening `tallest` high leaves there, 4 at least. The
// bars: 49 over 24 at the station, 9 over 3 on the Ironclad, 32 over 15 on
// the Carrack.
cv::Mat colourOverGround(const cv::Mat& bgr, int tallest) {
    std::vector<cv::Mat> ch;
    cv::split(bgr, ch);
    const cv::Mat colour = cv::max(cv::max(ch[0], ch[1]), ch[2]) - cv::min(cv::min(ch[0], ch[1]), ch[2]);
    cv::Mat quarter, ground;
    cv::resize(colour, quarter, cv::Size(), 0.5, 0.5, cv::INTER_AREA);
    cv::morphologyEx(quarter, quarter, cv::MORPH_OPEN,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, (tallest / 2) | 1)));
    cv::resize(quarter, ground, colour.size(), 0, 0, cv::INTER_LINEAR);
    cv::Mat twice, ground3;
    colour.convertTo(twice, CV_16S, 2.0);
    ground.convertTo(ground3, CV_16S, 3.0, 2.0);
    return (twice >= ground3) & (colour >= TEAL_OVER_GROUND_LEAST);
}

// A part turned by `degrees` (counter-clockwise on the screen) round its
// middle onto a canvas that holds all of it; `M` maps the part onto it
cv::Mat turnedPart(const cv::Mat& part, double degrees, int interpolation, cv::Mat& M) {
    const double a = std::abs(degrees) * CV_PI / 180.0;
    const cv::Size size(static_cast<int>(std::ceil(part.cols * std::cos(a) + part.rows * std::sin(a))) + 2,
                        static_cast<int>(std::ceil(part.cols * std::sin(a) + part.rows * std::cos(a))) + 2);
    M = cv::getRotationMatrix2D(cv::Point2f((part.cols - 1) / 2.0f, (part.rows - 1) / 2.0f), degrees, 1.0);
    M.at<double>(0, 2) += (size.width - part.cols) / 2.0;
    M.at<double>(1, 2) += (size.height - part.rows) / 2.0;
    cv::Mat out;
    cv::warpAffine(part, out, M, size, interpolation, cv::BORDER_CONSTANT, cv::Scalar::all(0));
    return out;
}

// A bar's share that is its colour or its lettering, as barShare: the
// lettering lighter in every channel than the bar's own brightest
double colourShare(const cv::Mat& part, const cv::Mat& colour) {
    std::vector<uchar> brightest;
    for (int y = 0; y < part.rows; y++) {
        const cv::Vec3b* px = part.ptr<cv::Vec3b>(y);
        const uchar* c = colour.ptr<uchar>(y);
        for (int x = 0; x < part.cols; x++) {
            if (c[x]) brightest.push_back((std::max)({px[x][0], px[x][1], px[x][2]}));
        }
    }
    if (brightest.empty() || part.empty()) return 0;
    std::nth_element(brightest.begin(), brightest.begin() + brightest.size() / 2, brightest.end());
    const cv::Mat counted = colour | (leastChannel(part) > brightest[brightest.size() / 2]) | paleOf(part);
    return cv::countNonZero(counted) / static_cast<double>(part.total());
}

struct TiltedSolid {
    cv::RotatedRect rect;   // in the part's pixels; angle in degrees, + for the right end lower
    double fill = 0;
};

// The solid shapes of a mask, each as the largest rectangle it holds along
// the line it runs - the line by the shape's own moments, the shape turned
// straight on it first. `bgr`: the part of the picture the mask is of.
std::vector<TiltedSolid> tiltedSolids(const cv::Mat& bgr, const cv::Mat& colour, int minLong, int minHigh) {
    std::vector<TiltedSolid> found;
    cv::Mat mask = colour | paleOf(bgr);
    cv::morphologyEx(mask, mask, cv::MORPH_OPEN, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));
    cv::Mat labels, stats, centroids;
    const int n = cv::connectedComponentsWithStats(mask, labels, stats, centroids, 8, CV_32S);
    const double leastAcross = minLong * std::cos(MOST_TILT * CV_PI / 180.0);
    for (int i = 1; i < n; i++) {
        const cv::Rect bbox(stats.at<int>(i, cv::CC_STAT_LEFT), stats.at<int>(i, cv::CC_STAT_TOP),
                            stats.at<int>(i, cv::CC_STAT_WIDTH), stats.at<int>(i, cv::CC_STAT_HEIGHT));
        if (bbox.width < leastAcross || bbox.height < minHigh || bbox.height > bbox.width) continue;
        const cv::Mat own = labels(bbox) == i;
        std::vector<std::vector<cv::Point>> outline;
        cv::findContours(own.clone(), outline, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
        cv::Mat whole = cv::Mat::zeros(own.size(), CV_8U);
        cv::drawContours(whole, outline, -1, cv::Scalar(255), cv::FILLED);
        cv::morphologyEx(whole, whole, cv::MORPH_CLOSE, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));
        const cv::Moments m = cv::moments(whole, true);
        if (m.m00 <= 0) continue;
        const double moments = 0.5 * std::atan2(2.0 * m.mu11, m.mu20 - m.mu02) * 180.0 / CV_PI;
        // ...and of the turns round it the one that leaves the largest
        // rectangle: what hangs on to a bar - the filter row's chips, a
        // tile's frame - pulls the moments' line off by a degree (the
        // Carrack's bar 6.8 for 7.8)
        double degrees = moments;
        long most = -1;
        for (int step = -4; step <= 4; step++) {
            const double a = moments + 0.5 * step;
            if (std::abs(a) > MOST_TILT) continue;
            cv::Mat Mt;
            const cv::Mat t = std::abs(a) < LEAST_TILT ? whole : turnedPart(whole, a, cv::INTER_NEAREST, Mt);
            const long area = static_cast<long>(grown(largestRectangle(t), t, true).area());
            if (area > most) {
                most = area;
                degrees = a;
            }
        }
        if (most < 0) continue;
        // ...and that turn set to a tenth of a degree by the slope the
        // rectangle's own top and bottom edges still have on it: turned on
        // the moments' line or on half degrees, a kiosk seen from aside reads
        // a letter off (the Carrack's bar 8.34 or 8.11 degrees for 7.9)
        for (int pass = 0; pass < 2 && std::abs(degrees) >= LEAST_TILT; pass++) {
            cv::Mat Mr;
            const cv::Mat t = turnedPart(whole, degrees, cv::INTER_NEAREST, Mr);
            const cv::Rect c = grown(largestRectangle(t), t, true);
            if (c.width < minLong || c.height < minHigh) break;
            double sx = 0, sy = 0, sxx = 0, sxy = 0;
            int n = 0;
            for (int x = c.x; x < c.x + c.width; x++) {
                // the edges where the rectangle meets them, a few pixels on
                int top = -1, bottom = -1;
                for (int y = (std::max)(0, c.y - 4); y <= c.y + 1 && y < t.rows; y++) {
                    if (t.at<uchar>(y, x)) {
                        top = y;
                        break;
                    }
                }
                for (int y = (std::min)(t.rows - 1, c.y + c.height + 3); y >= c.y + c.height - 2 && y >= 0; y--) {
                    if (t.at<uchar>(y, x)) {
                        bottom = y;
                        break;
                    }
                }
                if (top < 0 || bottom < 0) continue;
                const double mid = (top + bottom) / 2.0;
                sx += x;
                sy += mid;
                sxx += static_cast<double>(x) * x;
                sxy += x * mid;
                n++;
            }
            const double spread = n * sxx - sx * sx;
            if (n < c.width / 2 || spread <= 0) break;
            const double slope = (n * sxy - sx * sy) / spread;
            const double more = std::atan(slope) * 180.0 / CV_PI;
            if (std::abs(more) > 1.0 || std::abs(degrees + more) > MOST_TILT) break;
            degrees += more;
            if (std::abs(more) < 0.05) break;
        }
        const bool straight = std::abs(degrees) < LEAST_TILT;
        cv::Mat M = (cv::Mat_<double>(2, 3) << 1, 0, 0, 0, 1, 0);
        const cv::Mat wholeT = straight ? whole : turnedPart(whole, degrees, cv::INTER_NEAREST, M);
        const cv::Mat ownT = straight ? own : turnedPart(own, degrees, cv::INTER_NEAREST, M);
        const cv::Rect core = grown(largestRectangle(wholeT), wholeT, true);
        if (core.width < minLong || core.height < minHigh) continue;
        TiltedSolid s;
        s.fill = cv::countNonZero(ownT(core)) / static_cast<double>(core.area());
        const double aspect = core.width / static_cast<double>(core.height);
        if (s.fill < BAR_FILL && aspect >= 12 && aspect <= 26) {
            const cv::Mat bgrT = straight ? bgr(bbox) : turnedPart(bgr(bbox), degrees, cv::INTER_LINEAR, M);
            s.fill = (std::max)(s.fill, colourShare(bgrT(core), ownT(core)));
        }
        // the core's middle back on the part
        cv::Mat back;
        cv::invertAffineTransform(M, back);
        const double cx = core.x + (core.width - 1) / 2.0, cy = core.y + (core.height - 1) / 2.0;
        const cv::Point2f middle(
            static_cast<float>(bbox.x + back.at<double>(0, 0) * cx + back.at<double>(0, 1) * cy + back.at<double>(0, 2)),
            static_cast<float>(bbox.y + back.at<double>(1, 0) * cx + back.at<double>(1, 1) * cy + back.at<double>(1, 2)));
        s.rect = cv::RotatedRect(middle, cv::Size2f(static_cast<float>(core.width), static_cast<float>(core.height)),
                                 straight ? 0.0f : static_cast<float>(degrees));
        found.push_back(s);
    }
    return found;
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
        std::nth_element(ch[k].begin(), ch[k].begin() + ch[k].size() / 2, ch[k].end());
        out[k] = ch[k][ch[k].size() / 2];
    }
    return out;
}

// A part of the picture turned straight by `toView`, `r` on the view
cv::Mat turnedOnView(const cv::Mat& bgr, const cv::Mat& toView, const cv::Rect& r) {
    cv::Mat shifted = toView.clone(), out;
    shifted.at<double>(0, 2) -= r.x;
    shifted.at<double>(1, 2) -= r.y;
    cv::warpAffine(bgr, out, shifted, r.size(), cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar::all(0));
    return out;
}

// The picture as a list's kiosk would show at the station: turned straight
// round its bar's middle (`toView` maps the picture's points onto it), the
// kiosk's part (as kioskInLight's) brought from its own bar and ground to
// the station's - each channel less the kiosk's ground, times the station's
// bar-to-ground contrast over the kiosk's own, plus the station's ground: a
// kiosk of any colour keeps its colour, its contrast and level become the
// station's, its lettering stays the lightest. Black outside that part;
// empty where the bar has no colour of its own or no lettering over it where
// the filter row stands - a look in a cockpit meets many a colourful bar of
// its HUD, and only the few pieces measured are turned for those.
// `straight`: the bar on it.
cv::Mat kioskViewOf(const cv::Mat& bgr, const cv::RotatedRect& bar, cv::Mat& toView, cv::Rect& straight) {
    const cv::Size size = bgr.size();
    straight = cv::Rect(cvRound(bar.center.x - (bar.size.width - 1) / 2.0), cvRound(bar.center.y - (bar.size.height - 1) / 2.0),
                        cvRound(bar.size.width), cvRound(bar.size.height));
    toView = cv::getRotationMatrix2D(bar.center, bar.angle, 1.0);
    const cv::Rect part = partOf(straight, LIGHT_X0, LIGHT_X1, LIGHT_Y0, LIGHT_Y1, size);
    if (part.width < 8 || part.height < 8) return cv::Mat();
    const cv::Rect fill = barFill(straight, size), groundPart = partOf(straight, GROUND_X0, GROUND_X1, OWNED_Y0, OWNED_Y1, size);
    const cv::Rect filter = partOf(straight, FILTER_X0, FILTER_X1, FILTER_Y0, FILTER_Y1, size);
    if (fill.area() <= 0 || groundPart.area() <= 0 || filter.width < 8 || filter.height < 6) return cv::Mat();
    const cv::Mat fillSeen = turnedOnView(bgr, toView, fill), groundSeen = turnedOnView(bgr, toView, groundPart);
    const cv::Vec3d own = middleColour(fillSeen, cv::Rect(cv::Point(), fill.size())),
                    ground = middleColour(groundSeen, cv::Rect(cv::Point(), groundPart.size()));
    if (own[0] < 0 || ground[0] < 0) return cv::Mat();
    const double contrast = cv::norm(own - ground);
    if (contrast < LEAST_OWN_COLOUR) return cv::Mat();
    const double k = std::clamp(cv::norm(STATION_BAR - STATION_GROUND) / contrast, 1.0 / LIGHT_MOST, LIGHT_MOST);
    const cv::Matx34d colours(k, 0, 0, STATION_GROUND[0] - k * ground[0], 0, k, 0, STATION_GROUND[1] - k * ground[1], 0,
                              0, k, STATION_GROUND[2] - k * ground[2]);
    cv::Mat row;
    cv::transform(turnedOnView(bgr, toView, filter), row, colours);
    const bool lettered = letterLevel(leastChannel(row)) <= 255;
    if (tracing()) {
        std::printf("    view: turned %.2f degrees, bar %d,%d %dx%d, its colour %.0f,%.0f,%.0f on %.0f,%.0f,%.0f (RGB), x%.2f%s\n",
                    bar.angle, straight.x, straight.y, straight.width, straight.height, own[2], own[1], own[0], ground[2],
                    ground[1], ground[0], k, lettered ? "" : ", no lettering over it");
    }
    if (!lettered) return cv::Mat();
    cv::Mat view(size, CV_8UC3, cv::Scalar::all(0));
    cv::Mat inPart = view(part);
    cv::transform(turnedOnView(bgr, toView, part), inPart, colours);
    return view;
}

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
    const int grid = (std::max)(3, static_cast<int>(std::lround(bar.width / 200.0)) | 1);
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

// The filter row over a bar on a view, read in the least of the three
// channels: the screen's pixel grid stripes a ship's kiosk in colours (green
// and violet on the Ironclad's, where the row read whole as 'showA' only),
// its lettering is light in all three
TextLineReader::Line filterRowOn(const cv::Mat& view, const cv::Rect& filter, TextLineReader& reader, const char* which) {
    cv::Mat least;
    cv::cvtColor(leastChannel(view(filter)), least, cv::COLOR_GRAY2BGR);
    const TextLineReader::Line read = reader.read(least);
    if (tracing()) {
        std::printf("    filter row on the %s view at %d,%d %dx%d: '%s' mean %.2f\n", which, filter.x, filter.y, filter.width,
                    filter.height, read.text.c_str(), read.mean);
    }
    return read;
}

// The list's filter row, Owned chip and page counter over a bar standing
// straight on a view in the station's colours - as readKioskList reads them
// over a bar it found; the filter row read sharp, and evened where that
// misses. False where the filter row is not over it.
bool readListOnBar(const cv::Mat& view, const cv::Rect& bar, TextLineReader& reader, KioskList& list) {
    const cv::Size size = view.size();
    const cv::Rect filter = partOf(bar, FILTER_X0, FILTER_X1, FILTER_Y0, FILTER_Y1, size);
    if (filter.width < 8 || filter.height < 6) return false;
    TextLineReader::Line read = filterRowOn(view, filter, reader, "sharp");
    std::string letters = lowLetters(read.text);
    bool owned = hasWord(letters, "owned");
    if (!owned && !hasWord(letters, "affordable")) {
        read = filterRowOn(evenedView(view, bar, false), filter, reader, "evened");
        letters = lowLetters(read.text);
        owned = hasWord(letters, "owned");
    }
    if (!owned && !hasWord(letters, "affordable")) return false;
    // ...read from its start, 'Show:' first: a bar found in part only has
    // the row read from its middle on
    const size_t show = letters.find("show");
    if (letters.rfind("sho", 0) != 0 && (show == std::string::npos || show > 2)) return false;
    list.bar = bar;
    list.filterText = read.text;
    list.gain = 1.0;
    if (owned) {
        const cv::Rect chip = partOf(bar, OWNED_X0, OWNED_X1, OWNED_Y0, OWNED_Y1, size);
        const double barGreen = groundGreen(view, barFill(bar, size));
        const double chipGreen = groundGreen(view, chip);
        list.ownedFill = barGreen > 0 ? chipGreen / barGreen : 0;
        if (list.ownedFill >= CHIP_ON) list.owned = KioskFilter::On;
        else if (list.ownedFill > 0 && list.ownedFill <= CHIP_OFF) list.owned = KioskFilter::Off;
        if (tracing()) std::printf("    owned chip green %.0f, bar %.0f\n", chipGreen, barGreen);
    }
    const cv::Rect pagePart = partOf(bar, PAGE_X0, PAGE_X1, PAGE_Y0, PAGE_Y1, size);
    cv::Rect counter = counterInk(view, pagePart, bar.width);
    if (counter.area() > 0) {
        const int h = counter.height;
        const cv::Rect where =
            cv::Rect(counter.x - h, counter.y - h / 3, counter.width + 2 * h, counter.height + 2 * (h / 3)) &
            cv::Rect(0, 0, size.width, size.height);
        const TextLineReader::Line page = reader.read(view(where));
        list.pageText = page.text;
        if (tracing()) std::printf("    page counter at %d,%d %dx%d: '%s'\n", where.x, where.y, where.width, where.height, page.text.c_str());
        parseKioskPage(page.text, list.page, list.pages);
    }
    list.found = true;
    return true;
}

}  // namespace

namespace {

// Where bars of any colour may stand, looked for at a quarter of the
// picture's size: the whole picture at half its size cost a look without a
// kiosk 35 ms on top of today's 15 to 25; each place found is looked at
// closer, at half its size, with what lies above and below it
std::vector<cv::Rect> placesForBars(const cv::Mat& bgr) {
    std::vector<cv::Rect> places;
    cv::Mat quarter, smooth;
    cv::resize(bgr, quarter, cv::Size(), 0.25, 0.25, cv::INTER_AREA);
    cv::blur(quarter, smooth, cv::Size(3, 1));
    const double rows = quarter.rows;
    cv::Mat mask = colourOverGround(smooth, static_cast<int>(rows * 0.045) | 1) | paleOf(smooth);
    cv::morphologyEx(mask, mask, cv::MORPH_OPEN, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));
    cv::Mat labels, stats, centroids;
    const int n = cv::connectedComponentsWithStats(mask, labels, stats, centroids, 8, CV_32S);
    const double leastAcross = rows * BAR_LONG_LEAST * std::cos(MOST_TILT * CV_PI / 180.0) * 0.9;
    const int margin = static_cast<int>(bgr.rows * 0.05);
    const cv::Rect whole(0, 0, bgr.cols, bgr.rows);
    for (int i = 1; i < n; i++) {
        const int w = stats.at<int>(i, cv::CC_STAT_WIDTH), h = stats.at<int>(i, cv::CC_STAT_HEIGHT);
        if (w < leastAcross || h < 2) continue;
        const cv::Rect place(stats.at<int>(i, cv::CC_STAT_LEFT) * 4 - margin, stats.at<int>(i, cv::CC_STAT_TOP) * 4 - margin,
                             w * 4 + 2 * margin, h * 4 + 2 * margin);
        places.push_back(place & whole);
    }
    // ...places that meet made one: a bar's lettered end can stand apart
    // from the rest of it at a quarter of the size, and a place holding a
    // part of a bar only found that part (the Ironclad's 344 of 498 pixels,
    // its filter row read from 'Owned' on)
    for (bool merged = true; merged;) {
        merged = false;
        for (size_t a = 0; a < places.size() && !merged; a++) {
            for (size_t b = a + 1; b < places.size(); b++) {
                if ((places[a] & places[b]).area() <= 0) continue;
                places[a] |= places[b];
                places.erase(places.begin() + static_cast<long>(b));
                merged = true;
                break;
            }
        }
    }
    return places;
}

}  // namespace

std::vector<cv::RotatedRect> findKioskBarsAnyColour(const cv::Mat& bgr, const cv::Rect& within) {
    std::vector<cv::RotatedRect> bars;
    const cv::Rect whole(0, 0, bgr.cols, bgr.rows);
    const cv::Rect area = within.area() > 0 ? (within & whole) : whole;
    if (bgr.empty() || bgr.channels() != 3 || area.area() <= 0) return bars;
    if (within.area() <= 0 && bgr.rows > 900) {
        for (const cv::Rect& place : placesForBars(bgr)) {
            for (const cv::RotatedRect& bar : findKioskBarsAnyColour(bgr, place)) bars.push_back(bar);
        }
        std::sort(bars.begin(), bars.end(), [](const cv::RotatedRect& a, const cv::RotatedRect& b) { return a.center.y < b.center.y; });
        return bars;
    }
    cv::Mat half = bgr(area);
    double s = 1.0;
    if (bgr.rows > 900) {
        cv::resize(bgr(area), half, cv::Size(), 0.5, 0.5, cv::INTER_AREA);
        s = 0.5;
    }
    const double rows = bgr.rows * s;
    const int grid = (std::max)(3, static_cast<int>(std::lround(rows * GRID_SMOOTH)) | 1);
    cv::Mat smooth;
    cv::blur(half, smooth, cv::Size(grid, 3));
    // the sizes findKioskBars asks of a bar
    const int minLong = static_cast<int>(rows * BAR_LONG_LEAST);
    const int minHigh = (std::max)(5, static_cast<int>(std::lround(rows * BAR_HIGH_LEAST)));
    const int tallest = static_cast<int>(rows * 0.045) | 1;
    const cv::Mat over = colourOverGround(smooth, tallest);
    for (const TiltedSolid& t : tiltedSolids(smooth, over, minLong, minHigh)) {
        const double aspect = t.rect.size.width / static_cast<double>(t.rect.size.height);
        if (tracing() && aspect > 8) {
            std::printf("    bar in any colour? %.0f,%.0f %.0fx%.0f turned %.2f fill %.2f aspect %.1f\n",
                        area.x + t.rect.center.x / s, area.y + t.rect.center.y / s, t.rect.size.width / s,
                        t.rect.size.height / s, t.rect.angle, t.fill, aspect);
        }
        if (t.fill < BAR_FILL || aspect < 12 || aspect > 26 || t.rect.size.width > rows * 1.6) continue;
        bars.push_back(cv::RotatedRect(
            cv::Point2f(static_cast<float>(area.x + t.rect.center.x / s), static_cast<float>(area.y + t.rect.center.y / s)),
            cv::Size2f(static_cast<float>(t.rect.size.width / s), static_cast<float>(t.rect.size.height / s)), t.rect.angle));
    }
    std::sort(bars.begin(), bars.end(), [](const cv::RotatedRect& a, const cv::RotatedRect& b) { return a.center.y < b.center.y; });
    return bars;
}

KioskList readKioskListAnyColour(const cv::Mat& input, TextLineReader& reader, const cv::Rect& lastBar) {
    KioskList list;
    if (input.empty() || !reader.ready() || DEV_ENV("SCMINER_FABRICATOR_STATION_ONLY")) return list;
    cv::Mat bgr;
    if (input.channels() == 4) {
        cv::cvtColor(input, bgr, cv::COLOR_BGRA2BGR);
    } else {
        bgr = input;
    }
    const cv::Size size = bgr.size();
    // near where the bar stood first, as readKioskList
    std::vector<cv::Rect> areas;
    if (lastBar.area() > 0) {
        const int b = lastBar.width;
        const cv::Rect around = cv::Rect(lastBar.x - b / 2, lastBar.y - b / 4, 2 * b, lastBar.height + b / 2) &
                                cv::Rect(0, 0, size.width, size.height);
        if (around.area() > 0) areas.push_back(around);
    }
    areas.push_back(cv::Rect());
    std::vector<cv::Point2f> tried;
    for (const cv::Rect& area : areas) {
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
            cv::Mat toView;
            cv::Rect straight;
            const cv::Mat view = kioskViewOf(bgr, bar, toView, straight);
            if (view.empty()) continue;
            if (!readListOnBar(view, straight, reader, list)) continue;
            list.view = evenedView(view, straight, false);
            list.shapes = evenedView(view, straight, true);
            list.toView = toView;
            list.tilt = bar.angle;
            return list;
        }
    }
    return list;
}

cv::Point kioskPointOnView(const KioskList& list, const cv::Point& p) {
    if (list.toView.empty() || p.x < 0 || p.y < 0) return p;
    const cv::Mat& m = list.toView;
    return cv::Point(cvRound(m.at<double>(0, 0) * p.x + m.at<double>(0, 1) * p.y + m.at<double>(0, 2)),
                     cvRound(m.at<double>(1, 0) * p.x + m.at<double>(1, 1) * p.y + m.at<double>(1, 2)));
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
    std::nth_element(greens.begin(), greens.begin() + greens.size() / 2, greens.end());
    return greens[greens.size() / 2];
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
    cv::Mat bgr;
    if (input.channels() == 4) {
        cv::cvtColor(input, bgr, cv::COLOR_BGRA2BGR);
    } else {
        bgr = input;
    }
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
    cv::Mat bgr;
    if (input.channels() == 4) {
        cv::cvtColor(input, bgr, cv::COLOR_BGRA2BGR);
    } else {
        bgr = input;
    }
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
    KioskTooltip beside = readKioskTooltip(bgr, box.tl() - cv::Point(arrow, arrow), reader, own ? shapes : cv::Mat());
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
    if (onPicture) reading.tooltip = readKioskTooltip(seen, at, reader, reading.list.shapes);
    // none at the pointer, or the pointer not known: the one beside the list
    readTooltipBesideList(seen, onPicture ? at : cv::Point(-1, -1), reading, reader);
    fitTooltipToList(reading.tooltip, reading.list);
}

}  // namespace SCMiner
