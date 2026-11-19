// The map pin beside a signature: where its strip lies, the strip and the
// pin templates normalised and centred, and how well they match (pinScore),
// with the templates' centred caches. Not the digits.

#include "GlyphReader.h"
#include "DevSwitch.h"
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

namespace SCMiner {

namespace glyph_detail {

// The area the pin occupies relative to a digit row: just left of the first
// digit, a little taller than the digits (the pin rises above them)
cv::Rect pinStripFor(const std::vector<GlyphReader::Glyph>& row, const cv::Size& size) {
    int rowLeft = INT_MAX, rowTop = INT_MAX, rowBottom = 0;
    std::vector<int> heights;
    for (const auto& g : row) {
        rowLeft = (std::min)(rowLeft, g.box.x);
        rowTop = (std::min)(rowTop, g.box.y);
        rowBottom = (std::max)(rowBottom, g.box.br().y);
        heights.push_back(g.box.height);
    }
    std::sort(heights.begin(), heights.end());
    const double h = heights[heights.size() / 2];

    // Not used: a wider strip with the template slid across it, so the match
    // would not depend on the pin sitting exactly where the row predicts. It
    // gains nothing and narrows the gap to contact labels from 88-100 vs 53
    // down to 70-81 vs 53-63.
    cv::Rect strip(static_cast<int>(std::lround(rowLeft - 2.3 * h)),
                   static_cast<int>(std::lround(rowTop - 0.6 * h)),
                   static_cast<int>(std::lround(2.15 * h)),
                   static_cast<int>(std::lround(rowBottom - rowTop + 0.95 * h)));
    strip &= cv::Rect(0, 0, size.width, size.height);
    return strip;
}

// The area the pin occupies relative to the plate alone: its left end
cv::Rect pinStripForPlate(const cv::Rect& plate, const cv::Size& size) {
    cv::Rect strip(plate.x, plate.y, static_cast<int>(std::lround(plate.height * 1.0)), plate.height);
    strip &= cv::Rect(0, 0, size.width, size.height);
    return strip;
}

// Scales a chroma strip so its height matches the template grid, leaving the
// width free: the pin then occupies part of the strip and can be searched for
// rather than having to fill it exactly.
cv::Mat normalisePin(const cv::Mat& chromaStrip, int margin /* = 0 */) {
    cv::Mat scaled;
    cv::resize(chromaStrip, scaled,
               cv::Size(GlyphReader::PIN_W + 2 * margin, GlyphReader::PIN_H + 2 * margin),
               0, 0, cv::INTER_AREA);
    cv::Mat result;
    scaled.convertTo(result, CV_32F, 1.0 / 255.0);
    cv::GaussianBlur(result, result, cv::Size(3, 3), 0.8);
    return result;
}

// The strip, widened by the same fraction the normalised grid is widened
// by, so the pin inside it keeps its size and only gains room around it.
// Returns an empty rect when the picture has no room to give - at the edge
// of a capture the geometry would change instead, which is worse than not
// sliding at all.
cv::Rect grownStrip(const cv::Rect& strip, const cv::Size& bounds, int margin) {
    if (margin <= 0) return strip;
    const int dx = (int)std::lround((double)strip.width * margin / GlyphReader::PIN_W);
    const int dy = (int)std::lround((double)strip.height * margin / GlyphReader::PIN_H);
    const cv::Rect grown(strip.x - dx, strip.y - dy, strip.width + 2 * dx, strip.height + 2 * dy);
    if ((grown & cv::Rect(0, 0, bounds.width, bounds.height)) != grown) return {};
    return grown;
}

}  // namespace glyph_detail

// How well the strip beside the digits looks like the map pin - judged on its
// SHAPE, not on its colour.
//
// The templates are harvested as chroma patches, but comparing the strip as
// chroma makes the answer depend on the pin being more colourful than the
// plate behind it, which is only true in some lighting: under HDR the
// relationship inverts and the same pin scores -21 % to -37 %, a perfect
// match with the contrast the wrong way round; against the sun it weakens to
// 63 %, under the locator's bar.
//
// So the strip is offered in four forms: its colourfulness and its brightness,
// each in both polarities. Normalised correlation already ignores brightness
// and contrast; taking the best of these four adds indifference to WHICH
// channel carries the pin and to which way round it sits. What is left is the
// shape, which is the only thing that actually identifies a map pin.

Centred centre(const cv::Mat& input) {
    Centred c;
    cv::Mat m = input;
    if (m.type() != CV_32F) m.convertTo(m, CV_32F);
    const int n = m.rows * m.cols;
    c.values.assign(static_cast<size_t>(n), 0.0f);
    double mean = 0.0;
    for (int y = 0; y < m.rows; y++) {
        const float* row = m.ptr<float>(y);
        for (int x = 0; x < m.cols; x++) mean += row[x];
    }
    mean /= (std::max)(1, n);
    double squares = 0.0;
    int i = 0;
    for (int y = 0; y < m.rows; y++) {
        const float* row = m.ptr<float>(y);
        for (int x = 0; x < m.cols; x++, i++) {
            const double d = row[x] - mean;
            c.values[i] = static_cast<float>(d);
            squares += d * d;
        }
    }
    c.norm = std::sqrt(squares);
    return c;
}

// The pin templates, centred once at load - filled by loadTemplates, index
// for index with GlyphReader::pinTemplates_
std::vector<Centred> g_pinCentred;
// ...and the panel pins' own. pinScore takes the cache by index once the
// sizes agree, so a second set sharing the first's cache would correlate
// against the wrong vectors without a word - each set carries its own.
std::vector<Centred> g_mfdPinCentred;
// ...and per template family: the raw pins as loaded, and per scene family
// the legacy pins plus the family's own (see GlyphReader::buildFamilyPools)
std::map<std::string, std::vector<cv::Mat>> g_rawFamilyPins;
std::map<std::string, std::vector<cv::Mat>> g_familyPins;
std::map<std::string, std::vector<Centred>> g_familyPinCentred;

// "0_MB_124704_1_a70.png" / "pin_MB_124704.png" -> "MB"; "" when the name
// carries no family token (two capitals between the first two underscores)
std::string familyToken(const std::string& name) {
    const size_t first = name.find('_');
    if (first == std::string::npos) return "";
    const size_t second = name.find('_', first + 1);
    if (second == std::string::npos || second - first - 1 != 2) return "";
    const std::string token = name.substr(first + 1, 2);
    for (char c : token) {
        if (!std::isupper(static_cast<unsigned char>(c))) return "";
    }
    return token;
}

// `centred`, when given, receives what the score would have been WITHOUT
// sliding - the one alignment the crop produced. The difference is what
// says a reading was rescued rather than recognised.
// The correlation of a centred template with every window of a strip, as
// cv::matchTemplate's TM_CCOEFF_NORMED computes it - the same sums, the same
// rule for a window with no variance - but with the template's centred values
// and norm taken from the cache and the strip's window sums from two integral
// images made once per strip. A pin strip is 20 x 28 and a pin 16 x 24, so
// there are 25 windows of 384 pixels each; setting up cv::matchTemplate 66
// times a strip costs 2.6 ms, 161 ms of every signature scan with nothing on
// screen.
struct StripSums {
    cv::Mat sum, sqsum;   // integral images, CV_64F, (rows + 1) x (cols + 1)
};
double directCoeffNormed(const cv::Mat& strip, const StripSums& sums, int th, int tw, const Centred& tc, double* mid) {
    const int rows = strip.rows - th + 1, cols = strip.cols - tw + 1;
    double extreme = 0.0;
    double extremeAbs = -1.0;
    *mid = 0.0;
    const double area = (double)th * tw;
    const double normT2 = tc.norm * tc.norm;
    for (int y = 0; y < rows; y++) {
        const double* s0 = sums.sum.ptr<double>(y);
        const double* s1 = sums.sum.ptr<double>(y + th);
        const double* q0 = sums.sqsum.ptr<double>(y);
        const double* q1 = sums.sqsum.ptr<double>(y + th);
        for (int x = 0; x < cols; x++) {
            // the window's sum and sum of squares
            const double wndSum = s1[x + tw] - s1[x] - s0[x + tw] + s0[x];
            const double wndSum2 = q1[x + tw] - q1[x] - q0[x + tw] + q0[x];
            const double wndMean2 = wndSum * wndSum / area;
            // the numerator: the centred template against the raw window -
            // the template's values add up to nothing, so the window's mean
            // drops out
            double num = 0.0;
            const float* tv = tc.values.data();
            for (int v = 0; v < th; v++) {
                const float* row = strip.ptr<float>(y + v) + x;
                const float* trow = tv + v * tw;
                double acc = 0.0;
                for (int u = 0; u < tw; u++) acc += (double)row[u] * trow[u];
                num += acc;
            }
            // as OpenCV: a window with (as good as) no variance scores
            // nothing, and a little over one is one
            const double varWnd = (std::max)(0.0, wndSum2 - wndMean2);
            const double t = varWnd <= (std::min)(0.5, 10.0 * FLT_EPSILON * wndSum2) ? 0.0
                                                                                     : std::sqrt(varWnd * normT2);
            double c;
            if (std::fabs(num) < t) c = num / t;
            else if (std::fabs(num) < t * 1.125) c = num > 0 ? 1.0 : -1.0;
            else c = 0.0;
            if (y == rows / 2 && x == cols / 2) *mid = c;
            if (std::fabs(c) > extremeAbs) {
                extremeAbs = std::fabs(c);
                extreme = c;
            }
        }
    }
    return extreme;
}

double pinScore(const std::vector<cv::Mat>& strips, const std::vector<cv::Mat>& templates,
                double* centred /* = nullptr */,
                const std::vector<Centred>* cache /* = &g_pinCentred */) {
    // SCMINER_PIN_OPENCV=1 goes back to cv::matchTemplate for the strips
    // bigger than the template, to measure the direct correlation against it
    static const bool noDirect = DEV_ENV("SCMINER_PIN_OPENCV") != nullptr;
    // The absolute value is the point: a shape matched with inverted
    // contrast is still that shape. SCMINER_PIN_SIGNED=1 measures what the
    // signed correlation alone would do.
    static const bool signedOnly = DEV_ENV("SCMINER_PIN_SIGNED") != nullptr;
    // SCMINER_PIN_VIEWS=1 says what each view scored on its own, in the
    // order pinViews built them: chroma, then bright. Without it there is
    // no way to tell a view that does not help from a view that is never
    // reached.
    static const bool traceViews = DEV_ENV("SCMINER_PIN_VIEWS") != nullptr;
    const bool prepared = cache->size() == templates.size();
    double best = -1.0;
    double bestCentred = -1.0;
    int viewIndex = -1;
    for (const auto& strip : strips) {
        viewIndex++;
        double bestHere = -1.0;
        if (strip.empty()) {
            if (traceViews) std::cerr << "  [pin] view " << viewIndex << ": empty" << std::endl;
            continue;
        }
        // Strip and template are the same size (normalisePin), so the
        // correlation is one dot product per template - the same number
        // cv::matchTemplate(TM_CCOEFF_NORMED) computes, without its setup,
        // which cost more than the arithmetic 36 times per strip.
        const Centred stripCentred = prepared ? centre(strip) : Centred();
        StripSums sums;
        const bool direct = prepared && !noDirect && strip.type() == CV_32F;
        if (direct) cv::integral(strip, sums.sum, sums.sqsum, CV_64F, CV_64F);
        for (size_t i = 0; i < templates.size(); i++) {
            const cv::Mat& t = templates[i];
            if (strip.rows < t.rows || strip.cols < t.cols) continue;
            double c = 0.0;
            if (prepared && strip.rows == t.rows && strip.cols == t.cols &&
                (*cache)[i].values.size() == stripCentred.values.size()) {
                const Centred& tc = (*cache)[i];
                if (stripCentred.norm > 1e-9 && tc.norm > 1e-9) {
                    double dot = 0.0;
                    const float* a = stripCentred.values.data();
                    const float* b = tc.values.data();
                    const size_t n = tc.values.size();
                    for (size_t k = 0; k < n; k++) dot += static_cast<double>(a[k]) * b[k];
                    c = dot / (stripCentred.norm * tc.norm);
                }
            } else if (direct && (*cache)[i].values.size() == (size_t)t.rows * t.cols) {
                double mid = 0.0;
                c = directCoeffNormed(strip, sums, t.rows, t.cols, (*cache)[i], &mid);
                bestCentred = (std::max)(bestCentred, signedOnly ? mid : std::abs(mid));
            } else {
                // Bigger strip than template: the correlation map has one
                // entry per alignment and the BEST of them is the answer.
                // Element (0,0) alone would judge only the one alignment
                // the crop happened to produce: the same map pin, one
                // second apart and indistinguishable by eye, scored 88 %
                // and then 51 % purely on where the strip had been cut.
                // Both polarities count, as everywhere in this function.
                cv::Mat corr;
                cv::matchTemplate(strip, t, corr, cv::TM_CCOEFF_NORMED);
                double lo = 0.0, hi = 0.0;
                cv::minMaxLoc(corr, &lo, &hi);
                c = (std::abs(lo) > std::abs(hi)) ? lo : hi;
                // The middle of the map is the alignment the crop gave -
                // what the score was before sliding was allowed
                const double mid = corr.at<float>(corr.rows / 2, corr.cols / 2);
                bestCentred = (std::max)(bestCentred, signedOnly ? mid : std::abs(mid));
            }
            const double score = signedOnly ? c : std::abs(c);
            best = (std::max)(best, score);
            bestHere = (std::max)(bestHere, score);
            // Same size as the template means there was nothing to slide
            if (strip.rows == t.rows && strip.cols == t.cols) {
                bestCentred = (std::max)(bestCentred, score);
            }
        }
        if (traceViews) {
            std::cerr << "  [pin] view " << viewIndex << ": "
                      << static_cast<int>(bestHere * 100) << " %" << std::endl;
        }
    }
    if (centred) *centred = bestCentred;
    return best;
}

}  // namespace SCMiner
