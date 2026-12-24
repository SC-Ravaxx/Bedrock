// One channel cut into digit glyphs: thresholds learnt over the plate
// (Otsu, as OpenCV computes it), the bright shapes split where digits are
// welded (segmentChannel), and the tests a row of them must pass. No pin and
// no classifying here.

#include "GlyphReader.h"
#include "DevSwitch.h"
#include "MaskParts.h"
#include "MiningData.h"
#include "EmbeddedData.h"
#include <map>
#include <set>
#include <chrono>
#include <algorithm>
#include <array>
#include <functional>
#include <cctype>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iostream>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifdef _WIN32
#include <windows.h>
#endif

#include "GlyphReaderDetail.h"

#include <emmintrin.h>

#include <bit>

namespace SCMiner {

namespace {

// A digit is about this wide relative to the line height (a 1 is narrower,
// a 4 slightly wider); shapes several times as wide are welded digits
constexpr double DIGIT_WIDTH_RATIO = 0.55;

constexpr double MAX_WIDTH_TO_HEIGHT = 1.3;
constexpr double MAX_DIGIT_ASPECT = 0.95;
// Shortest glyph in a row relative to the tallest (see plausibleRow).
// Measured on the benchmark: 0.75 read 46 of 50, 0.70 and 0.65 both 48, none
// wrong at any of them. 0.70 is the smallest step that admits the measured
// case - an 8 one pixel taller than its neighbours (12/17) after a plate
// mask shifted by a pixel.
constexpr double MIN_ROW_HEIGHT_RATIO = 0.70;
// How far apart two digits of one number may sit, as a fraction of their
// height - and the one exception.
//
// A number carries at most one thousands comma, the comma is below the
// baseline and shorter than a digit, so it is dropped with the pin's hole
// and leaves a hole in the row. On the canopy marker that hole is small
// enough to pass: 3,170 has digits 5 px wide and 12 tall. On the Drake
// instrument panel the same font is set wider - 3,900 measured 7 px wide
// and 11 tall, and the comma's hole came to 13 px against a limit of 8.8.
// Four clean digits, found by six of the seven channels, thrown away for
// the gap where the comma had been.
//
// So ONE gap may be a comma's width; every other gap still has to be
// text-spacing. That is what a number looks like, and it is a far
// narrower licence than simply raising the limit for all of them.
constexpr double MAX_DIGIT_GAP = 0.8;
constexpr double MAX_COMMA_GAP = 1.6;

constexpr double MAX_DIGIT_FILL = 0.85;

// ...and a single glyph is refused only as a solid block (the locator's own
// bound for a glyph-sized piece)
constexpr double SOLID_BLOCK_FILL = 0.95;
// A cut through a welded shape must hit a column that really is a gap.
// Measured on real captures: gaps between digits sit at 25-42 % of the
// densest column, the lumps sun glare welds together at 62-69 %.
// With the acceptance bar at 80/88, on the benchmark 0.68 reads 46 of 50,
// 0.70 and 0.72 read 48, none wrong; 0.75 produces a confident wrong
// reading. 0.70 is the smallest step that admits a sun-blown 12,000 whose
// one valley sits at 69 %. Under a lower acceptance bar even 0.58 cost more
// than it gained - 3,185 stopped reading and 12,000 became 4,000.
constexpr double MAX_CUT_FILL = 0.70;

// The share of the digit threshold the thousands comma has to reach
constexpr double SEPARATOR_THRESHOLD_SHARE = 0.7;

// Tried and measured WORSE: rejecting low-variance pin strips (stddev < 0.1)
// to stop featureless background from correlating. It cost three real night
// readings (45/50 -> 43/50) and the false positives it was meant to stop are
// better handled by the score threshold itself.
// The plate around a digit must be at least this colourful
constexpr int RING_CHROMA = 15;
// ...unless the ship's lamp has washed the colour out of it. Measured on a
// lamp-lit 17,080 in the Prospector: the plate keeps only chroma 13 at
// brightness 203, while the blue world behind it runs the other way round -
// chroma 115 at brightness 65. The whole "coloured plate, neutral digits"
// assumption inverts. What survives is that the plate is BRIGHT and the
// strokes on it are brighter still, so a washed plate is allowed in on that
// instead. Both bars matter: without the brightness floor every dark HUD
// label would qualify.
constexpr int MIN_PLATE_LUMA = 120;
constexpr int MIN_RING_CONTRAST = 25;

// The box round the set pixels of an 8-bit mask, as cv::boundingRect
// gives it (empty when nothing is set)
cv::Rect nonZeroBox(const cv::Mat& mask) {
    int minX = mask.cols, maxX = -1, minY = mask.rows, maxY = -1;
    for (int y = 0; y < mask.rows; y++) {
        const uchar* m = mask.ptr<uchar>(y);
        int first = -1, last = -1;
        for (int x = 0; x < mask.cols; x++) {
            if (!m[x]) continue;
            if (first < 0) first = x;
            last = x;
        }
        if (first < 0) continue;
        minX = (std::min)(minX, first);
        maxX = (std::max)(maxX, last);
        minY = (std::min)(minY, y);
        maxY = y;
    }
    if (maxX < 0) return cv::Rect();
    return cv::Rect(minX, minY, maxX - minX + 1, maxY - minY + 1);
}

// How many pixels of an 8-bit mask are set
int countSet(const cv::Mat& mask) {
    int n = 0;
    for (int y = 0; y < mask.rows; y++) {
        const uchar* m = mask.ptr<uchar>(y);
        for (int x = 0; x < mask.cols; x++) n += m[x] != 0;
    }
    return n;
}

}  // namespace

namespace glyph_detail {

// Scales a binary crop into the template grid, keeping its proportions
cv::Mat normaliseGlyph(const cv::Mat& crop) {
    const double scale = (std::min)(static_cast<double>(GlyphReader::GLYPH_W) / crop.cols,
                                    static_cast<double>(GlyphReader::GLYPH_H) / crop.rows);
    const int w = (std::max)(1, static_cast<int>(std::lround(crop.cols * scale)));
    const int h = (std::max)(1, static_cast<int>(std::lround(crop.rows * scale)));

    cv::Mat scaled;
    cv::resize(crop, scaled, cv::Size(w, h), 0, 0, cv::INTER_AREA);

    // Centred on a blank grid, as floats of 0..1 - the scaling by 1/255 in
    // single precision, which is how convertTo did it
    cv::Mat result = cv::Mat::zeros(GlyphReader::GLYPH_H, GlyphReader::GLYPH_W, CV_32F);
    const int x0 = (GlyphReader::GLYPH_W - w) / 2;
    const int y0 = (GlyphReader::GLYPH_H - h) / 2;
    const float unit = static_cast<float>(1.0 / 255.0);
    for (int y = 0; y < h; y++) {
        const uchar* src = scaled.ptr<uchar>(y);
        float* dst = result.ptr<float>(y0 + y) + x0;
        for (int x = 0; x < w; x++) dst[x] = static_cast<float>(src[x]) * unit;
    }
    return result;
}

// The level an 8-bit pixel has to exceed for cv::compare to call it
// "greater than t": OpenCV takes the floor of a fractional t. Returns
// false when the answer is the same for every pixel, and says in `all`
// what it is (t below 0: everything; above 255: nothing).
bool greaterLevel8u(double t, int* level, bool* all) {
    if (t < 0.0) { *all = true; return false; }
    if (t > 255.0) { *all = false; return false; }
    *level = cvFloor(t);
    return true;
}

// One row of the digit mask from pixel `from` to before `to`: 255 where the
// plate's own mask is set and the value is over `level` (-1: whatever it is),
// 0 elsewhere, sixteen pixels at a time. Returns the first and the last pixel
// set, -1 and -1 where none is.
std::pair<int, int> cutDigitRow(const uchar* values, const uchar* plate, int from, int to, int level, uchar* mask) {
    int first = -1, last = -1, x = from;
    if (level < 255) {   // no value is over 255
        const __m128i zero = _mm_setzero_si128(), least = _mm_set1_epi8(static_cast<char>(level + 1));
        for (; x + 16 <= to; x += 16) {
            const __m128i value = _mm_loadu_si128(reinterpret_cast<const __m128i*>(values + x));
            const __m128i ground = _mm_cmpeq_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(plate + x)), zero);
            const __m128i on = _mm_andnot_si128(ground, _mm_cmpeq_epi8(_mm_max_epu8(value, least), value));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(mask + x), on);
            const unsigned set = static_cast<unsigned>(_mm_movemask_epi8(on));
            if (set == 0) continue;
            if (first < 0) first = x + std::countr_zero(set);
            last = x + std::bit_width(set) - 1;
        }
    }
    for (; x < to; x++) {
        const bool on = plate[x] != 0 && values[x] > level;
        mask[x] = on ? 255 : 0;
        if (!on) continue;
        if (first < 0) first = x;
        last = x;
    }
    return {first, last};
}

// Otsu's threshold over a histogram of `count` 8-bit values, step for step
// as OpenCV 4.12's getThreshVal_Otsu computes it (the same sums in the
// same order, so the same level comes out of it), without the copy of the
// samples cv::threshold needs - it runs 690 times a signature scan.
double otsuLevel(const int* h, int count) {
    const int N = 256;
    double mu = 0, scale = 1. / count;
    for (int i = 0; i < N; i++) mu += i * (double)h[i];
    mu *= scale;
    double mu1 = 0, q1 = 0;
    double max_sigma = 0, max_val = 0;
    for (int i = 0; i < N; i++) {
        double p_i, q2, mu2, sigma;
        p_i = h[i] * scale;
        mu1 *= q1;
        q1 += p_i;
        q2 = 1. - q1;
        if ((std::min)(q1, q2) < FLT_EPSILON || (std::max)(q1, q2) > 1. - FLT_EPSILON) continue;
        mu1 = (mu1 + i * p_i) / q1;
        mu2 = (mu - q1 * mu1) / q2;
        sigma = q1 * q2 * (mu1 - mu2) * (mu1 - mu2);
        if (sigma > max_sigma) {
            max_sigma = sigma;
            max_val = i;
        }
    }
    // cv::threshold hands the level back floored - it is a whole number
    return cvFloor(max_val);
}

// Otsu threshold over the channel values inside the mask - and, when
// `above` is 0 or more, only those over that level (the peel: the cut
// learnt again within the bright class of the first)
double learnThreshold(const cv::Mat& channel, const cv::Mat& mask, const cv::Rect& within, double above /* = -1.0 */) {
    int level = 0;
    bool all = true;
    const bool varies = above >= 0.0 ? greaterLevel8u(above, &level, &all) : false;
    int h[256] = {0};
    int count = 0;
    for (int y = within.y; y < within.br().y; y++) {
        const uchar* m = mask.ptr<uchar>(y);
        const uchar* c = channel.ptr<uchar>(y);
        for (int x = within.x; x < within.br().x; x++) {
            if (!m[x]) continue;
            if (varies ? c[x] <= level : !all) continue;
            h[c[x]]++;
            count++;
        }
    }
    if (count < 50) return -1.0;
    return otsuLevel(h, count);
}

// Cuts the bright shapes of one channel inside the plate into digit-sized
// pieces, left to right
std::vector<GlyphReader::Glyph> segmentChannel(const cv::Mat& channel, const cv::Mat& roi,
                                               const cv::Rect& plate, double threshold,
                                               const cv::Mat& chroma) {
    std::vector<GlyphReader::Glyph> glyphs;

    ReaderClock* maskClock = new ReaderClock("    seg: mask + components");
    // The pixels over the threshold inside the plate, in one pass into a
    // buffer kept between calls (two OpenCV expressions would cost two
    // allocations and two passes a channel). An empty mask has no
    // components, so it is not handed on.
    CV_Assert(channel.size() == roi.size() && channel.type() == CV_8U && roi.type() == CV_8U);
    int level = 0;
    bool all = false;
    const bool varies = greaterLevel8u(threshold, &level, &all);
    thread_local cv::Mat digitMask;
    digitMask.create(channel.size(), CV_8U);
    // The plate mask lies inside the plate's box (see analyseScene: the
    // box is the mask's, or the mask is the box), so that box is all the
    // mask that has to be looked at - plus one pixel up and left, which
    // the even alignment of the labelled box below can reach into and
    // which must not be left over from the last call
    const cv::Rect picture(0, 0, channel.cols, channel.rows);
    const cv::Rect plateBox = plate & picture;
    const cv::Rect within = cv::Rect(plateBox.x - 1, plateBox.y - 1, plateBox.width + 1, plateBox.height + 1) & picture;
    const int over = varies ? level : all ? -1 : 255;
    int minX = channel.cols, maxX = -1, minY = channel.rows, maxY = -1;
    for (int y = within.y; y < within.br().y; y++) {
        const auto [first, last] = cutDigitRow(channel.ptr<uchar>(y), roi.ptr<uchar>(y), within.x, within.br().x,
                                               over, digitMask.ptr<uchar>(y));
        if (first < 0) continue;
        minX = (std::min)(minX, first);
        maxX = (std::max)(maxX, last);
        minY = (std::min)(minY, y);
        maxY = y;
    }
    // ...and when nothing set is as tall as a glyph, no shape can be
    // (every shape would be dropped for its height below)
    static const bool tracePieces = DEV_ENV("SCMINER_GLYPH_TRACE") != nullptr;
    if (maxX < 0 || (!tracePieces && maxY - minY + 1 < MIN_GLYPH_HEIGHT)) {
        delete maskClock;
        return glyphs;
    }
    // The components are labelled inside the box round the set pixels
    // only; the rest of the crop is blank and labels nothing. The box
    // starts on an even row and an even column so that the 2 x 2 block
    // grid - and with it the order the components come back in, which is
    // the order of their first block (MaskParts.h) - is the whole crop's.
    const cv::Rect sub(minX & ~1, minY & ~1, maxX - (minX & ~1) + 1, maxY - (minY & ~1) + 1);
    cv::Mat labels, stats;
    const int count = maskParts(digitMask(sub), stats, &labels);
    delete maskClock;
    // The labels of one crop row, and a label at crop coordinates - 0
    // outside the labelled box
    auto labelRowPtr = [&](int y) -> const int* {
        return (y >= sub.y && y < sub.br().y) ? labels.ptr<int>(y - sub.y) : nullptr;
    };
    auto labelAt = [&](const int* row, int x) -> int {
        return (row && x >= sub.x && x < sub.br().x) ? row[x - sub.x] : 0;
    };
    ReaderClock* ringClock = new ReaderClock("    seg: ring tests");

    // The tallest shape first: once one has passed its ring, a shape under
    // MIN_RELATIVE_HEIGHT of it is no glyph whatever its own ring says
    std::vector<int> byHeight;
    for (int i = 1; i < count; i++) {
        if (stats.at<int>(i, cv::CC_STAT_HEIGHT) >= MIN_GLYPH_HEIGHT) byHeight.push_back(i);
    }
    std::stable_sort(byHeight.begin(), byHeight.end(), [&](int a, int b) {
        return stats.at<int>(a, cv::CC_STAT_HEIGHT) > stats.at<int>(b, cv::CC_STAT_HEIGHT);
    });

    struct Piece { cv::Rect box; int index; };
    std::vector<Piece> pieces;
    int tallest = 0;
    for (int i : byHeight) {
        if (stats.at<int>(i, cv::CC_STAT_HEIGHT) < tallest * MIN_RELATIVE_HEIGHT) break;
        cv::Rect box(stats.at<int>(i, cv::CC_STAT_LEFT) + sub.x, stats.at<int>(i, cv::CC_STAT_TOP) + sub.y,
                     stats.at<int>(i, cv::CC_STAT_WIDTH), stats.at<int>(i, cv::CC_STAT_HEIGHT));
        // Shapes running into the edge of the capture are the scene leaking in
        if (box.x <= 0 || box.y <= 0 ||
            box.br().x >= channel.cols || box.br().y >= channel.rows) continue;

        // A digit is a neutral shape embedded in the coloured plate, so the
        // pixels immediately around it must be coloured. Bright terrain or
        // sky that slipped into the plate area is surrounded by more of the
        // same and fails this.
        cv::Rect around(box.x - 2, box.y - 2, box.width + 4, box.height + 4);
        around &= cv::Rect(0, 0, channel.cols, channel.rows);
        // The ring is the shape grown by two pixels each way (a 5 x 5
        // dilation) less the shape itself, inside `around`. Summed in one
        // pass over that little rectangle; six OpenCV calls a component cost
        // 178 ms of a 388 ms signature scan with nothing on screen. The means
        // are formed the way cv::mean forms them - the sum times one over the
        // count - so the comparisons match cv::mean to the last bit.
        // The dilation is separable: each row of the shape is widened by
        // two pixels, then a pixel is in the grown shape when one of the
        // five widened rows about it is set there. Two little buffers of
        // `around`'s size, kept between components.
        const int aw = around.width, ah = around.height;
        thread_local std::vector<uchar> shapeBuf, wideBuf;
        shapeBuf.assign(static_cast<size_t>(aw) * ah, 0);
        wideBuf.assign(static_cast<size_t>(aw) * ah, 0);
        for (int y = 0; y < ah; y++) {
            const int* lab = labelRowPtr(around.y + y);
            uchar* sh = shapeBuf.data() + static_cast<size_t>(y) * aw;
            uchar* wd = wideBuf.data() + static_cast<size_t>(y) * aw;
            for (int x = 0; x < aw; x++) sh[x] = labelAt(lab, around.x + x) == i ? 1 : 0;
            int since = 1000;   // pixels since the last set one, looking left
            for (int x = 0; x < aw; x++) {
                since = sh[x] ? 0 : since + 1;
                wd[x] = since <= 2;
            }
            since = 1000;       // ...and looking right
            for (int x = aw - 1; x >= 0; x--) {
                since = sh[x] ? 0 : since + 1;
                if (since <= 2) wd[x] = 1;
            }
        }
        long long ringChroma = 0, ringLuma = 0, shapeLuma = 0;
        int ringCount = 0, shapeCount = 0;
        for (int y = 0; y < ah; y++) {
            const uchar* chr = chroma.ptr<uchar>(around.y + y) + around.x;
            const uchar* lum = channel.ptr<uchar>(around.y + y) + around.x;
            const uchar* sh = shapeBuf.data() + static_cast<size_t>(y) * aw;
            const int v0 = (std::max)(0, y - 2), v1 = (std::min)(ah - 1, y + 2);
            for (int x = 0; x < aw; x++) {
                if (sh[x]) {
                    shapeLuma += lum[x];
                    shapeCount++;
                    continue;
                }
                bool touches = false;
                for (int v = v0; v <= v1; v++) {
                    if (wideBuf[static_cast<size_t>(v) * aw + x]) {
                        touches = true;
                        break;
                    }
                }
                if (!touches) continue;
                ringChroma += chr[x];
                ringLuma += lum[x];
                ringCount++;
            }
        }
        if (ringCount == 0) continue;
        if (static_cast<double>(ringChroma) * (1.0 / ringCount) < RING_CHROMA) {
            // No colour left in the ring. Either this is terrain leaking into
            // the crop, or the lamp has bleached the plate - and those two are
            // told apart by brightness: a bleached plate stays bright and the
            // digit on it brighter still, terrain does neither.
            const double ringMean = static_cast<double>(ringLuma) * (1.0 / ringCount);
            const double shapeMean = static_cast<double>(shapeLuma) * (1.0 / shapeCount);
            if (ringMean < MIN_PLATE_LUMA) continue;
            if (shapeMean - ringMean < MIN_RING_CONTRAST) continue;
        }

        pieces.push_back({box, i});
        tallest = (std::max)(tallest, box.height);
    }
    // ...and back in the order of their labels
    std::sort(pieces.begin(), pieces.end(), [](const Piece& a, const Piece& b) { return a.index < b.index; });
    delete ringClock;
    ReaderClock piecesClock("    seg: pieces + cuts");
    if (tracePieces) {
        std::cerr << "  [glyph]   raw pieces:";
        for (const auto& piece : pieces) {
            std::cerr << " " << piece.box.x << "," << piece.box.y << " "
                      << piece.box.width << "x" << piece.box.height;
        }
        std::cerr << std::endl;
    }
    if (tallest < MIN_GLYPH_HEIGHT) return glyphs;

    for (const auto& piece : pieces) {
        const cv::Rect& box = piece.box;
        // The pin sits at the left end of the plate; nothing there is a digit
        if (box.x + box.width / 2 < plate.x + plate.width * PIN_ZONE) continue;

        // The shape's own pixels as a mask, straight from the labels - in
        // memory of its own, the glyphs handed out are views of it
        cv::Mat crop(box.height, box.width, CV_8U);
        for (int y = 0; y < box.height; y++) {
            const int* lab = labels.ptr<int>(box.y - sub.y + y) + (box.x - sub.x);
            uchar* m = crop.ptr<uchar>(y);
            for (int x = 0; x < box.width; x++) m[x] = lab[x] == piece.index ? 255 : 0;
        }

        // The glow can weld neighbouring digits into one shape. A digit is
        // never much wider than it is tall, so a wide shape is several digits
        // and gets cut at its thinnest columns.
        // How many digits are welded into this block. Rounding the estimate
        // to nearest was losing one digit whenever the answer sat near a half:
        // measured on a sun-blown "12,000", the whole value came through as a
        // single 37x15 lump, 37 / (0.5 * 15) = 4.9 rounded to 4, and the four
        // pieces read 4394. Erring upwards costs nothing when it is wrong - an
        // over-split piece fails to match any digit template and the row is
        // rejected - while erring downwards silently produces a plausible
        // wrong number, which is the worse of the two.
        const int parts = (std::max)(1, static_cast<int>(std::ceil(
            box.width / (DIGIT_WIDTH_RATIO * tallest) - 0.25)));
        if (parts == 1 && box.width > box.height * MAX_WIDTH_TO_HEIGHT) continue;

        std::vector<int> cuts{0};
        bool cleanCuts = true;
        if (parts > 1) {
            // Set pixels per column, and the fullest column
            std::vector<int> profile(box.width, 0);
            for (int y = 0; y < box.height; y++) {
                const uchar* m = crop.ptr<uchar>(y);
                for (int x = 0; x < box.width; x++) profile[x] += m[x] != 0;
            }
            double maxColumn = 0.0;
            for (int x = 0; x < box.width; x++) maxColumn = (std::max)(maxColumn, static_cast<double>(profile[x]));
            for (int p = 1; p < parts; p++) {
                const int centre = box.width * p / parts;
                const int radius = (std::max)(1, box.width / (parts * 4));
                int bestX = centre;
                int bestSum = INT_MAX;
                const int from = (std::max)(cuts.back() + 2, centre - radius);
                const int to = (std::min)(box.width - 2, centre + radius);
                for (int x = from; x <= to; x++) {
                    const int columnSum = profile[x];
                    if (columnSum < bestSum) {
                        bestSum = columnSum;
                        bestX = x;
                    }
                }
                // A real gap between digits is nearly empty. When the glow
                // has filled it, cutting at the arithmetic centre lands
                // anywhere - and a 1 next to a 2 turns into two 6s - so a
                // weld without a true valley is left to the OCR fallback.
                // Overridable for measurement: SCMINER_CUT_FILL=0.70
                static const double cutFill = DEV_ENV("SCMINER_CUT_FILL")
                    ? std::atof(DEV_ENV("SCMINER_CUT_FILL")) : MAX_CUT_FILL;
                if (bestSum > maxColumn * cutFill) cleanCuts = false;
                if (tracePieces) {
                    std::cerr << "  [glyph]   cut " << box.width << "x" << box.height << " into "
                              << parts << " at " << bestX << ": column " << bestSum
                              << " of max " << static_cast<int>(maxColumn) << std::endl;
                }
                cuts.push_back(bestX);
            }
        }
        if (!cleanCuts) continue;
        cuts.push_back(box.width);

        for (size_t p = 0; p + 1 < cuts.size(); p++) {
            cv::Rect part(cuts[p], 0, cuts[p + 1] - cuts[p], box.height);
            if (part.width < 1) continue;
            cv::Mat partCrop = crop(part);
            // Trim the empty rows and columns a cut leaves behind
            const cv::Rect tight = nonZeroBox(partCrop);
            if (tracePieces) {
                std::cerr << "  [glyph]     part " << p << ": " << tight.width << "x" << tight.height
                          << ((tight.width < 1 || tight.height < MIN_GLYPH_HEIGHT) ? " dropped" : "")
                          << std::endl;
            }
            if (tight.width < 1 || tight.height < MIN_GLYPH_HEIGHT) continue;
            partCrop = partCrop(tight);

            GlyphReader::Glyph glyph;
            glyph.bitmap = partCrop;   // brought to the templates' grid once its row stands (collectRows)
            glyph.box = cv::Rect(box.x + part.x + tight.x, box.y + tight.y,
                                 tight.width, tight.height);
            glyph.aspect = static_cast<double>(tight.width) / tight.height;
            glyph.fill = countSet(partCrop) / static_cast<double>(tight.area());
            glyphs.push_back(std::move(glyph));
        }
    }

    std::sort(glyphs.begin(), glyphs.end(),
              [](const GlyphReader::Glyph& a, const GlyphReader::Glyph& b) {
                  return a.box.x < b.box.x;
              });
    return glyphs;
}

// A signature is 4-6 digits of one height on one baseline, spaced like text
bool plausibleRow(const std::vector<GlyphReader::Glyph>& glyphs) {
    if (glyphs.size() < 4 || glyphs.size() > 6) return false;
    int minH = INT_MAX, maxH = 0, minY = INT_MAX, maxY = 0, widestGap = 0;
    int maxStep = 0;   // largest baseline shift between neighbours
    int commaGaps = 0;
    double fillSum = 0.0;
    for (size_t i = 0; i < glyphs.size(); i++) {
        const cv::Rect& box = glyphs[i].box;
        minH = (std::min)(minH, box.height);
        maxH = (std::max)(maxH, box.height);
        minY = (std::min)(minY, box.y);
        maxY = (std::max)(maxY, box.y);
        // Digits of this font are at most about 0.7 as wide as tall and are
        // strokes, not blobs. Sun glare bloats them into solid lumps that would
        // otherwise match some template confidently - and wrongly. The fill
        // is judged over the ROW, though: a Drake 8 at 7x12 px fills 86-91 %
        // of its box with glow round its bars and is still an 8 among four
        // digits at 58-80 %. Only a solid block is refused on its own.
        if (glyphs[i].aspect > MAX_DIGIT_ASPECT || glyphs[i].fill > SOLID_BLOCK_FILL) return false;
        fillSum += glyphs[i].fill;
        if (i > 0) widestGap = (std::max)(widestGap, box.x - glyphs[i - 1].box.br().x);
        if (i > 0) maxStep = (std::max)(maxStep, std::abs(box.y - glyphs[i - 1].box.y));
    }
    // Which gaps are too wide for plain text spacing. One of those is a
    // comma and is forgiven; a second one means this is not one number.
    for (size_t i = 1; i < glyphs.size(); i++) {
        const int gap = glyphs[i].box.x - glyphs[i - 1].box.br().x;
        if (gap > maxH * MAX_DIGIT_GAP) commaGaps++;
    }
    // How uniform the heights must be. Overridable for measurement:
    // SCMINER_ROW_HEIGHT=0.70. An 8480 at 12/16 = 0.75 drops to 12/17 = 0.71
    // when a one-pixel shift of the plate mask makes its 8 a pixel taller.
    static const double minHeightRatio = DEV_ENV("SCMINER_ROW_HEIGHT")
        ? std::atof(DEV_ENV("SCMINER_ROW_HEIGHT")) : MIN_ROW_HEIGHT_RATIO;
    if (commaGaps > 1) return false;
    if (fillSum / glyphs.size() > MAX_DIGIT_FILL) return false;
    const double gapLimit = commaGaps == 1 ? MAX_COMMA_GAP : MAX_DIGIT_GAP;
    // The baseline: level within 0.3 of the height, OR tilted evenly. The
    // Drake canopy plate is drawn in perspective and its digits climb a pixel
    // at a time - 16,840 measures y 53 to 57 across the row, over the 3.6 px
    // a 12 px digit is allowed, and with the level rule alone trimToRow sheds
    // the last digit and the row reads 1684. A row whose neighbours never jump
    // more than a fifth of the height is one line however far it drifts over
    // its length (bounded at 0.6); a broken row shows as a jump.
    const bool level = (maxY - minY) <= maxH * 0.3;
    const bool tilted = maxStep <= maxH * 0.2 && (maxY - minY) <= maxH * 0.6;
    return minH >= maxH * minHeightRatio && (level || tilted) &&
           widestGap <= maxH * gapLimit;
}

// Shedding one shape from either end of what a channel found. The pin on the
// left or a stray highlight on the right can ride along, and the digits still
// form a regular row without it.
void trimToRow(std::vector<GlyphReader::Glyph>& found) {
    if (plausibleRow(found) || found.size() <= 4) return;
    std::vector<GlyphReader::Glyph> withoutFirst(found.begin() + 1, found.end());
    std::vector<GlyphReader::Glyph> withoutLast(found.begin(), found.end() - 1);
    if (plausibleRow(withoutFirst)) { found = std::move(withoutFirst); return; }
    if (plausibleRow(withoutLast)) { found = std::move(withoutLast); return; }
    if (found.size() > 5) {
        std::vector<GlyphReader::Glyph> withoutBoth(found.begin() + 1, found.end() - 1);
        if (plausibleRow(withoutBoth)) found = std::move(withoutBoth);
    }
}

// More shapes than a signature has does not mean junk. The crop usually holds
// a second line of HUD text as well - under LAMP over a planet it is the
// compass ribbon a few pixels below the marker - and the marker's own digits
// sit among them in perfect order, while plausibleRow() refuses anything
// past six shapes.
//
// So the find is split by baseline first, using the same measure the row test
// uses for one row - tops within 0.3 of the tallest shape, or climbing evenly
// (the Drake canopy plate is drawn in perspective). Each group is then
// offered as its own candidate. Nothing downstream is relaxed: a group still
// has to pass plausibleRow, still gets its OWN pin strip checked, and still
// has to clear goodEnough. A group that is not the marker therefore costs
// exactly what finding nothing costs.
std::vector<std::vector<GlyphReader::Glyph>> rowsByBaseline(
        const std::vector<GlyphReader::Glyph>& glyphs) {
    std::vector<std::vector<GlyphReader::Glyph>> rows;
    std::vector<bool> taken(glyphs.size(), false);
    for (size_t i = 0; i < glyphs.size(); i++) {
        if (taken[i]) continue;
        std::vector<GlyphReader::Glyph> row{glyphs[i]};
        taken[i] = true;
        int top = glyphs[i].box.y, bottom = glyphs[i].box.y, tall = glyphs[i].box.height;
        int lastY = glyphs[i].box.y;   // the neighbour to the left, shapes come in x order
        for (size_t j = i + 1; j < glyphs.size(); j++) {
            if (taken[j]) continue;
            // A shape of another height is another line - or the pin. The
            // tolerance below scales with the tallest shape in the group, so
            // a 20 px pin fragment that seeds a group pulls 12 px digits in
            // across 6 px of baseline (pin, digits and a plate corner end up in
            // one group of eight, nothing left to read). A row's heights agree
            // within MIN_ROW_HEIGHT_RATIO anyway, so a shape outside that can be
            // refused here.
            const int h = glyphs[j].box.height;
            if ((std::min)(h, tall) < (std::max)(h, tall) * MIN_ROW_HEIGHT_RATIO) continue;
            const int y = glyphs[j].box.y;
            const int newTop = (std::min)(top, y), newBottom = (std::max)(bottom, y);
            const int newTall = (std::max)(tall, glyphs[j].box.height);
            // The same two shapes of a row plausibleRow() accepts: level
            // within 0.3 of the height, or climbing evenly - no step over a
            // fifth, the whole drift under 0.6. With only the level rule the
            // Drake canopy's 16,840 (y 53 to 57, 12 px tall) lost its last
            // digit HERE, before the tilt rule ever saw the row, and read 1684.
            const bool level = newBottom - newTop <= newTall * 0.3;
            const bool tilted = std::abs(y - lastY) <= newTall * 0.2 &&
                                newBottom - newTop <= newTall * 0.6;
            if (!level && !tilted) continue;
            // A row is contiguous: nothing joins across more than a comma's
            // gap, and the shapes come in x order, so past that gap there
            // is nothing left to join. Without this a 3 px sliver at the
            // plate's left edge seeded a group, took the four digits level
            // with it, and left the 6 of a Drake 68,000 - one pixel higher
            // than the rest - to itself: the row read 8,000, a table value.
            const int gap = glyphs[j].box.x - (row.back().box.x + row.back().box.width);
            if (gap > newTall * MAX_COMMA_GAP) break;
            row.push_back(glyphs[j]);
            taken[j] = true;
            top = newTop; bottom = newBottom; tall = newTall; lastY = y;
        }
        rows.push_back(std::move(row));
    }
    // The marker is the foreground element, so its digits are the tallest
    // thing on the crop; trying the tallest group first keeps the extra pin
    // scoring bounded when several lines are in view.
    std::sort(rows.begin(), rows.end(),
              [](const std::vector<GlyphReader::Glyph>& a,
                 const std::vector<GlyphReader::Glyph>& b) {
                  const auto tallest = [](const std::vector<GlyphReader::Glyph>& r) {
                      int h = 0;
                      for (const auto& g : r) h = (std::max)(h, g.box.height);
                      return h;
                  };
                  return tallest(a) > tallest(b);
              });
    return rows;
}

// The game writes every signature with a thousands separator: 8,390 - 16,960
// - 123,456. The HUD elements that keep being read as signatures do not: the
// status pills (61% 92% 93%), the mining module panel, a distance, an MFD
// label. All of them are a row of digits beside a coloured glyph on a plate,
// which is exactly what a marker is - the comma is the one thing they lack.
//
// It sits on the baseline in the gap three digits from the right end. Only
// the true gap between the two digits is examined: reaching into either digit
// to catch a comma the glow has welded on would find the digit itself and
// answer yes for everything.
bool hasThousandsSeparator(const cv::Mat& channel, double threshold,
                           const std::vector<GlyphReader::Glyph>& row) {
    if (row.size() < 4) return false;
    const cv::Rect& before = row[row.size() - 4].box;
    const cv::Rect& after = row[row.size() - 3].box;

    int top = INT_MAX, bottom = 0;
    for (const auto& g : row) {
        top = (std::min)(top, g.box.y);
        bottom = (std::max)(bottom, g.box.br().y);
    }
    const int height = bottom - top;
    if (height < 6) return false;

    cv::Rect gap(before.br().x, bottom - static_cast<int>(std::lround(height * 0.45)),
                 after.x - before.br().x,
                 static_cast<int>(std::lround(height * 0.7)));
    gap &= cv::Rect(0, 0, channel.cols, channel.rows);
    if (gap.width < 1 || gap.height < 2) return false;

    // A lower bar than the digits get: the comma is two pixels wide, so
    // antialiasing leaves it dimmer than any stroke the threshold was learnt
    // from. At the digit threshold it was found on only 13 of 46 real markers.
    int level = 0;
    bool all = false;
    const bool varies = greaterLevel8u(threshold * SEPARATOR_THRESHOLD_SHARE, &level, &all);
    int found = 0;
    for (int y = gap.y; y < gap.br().y; y++) {
        const uchar* c = channel.ptr<uchar>(y);
        for (int x = gap.x; x < gap.br().x; x++) found += (varies ? c[x] > level : all);
    }
    return found >= 2;
}

}  // namespace glyph_detail

}  // namespace SCMiner
