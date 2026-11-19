// The marker crop as the reader sees it: its colour channels and the plate
// (analyseScene), a crop too dark to threshold lifted first (liftExposure),
// and the pin's strip in the matcher's views (pinViews). No digit is cut here.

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

// Pixels of the coloured plate (and its glow): clearly saturated, not dark.
// Judged by chroma rather than hue because the plate takes the ship UI colour.
constexpr int PLATE_CHROMA = 35;
constexpr int PLATE_BRIGHTNESS = 60;

// How far a row hint is opened up into the region the thresholds are learnt
// over, in row heights: sideways enough for a digit the locator's row missed
// and the pin, above and below enough for the plate
constexpr double HINT_SIDE = 1.5;
constexpr double HINT_ABOVE = 0.5;
constexpr double HINT_BELOW = 0.5;

// Crops shorter than this are analysed at double size - see analyseScene
constexpr int SMALL_MARKER_ROWS = 30;

// A crop this size or smaller (after any doubling) can BE a marker, so when no
// plate stands out in it the whole crop is taken as the plate
constexpr int MARKER_CROP_MAX_COLS = 520;
constexpr int MARKER_CROP_MAX_ROWS = 180;

}  // namespace

namespace glyph_detail {

double profMs(ProfClock::time_point since) {
    return std::chrono::duration<double, std::milli>(ProfClock::now() - since).count();
}

// The strip as the matcher wants to see it: how colourful it is, and how
// bright, both normalised to the template grid.
// SCMINER_LUMA_ONLY=1: judge everything by brightness alone - no saturation
// view of the pin, no neutral/whiteness/green channel for the digits. A
// measurement switch, to answer whether the "how white is it" criterion
// carries any weight, not a mode for playing.
bool lumaOnly() {
    static const bool on = DEV_ENV("SCMINER_LUMA_ONLY") != nullptr;
    return on;
}

}  // namespace glyph_detail

namespace {

// How far the pin may sit from where the crop put it, in cells of the
// normalised grid. Two is about a fifth of the pin's width - enough for the
// wobble a probe box introduces, far too little to find a pin that is not
// there. It is not free: the best of more alignments is also a higher
// number for noise.
constexpr int PIN_SLIDE = 2;

}  // namespace

namespace glyph_detail {

std::vector<cv::Mat> pinViews(const Scene& scene, const cv::Rect& strip) {
    // SCMINER_PIN_DUMP=<dir> writes the strip the matcher is about to judge,
    // as it comes out of the frame and as each view sees it. Reasoning about
    // a correlation without looking at what went into it wastes more time
    // than the dump costs.
    static const char* const dumpDir = DEV_ENV("SCMINER_PIN_DUMP");
    if (dumpDir && !scene.bgr.empty()) {
        static int shot = 0;
        const std::string stem = std::string(dumpDir) + "/pin" + std::to_string(shot++);
        std::error_code ec;
        std::filesystem::create_directories(dumpDir, ec);
        cv::Mat big;
        cv::resize(scene.bgr(strip), big, cv::Size(), 6.0, 6.0, cv::INTER_NEAREST);
        cv::imwrite(stem + "_bgr.png", big);
        cv::resize(scene.chroma(strip), big, cv::Size(), 6.0, 6.0, cv::INTER_NEAREST);
        cv::imwrite(stem + "_chroma.png", big);
        cv::resize(scene.bright(strip), big, cv::Size(), 6.0, 6.0, cv::INTER_NEAREST);
        cv::imwrite(stem + "_bright.png", big);
        // ...and the whole scene once, with the strip drawn on it, so the
        // question "is it even looking in the right place" is answerable
        cv::Mat marked = scene.bgr.clone();
        cv::rectangle(marked, strip, cv::Scalar(0, 0, 255), 1);
        cv::imwrite(stem + "_where.png", marked);
    }
    std::vector<cv::Mat> views;
    // SCMINER_PIN_SLIDE=0 pins the match back to the single alignment the
    // crop produces, to measure what the sliding is worth.
    static const int slide = DEV_ENV("SCMINER_PIN_SLIDE")
        ? std::atoi(DEV_ENV("SCMINER_PIN_SLIDE")) : PIN_SLIDE;
    const cv::Rect room = grownStrip(strip, scene.chroma.size(), slide);
    const cv::Rect use = room.empty() ? strip : room;
    const int margin = room.empty() ? 0 : slide;
    if (!lumaOnly()) views.push_back(normalisePin(scene.chroma(use), margin));
    if (!scene.bright.empty()) views.push_back(normalisePin(scene.bright(use), margin));
    return views;
}

}  // namespace glyph_detail

namespace {

// Where a well-exposed marker's brightest pixels sit, and how far a dark crop
// may be pulled towards it. Four is enough to bring a Drake instrument panel
// up to the canopy markers this reader was built on, and short of amplifying
// an almost black crop into noise.
// The anchor is the 90th percentile, NOT the brightest pixels: the Golem
// crop's 99th percentile is 247, because the digits themselves are white -
// by that measure it is perfectly exposed. It is everything BELOW them that
// is dark. p90 is 66 there against 191 on the canopy marker that reads, and
// pulling 66 up to 190 is the same factor of three that made the identical
// crop readable by hand.
constexpr double LIFT_ANCHOR = 0.90;
constexpr int LIFT_TARGET = 190;
constexpr double LIFT_MAX_GAIN = 4.0;
// Above this the crop is exposed well enough and nothing is done at all
constexpr int LIFT_SKIP_ABOVE = 170;
// The gain a forced lift applies. The anchor cannot be trusted where a dark
// marker has bright neighbours - the locator's probe box round a Golem
// 10,800 measured p90 240 because of the orange text above the plate, was
// judged a canopy crop and read nothing. When the canopy reading finds no
// row at all, the crop is lifted by the factor that made the panel markers
// readable by hand and read once more as a panel. Only after a failure, so
// it costs nothing on a frame that reads.
constexpr double LIFT_FORCED_GAIN = 3.0;


// Below this plate brightness (as captured) the marker is the Drake's dark
// plate and is read with the panel's digits and pins. SCMINER_PANEL_LUMA
// to try another bar.
static const double PANEL_PLATE_LUMA = DEV_ENV("SCMINER_PANEL_LUMA")
    ? std::atof(DEV_ENV("SCMINER_PANEL_LUMA")) : 120.0;

// Opens up a crop that is too dark for any channel to threshold.
//
// On the Drake Golem the signature is drawn INSIDE the ship's radar screen,
// and there the plate is barely brighter than the screen behind it:
// R=58 G=34 B=10, against R=184 G=148 B=57 for the canopy marker this
// reader was built on. Unlifted, every channel is flat, the threshold lands
// at 0 and the row is thrown away before the pin or the digits are looked
// at; lifted, the same crop gives the plate, the pin at 79 % and four
// digits. What is missing is exposure, not a template.
//
// A percentile rather than the maximum, so one specular pixel cannot set
// the scale for the whole crop.
//
// It is a no-op where it is not wanted: a canopy marker is already bright
// enough to land above LIFT_SKIP_ABOVE, and the crop comes back untouched.
// The fixtures in the self-test are what says so, not this comment.
cv::Mat liftExposure(const cv::Mat& bgr, bool* lifted, bool force = false,
                     double* gainOut = nullptr) {
    if (bgr.empty() || bgr.channels() < 3) return bgr;
    cv::Mat grey;
    cv::cvtColor(bgr, grey, cv::COLOR_BGR2GRAY);

    int hist[256] = {0};
    for (int y = 0; y < grey.rows; y++) {
        const uchar* row = grey.ptr<uchar>(y);
        for (int x = 0; x < grey.cols; x++) hist[row[x]]++;
    }
    const long long total = (long long)grey.rows * grey.cols;
    if (total <= 0) return bgr;

    auto percentile = [&](double fraction) {
        const long long want = (long long)(total * fraction);
        long long seen = 0;
        for (int i = 0; i < 256; i++) {
            seen += hist[i];
            if (seen >= want) return i;
        }
        return 255;
    };
    const int anchor = percentile(LIFT_ANCHOR);
    if (!force && anchor >= LIFT_SKIP_ABOVE) return bgr;   // already exposed
    const double gain = force ? LIFT_FORCED_GAIN : (std::min)(LIFT_MAX_GAIN,
                                   (double)LIFT_TARGET / (std::max)(1, anchor));
    if (!force && gain <= 1.05) return bgr;      // nothing worth doing

    // A plain gain, with no floor taken off first. Subtracting the floor was
    // tried and is worse here: it pulls the plate back down towards the
    // screen it has to stand out from, and the plate is the thing that has
    // to become bright.
    cv::Mat out;
    bgr.convertTo(out, -1, gain, 0.0);
    if (gainOut) *gainOut = gain;
    if (lifted) *lifted = true;
    return out;
}

}  // namespace

namespace glyph_detail {

Scene analyseScene(const cv::Mat& input, bool wholePlate, bool forceLift /* = false */,
                   const cv::Rect* rowHint /* = nullptr */, const Scene* from /* = nullptr */) {
    ReaderClock clock(wholePlate ? "analyseScene (whole)" : "analyseScene");
    Scene scene;
    if (input.empty() || input.rows < 8 || input.cols < 16) return scene;

    // The retry over the same crop: the picture and its channels are the
    // ones the first look made (same lift, same margin, same doubling), so
    // they are taken over and only the plate is decided afresh. Nothing
    // writes into them.
    if (from && !from->bgr.empty() && from->forcedLift == forceLift) {
        scene.bgr = from->bgr;
        scene.lifted = from->lifted;
        scene.gain = from->gain;
        scene.forcedLift = from->forcedLift;
        scene.pad = from->pad;
        scene.scale = from->scale;
        scene.green = from->green;
        scene.white = from->white;
        scene.bright = from->bright;
        scene.chroma = from->chroma;
        scene.whiteness = from->whiteness;
    } else {
    scene.forcedLift = forceLift;
    if (input.channels() == 4) cv::cvtColor(input, scene.bgr, cv::COLOR_BGRA2BGR);
    else if (input.channels() == 1) cv::cvtColor(input, scene.bgr, cv::COLOR_GRAY2BGR);
    else scene.bgr = input;

    // The input may be a VIEW into a bigger image - in the locator it is a
    // candidate cut out of the search area - so everything below works on a
    // copy. Writing back into a shared buffer corrupts the neighbouring
    // candidates and blinds the whole scan. The copy is also what makes the
    // margin below black: copyMakeBorder on a view takes the border from the
    // picture round the view (without the copy, 33 of 413 scan frames read
    // differently).
    scene.bgr = scene.bgr.clone();

    // ...and before any channel is built from it, make sure there is
    // something to build from. A marker on a lit instrument panel is
    // dark on dark; every channel below assumes it is not.
    scene.bgr = liftExposure(scene.bgr, &scene.lifted, forceLift, &scene.gain);

    // Small markers are doubled before anything looks at them. A marker seen
    // at distance is 20 px tall with digits of 8 or 9, and at that size the
    // chromatic fringe the game draws around every stroke is as wide as the
    // stroke itself: no channel separates the digits from their own halo,
    // every threshold learnt on the crop lands inside the fringe, and the
    // row comes out as nothing. Doubling adds no information, but it spreads
    // the fringe over more pixels relative to the stroke, lifts the digits
    // over the absolute size floors, and halves what the plate erosion below
    // takes from a plate that is only 20 px tall. Everything reported back is
    // scaled down again by `scale`.
    //
    // EVERY crop gets a margin, whatever its size, and the margin is BLACK.
    // A glow edge or a compass tick can connect the digits to the border of
    // the picture from anywhere, and the digit stage drops every shape that
    // touches the edge as scene leaking in. On a 108x43 crop reading 16,780
    // with the marker well inside it, seven channels produce no digit without
    // the margin and all five with it.
    //
    // Black, not a replicated rim: a replicated rim continues the plate
    // outward, the plate blob the thresholds are learnt on grows, and a clean
    // 16,960 reads as 16,900 at full confidence - exactly the wrong answer
    // this reader must never give. Black has no chroma and no brightness, so
    // it is never plate and never digit.
    //
    // For diagnosis the behaviour can be forced: SCMINER_PAD=small|none|
    // replicate, SCMINER_UPSCALE=0. Left unset, the defaults below apply.
    const int originalRows = scene.bgr.rows;
    const bool small = originalRows < SMALL_MARKER_ROWS;
    static const char* padMode = DEV_ENV("SCMINER_PAD");
    static const bool noUpscale =
        DEV_ENV("SCMINER_UPSCALE") && std::string(DEV_ENV("SCMINER_UPSCALE")) == "0";
    const bool padSmallOnly = padMode && std::string(padMode) == "small";
    const bool padNone = padMode && std::string(padMode) == "none";
    const bool padReplicate = padMode && std::string(padMode) == "replicate";

    scene.pad = 0;
    if (!padNone && (!padSmallOnly || small)) {
        scene.pad = (std::max)(8, originalRows / 3);
        if (padReplicate) {
            cv::copyMakeBorder(scene.bgr, scene.bgr, scene.pad, scene.pad, scene.pad, scene.pad,
                               cv::BORDER_REPLICATE);
        } else {
            cv::copyMakeBorder(scene.bgr, scene.bgr, scene.pad, scene.pad, scene.pad, scene.pad,
                               cv::BORDER_CONSTANT, cv::Scalar(0, 0, 0));
        }
    }

    scene.scale = 1.0;
    if (small && !noUpscale) {
        cv::resize(scene.bgr, scene.bgr, cv::Size(), 2.0, 2.0, cv::INTER_LINEAR);
        scene.scale = 2.0;
    }

    std::vector<cv::Mat> planes;
    cv::split(scene.bgr, planes);

    scene.green = planes[1];
    scene.white = cv::min(planes[0], cv::min(planes[1], planes[2]));
    scene.bright = cv::max(planes[0], cv::max(planes[1], planes[2]));
    scene.chroma = scene.bright - scene.white;

    // "Whiteness" = 2 * min - max: high only for pixels that are bright AND
    // neutral. The coloured plate scores low, so do the chromatic fringes the
    // game renders around the digits; the digit cores score high.
    // (A scalar pass computing all five at once is slower than these
    // vectorised calls.)
    {
        cv::Mat w16, b16;
        scene.white.convertTo(w16, CV_16S);
        scene.bright.convertTo(b16, CV_16S);
        cv::Mat diff = 2 * w16 - b16;
        diff.convertTo(scene.whiteness, CV_8U);   // negatives saturate to 0
    }
    }   // else: made afresh

    auto wholeCropAsPlate = [&]() {
        if (scene.bgr.cols > MARKER_CROP_MAX_COLS || scene.bgr.rows > MARKER_CROP_MAX_ROWS) return;
        // The crop as it was handed in - the black margin around it is not
        // part of the picture and must not pull the learnt thresholds down
        const int rim = static_cast<int>(std::lround(scene.pad * scene.scale));
        cv::Rect inner(rim, rim, scene.bgr.cols - 2 * rim, scene.bgr.rows - 2 * rim);
        inner &= cv::Rect(0, 0, scene.bgr.cols, scene.bgr.rows);
        if (inner.width < 12 || inner.height < 6) return;
        scene.plate = inner;
        scene.roi = cv::Mat::zeros(scene.bgr.size(), CV_8U);
        scene.roi(inner).setTo(255);
        scene.valid = true;
        scene.wholeCrop = true;
        scene.plateLuma = cv::mean(scene.bright, scene.roi)[0] / scene.gain;
        { cv::Scalar mu, sd; cv::meanStdDev(scene.bright, mu, sd, scene.roi); scene.plateStd = sd[0] / scene.gain; }
        scene.panel = scene.plateLuma < PANEL_PLATE_LUMA;
    };
    // Asked to skip the plate search altogether: the caller's first pass over
    // a plate the colour test DID find produced nothing. At night the plate
    // can be olive over black at brightness 58 and chroma 24 - under both
    // floors - and the only coloured blob left is the yellow pin, which the
    // closing welds to the digits' fringes into a 67x23 "plate" wide enough
    // to pass the shape test and too small to hold the digits. No floor tells
    // that plate from the ground behind it; the crop is marker-sized, so the
    // crop is the plate and the pin and the digit channels decide, exactly as
    // for a plate the sun has bleached.
    if (wholePlate) { wholeCropAsPlate(); return scene; }

    // The caller knows where the digits are: the locator found their row
    // before it cut this crop. Then the region the thresholds are learnt
    // over is that row with the plate around it - not the largest coloured
    // patch in the crop, which on the Drake's dark translucent plate is
    // whatever bright thing stands beside it: an asteroid at the plate's
    // edge, or the panel's own orange readout.
    if (rowHint && rowHint->width > 0 && rowHint->height > 0) {
        const double h = rowHint->height;
        cv::Rect region(static_cast<int>(std::lround(rowHint->x - h * HINT_SIDE)),
                        static_cast<int>(std::lround(rowHint->y - h * HINT_ABOVE)),
                        static_cast<int>(std::lround(rowHint->width + 2.0 * h * HINT_SIDE)),
                        static_cast<int>(std::lround(rowHint->height + h * (HINT_ABOVE + HINT_BELOW))));
        // Into the padded, possibly doubled picture
        region.x = static_cast<int>(std::lround((region.x + scene.pad) * scene.scale));
        region.y = static_cast<int>(std::lround((region.y + scene.pad) * scene.scale));
        region.width = static_cast<int>(std::lround(region.width * scene.scale));
        region.height = static_cast<int>(std::lround(region.height * scene.scale));
        region &= cv::Rect(0, 0, scene.bgr.cols, scene.bgr.rows);
        if (region.width >= 12 && region.height >= 6) {
            scene.plate = region;
            scene.roi = cv::Mat::zeros(scene.bgr.size(), CV_8U);
            scene.roi(region).setTo(255);
            scene.valid = true;
            scene.wholeCrop = false;
            scene.hinted = true;
            scene.plateLuma = cv::mean(scene.bright, scene.roi)[0] / scene.gain;
            { cv::Scalar mu, sd; cv::meanStdDev(scene.bright, mu, sd, scene.roi); scene.plateStd = sd[0] / scene.gain; }
            scene.panel = scene.plateLuma < PANEL_PLATE_LUMA;
            return scene;
        }
    }

    // The plate: the largest coloured blob once the digit holes are bridged
    cv::Mat plateMask(scene.bgr.size(), CV_8U);
    for (int y = 0; y < plateMask.rows; y++) {
        const uchar* c = scene.chroma.ptr<uchar>(y);
        const uchar* b = scene.bright.ptr<uchar>(y);
        uchar* m = plateMask.ptr<uchar>(y);
        for (int x = 0; x < plateMask.cols; x++) m[x] = (c[x] >= PLATE_CHROMA && b[x] >= PLATE_BRIGHTNESS) ? 255 : 0;
    }
    const int closeW = (std::max)(5, scene.bgr.rows / 3);
    const int closeH = (std::max)(3, scene.bgr.rows / 8);
    cv::morphologyEx(plateMask, plateMask, cv::MORPH_CLOSE,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(closeW, closeH)));

    cv::Mat labels, stats, centroids;
    const int count = cv::connectedComponentsWithStats(plateMask, labels, stats, centroids);
    int plateIndex = -1;
    int plateArea = 0;
    for (int i = 1; i < count; i++) {
        const int area = stats.at<int>(i, cv::CC_STAT_AREA);
        if (area > plateArea) {
            plateArea = area;
            plateIndex = i;
        }
    }
    // No coloured plate stands out. A plate bleached by the sun, or washed to
    // grey by the ship's lamp, has no chroma left to be found by - and then
    // nothing downstream can work, not because the digits are unreadable but
    // because the region they have to be found in is empty. Measured: a
    // sun-blown 12,000 produced nothing in any channel for exactly this
    // reason. The crop is small enough to BE a marker (the locator cut it, or
    // a hand did), so the whole of it becomes the plate and the digit
    // channels and the pin decide.
    if (plateIndex < 0) { wholeCropAsPlate(); return scene; }

    scene.plate = cv::Rect(stats.at<int>(plateIndex, cv::CC_STAT_LEFT),
                           stats.at<int>(plateIndex, cv::CC_STAT_TOP),
                           stats.at<int>(plateIndex, cv::CC_STAT_WIDTH),
                           stats.at<int>(plateIndex, cv::CC_STAT_HEIGHT));
    if (scene.plate.width < 12 || scene.plate.height < 6) { wholeCropAsPlate(); return scene; }
    // A plate is WIDE - a row of digits and a pin sit on it. What the chroma
    // mask finds on a distant marker (~10 px digits) is the pin alone: the
    // half-transparent plate behind the digits has washed out below the
    // chroma floor, and the yellow pin is the only coloured blob left. A blob
    // no wider than twice its height is not the plate, so the whole crop
    // takes its place, as for a bleached one.
    if (scene.plate.width < 2 * scene.plate.height) { wholeCropAsPlate(); return scene; }

    // Only the plate itself counts, not its bounding box: the box corners
    // hold whatever bright scene surrounds the marker. Shrinking it by a
    // pixel also drops the outer glow edge.
    scene.roi = (labels == plateIndex);
    cv::erode(scene.roi, scene.roi, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));
    scene.valid = true;
    scene.plateLuma = cv::mean(scene.bright, scene.roi)[0] / scene.gain;
    { cv::Scalar mu, sd; cv::meanStdDev(scene.bright, mu, sd, scene.roi); scene.plateStd = sd[0] / scene.gain; }
    scene.panel = scene.plateLuma < PANEL_PLATE_LUMA;
    return scene;
}

}  // namespace glyph_detail

}  // namespace SCMiner
