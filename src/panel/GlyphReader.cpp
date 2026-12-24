// GlyphReader's reading: a marker crop read at its HUD scale (read, readOnce),
// the digit glyphs found in it (extractGlyphs, readByGrid), whether a marker
// is there at all, and the stage clock for the bench. The parts it reads
// with - scene, rows, segments, pins, templates - are in the files beside it.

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

namespace SCMiner {

std::vector<cv::Mat> GlyphReader::pinTemplates_;
std::vector<cv::Mat> GlyphReader::mfdPinTemplates_;

// For the bench: what the reader's inner stages cost, added up until asked
// for (SCMINER_READER_STAGES=1, printed by --pipeline)

namespace glyph_detail {

std::map<std::string, std::pair<double, int>> g_readerStages;
const bool g_readerStagesOn = DEV_ENV("SCMINER_READER_STAGES") != nullptr;

}  // namespace glyph_detail

void reportReaderStages(std::ostream& out, int frames) {
    for (const auto& kv : g_readerStages) {
        out << "    " << std::left << std::setw(30) << kv.first << std::right << std::fixed << std::setprecision(1)
            << std::setw(8) << kv.second.first / (std::max)(1, frames) << " ms a frame  (" << kv.second.second / (std::max)(1, frames)
            << " calls a frame, " << std::setprecision(3) << kv.second.first / (std::max)(1, kv.second.second) << " ms each)"
            << std::endl;
    }
    g_readerStages.clear();
}

namespace {

// Digits shorter than this get a second look at double size - see read()
constexpr int SMALL_GLYPH_PX = 13;

}  // namespace

GlyphReader::Profile& GlyphReader::profile() {
    static Profile p;
    return p;
}

std::vector<GlyphReader::Glyph> GlyphReader::extractGlyphs(const cv::Mat& input, Trace* trace,
                                                           bool requirePin, double minPinScore,
                                                           const cv::Rect* rowHint,
                                                           std::shared_ptr<const ProbedCrop>* probed) {
    ReaderClock clock("probe: extractGlyphs (all)");
    std::vector<Glyph> glyphs;
    if (probed) probed->reset();
    const bool wantPicture = trace && trace->wantPicture;
    if (trace) {
        *trace = Trace();
        trace->wantPicture = wantPicture;
    }
    struct Clocked {
        ProfClock::time_point start;
        ~Clocked() { profile().extractMs += profMs(start); profile().extracts++; }
    } clocked{ProfClock::now()};

    const auto analyseStart = ProfClock::now();
    Scene scene = analyseScene(input, false, false, rowHint);
    profile().probeAnalyseMs += profMs(analyseStart);
    if (trace) {
        trace->plate = scene.plate;
        trace->scale = scene.scale;
        trace->pad = scene.pad;
        trace->plateLuma = scene.plateLuma;
        trace->plateStd = scene.plateStd;
    }
    if (!scene.valid) return glyphs;

    // Every channel that yields a pinned row; the first is the most specific
    // one to pass, which is what callers that only ask "is there a marker"
    // (the locator, the pin harvest) want. The reader itself asks for all of
    // them and keeps the best - see read().
    const auto rowsStart = ProfClock::now();
    auto rows = collectRows(scene, requirePin, minPinScore, pinsFor(scene), pinCacheFor(scene));
    profile().probeRowsMs += profMs(rowsStart);
    std::shared_ptr<ProbedCrop> made;   // for the read of the same crop
    if (probed && rowHint && requirePin) {
        made = std::make_shared<ProbedCrop>();
        made->size = input.size();
        made->hint = *rowHint;
        made->pinBar = minPinScore;
        made->plate = {scene, rows};
    }
    // Nothing on the plate the colour test found? Then perhaps it found the
    // wrong thing - see analyseScene. One more pass over the whole crop; a
    // crop too big to be a marker is refused there and this stays empty.
    // Every failing pass gets the retry, even when the colour plate covers
    // most of the crop: the plate's mask is the eroded blob with the digits
    // punched out of it, the retry's is the plain rectangle, and the
    // thresholds learnt over the two differ (a 48,000 under LAMP whose colour
    // plate is the whole crop reads only on the retry). Cost: 10-20 ms a
    // frame.
    if (rows.empty() && !scene.wholeCrop) {
        const auto wholeStart = ProfClock::now();
        struct WholeClock {
            ProfClock::time_point start;
            ~WholeClock() { GlyphReader::profile().probeWholeMs += profMs(start); }
        } wholeClock{wholeStart};
        Scene whole = analyseScene(input, true, false, nullptr, &scene);
        if (whole.valid) {
            rows = collectRows(whole, requirePin, minPinScore, pinsFor(whole), pinCacheFor(whole));
            if (made) made->whole = Look{whole, rows};
            if (!rows.empty()) {
                scene = std::move(whole);
                if (trace) {
                    trace->plate = scene.plate;
                    trace->scale = scene.scale;
                    trace->pad = scene.pad;
                }
            }
        }
    }
    // Still nothing, and the crop was taken for a canopy one: try it as a
    // panel, lifted by force and judged with the panel's pins. This is
    // what gets a dark marker with bright neighbours through the probe.
    if (rows.empty() && !scene.panel && !GlyphReader::mfdPinTemplates_.empty()) {
        Scene panel = analyseScene(input, false, true, rowHint);
        if (panel.valid) {
            rows = collectRows(panel, requirePin, minPinScore, pinsFor(panel), pinCacheFor(panel));
            if (made) made->panel = Look{panel, rows};
            if (!rows.empty()) {
                scene = std::move(panel);
                if (trace) {
                    trace->plate = scene.plate;
                    trace->scale = scene.scale;
                    trace->pad = scene.pad;
                }
            }
        }
    }
    if (!rows.empty()) {
        if (probed) *probed = std::move(made);
        const RowCandidate& chosen = rows.front();
        if (trace) {
            trace->channel = chosen.channel;
            trace->threshold = chosen.threshold;
            trace->pinScore = chosen.pinScore;
            trace->separator = chosen.separator;
        }
        glyphs = chosen.glyphs;
    }

    // The picture is for the glyph tool's eyes; the locator, which traces
    // every probe, never looks at it, and drawing it at four times the
    // crop cost a few milliseconds a frame
    if (trace && trace->wantPicture) {
        cv::Mat picture;
        cv::resize(scene.bgr, picture, cv::Size(), 4.0, 4.0, cv::INTER_NEAREST);
        auto scaled = [](const cv::Rect& r) {
            return cv::Rect(r.x * 4, r.y * 4, r.width * 4, r.height * 4);
        };
        cv::rectangle(picture, scaled(scene.plate), cv::Scalar(0, 255, 0), 1);
        for (const auto& g : glyphs) {
            cv::rectangle(picture, scaled(g.box), cv::Scalar(0, 0, 255), 1);
        }
        trace->picture = picture;
    }
    return glyphs;
}

double GlyphReader::pinScoreForRow(const cv::Mat& chroma, const cv::Mat& bright, const cv::Rect& row) {
    if (pinTemplates_.empty() || row.height < 4) return 0.0;
    // The same strip pinStripFor lays beside a row of glyphs, from the box
    const double h = row.height;
    cv::Rect strip(static_cast<int>(std::lround(row.x - 2.3 * h)),
                   static_cast<int>(std::lround(row.y - 0.6 * h)),
                   static_cast<int>(std::lround(2.15 * h)),
                   static_cast<int>(std::lround(row.height + 0.95 * h)));
    strip &= cv::Rect(0, 0, chroma.cols, chroma.rows);
    if (strip.width < h * 1.6 || strip.height < 6) return 0.0;
    std::vector<cv::Mat> views;
    if (!lumaOnly()) views.push_back(normalisePin(chroma(strip)));
    views.push_back(normalisePin(bright(strip)));
    return pinScore(views, pinTemplates_);
}

bool GlyphReader::markerLikely(const cv::Mat& input) {
    if (pinTemplates_.empty()) return false;
    Scene scene = analyseScene(input, false);
    if (!scene.valid) return false;
    const cv::Rect strip = pinStripForPlate(scene.plate, scene.chroma.size());
    if (strip.width < 4 || strip.height < 6) return false;
    return pinScore(pinViews(scene, strip), pinsFor(scene), nullptr, pinCacheFor(scene)) >= PIN_MIN_NCC;
}

bool GlyphReader::harvestPin(const cv::Mat& input, const std::string& dir, const std::string& tag,
                             const std::string& expected, const cv::Rect* rowHint) const {
    Scene scene = analyseScene(input, false, false, rowHint);
    if (!scene.valid) return false;
    std::vector<Glyph> row;
    if (!expected.empty()) {
        Reading reading;
        const auto value = read(input, &reading, {}, nullptr, {}, rowHint);
        if (!value || std::to_string(*value) != expected || reading.glyphs.size() != expected.size()) {
            return false;
        }
        // The strip as the pin check saw it, in the scene the row was read in
        if (reading.pinStrip.empty()) return false;
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        cv::Scalar mean, stddev;
        cv::meanStdDev(reading.pinStrip, mean, stddev);
        if (stddev[0] < MIN_PIN_STDDEV) return false;
        return cv::imwrite((std::filesystem::path(dir) / ("pin_" + tag + ".png")).string(), reading.pinStrip);
    } else {
        row = extractGlyphs(input, nullptr, false);
    }
    if (row.size() < 4) return false;
    const cv::Rect strip = pinStripFor(row, scene.chroma.size());
    if (strip.width < 4 || strip.height < 6) return false;

    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    cv::Mat image;
    cv::resize(scene.chroma(strip), image, cv::Size(PIN_W, PIN_H), 0, 0, cv::INTER_AREA);
    cv::Scalar mean, stddev;
    cv::meanStdDev(image, mean, stddev);
    if (stddev[0] < MIN_PIN_STDDEV) return false;   // a blank strip is not a pin
    return cv::imwrite((std::filesystem::path(dir) / ("pin_" + tag + ".png")).string(), image);
}

// Every remaining failure this reader had was a SEGMENTATION failure. Once
// the digits are apart, the templates read them at 99 %; what goes wrong is
// deciding where one digit ends and the next begins. The cutter looks for
// valleys between strokes, and those are exactly what glare, glow and a sun
// behind the marker fill in - "12,000" then arrives as one 37x15 lump, the
// cutter guesses four pieces, and the pieces read 4394.
//
// So this does not cut at all. The HUD font has a fixed pitch and the format
// is known - four to six digits with a comma before the last three - so the
// digit positions follow from the row's extent alone. Windows are laid over
// the row at that pitch, every window is scored against every digit template
// once, and then the question is put the other way round: of the few hundred
// values a signature can show, which one's digits fit these windows best?
// There is no per-digit decision anywhere; the whole string is judged at once
// against the whole table, which is far harder to fool than five separate
// coin tosses.
std::optional<int> GlyphReader::readByGrid(const cv::Mat& bgr, const std::vector<int>& candidates,
                                           const std::function<bool(int)>& accept,
                                           Reading* reading, bool panelFont) const {
    if (candidates.empty() || templates_.empty()) return std::nullopt;
    // Pins and digits of the font the caller names, not guessed from the
    // plate's brightness: a Prospector's 20,975 on a dim plate scores only
    // 56-63 % against the Drake's pins, under the bar, and never reads.
    const bool usePanel = panelFont && !mfdTemplates_.empty() && !mfdPinTemplates_.empty();
    const std::vector<cv::Mat>& gridPins = usePanel ? mfdPinTemplates_ : pinTemplates_;
    const CentredPins* gridPinCache = usePanel ? &g_mfdPinCentred : &g_pinCentred;
    struct PoolGuard {
        const std::vector<Template>*& slot;
        const std::vector<Template>* before;
        ~PoolGuard() { slot = before; }
    } poolGuard{pool_, pool_};
    pool_ = usePanel ? &mfdTemplates_ : nullptr;
    static const bool trace = DEV_ENV("SCMINER_GLYPH_TRACE") != nullptr;
    const Scene scene = analyseScene(bgr, false);
    if (!scene.valid) {
        if (trace) std::cerr << "  [grid] no plate" << std::endl;
        return std::nullopt;
    }

    // The table, grouped by digit count, digits spelt out once
    std::array<std::vector<std::pair<int, std::array<int, 6>>>, 7> byLength;
    for (int v : candidates) {
        if (v < 1000 || v > 999999) continue;
        int n = 0;
        for (int t = v; t > 0; t /= 10) n++;
        std::array<int, 6> digits{};
        int t = v;
        for (int i = n - 1; i >= 0; i--) { digits[i] = t % 10; t /= 10; }
        byLength[n].push_back({v, digits});
    }

    // The channels the row can be lifted from, most reliable first. The mask
    // is what the windows are cut from, so it decides what a "digit" looks
    // like here - the same masks the cutter uses.
    // Each mask is cut in one pass, and the box round its set pixels
    // (empty when there are none) is where its components are labelled
    struct Channel { cv::Mat mask; const char* name; cv::Rect box; };
    std::vector<Channel> channels;
    auto maskWhere = [&](const cv::Mat& image, const std::function<bool(uchar)>& pick, const char* name) {
        Channel ch;
        ch.name = name;
        ch.mask = cv::Mat::zeros(image.size(), CV_8U);
        int minX = image.cols, maxX = -1, minY = image.rows, maxY = -1;
        for (int y = 0; y < image.rows; y++) {
            const uchar* v = image.ptr<uchar>(y);
            const uchar* r = scene.roi.ptr<uchar>(y);
            uchar* m = ch.mask.ptr<uchar>(y);
            int first = -1, last = -1;
            for (int x = 0; x < image.cols; x++) {
                if (!r[x] || !pick(v[x])) continue;
                m[x] = 255;
                if (first < 0) first = x;
                last = x;
            }
            if (first < 0) continue;
            minX = (std::min)(minX, first);
            maxX = (std::max)(maxX, last);
            minY = (std::min)(minY, y);
            maxY = y;
        }
        if (maxX >= 0) ch.box = cv::Rect(minX & ~1, minY & ~1, maxX - (minX & ~1) + 1, maxY - (minY & ~1) + 1);
        channels.push_back(std::move(ch));
    };
    if (!lumaOnly()) maskWhere(scene.chroma, [](uchar v) { return v <= 18; }, "neutral");
    auto addOtsu = [&](const cv::Mat& image, const char* name) {
        // Otsu over the whole picture, as cv::threshold learnt it here
        int h[256] = {0};
        for (int y = 0; y < image.rows; y++) {
            const uchar* v = image.ptr<uchar>(y);
            for (int x = 0; x < image.cols; x++) h[v[x]]++;
        }
        const double level = otsuLevel(h, image.rows * image.cols);
        if (level >= MIN_DIGIT_CONTRAST) maskWhere(image, [level](uchar v) { return v > level; }, name);
    };
    if (!lumaOnly()) addOtsu(scene.whiteness, "whiteness");
    addOtsu(scene.bright, "bright");
    if (!lumaOnly()) addOtsu(scene.green, "green");
    maskWhere(scene.white, [](uchar v) { return v >= 248; }, "white!");   // see the row channels

    // The pin beside a row, judged once a strip: the channels' rows often
    // come out alike
    struct PinJudged { cv::Rect strip; double pin, centred; };
    std::vector<PinJudged> judged;

    double bestMean = -1.0, bestWeakest = 0.0, bestLead = 0.0, bestPin = 0.0;
    bool bestSlid = false;   // the winning grid row needed the pin to slide
    int bestValue = -1, bestCount = 0;
    const char* bestHow = "";

    for (const auto& channel : channels) {
        // The row: the digit-sized shapes right of the pin, taken together
        if (channel.box.empty()) continue;   // nothing set: no shapes, no row
        cv::Mat stats;
        const int count = maskParts(channel.mask(channel.box), stats);
        std::vector<cv::Rect> pieces;
        int tallest = 0;
        for (int i = 1; i < count; i++) {
            const cv::Rect box(stats.at<int>(i, cv::CC_STAT_LEFT) + channel.box.x,
                               stats.at<int>(i, cv::CC_STAT_TOP) + channel.box.y,
                               stats.at<int>(i, cv::CC_STAT_WIDTH), stats.at<int>(i, cv::CC_STAT_HEIGHT));
            if (box.height < MIN_GLYPH_HEIGHT) continue;
            if (box.x + box.width / 2 < scene.plate.x + scene.plate.width * PIN_ZONE) continue;
            pieces.push_back(box);
            tallest = (std::max)(tallest, box.height);
        }
        if (tallest < MIN_GLYPH_HEIGHT) continue;
        cv::Rect row;
        bool any = false;
        for (const auto& box : pieces) {
            if (box.height < tallest * MIN_RELATIVE_HEIGHT) continue;
            row = any ? (row | box) : box;
            any = true;
        }
        if (!any || row.width < row.height) {
            if (trace) std::cerr << "  [grid] " << channel.name << ": no row" << std::endl;
            continue;
        }
        const int h = row.height;

        // Only a row with the map pin beside it is a signature; without this
        // the grid would happily read any line of text into a table value
        cv::Rect strip(static_cast<int>(std::lround(row.x - 2.3 * h)),
                       static_cast<int>(std::lround(row.y - 0.6 * h)),
                       static_cast<int>(std::lround(2.15 * h)),
                       static_cast<int>(std::lround(h + 0.95 * h)));
        strip &= cv::Rect(0, 0, scene.chroma.cols, scene.chroma.rows);
        if (strip.width < 4 || strip.height < 6) continue;
        double pinCentred = -1.0;
        double pin = 0.0;
        bool pinSeen = false;
        for (const auto& j : judged) {
            if (j.strip == strip) {
                pin = j.pin;
                pinCentred = j.centred;
                pinSeen = true;
                break;
            }
        }
        if (!pinSeen) {
            pin = pinScore(pinViews(scene, strip), gridPins, &pinCentred, gridPinCache);
            judged.push_back({strip, pin, pinCentred});
        }
        const bool pinWasSlid = pinCentred >= 0.0 && pinCentred < GRID_MIN_PIN &&
                                pin >= GRID_MIN_PIN;
        if (pin < PIN_MIN_NCC) {
            if (trace) {
                std::cerr << "  [grid] " << channel.name << ": row " << row.x << "," << row.y << " "
                          << row.width << "x" << row.height << " but pin " << static_cast<int>(pin * 100)
                          << "%" << std::endl;
            }
            continue;
        }

        for (int n = 4; n <= 6; n++) {
            if (byLength[n].empty()) continue;
            // The comma takes a slot of its own between the thousands and the
            // hundreds; its width is not known exactly, so a few are tried
            for (double commaShare : {0.25, 0.4, 0.55}) {
                const double comma = commaShare * h;
                const double advance = (row.width - comma) / n;
                // A digit of this font is roughly half as wide as it is tall,
                // plus its spacing. A pitch outside this is not n digits.
                if (advance < 0.40 * h || advance > 0.95 * h) continue;

                std::vector<std::array<double, 10>> scores(n);
                bool complete = true;
                for (int i = 0; i < n && complete; i++) {
                    const double x = row.x + i * advance + (i >= n - 3 ? comma : 0.0);
                    cv::Rect window(static_cast<int>(std::lround(x)), row.y,
                                    (std::max)(1, static_cast<int>(std::lround(advance))), h);
                    window &= cv::Rect(0, 0, channel.mask.cols, channel.mask.rows);
                    if (window.width < 2) { complete = false; break; }
                    cv::Mat crop = channel.mask(window);
                    const cv::Rect tight = cv::boundingRect(crop);
                    if (tight.width < 1 || tight.height < MIN_GLYPH_HEIGHT) { complete = false; break; }
                    cv::Mat part = crop(tight);
                    Glyph glyph;
                    glyph.bitmap = normaliseGlyph(part);
                    glyph.box = cv::Rect(window.x + tight.x, window.y + tight.y, tight.width, tight.height);
                    glyph.aspect = static_cast<double>(tight.width) / tight.height;
                    glyph.fill = cv::countNonZero(part) / static_cast<double>(tight.area());
                    scoreDigits(glyph, scores[i].data());
                }
                if (!complete) continue;

                // Which value explains these windows best - and by how much
                double top = -1.0, second = -1.0, topWeakest = 0.0;
                int topValue = -1;
                for (const auto& [value, digits] : byLength[n]) {
                    double sum = 0.0, weak = 1.0;
                    for (int i = 0; i < n; i++) {
                        const double sc = scores[i][digits[i]];
                        sum += sc;
                        weak = (std::min)(weak, sc);
                    }
                    if (sum > top) { second = top; top = sum; topValue = value; topWeakest = weak; }
                    else if (sum > second) second = sum;
                }
                if (topValue < 0) continue;
                const double mean = top / n;
                const double lead = (second < 0.0 ? top : top - second) / n;
                if (trace) {
                    std::cerr << "  [grid] " << channel.name << " n=" << n << " comma " << commaShare
                              << ": " << topValue << " mean " << static_cast<int>(mean * 100)
                              << "% weakest " << static_cast<int>(topWeakest * 100)
                              << "% lead " << static_cast<int>(lead * 100) << "%" << std::endl;
                }
                if (mean > bestMean) {
                    bestMean = mean; bestWeakest = topWeakest; bestLead = lead; bestPin = pin;
                    bestValue = topValue; bestCount = n; bestHow = channel.name;
                    bestSlid = pinWasSlid;
                }
            }
        }
    }

    if (bestValue < 0) return std::nullopt;
    if (trace) {
        std::cerr << "  [grid] best " << bestValue << " via " << bestHow << " (mean "
                  << static_cast<int>(bestMean * 100) << "%, weakest "
                  << static_cast<int>(bestWeakest * 100) << "%, lead "
                  << static_cast<int>(bestLead * 100) << "%)" << std::endl;
    }
    if (bestMean * 100.0 < GRID_MIN_MEAN || bestWeakest * 100.0 < GRID_MIN_WEAKEST ||
        bestLead * 100.0 < GRID_MIN_LEAD) {
        return std::nullopt;
    }
    if (accept && !accept(bestValue)) return std::nullopt;

    if (reading) {
        reading->value = bestValue;
        reading->glyphCount = bestCount;
        reading->markerLikely = true;
        reading->weakest = bestWeakest * 100.0;
        reading->mean = bestMean * 100.0;
        reading->minMargin = bestLead * 100.0;
        reading->repaired = true;   // a reconstruction
        reading->grid = true;       // judged by the grid's own bar in goodEnough()
        reading->pinScore = bestPin;
        reading->pinSlid = bestSlid;
    }
    return bestValue;
}

// See REFERENCE_VIEWPORT_HEIGHT in the header
static double g_hudScale = 1.0;

void GlyphReader::setHudScale(double scale) {
    g_hudScale = (scale > 0.2 && scale < 5.0) ? scale : 1.0;
}

double GlyphReader::hudScale() { return g_hudScale; }

// Measured (see Application::hudScalePercent_): with the scale on, the
// reader does better on the crop as captured than on one resampled to the
// reference - its glyphs are scaled into the template grid anyway
static bool g_readNative = true;

void GlyphReader::setReadAtNativeScale(bool native) { g_readNative = native; }

bool GlyphReader::readAtNativeScale() { return g_readNative; }

cv::Rect GlyphReader::fromReferenceScale(const cv::Rect& r, double scale) {
    // A crop a pixel too generous still holds the whole marker; one a pixel
    // too tight clips a stroke
    const int x = static_cast<int>(std::floor(r.x * scale));
    const int y = static_cast<int>(std::floor(r.y * scale));
    const int x2 = static_cast<int>(std::ceil((r.x + r.width) * scale));
    const int y2 = static_cast<int>(std::ceil((r.y + r.height) * scale));
    return cv::Rect(x, y, x2 - x, y2 - y);
}

// The picture as the reader was measured on: shrunk (or grown) by the HUD
// scale so a 4K marker looks like a 1440p one. Area interpolation when
// shrinking - it averages the pixels a stroke covers instead of dropping
// some of them - and bilinear when growing, which measured better than
// bicubic for the doubling of small digits below.
static cv::Mat toReferenceScale(const cv::Mat& image, double scale) {
    if (image.empty() || std::abs(scale - 1.0) < 0.01) return image;
    cv::Mat scaled;
    cv::resize(image, scaled, cv::Size(), 1.0 / scale, 1.0 / scale,
               scale > 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
    return scaled;
}

// The row hint is what the locator saw, and it is usually right. When it
// is wrong it is wrong in one particular way: the window it opens around
// the row - a height and a half either side - catches the line of HUD text
// below or above, the shapes then straddle two baselines, and what the
// reader ends up scoring is neither row whole (a Golem 12,000 reads
// 211,641 hinted, and 12,000 at weakest 88 % with no hint).
//
// So a hinted read that comes back with nothing gets one more pass with
// the hint dropped. It costs nothing on a crop that reads - and a crop
// that does not read has already cost its probe. What the first pass made
// without looking at the hint, the second takes over (PassShare).
std::optional<int> GlyphReader::read(const cv::Mat& input, Reading* reading,
                                     const std::function<bool(int)>& accept,
                                     const std::vector<int>* candidates,
                                     const std::function<bool(int)>& acceptPlain,
                                     const cv::Rect* rowHint, bool secondChance,
                                     const ProbedCrop* probed) const {
    Reading first;
    PassShare share;
    auto value = readOnce(input, &first, accept, candidates, acceptPlain, rowHint, probed, share);
    // "Solid" is what the callers ask of a reading before they show it: a
    // row the bars pass and a value the table knows. Anything less is worth
    // a second look, because that is exactly where a hint that caught the
    // wrong baseline ends up - with a row that reads SOMETHING, badly.
    auto solid = [&](const std::optional<int>& v, const Reading& r) {
        return v.has_value() && !r.unknown && goodEnough(r);
    };
    const bool haveHint = rowHint && rowHint->width > 0 && rowHint->height > 0;
    // Only where the caller asked for it. The second pass costs as much as
    // the first, and a frame carries a dozen candidates - paying it on all
    // of them doubled the scan (measured: 265 ms to 524 on the MOLE set).
    // The callers hand it to the few candidates nearest the aim, which is
    // where the marker is.
    static const bool noSecond = DEV_ENV("SCMINER_NO_SECOND") != nullptr;
    if (secondChance && !noSecond && haveHint && !solid(value, first)) {
        Reading second;
        auto again = readOnce(input, &second, accept, candidates, acceptPlain, nullptr, nullptr, share);
        static const bool traceRetry = DEV_ENV("SCMINER_GLYPH_TRACE") != nullptr;
        if (traceRetry) {
            std::cerr << "  [glyph] hint dropped, second pass -> "
                      << (again ? std::to_string(*again) : std::string("nothing"))
                      << (solid(again, second) ? " (solid)" : "") << std::endl;
        }
        if (solid(again, second)) {
            if (reading) *reading = second;
            return again;
        }
    }
    if (reading) *reading = first;
    return value;
}

std::optional<int> GlyphReader::readOnce(const cv::Mat& input, Reading* reading,
                                     const std::function<bool(int)>& accept,
                                     const std::vector<int>* candidates,
                                     const std::function<bool(int)>& acceptPlain,
                                     const cv::Rect* rowHint, const ProbedCrop* probed,
                                     PassShare& share) const {
    if (reading) *reading = Reading();
    if (templates_.empty()) return std::nullopt;

    // Brought to the scale the templates were cut at - see
    // REFERENCE_VIEWPORT_HEIGHT. Everything below works on `bgr`; only the
    // plate handed back is mapped into the caller's pixels again.
    const double hud = g_readNative ? 1.0 : g_hudScale;
    const cv::Mat bgr = toReferenceScale(input, hud);
    // The row hint in the same pixels as `bgr`
    cv::Rect hintRef;
    const cv::Rect* hint = nullptr;
    if (rowHint && rowHint->width > 0 && rowHint->height > 0) {
        hintRef = *rowHint;
        if (std::abs(hud - 1.0) >= 0.01) {
            hintRef = cv::Rect(static_cast<int>(std::lround(rowHint->x / hud)),
                               static_cast<int>(std::lround(rowHint->y / hud)),
                               static_cast<int>(std::lround(rowHint->width / hud)),
                               static_cast<int>(std::lround(rowHint->height / hud)));
        }
        hint = &hintRef;
    }

    // A probe of another crop, with another hint or another bar is not this read's
    if (probed && !(hint && probed->hint == *hint && probed->size == bgr.size() && probed->pinBar == PIN_MIN_NCC)) {
        probed = nullptr;
    }

    const auto analyseStart = ProfClock::now();
    Scene scene = probed ? probed->plate.scene
                         : analyseScene(bgr, false, false, hint, share.seen ? &*share.seen : nullptr);
    if (!share.seen) share.seen = scene;
    profile().analyseMs += profMs(analyseStart);
    profile().reads++;

    // Which font. A plate that had to be opened up is an instrument panel,
    // and the panel's digits are scored against the panel's own set - the
    // canopy set reads a panel 10,800 as 20,800, with the runner-up level
    // with the winner. Canopy markers sit at p90 191-231, panel markers at
    // 56-151, so the lift itself is the switch. With no panel set loaded
    // this is a no-op.
    struct PoolGuard {
        const std::vector<Template>*& slot;
        ~PoolGuard() { slot = nullptr; }
    } poolGuard{pool_};
    const bool panel = scene.panel && !mfdTemplates_.empty();
    pool_ = panel ? &mfdTemplates_ : nullptr;
    if (reading) reading->mfd = panel;

    // Every pinned row a scene yields, at its own size - `ready`, where the
    // probe has them - and, for small digits, doubled. The doubled picture,
    // and the channels made from it, serve every look of this read that
    // doubles: the whole-crop retry decides its plate afresh but looks at the
    // same pixels, and so does the pass without the hint.
    auto gather = [&](const Scene& base, const std::vector<RowCandidate>* ready) {
        const auto rowsStart = ProfClock::now();
        std::vector<RowCandidate> found =
            ready ? *ready : collectRows(base, true, PIN_MIN_NCC, pinsFor(base), pinCacheFor(base));
        profile().rowsMs += profMs(rowsStart);

        // Small digits get a second look at double size, and the rows from
        // both sizes then compete like any others. The doubling in
        // analyseScene keys on the CROP being small; what matters is the
        // DIGITS. A 108x43 crop of a distant marker carries 11 px digits, and
        // at 11 px the loops of a 6 and an 8 close up and both read as 0
        // (10,700 at 1x; doubled, 16,780 at 80 %). Digits of 12-14 px read
        // at 99 % without any of this, which is where the limit sits.
        //
        // Judged per ROW, by the smallest row's tallest glyph. Judged over
        // every glyph of every row, one row of 50 px glow chunks (the plate's
        // own pieces in the bright channel) says "nothing small here" and the
        // 10 px digits beside it never get their second look.
        int smallestRow = INT_MAX;
        for (const auto& row : found) {
            int rowTall = 0;
            for (const auto& g : row.glyphs) rowTall = (std::max)(rowTall, g.box.height);
            smallestRow = (std::min)(smallestRow, rowTall);
        }
        // "<=": the capture that needed this had its tallest digit at exactly 12 px
        if (base.scale == 1.0 && (found.empty() || smallestRow <= SMALL_GLYPH_PX)) {
            const auto doubledStart = ProfClock::now();
            ReaderClock doubledClock("read: doubled pass");
            // Bilinear, not bicubic: measured on the capture that needed
            // this, bilinear doubling read at 81 %, bicubic at 80 - and the
            // bar is 80. Bicubic's ringing sharpens the fringe along with
            // the stroke.
            if (share.doubledImage.empty()) cv::resize(bgr, share.doubledImage, cv::Size(), 2.0, 2.0, cv::INTER_LINEAR);
            cv::Rect hintDoubled;
            if (hint) hintDoubled = cv::Rect(hint->x * 2, hint->y * 2, hint->width * 2, hint->height * 2);
            const Scene bigger = analyseScene(share.doubledImage, base.wholeCrop, base.lifted,
                                              hint && !base.wholeCrop ? &hintDoubled : nullptr,
                                              share.doubled ? &*share.doubled : nullptr);
            if (!share.doubled) share.doubled = bigger;
            auto more = collectRows(bigger, true, PIN_MIN_NCC, pinsFor(bigger), pinCacheFor(bigger));
            for (auto& row : more) {
                row.sceneOuter = 2.0;
                found.push_back(std::move(row));
            }
            profile().doubledMs += profMs(doubledStart);
        }
        return found;
    };

    std::vector<RowCandidate> rows = scene.wholeCrop && share.whole
        ? share.whole->rows : gather(scene, probed ? &probed->plate.rows : nullptr);
    // Nothing on the plate the colour test found: one more pass with the
    // whole crop as the plate - see analyseScene for the night marker that
    // needed it. Refused there for a crop too big to be a marker.
    if (rows.empty() && !scene.wholeCrop) {
        const auto wholeStart = ProfClock::now();
        if (!share.whole) {
            const Look* ready = probed && probed->whole ? &*probed->whole : nullptr;
            Look whole;
            whole.scene = ready ? ready->scene : analyseScene(bgr, true, false, nullptr, &scene);
            if (whole.scene.valid) whole.rows = gather(whole.scene, ready ? &ready->rows : nullptr);
            share.whole = std::move(whole);
        }
        rows = share.whole->rows;
        if (!rows.empty()) scene = share.whole->scene;
        profile().wholeMs += profMs(wholeStart);
    }
    // Still nothing, and the crop was taken for a canopy one: read it once
    // as a panel - lifted by force, panel pins, panel digits. See the
    // same retry in extractGlyphs for the marker that needed it.
    if (rows.empty() && !scene.panel && !mfdTemplates_.empty()) {
        const Look* ready = probed && probed->panel ? &*probed->panel : nullptr;
        Scene panel = ready ? ready->scene
                            : analyseScene(bgr, false, true, hint, share.lifted ? &*share.lifted : nullptr);
        if (!share.lifted) share.lifted = panel;
        if (panel.valid) {
            rows = gather(panel, ready ? &ready->rows : nullptr);
            if (!rows.empty()) {
                scene = std::move(panel);
                pool_ = &mfdTemplates_;
                if (reading) reading->mfd = true;
            }
        }
    }

    if (reading && scene.valid) {
        // Back into the caller's coordinates - the picture was padded and
        // possibly doubled before anything looked at it
        reading->plate = cv::Rect(
            static_cast<int>(std::lround(scene.plate.x / scene.scale)) - scene.pad,
            static_cast<int>(std::lround(scene.plate.y / scene.scale)) - scene.pad,
            static_cast<int>(std::lround(scene.plate.width / scene.scale)),
            static_cast<int>(std::lround(scene.plate.height / scene.scale)));
        if (std::abs(hud - 1.0) >= 0.01) reading->plate = fromReferenceScale(reading->plate, hud);
    }
    if (reading) {
        reading->glyphCount = rows.empty() ? 0 : static_cast<int>(rows.front().glyphs.size());
        // Only a digit row with the pin beside it proves a marker; the pin
        // alone at the plate edge also fires on text glow, so it is not used
        reading->markerLikely = !rows.empty();
        reading->separator = !rows.empty() && rows.front().separator;
    }
    // The grid, which looks at the crop without the hint: where it gave no
    // value in the first pass it has none for the second
    auto tryGrid = [&](bool panelFont) {
        std::optional<int> grid;
        if (!share.gridFailed[panelFont]) grid = readByGrid(bgr, *candidates, accept, reading, panelFont);
        share.gridFailed[panelFont] = !grid;
        return grid;
    };
    if (rows.empty()) {
        // No usable row from the cutter. The grid does not need one - it
        // finds the row's extent for itself.
        if (candidates && !candidates->empty()) {
            const auto gridStart = ProfClock::now();
            ReaderClock gridClock("read: grid");
            // No row to tell the font by: the panel set only when forced
            auto grid = tryGrid(fontForced() == 1);
            profile().gridMs += profMs(gridStart);
            profile().grids++;
            if (grid) return grid;
        }
        return std::nullopt;
    }

    // Every row classified. Full per-digit scores are kept, so an unsure
    // glyph can be reconsidered against more than just its runner-up: at
    // this size the right digit is sometimes only third.
    struct Evaluated {
        const RowCandidate* row = nullptr;
        std::vector<std::array<double, 10>> scores;
        std::vector<int> best;
        std::vector<double> margins;
        double weakest = 1.0;
        double mean = 0.0;
        int strong = 0;   // glyphs read at MIN_WEAKEST or better
    };
    std::vector<Evaluated> evals;
    for (const auto& row : rows) {
        Evaluated e;
        e.row = &row;
        // Scored against the set of the font the row is set in
        pool_ = (row.panelFont && !mfdTemplates_.empty()) ? &mfdTemplates_ : familyPool(row.family);
        const size_t n = row.glyphs.size();
        e.scores.resize(n);
        e.best.assign(n, -1);
        e.margins.assign(n, 1.0);
        double total = 0.0;
        bool usable = true;
        for (size_t i = 0; i < n; i++) {
            scoreDigits(row.glyphs[i], e.scores[i].data());
            int bestDigit = -1;
            double bestScore = -1.0, runnerUp = -1.0;
            for (int d = 0; d < 10; d++) {
                if (e.scores[i][d] > bestScore) {
                    runnerUp = bestScore;
                    bestScore = e.scores[i][d];
                    bestDigit = d;
                } else if (e.scores[i][d] > runnerUp) {
                    runnerUp = e.scores[i][d];
                }
            }
            if (bestDigit < 0) { usable = false; break; }
            e.best[i] = bestDigit;
            e.margins[i] = (std::max)(0.0, bestScore - runnerUp);
            e.weakest = (std::min)(e.weakest, bestScore);
            if (bestScore * 100.0 >= MIN_WEAKEST) e.strong++;
            total += bestScore;
        }
        if (!usable || n == 0) continue;
        e.mean = total / n;
        // What every candidate row read, before the sort below decides which
        // one the caller is told about. Without this the only visible answer
        // is the winner, and a frame that reads nothing says nothing about
        // the five rows that were in the running.
        static const bool traceRows = DEV_ENV("SCMINER_GLYPH_TRACE") != nullptr;
        if (traceRows) {
            std::cerr << "  [glyph]   row from " << row.channel << ": ";
            for (size_t i = 0; i < n; i++) std::cerr << e.best[i];
            std::cerr << "  (" << n << " glyphs, weakest " << static_cast<int>(e.weakest * 100)
                      << "%, mean " << static_cast<int>(e.mean * 100) << "%, strong " << e.strong
                      << ", height " << row.glyphs.front().box.height << ")" << std::endl;
        }
        evals.push_back(std::move(e));
    }
    if (evals.empty()) return std::nullopt;

    // Most digits read with confidence first, then best digits. Not the
    // first channel to pass: a peeled channel with thin, eroded strokes can
    // beat a plain one that reads the same digits at 99 %. Not the mean
    // alone: a FRAGMENT beats the whole row (a Drake 68,000 whose neutral
    // row lost its 6 reads 8,000 at mean 97, the white+ row all five at 95,
    // both table values). Not plain glyph counts: an 8,540 whose 5 one
    // channel splits into two slivers goes first as a five-shape row and
    // reads nothing. A sliver is not a digit read with confidence; a sixth
    // digit is.
    std::stable_sort(evals.begin(), evals.end(), [](const Evaluated& a, const Evaluated& b) {
        if (a.strong != b.strong) return a.strong > b.strong;
        if (a.mean != b.mean) return a.mean > b.mean;
        return a.weakest > b.weakest;
    });

    // Resolves one run of a row's glyphs into a value the caller accepts,
    // trying the digits the classifier nearly chose wherever it hesitated.
    // Returns -1 when nothing in reach is a real signature.
    // stage 0: the run as read, if the table (or the sums) accept it.
    // stage 1: the run as read, if it is clean and the table lacks it.
    // stage 2: one hesitant digit swapped towards the table.
    // The rows are asked in that order - every row at stage 0 before any row
    // at stage 1 - so that a five-digit row read plainly beats a four-digit
    // fragment of it that happens to be clean (measured: "5100" clean
    // beside "51,000" plain, "2130" beside "21,350"), and a clean row beats a
    // repair from any row (measured: "70,000" clean beside "78,000" repaired).
    auto resolveRun = [&](const Evaluated& e, const std::vector<size_t>& run,
                          bool* usedAlternative, bool wholeRow, bool* unknownOut, int stage) -> int {
        std::vector<int> digits;
        digits.reserve(run.size());
        for (size_t i : run) digits.push_back(e.best[i]);

        // No signature starts with a zero. A leading 0 is a misread digit, and
        // assembling past it shortens the number: "63,000" with its 6 taken for
        // a 0 becomes 3,000 - a table value.
        auto assemble = [&]() {
            if (digits.empty() || digits.front() == 0) return -1;
            int v = 0;
            for (int d : digits) v = v * 10 + d;
            return v;
        };

        const int plain = assemble();
        if (usedAlternative) *usedAlternative = false;
        if (plain >= 0 && (!accept || accept(plain))) return plain;
        // Exactly as read, the whole row: the rarer kind of value counts too.
        // A trimmed row does not get this - a row missing a digit that lands
        // on a sum is the fragment problem all over again.
        if (plain >= 0 && wholeRow && acceptPlain && acceptPlain(plain)) return plain;
        if (stage == 0) return -1;

        // Read cleanly and still unknown: the table is short, not the
        // reading - see CLEAN_SCORE. Handed back as read, never repaired.
        if (plain >= 0 && wholeRow && accept) {
            bool clean = true;
            for (size_t i : run) {
                if (e.scores[i][e.best[i]] < CLEAN_SCORE || e.margins[i] < CLEAN_MARGIN) {
                    clean = false;
                    break;
                }
            }
            if (clean) {
                if (unknownOut) *unknownOut = true;
                return plain;
            }
        }
        if (stage == 1) return -1;
        // No table to repair towards (the harvest reads without one), and an
        // empty std::function must not be called: a row starting with a 0 and
        // carrying one hesitant glyph would reach explore(), which calls accept(),
        // and the process would die in std::bad_function_call with its stdout
        // unflushed - no output, no message, one value silently missing.
        if (!accept) return -1;

        std::vector<size_t> unsure;
        for (size_t k = 0; k < run.size(); k++) {
            if (e.margins[run[k]] < AMBIGUOUS_MARGIN) unsure.push_back(k);
        }
        std::sort(unsure.begin(), unsure.end(),
                  [&](size_t x, size_t y) { return e.margins[run[x]] < e.margins[run[y]]; });
        if (unsure.size() > MAX_AMBIGUOUS) unsure.resize(MAX_AMBIGUOUS);
        if (unsure.empty()) return -1;

        // Per unsure position, the digits that were genuinely in contention
        std::vector<std::vector<int>> options(unsure.size());
        for (size_t k = 0; k < unsure.size(); k++) {
            const size_t i = run[unsure[k]];
            options[k].push_back(e.best[i]);
            for (int d = 0; d < 10; d++) {
                if (d == e.best[i]) continue;
                if (e.scores[i][e.best[i]] - e.scores[i][d] <= AMBIGUOUS_MARGIN * 0.5) {
                    options[k].push_back(d);
                }
            }
        }

        double bestTotal = -1.0;
        int bestValue = -1;
        std::set<int> reachable;   // every table value within one swap
        std::function<void(size_t, double, int)> explore = [&](size_t k, double sum, int changes) {
            if (k == unsure.size()) {
                const int candidate = assemble();
                if (candidate >= 0 && candidate != plain && accept(candidate)) {
                    reachable.insert(candidate);
                    if (sum > bestTotal) {
                        bestTotal = sum;
                        bestValue = candidate;
                    }
                }
                return;
            }
            for (int d : options[k]) {
                // One hesitant glyph may be settled by the table. Two or more
                // is the table inventing a number: "1 6 9 6 0" reaches 18,000 by
                // three swaps, at 92 %.
                const int swapped = (d != e.best[run[unsure[k]]]) ? 1 : 0;
                if (changes + swapped > 1) continue;
                digits[unsure[k]] = d;
                explore(k + 1, sum + e.scores[run[unsure[k]]][d], changes + swapped);
            }
            digits[unsure[k]] = e.best[run[unsure[k]]];
        };
        explore(0, 0.0, 0);
        // Two different table values one swap away - 16,900 and 16,960 from
        // the same picture - cannot be told apart by the picture, and the
        // higher score was a coin toss. No value is the honest answer.
        if (reachable.size() > 1) bestValue = -1;

        if (bestValue >= 0 && usedAlternative) *usedAlternative = true;
        return bestValue;
    };

    // The best row whose digits resolve to something in the table wins. A
    // row that classifies beautifully but spells no signature is not a
    // reading - the next row is asked before that one is handed back as a
    // plain number.
    const Evaluated* chosen = nullptr;
    std::vector<size_t> usedRun;
    int value = -1;
    bool usedAlternative = false;
    bool trimmed = false;
    bool unknownValue = false;
    for (int stage = 0; stage < 3 && !chosen; stage++)
    for (const Evaluated& e : evals) {
        std::vector<size_t> all(e.row->glyphs.size());
        for (size_t i = 0; i < all.size(); i++) all[i] = i;

        bool alt = false;
        bool unk = false;
        int v = resolveRun(e, all, &alt, true, &unk, stage);
        std::vector<size_t> run = all;
        bool trim = false;

        // Still nothing? The glow can leave a stray shape at either end of
        // the row - a comma the split turned into a digit, or a piece of the
        // pin - and the run without it is then the real signature. Only the
        // table decides, so this cannot invent a value out of nothing.
        //
        // ...but only a shape that does not LOOK like one more digit may go:
        // one much shorter than its neighbour (a comma the split turned into
        // a digit) or one standing apart from the row (a piece of the pin).
        // A full-height glyph in line with the others is a digit, and a row
        // without its first digit is not a shorter signature: every multiple
        // of 3,000 and 4,000 is a ground deposit, so a dropped leading digit
        // lands on a table value almost every time ("63,000" without its 6
        // resolves to 3,000, "16,000" without its 1 to 6,000).
        auto stray = [&](size_t index, size_t neighbour) {
            const cv::Rect& g = e.row->glyphs[index].box;
            const cv::Rect& n = e.row->glyphs[neighbour].box;
            const bool shorter = g.height < 0.75 * n.height;
            const int gap = index < neighbour ? n.x - (g.x + g.width) : g.x - (n.x + n.width);
            const bool apart = gap > 0.6 * n.height;
            return shorter || apart;
        };
        if (v < 0 && stage == 2 && accept && all.size() > 4) {
            if (stray(all.front(), all[1])) {
                std::vector<size_t> withoutFirst(all.begin() + 1, all.end());
                v = resolveRun(e, withoutFirst, &alt, false, nullptr, 2);
                run = withoutFirst;
            }
            if (v < 0 && stray(all.back(), all[all.size() - 2])) {
                std::vector<size_t> withoutLast(all.begin(), all.end() - 1);
                v = resolveRun(e, withoutLast, &alt, false, nullptr, 2);
                run = withoutLast;
            }
            if (v >= 0) { alt = true; trim = true; }
        }
        if (v >= 0) {
            chosen = &e;
            usedRun = run;
            value = v;
            usedAlternative = alt;
            trimmed = trim;
            unknownValue = unk;
            break;
        }
    }
    if (!chosen) {
        // Nothing the caller recognises anywhere - the best-scoring row is
        // handed back as a plain reading so the caller can reject it on its
        // own terms (and the grid gets its turn first, below)
        chosen = &evals.front();
        usedRun.resize(chosen->row->glyphs.size());
        for (size_t i = 0; i < usedRun.size(); i++) usedRun[i] = i;
    }

    if (reading) {
        reading->glyphCount = static_cast<int>(chosen->row->glyphs.size());
        reading->separator = chosen->row->separator;
        reading->pinSlid = chosen->row->pinSlid;
        reading->mfd = chosen->row->panelFont && !mfdTemplates_.empty();
        // Only the glyphs the value was built from, and what the classifier
        // made of each: a stray the run shed is not a digit to learn from
        reading->glyphs.clear();
        reading->digits.clear();
        reading->runnerUp.clear();
        reading->leads.clear();
        for (size_t i : usedRun) {
            reading->glyphs.push_back(chosen->row->glyphs[i]);
            reading->digits.push_back(chosen->best[i]);
            int second = -1;
            for (int d = 0; d < 10; d++) {
                if (d == chosen->best[i]) continue;
                if (second < 0 || chosen->scores[i][d] > chosen->scores[i][second]) second = d;
            }
            reading->runnerUp.push_back(second);
            reading->leads.push_back(second < 0 ? 1.0 : chosen->scores[i][chosen->best[i]] - chosen->scores[i][second]);
        }
        // The whole row, strays included, in the caller's pixels - where
        // the second reader looks (see TextLineReader)
        cv::Rect row;
        for (const auto& g : chosen->row->glyphs) row = row.area() > 0 ? (row | g.box) : g.box;
        if (row.area() > 0) {
            const RowCandidate& r = *chosen->row;
            auto back = [&](double v) { return (v / r.sceneScale - r.scenePad) / r.sceneOuter; };
            const int x0 = static_cast<int>(std::floor(back(row.x)));
            const int y0 = static_cast<int>(std::floor(back(row.y)));
            const int x1 = static_cast<int>(std::ceil(back(row.br().x)));
            const int y1 = static_cast<int>(std::ceil(back(row.br().y)));
            reading->digitBox = cv::Rect(x0, y0, x1 - x0, y1 - y0);
            if (std::abs(hud - 1.0) >= 0.01) reading->digitBox = fromReferenceScale(reading->digitBox, hud);
        }
    }

    // Score only the glyphs the value was actually built from - a stray
    // shape that was discarded must not drag the confidence down with it
    double usedWeakest = 1.0;
    double usedTotal = 0.0;
    double usedMargin = 1.0;
    for (size_t i : usedRun) {
        usedWeakest = (std::min)(usedWeakest, chosen->scores[i][chosen->best[i]]);
        usedMargin = (std::min)(usedMargin, chosen->margins[i]);
        usedTotal += chosen->scores[i][chosen->best[i]];
    }
    const double usedMean = usedTotal / usedRun.size();
    const bool cutterRepaired = usedAlternative || trimmed;
    static const bool traceRead = DEV_ENV("SCMINER_GLYPH_TRACE") != nullptr;
    if (traceRead) {
        std::cerr << "  [read] " << chosen->row->channel << " (" << chosen->row->glyphs.size()
                  << " glyphs, mean " << static_cast<int>(chosen->mean * 100) << "%) -> " << value
                  << " weakest " << static_cast<int>(usedWeakest * 100) << "% mean "
                  << static_cast<int>(usedMean * 100) << "%" << (cutterRepaired ? " repaired" : "")
                  << std::endl;
        // Every glyph: what it read, how well, and what came second
        std::cerr << "  [read]  ";
        for (size_t i = 0; i < chosen->row->glyphs.size(); i++) {
            int second = -1;
            double secondScore = -1.0;
            for (int d = 0; d < 10; d++) {
                if (d == chosen->best[i]) continue;
                if (chosen->scores[i][d] > secondScore) { secondScore = chosen->scores[i][d]; second = d; }
            }
            std::cerr << " " << chosen->best[i] << ":" << static_cast<int>(chosen->scores[i][chosen->best[i]] * 100)
                      << "/" << second << ":" << static_cast<int>(secondScore * 100);
        }
        std::cerr << std::endl;
    }

    // The cutter's reading is weak: either nothing in the table was reachable
    // from any row, or what was reached, was reached on shaky glyphs. From
    // the caller's side both are the same thing - a value that will not be
    // shown. Before handing that back, the grid gets the row.
    //
    // The second case is the one that matters: a sun-blown 12,000 can come
    // through the cutter as 16600 at weakest 75 - a real table value, and
    // wrong. A weak reading is not a finding; it is a question, and the grid
    // is better placed to answer it, because it judges the whole string
    // against the whole table instead of one bloated glyph at a time.
    const bool weak = value < 0 ||
                      usedWeakest * 100.0 < (cutterRepaired ? MIN_WEAKEST_REPAIRED : MIN_WEAKEST) ||
                      usedMean * 100.0 < (cutterRepaired ? MIN_MEAN_REPAIRED : MIN_MEAN);
    if (weak && candidates && !candidates->empty()) {
        // The grid scores against pool_, and the loop above leaves pool_ on
        // whatever font the LAST row was judged to be - a junk row with a wide
        // gap would have the grid read a Prospector marker against the panel
        // set. The grid gets the chosen row's font, or the scene's.
        if (auto grid = tryGrid(chosen && chosen->row->panelFont)) return grid;
    }

    if (value < 0) {
        // The plain reading handed back for the caller to judge - unless it
        // starts with a zero, which no signature does
        int plain = 0;
        for (size_t i : usedRun) plain = plain * 10 + chosen->best[i];
        if (!usedRun.empty() && chosen->best[usedRun.front()] != 0) value = plain;
    }
    // A value the table lacks is still bound by what every signature is: a
    // multiple of 5, none under 1,500, none over the largest published. An
    // unknown is held to 2,000 at the low end.
    if (unknownValue && value >= 0 && (value % 5 != 0 || value < 2000 || value > MAX_VALID_SIGNATURE)) {
        value = -1;
        unknownValue = false;
    }
    // ...and has to be read better than a table value, not merely as well:
    // the table is what normally vouches for a reading, and here nothing
    // does. Junk rows beside the marker read 41,610, 53,520, 24,860 at
    // weakest 80-89, lead 1-9, pins of 65-76 % that had to slide; real
    // unknowns read like real values do.
    if (unknownValue && value >= 0 && chosen &&
        (usedWeakest * 100.0 < 90.0 || usedMean * 100.0 < 94.0 || usedMargin * 100.0 < 5.0 ||
         chosen->row->pinScore < 0.75 || chosen->row->pinSlid)) {
        value = -1;
        unknownValue = false;
    }

    if (reading) {
        reading->value = value;
        reading->weakest = usedWeakest * 100.0;
        reading->mean = usedMean * 100.0;
        reading->minMargin = usedMargin * 100.0;
        reading->repaired = cutterRepaired;
        reading->unknown = unknownValue;
        reading->pinScore = chosen ? chosen->row->pinScore : (rows.empty() ? 0.0 : rows.front().pinScore);
        reading->pinStrip = chosen ? chosen->row->pinStrip : cv::Mat();
        reading->digitChroma = chosen ? chosen->row->digitChroma : 0.0;
        reading->pinChroma = chosen ? chosen->row->pinChroma : 0.0;
        reading->commaGap = 0.0;
        if (chosen) {
            int widest = 0, tallest = 1;
            const auto& g = chosen->row->glyphs;
            for (size_t i = 0; i < g.size(); i++) {
                tallest = (std::max)(tallest, g[i].box.height);
                if (i > 0) widest = (std::max)(widest, g[i].box.x - g[i - 1].box.br().x);
            }
            reading->commaGap = static_cast<double>(widest) / tallest;
        }
    }
    return value;
}

}  // namespace SCMiner
