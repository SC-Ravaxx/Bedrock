// The digit rows the channels of a scene yield, each judged by the row test,
// the thousands separator and the pin, against the rows of the other
// channels (collectRows), and which template family a plate belongs to. Not
// the cutting (GlyphSegment.cpp) or the pin's score (GlyphPins.cpp).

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

namespace {

// How many baselines out of one cluttered find are worth trying. Three
// covers a marker with the compass ribbon above and below it; past that a
// crop is not a marker crop and the pin scoring should not pay for it.
constexpr int MAX_BASELINE_ROWS = 3;

// Which font a row is set in, by its thousands comma. The Drake face sets
// the comma's gap about one row height wide, the Prospector's under half:
// measured on real readings, Drake rows 0.85-1.24, Prospector rows
// 0.23-0.42 - and the wrong-pool readings a Prospector marker produces
// against the panel set (42,000 for a 60,000 at 93/95) sit at 0.39-0.55.
// The split is 0.65. SCMINER_FONT=canopy|panel forces.
constexpr double FONT_GAP_SPLIT = 0.65;

}  // namespace

namespace glyph_detail {

int fontForced() {
    static const int forced = [] {
        const char* f = DEV_ENV("SCMINER_FONT");
        if (!f) return 0;
        const std::string s(f);
        return s == "panel" ? 1 : (s == "canopy" ? 2 : 0);
    }();
    return forced;
}

}  // namespace glyph_detail

namespace {

static const double MAX_DIGIT_CHROMA_SHARE = DEV_ENV("SCMINER_DIGIT_CHROMA")
    ? std::atof(DEV_ENV("SCMINER_DIGIT_CHROMA")) : 0.5;   // 0.6 let a misread "785.5" through at 0.58

// Digits are neutral: below this chroma a pixel counts as uncoloured
constexpr int DIGIT_MAX_CHROMA = 18;

}  // namespace

// Which template family a scene belongs to, off its plate: washed white
// under the lamp, dark at night, blue without a helmet, orange or gold
// with one. Grey and anything in between is the legacy set alone.
static const double LAMP_PLATE_LUMA = DEV_ENV("SCMINER_LAMP_LUMA")
    ? std::atof(DEV_ENV("SCMINER_LAMP_LUMA")) : 235.0;
static const double NIGHT_PLATE_LUMA = DEV_ENV("SCMINER_NIGHT_LUMA")
    ? std::atof(DEV_ENV("SCMINER_NIGHT_LUMA")) : 90.0;
std::string plateFamily(const Scene& scene) {
    if (!scene.valid || scene.plate.width <= 0 || scene.plate.height <= 0) return "";
    const cv::Rect plate = scene.plate & cv::Rect(0, 0, scene.bgr.cols, scene.bgr.rows);
    if (plate.area() <= 0) return "";
    if (scene.plateLuma >= LAMP_PLATE_LUMA) return "W";
    if (scene.plateLuma < NIGHT_PLATE_LUMA) return "N";
    const cv::Scalar m = cv::mean(scene.bgr(plate));
    const double b = m[0], g = m[1], r = m[2];
    const double chroma = (std::max)({b, g, r}) - (std::min)({b, g, r});
    if (chroma < 25.0) return "";
    if (b >= r && b >= g) return "B";
    if (r >= b && r >= g) return "O";
    return "";
}

// The widest gap between neighbouring glyphs, in row heights
double widestGapRatio(const std::vector<GlyphReader::Glyph>& glyphs) {
    int widest = 0, tallest = 1;
    for (size_t i = 0; i < glyphs.size(); i++) {
        tallest = (std::max)(tallest, glyphs[i].box.height);
        if (i > 0) widest = (std::max)(widest, glyphs[i].box.x - glyphs[i - 1].box.br().x);
    }
    return static_cast<double>(widest) / tallest;
}

namespace glyph_detail {

// Every channel's row that passes the row test and (when required) the pin.
//
// Which channel separates the digits depends on the light: in sunlight
// everything is bright and only neutrality tells the digits from the pale
// plate; at night the chromatic fringes thin the neutral cores to slivers and
// plain brightness works better. The first channel to pass is not the one to
// trust: a peeled channel that squeaks past the pin with thin, eroded strokes
// can beat a plain channel that reads the same digits cleanly (on an 8,480:
// green+ 78 %, under the bar, where white gave 99 %). So every passing row is
// handed back, and the reader picks the one whose digits match best.
// Which pin set a scene is judged with: a plate that had to be opened up is
// an instrument panel, and the panel's pins score it - with no panel pins
// loaded the canopy's do.
const std::vector<cv::Mat>& pinsFor(const Scene& scene) {
    return (scene.panel && !GlyphReader::mfdPinTemplates_.empty())
        ? GlyphReader::mfdPinTemplates_ : GlyphReader::pinTemplates_;
}
const CentredPins* pinCacheFor(const Scene& scene) {
    return (scene.panel && !GlyphReader::mfdPinTemplates_.empty())
        ? &g_mfdPinCentred : &g_pinCentred;
}

}  // namespace glyph_detail

std::vector<RowCandidate> collectRows(const Scene& scene, bool requirePin, double minPinScore,
                                      const std::vector<cv::Mat>& pinTemplates,
                                      const CentredPins* pinCache) {
    std::vector<RowCandidate> rows;
    if (!scene.valid) return rows;

    // On a pale sunlit plate even the plate itself is nearly white, so the
    // one thing left that marks the digits is the absence of colour
    cv::Mat neutral(scene.chroma.size(), CV_8U);
    for (int y = 0; y < neutral.rows; y++) {
        const uchar* c = scene.chroma.ptr<uchar>(y);
        uchar* n = neutral.ptr<uchar>(y);
        for (int x = 0; x < neutral.cols; x++) n[x] = static_cast<uchar>(255 - c[x]);
    }

    // fixed < 0 means: learn the threshold from the plate (Otsu); peel means
    // learn it a second time within the bright class only, which strips the
    // glow off the digits when the first split lands between plate and glow
    struct Channel { const char* name; const cv::Mat* image; double fixed; bool peel; };
    // Green sits in the middle of the chromatic aberration the game renders
    // (red and blue are shifted a pixel apart), so at night it keeps the
    // strokes whole where min(R,G,B) leaves only slivers
    const Channel channels[] = {
        {"neutral", &neutral, 255.0 - DIGIT_MAX_CHROMA, false},
        {"whiteness", &scene.whiteness, -1.0, false},
        {"green", &scene.green, -1.0, false}, {"green+", &scene.green, -1.0, true},
        {"white", &scene.white, -1.0, false}, {"white+", &scene.white, -1.0, true},
        {"bright", &scene.bright, -1.0, false},
        // Pure white on a pale plate: under a lamp without a helmet the
        // plate is (245,252,235) and the digits (255,255,255) - twenty
        // levels apart in min(R,G,B), which Otsu cannot split. A fixed bar
        // just under saturation can.
        {"white!", &scene.white, 248.0, false}
    };

    // SCMINER_GLYPH_TRACE=1 reports every channel attempt
    static const bool traceChannels = DEV_ENV("SCMINER_GLYPH_TRACE") != nullptr;

    // Several channels cut the same row, and then the strip beside it, the
    // pin's colour and its score are the same too: judged once a strip and
    // template set (33 pin scores a signature scan, 8 ms of it).
    struct PinJudged {
        cv::Rect strip;
        const std::vector<cv::Mat>* pins;
        double score, centred, pinChroma;
        cv::Mat stripImage;
    };
    std::vector<PinJudged> judged;

    for (const auto& channel : channels) {
        if (lumaOnly() && std::string(channel.name) != "bright") continue;
        ReaderClock* thrClock = new ReaderClock("  rows: learnThreshold");
        double threshold = channel.fixed >= 0.0
            ? channel.fixed : learnThreshold(*channel.image, scene.roi, scene.plate);
        if (channel.peel && threshold >= 0.0) {
            threshold = learnThreshold(*channel.image, scene.roi, scene.plate, threshold);
        }
        delete thrClock;
        if (channel.fixed < 0.0 && threshold < MIN_DIGIT_CONTRAST) {
            if (traceChannels) {
                std::cerr << "  [glyph] " << channel.name << ": threshold " << threshold
                          << " too low" << std::endl;
            }
            continue;
        }

        // SCMINER_CHANNEL_DUMP=<folder> writes what each channel cut, which is
        // the only way to see why a scene no eye has trouble with produces
        // nothing: the picture says at once whether the strokes came out
        // whole, hollow, or welded to the plate.
        static const char* dumpDir = DEV_ENV("SCMINER_CHANNEL_DUMP");
        if (dumpDir && *dumpDir) {
            cv::Mat mask = (*channel.image > threshold) & scene.roi;
            std::error_code dec;
            std::filesystem::create_directories(dumpDir, dec);
            cv::imwrite(std::string(dumpDir) + "/chan_" + channel.name + ".png", mask);
        }

        ReaderClock* segClock = new ReaderClock("  rows: segmentChannel");
        auto found = segmentChannel(*channel.image, scene.roi, scene.plate, threshold, scene.chroma);
        delete segClock;
        ReaderClock* trimClock = new ReaderClock("  rows: trim + baseline rows");
        trimToRow(found);
        if (traceChannels) {
            std::cerr << "  [glyph] " << channel.name << ": thr " << static_cast<int>(threshold)
                      << ", " << found.size() << " shapes:";
            for (const auto& g : found) {
                std::cerr << " " << g.box.x << "," << g.box.y << " " << g.box.width << "x" << g.box.height
                          << "f" << static_cast<int>(g.fill * 100) << "a" << static_cast<int>(g.aspect * 100);
            }
            std::cerr << (plausibleRow(found) ? "  -> row" : "  -> rejected, splitting by baseline")
                      << std::endl;
        }

        // One candidate when the find is a row already. Only when it is not
        // does the find get split into baselines, and at most MAX_BASELINE_ROWS
        // of those are tried, tallest first, so a cluttered crop cannot turn
        // into unbounded pin scoring.
        std::vector<std::vector<GlyphReader::Glyph>> candidates;
        if (plausibleRow(found)) {
            candidates.push_back(std::move(found));
        } else {
            for (auto& group : rowsByBaseline(found)) {
                if ((int)candidates.size() >= MAX_BASELINE_ROWS) break;
                trimToRow(group);
                if (!plausibleRow(group)) continue;
                if (traceChannels) {
                    std::cerr << "  [glyph]   baseline row at y " << group.front().box.y
                              << ", " << group.size() << " shapes" << std::endl;
                }
                candidates.push_back(std::move(group));
            }
        }

        delete trimClock;
        for (auto& rowGlyphs : candidates) {
            ReaderClock rowClock("  rows: per row (separator, chroma, pin)");
            const bool separator = hasThousandsSeparator(*channel.image, threshold, rowGlyphs);

            // The signature marker is the only HUD element with the map pin
            // beside its digits. Text labels in the same font (STRONG,
            // UNKNOWN) have nothing there, and without this check their
            // letters read as digits - confidently and wrongly.
            //
            // Each candidate row gets its OWN strip: letting one row's pin vouch
            // for every row in the scene lets a clipped "16,000" back in as 6,000,
            // because the row that lost its first digit lost the pin beside it too.
            double score = 0.0;
            double centred = -1.0;
            cv::Mat stripImage;
            double digitChroma = 0.0, pinChroma = 0.0;
            // Which font this row is set in - and so which pins vouch for it
            // and which digits it is scored against. The comma tells, and
            // only the comma: a Prospector's 18,780 on a dim plate (luma under
            // 120, digits 8 px) reads 68,840 when a dark plate is taken for the
            // Drake's and scored against the panel set. The Drake's comma gap is
            // 0.85 and up on the dark radar screen as much as over a lit planet,
            // so brightness adds nothing the gap does not say.
            const double gapRatio = widestGapRatio(rowGlyphs);
            const bool panelFont = fontForced() == 1 ? true
                                 : fontForced() == 2 ? false
                                 : gapRatio >= FONT_GAP_SPLIT;
            const bool haveMfdPins = !GlyphReader::mfdPinTemplates_.empty();
            // ...and, off the plate's colour, which family of the canopy
            // set - its pins and digits come with it
            const std::string family = panelFont ? std::string() : plateFamily(scene);
            const auto famPins = family.empty() ? g_familyPins.end() : g_familyPins.find(family);
            const bool haveFamilyPins = famPins != g_familyPins.end() && !famPins->second.empty();
            const std::vector<cv::Mat>& pinsHere =
                (panelFont && haveMfdPins) ? GlyphReader::mfdPinTemplates_
                                           : (haveFamilyPins ? famPins->second : GlyphReader::pinTemplates_);
            const CentredPins* cacheHere =
                (panelFont && haveMfdPins) ? &g_mfdPinCentred
                                           : (haveFamilyPins ? &g_familyPinCentred[family] : &g_pinCentred);
            (void)pinTemplates;
            (void)pinCache;
            {
                // The strokes' colour: chroma over the pixels the channel cut
                // as digit, inside each glyph's box
                double sum = 0.0;
                int n = 0;
                int level = 0;
                bool all = false;
                const bool varies = greaterLevel8u(threshold, &level, &all);
                for (const auto& g : rowGlyphs) {
                    const cv::Rect box = g.box & cv::Rect(0, 0, scene.chroma.cols, scene.chroma.rows);
                    if (box.area() <= 0) continue;
                    // The mean over the box's digit pixels, formed as
                    // cv::mean forms it (the sum times one over the count),
                    // times the count, so it matches cv::mean bit for bit
                    long long chromaSum = 0;
                    int count = 0;
                    for (int y = box.y; y < box.br().y; y++) {
                        const uchar* c = channel.image->ptr<uchar>(y);
                        const uchar* k = scene.chroma.ptr<uchar>(y);
                        for (int x = box.x; x < box.br().x; x++) {
                            if (varies ? c[x] > level : all) {
                                chromaSum += k[x];
                                count++;
                            }
                        }
                    }
                    const double m0 = count > 0 ? static_cast<double>(chromaSum) * (1.0 / count) : 0.0;
                    sum += m0 * count;
                    n += count;
                }
                digitChroma = n > 0 ? sum / n : 0.0;
            }
            if (requirePin) {
                // A strip cut short by the edge of the capture cannot be
                // judged; whatever the capture shows there, it is not the
                // whole pin
                const cv::Rect strip = pinStripFor(rowGlyphs, scene.chroma.size());
                const double rowHeight = rowGlyphs.front().box.height;
                const PinJudged* seen = nullptr;
                for (const auto& j : judged) {
                    if (j.strip == strip && j.pins == &pinsHere) { seen = &j; break; }
                }
                if (seen) {
                    score = seen->score;
                    centred = seen->centred;
                    pinChroma = seen->pinChroma;
                    stripImage = seen->stripImage;
                } else if (strip.width >= rowHeight * 1.6 && strip.height >= 6 && !pinsHere.empty()) {
                    const auto pinStart = ProfClock::now();
                    cv::resize(scene.chroma(strip), stripImage,
                               cv::Size(GlyphReader::PIN_W, GlyphReader::PIN_H), 0, 0, cv::INTER_AREA);
                    {
                        // The pin's colour: the strip's brightest chroma, as a
                        // 90th percentile so a stray pixel does not set it
                        std::vector<unsigned char> values;
                        values.reserve(static_cast<size_t>(strip.area()));
                        const cv::Mat part = scene.chroma(strip);
                        for (int y = 0; y < part.rows; y++) {
                            const unsigned char* row = part.ptr<unsigned char>(y);
                            values.insert(values.end(), row, row + part.cols);
                        }
                        if (!values.empty()) {
                            std::nth_element(values.begin(), values.begin() + values.size() * 9 / 10, values.end());
                            pinChroma = values[values.size() * 9 / 10];
                        }
                    }
                    ReaderClock pinClock("    pin: views + score");
                    score = pinScore(pinViews(scene, strip), pinsHere, &centred, cacheHere);
                    GlyphReader::profile().pinMs += profMs(pinStart);
                    GlyphReader::profile().pins++;
                    judged.push_back({strip, &pinsHere, score, centred, pinChroma, stripImage});
                }
                if (traceChannels) {
                    std::cerr << "  [glyph]   pin score " << static_cast<int>(score * 100)
                              << "% in " << strip.x << "," << strip.y << " " << strip.width
                              << "x" << strip.height << ", chroma digits " << static_cast<int>(digitChroma)
                              << " pin " << static_cast<int>(pinChroma) << ", gap " << static_cast<int>(gapRatio * 100)
                              << " -> " << (panelFont ? "panel" : "canopy") << " font"
                              << (family.empty() ? "" : " family " + family) << std::endl;
                }
                if (score < minPinScore) continue;
                // White digits beside a coloured pin, or it is not a marker.
                // A cockpit readout - "785.5" on the Drake's instrument
                // panel, orange like the letters beside it - otherwise reads
                // 7,855 with a pin of 88 % (really a "CS" label): its chroma is
                // 184-187 for the digits and 162-186 for the "pin". Over 56 Golem
                // frames, 36 Prospector frames, two LAMP clips and the fixtures,
                // real markers' digit chroma is at most 0.31 of the pin's - 67
                // against 218 under LAMP, 0-38 against 76-255 otherwise; one small
                // panel marker under amber glow reaches 0.73 (see the bar).
                if (pinChroma > 0.0 && digitChroma > pinChroma * MAX_DIGIT_CHROMA_SHARE) {
                    if (traceChannels) {
                        std::cerr << "  [glyph]   digits as coloured as the pin - not a marker" << std::endl;
                    }
                    continue;
                }
            }

            RowCandidate row;
            row.glyphs = std::move(rowGlyphs);
            for (GlyphReader::Glyph& glyph : row.glyphs) glyph.bitmap = normaliseGlyph(glyph.bitmap);
            row.sceneScale = scene.scale;
            row.scenePad = scene.pad;
            row.channel = channel.name;
            row.threshold = static_cast<int>(threshold);
            row.pinScore = score;
            row.pinStrip = stripImage;
            row.digitChroma = digitChroma;
            row.pinChroma = pinChroma;
            row.commaGap = gapRatio;
            row.panelFont = panelFont;
            row.family = family;
            row.separator = separator;
            // Rescued, not recognised: at the alignment the crop gave, this
            // pin was under the bar the reading is judged by
            row.pinSlid = requirePin && centred >= 0.0 &&
                          centred < GlyphReader::PIN_MIN_NCC &&
                          score >= GlyphReader::PIN_MIN_NCC;
            rows.push_back(std::move(row));
        }
    }

    // Measured and rejected: admitting every row of a scene once ANY row's
    // strip matched the pin (the pin belongs to the marker, not the channel)
    // recovers nothing and lets clipped "16,000" readings back in as 6,000:
    // the row that lost its first digit lost the pin beside it too, which is
    // exactly what the per-row strip detects.
    return rows;
}

}  // namespace SCMiner
