// The 5.0 figures read by glyphs: a line brought to size 1 and cut into
// words, the glyphs the reader knows, the figures' formats, and a figure
// read from its right end glyph by glyph (slide); the slashed zero against
// the eight. Not the line reader's text, not the bench's harvest.

#include "PanelFive.h"

#include "DevSwitch.h"
#include "MiningHardware.h"
#include "MiningLocations.h"
#include "PanelFiveShapes.h"
#include "RockContents.h"
#include "ScanPanel.h"
#include "TextLineReader.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "PanelFiveDetail.h"

namespace SCMiner {

namespace {

constexpr int GLYPH_CELL_W = 12;             // a place's cell as the glyph classifier sees it, ending
constexpr int GLYPH_CELL_BORDER = 2;         // where the glyph ends, with a border for shifts
constexpr double WORD_GAP = 4.5;             // wider than this between two pieces: two words
constexpr int LINE_BORDER = 6;               // nothing round a line's ink

}  // namespace

namespace five_detail {

Line lineAt(const cv::Mat& ink, const cv::Rect& wanted, double s, double floor) {
    Line line;
    line.s = s;
    const cv::Rect area = wanted & cv::Rect(0, 0, ink.cols, ink.rows);
    if (area.width < 8 || area.height < 8) return line;
    line.origin = cv::Point2d(area.x, area.y);
    if (std::abs(s - 1.0) < 0.004) {
        line.ink = ink(area).clone();
    } else {
        cv::resize(ink(area), line.ink, cv::Size((int)std::lround(area.width / s), (int)std::lround(area.height / s)), 0,
                   0, s > 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
    }
    // a border of nothing round it, so that a glyph's cell near the edge is whole
    cv::copyMakeBorder(line.ink, line.ink, LINE_BORDER, LINE_BORDER, LINE_BORDER, LINE_BORDER, cv::BORDER_CONSTANT, 0);
    line.origin -= cv::Point2d(LINE_BORDER * s, LINE_BORDER * s);
    cv::minMaxLoc(line.ink, nullptr, &line.most);
    if (line.most < floor) return line;
    cv::Mat on;
    cv::threshold(line.ink, on, 0.4 * line.most, 255, cv::THRESH_BINARY);
    on.convertTo(on, CV_8U);
    cv::Mat labels, stats, centres;
    const int count = cv::connectedComponentsWithStats(on, labels, stats, centres, 8, CV_32S);
    std::vector<cv::Rect> pieces;
    for (int i = 1; i < count; i++) {
        const cv::Rect r(stats.at<int>(i, cv::CC_STAT_LEFT), stats.at<int>(i, cv::CC_STAT_TOP),
                         stats.at<int>(i, cv::CC_STAT_WIDTH), stats.at<int>(i, cv::CC_STAT_HEIGHT));
        if (stats.at<int>(i, cv::CC_STAT_AREA) < 2) continue;
        if (r.height > 17 || r.width > 60) continue;   // a bar or a rule, no letter
        pieces.push_back(r);
    }
    std::vector<int> tops, bottoms;
    for (const cv::Rect& r : pieces) {
        if (r.height >= 8) {
            tops.push_back(r.y);
            bottoms.push_back(r.y + r.height);
        }
    }
    if (tops.empty()) return line;
    std::sort(tops.begin(), tops.end());
    std::sort(bottoms.begin(), bottoms.end());
    line.top = tops[tops.size() / 2];
    line.bottom = bottoms[bottoms.size() / 2];
    std::vector<cv::Rect> mine;
    for (const cv::Rect& r : pieces) {
        const double mid = r.y + r.height / 2.0;
        if (mid >= line.top - 2 && mid <= line.bottom + 2) mine.push_back(r);
    }
    std::sort(mine.begin(), mine.end(), [](const cv::Rect& a, const cv::Rect& b) { return a.x < b.x; });
    std::vector<cv::Rect> glyphs;
    for (const cv::Rect& r : mine) {
        if (!glyphs.empty()) {
            cv::Rect& last = glyphs.back();
            const int overlap = (std::min)(last.x + last.width, r.x + r.width) - (std::max)(last.x, r.x);
            if (overlap >= 2 || overlap >= (std::min)(last.width, r.width) / 2 + 1) {
                last |= r;
                continue;
            }
        }
        glyphs.push_back(r);
    }
    for (const cv::Rect& r : glyphs) {
        if (!line.words.empty() && r.x - (line.words.back().back().x + line.words.back().back().width) <= WORD_GAP) {
            line.words.back().push_back(r);
        } else {
            line.words.push_back({r});
        }
    }
    return line;
}

// Where a word's lettering ends: without a last glyph much shorter than the
// lettering - the small triangle 5.0 sets after the figure it points at. On
// the recording of 17 November 2026 it stands 8 to 9 units tall against the
// numerals' 13, 6 to 7 wide, its left 8 to 9 units after the figure on the
// Prospector and the MOLE, and on the Golem (larger numerals) 2 to 6 - near
// enough there to join the figure's word. A dot never ends a figure.
int textRight(const Line& line, size_t word) {
    const std::vector<cv::Rect>& w = line.words[word];
    const int tall = line.bottom - line.top;
    if (w.size() >= 2 && tall > 0 && w.back().height < 0.75 * tall) return w[w.size() - 2].x + w[w.size() - 2].width;
    return line.right(word);
}

// The word of a line whose lettering ends at `end` (in the line's units), up
// to `before` short of it or `after` past it; -1 for none. `whole`: the
// word's own end, with whatever short glyph it ends in.
int wordEndingAt(const Line& line, double end, double before /* = 3.5 */, double after /* = 3.5 */, bool whole /* = false */) {
    for (int w = (int)line.words.size() - 1; w >= 0; w--) {
        const int right = whole ? line.right((size_t)w) : textRight(line, (size_t)w);
        if (right >= end - before && right <= end + after) return w;
        if (right < end - before) break;
    }
    return -1;
}

const std::vector<Known>& knownGlyphs() {
    static const std::vector<Known> known = [] {
        std::vector<Known> out;
        // For the bench: the glyphs from a file instead (SCMINER_FIVE_SHAPES),
        // a line each: glyph width height and the values, row by row
        if (const char* from = DEV_ENV("SCMINER_FIVE_SHAPES")) {
            std::ifstream in(from);
            std::string glyph;
            int w = 0, h = 0;
            while (in >> glyph >> w >> h) {
                cv::Mat cell(h, w, CV_32F);
                for (int k = 0; k < w * h; k++) in >> cell.at<float>(k / w, k % w);
                if (in && h == GLYPH_H && w >= 2 && glyph.size() == 1) out.push_back({glyph[0], cell});
            }
            std::cerr << "[five] " << out.size() << " glyphs from " << from << std::endl;
            return out;
        }
        for (int i = 0; i < FIVE_SHAPE_COUNT; i++) {
            const FiveShape& s = FIVE_SHAPES[i];
            if (s.glyph == 'L' || s.height != GLYPH_H || s.width < 2) continue;
            out.push_back({s.glyph, cv::Mat(s.height, s.width, CV_32F, const_cast<float*>(s.grey)).clone()});
        }
        return out;
    }();
    return known;
}

}  // namespace five_detail

namespace {

// How alike two glyphs' shapes are as the matching sees them: b's best score
// on a clean cut of a - a's shape on blank ground, its right edge where the
// place ends - over the shifts the matching allows there (slackLeft to the
// left, slackRight to the right, a pixel up or down). Taken at one alignment,
// right edges together, the shifts raised the other glyph's score and not
// its likeness: a clean cut of a 6 stood (1 - shifted) / (2 (1 - aligned))
// from halfway to an 8, under the 0.5 every clean cut stands now, and on the
// app's pictures of 17 November 2026 the figures' margins came to 0.06-0.14
// in the median. Worked out once for every pair and slack up to 3.
constexpr int MOST_SLACK = 3;
double shiftedLikeness(const cv::Mat& a, const cv::Mat& b, int slackLeft, int slackRight) {
    const int right = (std::max)(a.cols, b.cols + slackLeft);
    double ground = 0;
    cv::minMaxLoc(a, &ground);
    cv::Mat clean(GLYPH_H + 2, right + slackRight, CV_32F, cv::Scalar(ground));
    a.copyTo(clean(cv::Rect(right - a.cols, 1, a.cols, GLYPH_H)));
    cv::Mat result;
    cv::matchTemplate(clean(cv::Rect(right - b.cols - slackLeft, 0, b.cols + slackLeft + slackRight, GLYPH_H + 2)), b,
                      result, cv::TM_CCOEFF_NORMED);
    double best = 0;
    cv::minMaxLoc(result, nullptr, &best);
    return best;
}
double likeness(const Known& a, const Known& b, int slackLeft, int slackRight) {
    const std::vector<Known>& known = knownGlyphs();
    const size_t n = known.size();
    static const std::vector<double> table = [&known, n] {
        std::vector<double> t((MOST_SLACK + 1) * (MOST_SLACK + 1) * n * n, 1.0);
        for (int l = 0; l <= MOST_SLACK; l++) {
            for (int r = 0; r <= MOST_SLACK; r++) {
                for (size_t i = 0; i < n; i++) {
                    for (size_t j = 0; j < n; j++) {
                        t[((size_t)(l * (MOST_SLACK + 1) + r) * n + i) * n + j] =
                            shiftedLikeness(known[i].cell, known[j].cell, l, r);
                    }
                }
            }
        }
        return t;
    }();
    const size_t i = (size_t)(&a - known.data()), j = (size_t)(&b - known.data());
    if (slackLeft < 0 || slackRight < 0 || slackLeft > MOST_SLACK || slackRight > MOST_SLACK || i >= n || j >= n) {
        return shiftedLikeness(a.cell, b.cell, (std::max)(slackLeft, 0), (std::max)(slackRight, 0));
    }
    return table[((size_t)(slackLeft * (MOST_SLACK + 1) + slackRight) * n + i) * n + j];
}

const char* const DIGITS = "0123456789";

}  // namespace

namespace five_detail {

const Format WHOLE{{DIGITS, 1, 7}};
const Format QUALITY{{DIGITS, 1, 4}};
const Format PERCENT{{"%", 1, 1}, {DIGITS, 1, 3}};
const Format DELTA{{"%", 1, 1}, {DIGITS, 1, 3}, {"+-", 1, 1}};
const Format TWO_PLACES{{DIGITS, 2, 2}, {".", 1, 1}, {DIGITS, 1, 5}};
const Format VOLUME{{"m", 0, 1}, {DIGITS, 2, 2}, {".", 1, 1}, {DIGITS, 1, 3}};
const Format SHARE{{"%", 1, 1}, {DIGITS, 2, 2}, {".", 1, 1}, {DIGITS, 1, 3}};
const Format SCU_WORD{{"U", 1, 1}, {"C", 1, 1}, {"S", 1, 1}};

}  // namespace five_detail

namespace {

// The ink round a place's glyph: GLYPH_CELL_W wide ending where the glyph
// ends, GLYPH_H tall from where it matched, and GLYPH_CELL_BORDER more on
// every side; nothing where the line ends
cv::Mat cellAt(const cv::Mat& ink, const cv::Rect& box) {
    const cv::Rect r(box.x + box.width - GLYPH_CELL_W - GLYPH_CELL_BORDER, box.y - GLYPH_CELL_BORDER,
                     GLYPH_CELL_W + 2 * GLYPH_CELL_BORDER, GLYPH_H + 2 * GLYPH_CELL_BORDER);
    cv::Mat cell(r.size(), CV_32F, cv::Scalar(0));
    const cv::Rect in = r & cv::Rect(0, 0, ink.cols, ink.rows);
    if (in.area() > 0) ink(in).copyTo(cell(in - r.tl()));
    return cell;
}

// The slashed zero against the eight, where the glyph was found: how dark the
// lighter of its two counters is, against the glyph's own range. An eight
// shows both counters dark, one over its waist and one under it; the zero's
// slash cuts its counter in two, and at this size the glow fills at least one
// half. Its waist does not tell them apart: the outer columns at mid-height
// hold 1.00 of their ink above and below in eights and 1.01 in zeros. On the
// recording of 15 November 2026: eights 0.53 in the median and nine in ten
// under 0.65, zeros 0.83 and three in four over 0.72, and the five eights
// misread as zeros that were checked by eye 0.58 to 0.72.
double countersOf(const cv::Mat& ink, const cv::Rect& box) {
    const int w = 9;   // a numeral's advance
    const cv::Rect r(box.x + box.width - w, box.y, w, GLYPH_H);
    if (box.width < w || (r & cv::Rect(0, 0, ink.cols, ink.rows)) != r) return 0.7;
    const cv::Mat cell = ink(r);
    double lo = 0, hi = 0;
    cv::minMaxLoc(cell, &lo, &hi);
    if (hi - lo < 1e-6) return 0.7;
    double upper = 0, lower = 0;
    cv::minMaxLoc(cell(cv::Rect(2, 4, 4, 3)), &upper);
    cv::minMaxLoc(cell(cv::Rect(2, 8, 5, 4)), &lower);
    return ((std::max)(upper, lower) - lo) / (hi - lo);
}

double zeroCounters() {
    return panelToneMapped() ? ZERO_COUNTERS_TONE_MAPPED : ZERO_COUNTERS;
}

}  // namespace

namespace five_detail {

// Whether a text read backwards fills its format: every slot at least as
// often as it must be, none more often than it may
bool fills(const std::string& backwards, const Format& format) {
    if (backwards.empty()) return false;
    size_t k = 0;
    int had = 0;
    for (char c : backwards) {
        while (k < format.size() && !(std::strchr(format[k].glyphs, c) && had < format[k].most)) {
            if (had < format[k].least) return false;
            k++;
            had = 0;
        }
        if (k == format.size()) return false;
        had++;
    }
    if (had < format[k].least) return false;
    for (size_t j = k + 1; j < format.size(); j++) {
        if (format[j].least > 0) return false;
    }
    return true;
}

// A figure read from its right end, glyph by glyph: at each place every glyph
// its format allows there is matched a pixel or two either way and the best
// taken. It ends where the format is whole and no ink follows, or where the
// next glyph would begin left of `leftmost` - and then it is not sure: the
// ink runs on, and what it is was not read. `right` is where its last glyph
// ends in the line.
Reading slide(const Line& line, int right, const Format& format, int firstSlack, double sureScore, double sureMargin,
              int leftmost /* = -100000 */) {
    Reading out;
    if (line.ink.empty() || line.top < 0 || knownGlyphs().empty()) return out;
    const int baseTop = line.top - GLYPH_ABOVE;
    size_t slot = 0;
    int inSlot = 0;
    int x = right;
    bool first = true;
    std::string backwards;
    auto blankBefore = [&](int at) {
        const cv::Rect r =
            cv::Rect(at - 5, line.top, 4, line.bottom - line.top) & cv::Rect(0, 0, line.ink.cols, line.ink.rows);
        if (r.width <= 0 || r.height <= 0) return true;
        double most = 0;
        cv::minMaxLoc(line.ink(r), nullptr, &most);
        return most < 0.3 * line.most;
    };
    for (int guard = 0; guard < 16; guard++) {
        // what may stand here: more of this slot, or of the slots after it
        // as far as the first that must have one
        std::string allowed;
        bool mayEnd = true;
        for (size_t k = slot; k < format.size(); k++) {
            const int had = k == slot ? inSlot : 0;
            if (had < format[k].most) allowed += format[k].glyphs;
            if (had < format[k].least) {
                mayEnd = false;
                break;
            }
        }
        if (allowed.empty()) break;
        if (mayEnd && !first && blankBefore(x)) break;
        double best = -2;
        char bestC = 0;
        cv::Rect bestBox;
        std::vector<std::pair<const Known*, double>> tried;
        const int slackLeft = first ? firstSlack : 2, slackRight = first ? firstSlack : 1;
        // every shape of every glyph allowed here - a glyph can have several,
        // as the recording and the app's own picture draw it
        const Known* mine = nullptr;
        for (const Known& k : knownGlyphs()) {
            if (allowed.find(k.c) == std::string::npos) continue;
            const cv::Rect window(x - k.cell.cols - slackLeft, baseTop - 1, k.cell.cols + slackLeft + slackRight,
                                  GLYPH_H + 2);
            if ((window & cv::Rect(0, 0, line.ink.cols, line.ink.rows)) != window) continue;
            cv::Mat result;
            cv::matchTemplate(line.ink(window), k.cell, result, cv::TM_CCOEFF_NORMED);
            double score = 0;
            cv::Point at;
            cv::minMaxLoc(result, nullptr, &score, nullptr, &at);
            tried.push_back({&k, score});
            if (score > best) {
                best = score;
                bestC = k.c;
                mine = &k;
                bestBox = cv::Rect(window.x + at.x, window.y + at.y, k.cell.cols, GLYPH_H);
            }
        }
        if (!bestC) break;
        // nothing like a glyph where the format could end: the figure ends
        if (mayEnd && best < 0.5) break;
        // ...and nothing is read left of where the figure can begin. A
        // glyph's likeness there ends the figure unsure: on the MOLE's
        // picture of 17 November 2026 08:54:15 a blurred 44.92% stood 6 left
        // of the list's edge and was read 4.92%, sure.
        if (bestBox.x < leftmost) {
            out.cut = true;
            break;
        }
        // how much nearer its own shape the glyph is than each other glyph's
        for (const auto& [other, score] : tried) {
            if (other->c == bestC) continue;
            const double apart = 2.0 * (1.0 - likeness(*mine, *other, slackLeft, slackRight));
            if (apart > 1e-6) out.margin = (std::min)(out.margin, (best - score) / apart);
        }
        // a zero or an eight where either may stand: their counters say which
        const bool zeroOrEightHere =
            allowed.find('0') != std::string::npos && allowed.find('8') != std::string::npos;
        if ((bestC == '0' || bestC == '8') && zeroOrEightHere) {
            const double c = countersOf(line.ink, bestBox);
            out.zeroEight = (std::min)(out.zeroEight, bestC == '0' ? c - zeroCounters() : EIGHT_COUNTERS - c);
        }
        // ...and every glyph allowed here at its best shape, for reading
        // several looks as one (FiveSteadier)
        {
            FivePlace place;
            std::vector<const Known*> shapes;
            for (const auto& [k, score] : tried) {
                const size_t at = place.glyphs.find(k->c);
                if (at == std::string::npos) {
                    place.glyphs += k->c;
                    place.scores.push_back((float)score);
                    shapes.push_back(k);
                } else if (score > place.scores[at]) {
                    place.scores[at] = (float)score;
                    shapes[at] = k;
                }
            }
            const size_t n = shapes.size();
            place.apart.assign(n * n, 0.0f);
            for (size_t i = 0; i < n; i++) {
                for (size_t j = 0; j < n; j++) {
                    if (i != j) place.apart[i * n + j] = (float)(2.0 * (1.0 - likeness(*shapes[i], *shapes[j], slackLeft, slackRight)));
                }
            }
            if (zeroOrEightHere) place.counters = (float)countersOf(line.ink, bestBox);
            out.places.push_back(std::move(place));
            out.cells.push_back(cellAt(line.ink, bestBox));
        }
        backwards += bestC;
        out.boxes.push_back(bestBox);
        out.least = (std::min)(out.least, best);
        x = bestBox.x;
        first = false;
        while (slot < format.size()) {
            if (std::strchr(format[slot].glyphs, bestC) && inSlot < format[slot].most) {
                inSlot++;
                break;
            }
            slot++;
            inSlot = 0;
        }
    }
    out.text.assign(backwards.rbegin(), backwards.rend());
    std::reverse(out.boxes.begin(), out.boxes.end());
    std::reverse(out.places.begin(), out.places.end());
    std::reverse(out.cells.begin(), out.cells.end());
    out.left = x;
    out.sure = fills(backwards, format) && out.least >= sureScore && out.margin >= sureMargin &&
               out.zeroEight >= 0 && !out.cut;
    return out;
}

}  // namespace five_detail

char zeroOrEight(const cv::Mat& cell) {
    const double c = countersOf(cell, cv::Rect(0, 0, cell.cols, cell.rows));
    return c >= zeroCounters() ? '0' : c <= EIGHT_COUNTERS ? '8' : 0;
}

}  // namespace SCMiner
