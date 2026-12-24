// The self-test of the signature scan's own loops against what they stand for: the connected parts of a mask against
// OpenCV's labelling (MaskParts.h), and many templates scored at once against the plain loops, one template at a time
// (GlyphLanes.h, GlyphReader's scoreDigits and pinScore) - every sum the same to the last bit; the digit mask cut
// sixteen pixels at a time, and which shapes of it are digits. And the reader going on from what the locator's probe and
// its own first pass made of a crop against the same read made afresh.
#include "SelfTestSupport.h"

#include "../panel/GlyphReaderDetail.h"
#include "GlyphLanes.h"
#include "MaskParts.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <random>

namespace selftest_detail {

namespace {

// --- the parts of a mask ---

// A made mask: `share` of 256 of its pixels set, loose ones or lumps like strokes and terrain. A cut out of a larger
// picture that is set all round it, so that a pixel read past the edge shows.
cv::Mat madeMask(std::mt19937& made, int width, int height, int share, bool lumps) {
    cv::Mat noise(height, width, CV_8U);
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) noise.at<uchar>(y, x) = static_cast<uchar>(made() >> 24);
    }
    int level = share;
    if (lumps) {
        cv::blur(noise, noise, cv::Size(3, 3));
        level = 128 + (share - 128) / 3;   // the blur draws the values together
    }
    cv::Mat around(height + 3, width + 5, CV_8U, cv::Scalar(255));
    cv::Mat mask = around(cv::Rect(3, 1, width, height));
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            const bool set = noise.at<uchar>(y, x) < level;
            mask.at<uchar>(y, x) = set ? static_cast<uchar>(1 + made() % 255) : 0;
        }
    }
    return mask;
}

bool sameRow(const cv::Mat& a, const cv::Mat& b, int y) {
    return std::equal(a.ptr<int>(y), a.ptr<int>(y) + a.cols, b.ptr<int>(y));
}

// Whether maskParts says what OpenCV says: how many parts, the box and the area of each, the picture of the labels -
// and the same parts where nobody asks for that picture
bool partsAsOpenCv(const cv::Mat& mask) {
    cv::Mat labels, stats, centroids, ownLabels, ownStats, statsAlone;
    const int count = cv::connectedComponentsWithStats(mask, labels, stats, centroids, 8, CV_32S);
    if (SCMiner::maskParts(mask, ownStats, &ownLabels) != count || ownStats.size() != stats.size() ||
        ownLabels.size() != labels.size() || SCMiner::maskParts(mask, statsAlone) != count) {
        return false;
    }
    for (int i = 1; i < count; i++) {
        if (!sameRow(ownStats, stats, i) || !sameRow(statsAlone, stats, i)) return false;
    }
    for (int y = 0; y < labels.rows; y++) {
        if (!sameRow(ownLabels, labels, y)) return false;
    }
    return true;
}

void checkMaskParts(bool& allPassed) {
    std::mt19937 made(20261224);
    // the crops the reader labels, of every size and from thin to dense
    constexpr int LARGEST = 48;
    int masks = 0, same = 0;
    for (int height = 1; height <= LARGEST; height++) {
        for (int width = 1; width <= LARGEST; width++) {
            const int share = 8 + static_cast<int>(made() % 240);
            same += partsAsOpenCv(madeMask(made, width, height, share, masks % 2 == 1));
            masks++;
        }
    }
    allPassed &= check(same == masks, "a mask's parts are OpenCV's - count, boxes, areas, labels - on " +
                                          std::to_string(same) + " of " + std::to_string(masks) +
                                          " made masks of every size to " + std::to_string(LARGEST));
    // the locator's: the search near the last marker and the wide one, an odd width and height among them
    bool whole = true;
    for (const cv::Size area : {cv::Size(652, 480), cv::Size(853, 681)}) {
        for (int share : {20, 90, 128, 200}) {
            for (bool lumps : {false, true}) whole &= partsAsOpenCv(madeMask(made, area.width, area.height, share, lumps));
        }
    }
    allPassed &= check(whole, "...and on masks as large as the locator's search areas");
    // shapes that join late: teeth that meet at the bottom row, touching corners, all set, nothing set
    cv::Mat comb(31, 64, CV_8U, cv::Scalar(0)), corners(33, 40, CV_8U, cv::Scalar(0));
    for (int x = 0; x < comb.cols; x += 2) comb.col(x).setTo(255);
    comb.row(comb.rows - 1).setTo(255);
    for (int y = 0; y < corners.rows; y++) {
        for (int x = y % 2; x < corners.cols; x += 2) corners.at<uchar>(y, x) = 255;
    }
    const cv::Mat full(17, 35, CV_8U, cv::Scalar(255)), blank(17, 35, CV_8U, cv::Scalar(0));
    cv::Mat stats;
    allPassed &= check(partsAsOpenCv(comb) && SCMiner::maskParts(comb, stats) == 2 && partsAsOpenCv(corners) &&
                           SCMiner::maskParts(corners, stats) == 2 && partsAsOpenCv(full) && partsAsOpenCv(blank) &&
                           SCMiner::maskParts(blank, stats) == 1,
                       "...and on a comb, touching corners, a mask all set and one with nothing set");
}

// --- many templates at once ---

using SCMiner::Centred;
using SCMiner::CentredPins;
using SCMiner::GlyphLanes;
using SCMiner::GlyphReader;

// Figures from -1 to 1, the same on every system
std::vector<float> madeFigures(std::mt19937& made, size_t count) {
    std::vector<float> figures(count);
    for (float& f : figures) f = static_cast<float>(made() >> 8) / 8388608.0f - 1.0f;
    return figures;
}

// ...and of mixed size, down to a millionth: a double cannot hold the exact sum of their products, so it depends on the
// order they are added up in
std::vector<float> unevenFigures(std::mt19937& made, size_t count) {
    std::vector<float> figures = madeFigures(made, count);
    for (float& f : figures) f = std::ldexp(f, -static_cast<int>(made() % 21));
    return figures;
}

double plainDot(const float* a, const float* b, int length) {
    double sum = 0.0;
    for (int i = 0; i < length; i++) sum += static_cast<double>(a[i]) * b[i];
    return sum;
}

double plainWindowDot(const float* window, size_t step, int rows, int cols, const float* b) {
    double sum = 0.0;
    for (int y = 0; y < rows; y++) sum += plainDot(window + y * step, b + y * cols, cols);
    return sum;
}

// Sets of 1 to 20 made templates of four shapes, against a row of figures and against a window in a wider picture
void checkLanesOnMadeSets(bool& allPassed) {
    std::mt19937 made(20261225);
    int sums = 0, same = 0, kept = 0, sets = 0;
    for (int count = 1; count <= 20; count++) {
        for (const cv::Size shape : {cv::Size(1, 1), cv::Size(5, 3), cv::Size(GlyphReader::GLYPH_W, GlyphReader::GLYPH_H),
                                     cv::Size(GlyphReader::PIN_W, GlyphReader::PIN_H)}) {
            GlyphLanes lanes;
            std::vector<std::vector<float>> each;
            for (int k = 0; k < count; k++) {
                each.push_back(unevenFigures(made, shape.area()));
                lanes.add(each.back());
            }
            const size_t step = static_cast<size_t>(shape.width) + 4;
            const std::vector<float> picture = unevenFigures(made, step * shape.height);
            // one place more than there are templates, which has to stay as it is
            std::vector<double> dots(count + 1, 7.0), windows(count + 1, 7.0);
            lanes.dots(picture.data(), dots.data());
            lanes.windowDots(picture.data() + 2, step, shape.height, shape.width, windows.data());
            for (int k = 0; k < count; k++, sums++) {
                same += dots[k] == plainDot(picture.data(), each[k].data(), shape.area()) &&
                        windows[k] == plainWindowDot(picture.data() + 2, step, shape.height, shape.width, each[k].data());
            }
            kept += dots[count] == 7.0 && windows[count] == 7.0;
            sets++;
        }
    }
    allPassed &= check(same == sums && kept == sets, "many templates at once give the plain loop's sums to the last bit: " +
                                                         std::to_string(same) + " of " + std::to_string(sums) +
                                                         " in " + std::to_string(sets) + " made sets");
}

// A glyph's scores one template at a time, before the pair models have their say
template <typename Templates>
std::array<double, 10> plainScores(const GlyphReader::Glyph& glyph, const Templates& set) {
    cv::Mat probe;
    cv::GaussianBlur(glyph.bitmap, probe, cv::Size(3, 3), 0.8);
    const Centred own = SCMiner::centre(probe);
    std::array<double, 10> scores;
    scores.fill(-1.0);
    for (const auto& t : set) {
        const double dot = plainDot(own.values.data(), t.centred.data(), static_cast<int>(own.values.size()));
        const double ncc = own.norm > 1e-9 && t.norm > 1e-9 ? dot / (own.norm * t.norm) : 0.0;
        const double aspectGap = std::abs(std::log((glyph.aspect + 0.05) / (t.aspect + 0.05)));
        scores[t.digit] = (std::max)(scores[t.digit], 0.5 * (ncc + 1.0) - (std::min)(0.3, aspectGap * 0.5));
    }
    return scores;
}

// Every digit template of both sets: as a row of figures against its whole set, and as a glyph - at its own proportions
// and at wider ones - against the plain scores. Where two digits are close the pair models set the margin, not the sums.
void checkLanesOnDigits(bool& allPassed, const GlyphReader& reader) {
    int sums = 0, sameSums = 0, glyphs = 0, sameScores = 0;
    for (bool panel : {false, true}) {
        const auto& set = reader.templates(panel);
        GlyphLanes lanes;
        for (const auto& t : set) lanes.add(t.centred);
        std::vector<double> dots(set.size());
        for (const auto& probe : set) {
            lanes.dots(probe.centred.data(), dots.data());
            for (size_t k = 0; k < set.size(); k++, sums++) {
                sameSums += dots[k] == plainDot(probe.centred.data(), set[k].centred.data(), lanes.length());
            }
            for (double wider : {1.0, 1.4}) {
                GlyphReader::Glyph glyph;
                glyph.bitmap = probe.bitmap;
                glyph.aspect = probe.aspect * wider;
                std::array<double, 10> plain = plainScores(glyph, set);
                std::sort(plain.begin(), plain.end(), std::greater<double>());
                const double lead = plain[1] < 0.0 ? 0.0 : plain[0] - plain[1];
                double similarity = 0.0, margin = 0.0;
                reader.classify(glyph, &similarity, &margin, nullptr, panel);
                sameScores += similarity == (std::max)(0.0, plain[0]) &&
                              (margin == lead || plain[0] - plain[1] < GlyphReader::PAIR_TIE);
                glyphs++;
            }
        }
    }
    allPassed &= check(glyphs > 0 && sameSums == sums, "...and on every digit template against its set: " +
                                                           std::to_string(sameSums) + " of " + std::to_string(sums));
    allPassed &= check(glyphs > 0 && sameScores == glyphs, "a glyph's scores are those of one template at a time: " +
                                                               std::to_string(sameScores) + " of " +
                                                               std::to_string(glyphs) + " glyphs");
}

// The best correlation of a strip with any pin, one pin at a time and window by window, and the best at the alignment
// the crop gave
std::pair<double, double> plainPinScore(const cv::Mat& strip, const std::vector<Centred>& pins) {
    constexpr int TH = GlyphReader::PIN_H, TW = GlyphReader::PIN_W;
    const Centred own = SCMiner::centre(strip);
    cv::Mat sum, sqsum;
    cv::integral(strip, sum, sqsum, CV_64F, CV_64F);
    auto within = [](const cv::Mat& m, int y, int x) {
        return m.at<double>(y + TH, x + TW) - m.at<double>(y + TH, x) - m.at<double>(y, x + TW) + m.at<double>(y, x);
    };
    double best = -1.0, bestCentred = -1.0;
    for (const Centred& pin : pins) {
        double strongest = 0.0, middle = 0.0;
        const int rows = strip.rows - TH + 1, cols = strip.cols - TW + 1;
        if (rows == 1 && cols == 1) {
            const double dot = plainDot(own.values.data(), pin.values.data(), TH * TW);
            strongest = middle = own.norm > 1e-9 && pin.norm > 1e-9 ? std::abs(dot / (own.norm * pin.norm)) : 0.0;
        } else {
            for (int at = 0; at < rows * cols; at++) {
                const int y = at / cols, x = at % cols;
                const double wndSum = within(sum, y, x), wndSum2 = within(sqsum, y, x);
                const double varWnd = (std::max)(0.0, wndSum2 - wndSum * wndSum / (TH * TW));
                const double full = varWnd <= (std::min)(0.5, 10.0 * FLT_EPSILON * wndSum2)
                                        ? 0.0 : std::sqrt(varWnd * (pin.norm * pin.norm));
                const double num = std::abs(plainWindowDot(strip.ptr<float>(y) + x, strip.step1(), TH, TW, pin.values.data()));
                const double c = num < full ? num / full : num < full * 1.125 ? 1.0 : 0.0;
                strongest = (std::max)(strongest, c);
                if (y == rows / 2 && x == cols / 2) middle = c;
            }
        }
        best = (std::max)(best, strongest);
        bestCentred = (std::max)(bestCentred, middle);
    }
    return {best, bestCentred};
}

// Strips made of every pin of both sets, in noise: of the pin's size, and wider with the pin off the middle; and strips
// with nothing on them
void checkLanesOnPins(bool& allPassed) {
    std::mt19937 made(20261226);
    int strips = 0, same = 0;
    auto judge = [&](const cv::Mat& strip, const std::vector<cv::Mat>& pins, const CentredPins& cache) {
        double centred = 0.0;
        const double score = SCMiner::pinScore({strip}, pins, &centred, &cache);
        same += std::make_pair(score, centred) == plainPinScore(strip, cache.each);
        strips++;
    };
    const std::pair<const std::vector<cv::Mat>*, const CentredPins*> sets[] = {
        {&GlyphReader::pinTemplates_, &SCMiner::g_pinCentred}, {&GlyphReader::mfdPinTemplates_, &SCMiner::g_mfdPinCentred}};
    for (const auto& [pins, cache] : sets) {
        for (size_t k = 0; k < pins->size(); k++) {
            for (int margin : {0, 2}) {
                cv::Mat strip(GlyphReader::PIN_H + 2 * margin, GlyphReader::PIN_W + 2 * margin, CV_32F);
                const std::vector<float> noise = madeFigures(made, strip.total());
                std::copy(noise.begin(), noise.end(), strip.ptr<float>());
                strip *= 0.15;
                const cv::Rect at(margin > 0 ? static_cast<int>(k % 5) : 0, margin > 0 ? static_cast<int>(k / 5 % 5) : 0,
                                  GlyphReader::PIN_W, GlyphReader::PIN_H);
                strip(at) += (*pins)[k];
                judge(strip, *pins, *cache);
            }
        }
        for (double level : {0.0, 0.5}) {
            for (int margin : {0, 2}) {
                judge(cv::Mat(GlyphReader::PIN_H + 2 * margin, GlyphReader::PIN_W + 2 * margin, CV_32F, cv::Scalar(level)),
                      *pins, *cache);
            }
        }
    }
    allPassed &= check(strips > 8 && same == strips, "a pin strip's score is that of one pin at a time: " +
                                                         std::to_string(same) + " of " + std::to_string(strips) +
                                                         " strips, every pin among them");
}

// --- the digit mask and its shapes ---

// Rows of 1 to 70 pixels at every level, against the rule pixel by pixel
void checkDigitRows(bool& allPassed) {
    std::mt19937 made(20261227);
    int rows = 0, same = 0;
    for (int level = -1; level <= 255; level++) {
        const int length = 1 + rows % 70, from = rows % 3;
        std::vector<uchar> values(from + length + 1), plate(from + length + 1), mask(from + length + 1, 7);
        for (uchar& v : values) v = static_cast<uchar>(made() % 4 == 0 ? (std::max)(level, 0) : made() >> 24);
        for (uchar& p : plate) p = made() % 3 == 0 ? 0 : 255;
        const auto ends = SCMiner::cutDigitRow(values.data(), plate.data(), from, from + length, level, mask.data());
        std::pair<int, int> expected{-1, -1};
        bool rowSame = mask[from + length] == 7;   // nothing written past the end
        for (int x = from; x < from + length; x++) {
            const bool on = plate[x] != 0 && values[x] > level;
            rowSame &= mask[x] == (on ? 255 : 0);
            if (!on) continue;
            if (expected.first < 0) expected.first = x;
            expected.second = x;
        }
        same += rowSame && ends == expected;
        rows++;
    }
    allPassed &= check(same == rows, "the digit mask is cut as pixel by pixel, at every level: " + std::to_string(same) +
                                         " of " + std::to_string(rows) + " made rows");
}

// Which shapes of a mask are digits: a shape as tall as three fifths of the tallest one on the coloured plate, whatever
// stands beside the plate - terrain twice as tall, without colour round it, does not raise the bar
void checkDigitShapes(bool& allPassed) {
    const cv::Size size(240, 60);
    cv::Mat values(size, CV_8U, cv::Scalar(60)), chroma(size, CV_8U, cv::Scalar(80)), plate(size, CV_8U, cv::Scalar(255));
    chroma(cv::Rect(190, 0, 50, 60)).setTo(0);
    const cv::Rect terrain(205, 12, 12, 36), low(80, 24, 6, 8), comma(130, 34, 3, 6);
    const std::vector<cv::Rect> digits = {{100, 20, 8, 14}, {115, 20, 8, 14}, {140, 22, 7, 12}, {155, 24, 6, 9}};
    int holeAt = 2;   // a hole a digit, each at another height
    for (const cv::Rect& shape : digits) {
        values(shape).setTo(220);
        values(cv::Rect(shape.x + 2, shape.y + holeAt++, 3, 2)).setTo(60);
    }
    for (const cv::Rect& shape : {terrain, low, comma}) values(shape).setTo(220);
    const auto glyphs = SCMiner::segmentChannel(values, plate, cv::Rect(10, 2, 220, 56), 120.0, chroma);
    bool same = glyphs.size() == digits.size();
    for (size_t i = 0; same && i < digits.size(); i++) same = glyphs[i].box == digits[i];
    std::string got;
    for (const auto& g : glyphs) got += " " + std::to_string(g.box.x) + "x" + std::to_string(g.box.height);
    allPassed &= check(same, "the digits of a plate are its shapes from three fifths of the tallest on, terrain beside it "
                             "left out (got" + got + ")");
    bool ownShape = !glyphs.empty();
    for (const auto& g : glyphs) ownShape &= cv::norm(g.bitmap, values(g.box) > 120, cv::NORM_INF) == 0.0;
    allPassed &= check(ownShape, "...and each keeps its own shape until its row stands, two of one size among them");
}

// --- a read that goes on from what is there ---

bool samePicture(const cv::Mat& a, const cv::Mat& b) {
    return a.size() == b.size() && a.type() == b.type() && (a.empty() || cv::norm(a, b, cv::NORM_INF) == 0.0);
}

bool sameReading(const GlyphReader::Reading& a, const GlyphReader::Reading& b) {
    bool same = a.value == b.value && a.glyphCount == b.glyphCount && a.markerLikely == b.markerLikely &&
                a.mfd == b.mfd && a.weakest == b.weakest && a.mean == b.mean && a.minMargin == b.minMargin &&
                a.digits == b.digits && a.runnerUp == b.runnerUp && a.leads == b.leads && a.repaired == b.repaired &&
                a.unknown == b.unknown && a.separator == b.separator && a.pinScore == b.pinScore &&
                a.pinSlid == b.pinSlid && a.plate == b.plate && a.digitBox == b.digitBox && a.grid == b.grid &&
                samePicture(a.pinStrip, b.pinStrip) && a.digitChroma == b.digitChroma && a.pinChroma == b.pinChroma &&
                a.commaGap == b.commaGap && a.family == b.family && a.glyphs.size() == b.glyphs.size();
    for (size_t i = 0; same && i < a.glyphs.size(); i++) {
        same = a.glyphs[i].box == b.glyphs[i].box && a.glyphs[i].aspect == b.glyphs[i].aspect &&
               a.glyphs[i].fill == b.glyphs[i].fill && samePicture(a.glyphs[i].bitmap, b.glyphs[i].bitmap);
    }
    return same;
}

constexpr std::pair<const char*, const wchar_t*> MARKERS[] = {{"canopy_marker_60000.png", L"SELFTEST_MARKER_CANOPY"},
                                                              {"lamp_marker_3170.png", L"SELFTEST_MARKER_LAMP"},
                                                              {"mfd_marker_15420.png", L"SELFTEST_MARKER_MFD"}};

// The markers the build carries in one search area: `turned` with the digits mirrored behind the pin, which reads as no
// value; `light` dims them, as a plate at night
cv::Mat areaWithMarkers(bool turned, double light) {
    cv::Mat area(480, 652, CV_8UC3, cv::Scalar(18, 14, 10));
    int top = 40;
    for (const auto& [file, resource] : MARKERS) {
        cv::Mat marker = testPicture(file, resource).clone();
        if (marker.empty() || marker.cols + 200 > area.cols || top + marker.rows > area.rows) continue;
        if (turned) {
            cv::Mat digits = marker.colRange(marker.cols / 3, marker.cols);
            cv::flip(digits.clone(), digits, 1);
        }
        marker.convertTo(marker, -1, light, 0.0);
        marker.copyTo(area(cv::Rect(180, top, marker.cols, marker.rows)));
        top += marker.rows + 60;
    }
    return area;
}

// A read's two passes over a crop - with its row hint, then without - made afresh and going on from the probe and from the
// first pass, and how often each way the reader has was taken in the first
class ReadsGoingOn {
public:
    explicit ReadsGoingOn(const GlyphReader& reader) : reader_(reader), known_(analyzer_.knownSignatures()) {}

    void add(const cv::Mat& crop, const cv::Rect& hint, const SCMiner::ProbedCrop* probed) {
        SCMiner::PassShare shared, afresh, afreshAgain;
        const auto first = pass(crop, &hint, probed, shared), firstAfresh = pass(crop, &hint, nullptr, afresh);
        withProbe += probed != nullptr;
        whole += shared.whole.has_value();
        lifted += shared.lifted.has_value();
        gridRead += first.second.grid;
        gridFailed += shared.gridFailed[0] || shared.gridFailed[1];
        const auto second = pass(crop, nullptr, nullptr, shared), secondAfresh = pass(crop, nullptr, nullptr, afreshAgain);
        same += first.first == firstAfresh.first && sameReading(first.second, firstAfresh.second) &&
                second.first == secondAfresh.first && sameReading(second.second, secondAfresh.second);
        crops++;
    }

    int crops = 0, same = 0, withProbe = 0, whole = 0, lifted = 0, gridRead = 0, gridFailed = 0;

private:
    std::pair<std::optional<int>, GlyphReader::Reading> pass(const cv::Mat& crop, const cv::Rect* hint,
                                                             const SCMiner::ProbedCrop* probed,
                                                             SCMiner::PassShare& share) {
        GlyphReader::Reading reading;
        const auto value = reader_.readOnce(crop, &reading, [this](int v) { return analyzer_.isSingleSignature(v); }, &known_,
                                            [this](int v) { return analyzer_.isKnownSignature(v); }, hint, probed, share);
        return {value, reading};
    }

    const GlyphReader& reader_;
    SCMiner::SignatureAnalyzer analyzer_;
    std::vector<int> known_;
};

// The build's markers changed so that the reader takes its last ways: the gaps between the digits filled, down to the
// row's foot or not quite, which leaves the lamp's to the grid; and far too dark beside something bright that the row hint
// caught, which only the lifted look reads
void readChangedMarkers(ReadsGoingOn& reads) {
    for (const auto& [file, resource] : MARKERS) {
        const cv::Mat marker = testPicture(file, resource);
        if (marker.empty()) continue;
        GlyphReader::Trace trace;
        const auto glyphs = GlyphReader::extractGlyphs(marker, &trace);
        const cv::Point margin(trace.pad, trace.pad);   // the reader works with one, and its boxes carry it
        cv::Rect row;
        for (const auto& g : glyphs) row |= g.box - margin;
        auto add = [&](const cv::Mat& crop, const cv::Rect& hint) {
            std::shared_ptr<const SCMiner::ProbedCrop> probed;
            GlyphReader::extractGlyphs(crop, nullptr, true, GlyphReader::PIN_MIN_NCC_STRICT, &hint, &probed);
            reads.add(crop, hint, probed.get());
        };
        for (int open : {0, 1}) {
            cv::Mat filled = marker.clone();
            for (size_t i = 1; i < glyphs.size(); i++) {
                const int from = glyphs[i - 1].box.br().x - margin.x - 2, to = glyphs[i].box.x - margin.x;
                filled(cv::Rect(from, row.y, to - from, row.height - open)).setTo(cv::Scalar(250, 252, 248));
            }
            add(filled, row);
        }
        cv::Mat dark;
        marker.convertTo(dark, -1, 0.13, 0.0);
        const cv::Rect bright(marker.cols / 4, marker.rows - 14, marker.cols / 2, 14);
        dark.rowRange(bright.y, bright.br().y).setTo(cv::Scalar(60, 170, 250));
        add(dark, bright);
    }
}

// Every label the locator hands out in areas with those markers, with its own probe, and the changed ones
void checkReadGoesOn(bool& allPassed, const GlyphReader& reader) {
    ReadsGoingOn reads(reader);
    for (bool turned : {false, true}) {
        for (double light : {1.0, 0.45}) {
            const cv::Mat area = areaWithMarkers(turned, light);
            SCMiner::ScreenCapture capture;
            for (const cv::Rect& label : capture.locateSignatureLabels(area, 12)) {
                if (const auto row = capture.rowOf(label)) {
                    reads.add(area(label).clone(), *row - label.tl(), capture.takeProbed(label).get());
                }
            }
        }
    }
    readChangedMarkers(reads);
    allPassed &= check(reads.crops > 0 && reads.same == reads.crops && reads.withProbe > 0 && reads.whole > 0 &&
                           reads.lifted > 0 && reads.gridRead > 0 && reads.gridFailed > 0,
                       "a read that goes on from the locator's probe and from its own first pass is the read made "
                       "afresh: " + std::to_string(reads.same) + " of " + std::to_string(reads.crops) + " crops (" +
                           std::to_string(reads.withProbe) + " with a probe; the whole crop looked at in " +
                           std::to_string(reads.whole) + ", lifted in " + std::to_string(reads.lifted) +
                           ", read by the grid in " + std::to_string(reads.gridRead) + ", not even by that in " +
                           std::to_string(reads.gridFailed) + ")");
}

}  // namespace

void checkScanKernels(bool& allPassed) {
    checkMaskParts(allPassed);
    GlyphReader reader;
    reader.loadTemplates("./glyphs");
    checkLanesOnMadeSets(allPassed);
    checkLanesOnDigits(allPassed, reader);
    checkLanesOnPins(allPassed);
    checkDigitRows(allPassed);
    checkDigitShapes(allPassed);
    checkReadGoesOn(allPassed, reader);
}

}  // namespace selftest_detail
