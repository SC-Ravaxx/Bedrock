// The self-test of what a look for the 5.0 panel does to spare the processor, each against the plain way of doing it.
// The label column's search by tiles (matchSizes in src/panel/FiveColumn.cpp; TileMatch.cpp, TileSumsAvx.cpp): each
// size's best match on ink made in code - the sizes, bands and column shapes of a look at three heights of the screen -
// against cv::matchTemplate and cv::minMaxLoc, score and place alike; on pictures whose sizes the tiles leave to those
// two; and without the tiles, as on a CPU that has no AVX. The look's own thread: what a look and the finder's net
// deal out to OpenCV's threads, and the ink's half size in pieces against cv::resize. The ink's pictures kept from look
// to look (InkCanvas in src/panel/PanelFive.cpp), and the ink worked out in strips (inkInto) against the whole picture's.
#include "SelfTestSupport.h"

#include "EmbeddedData.h"
#include "PanelFiveModel.h"
#include "ScanPanel.h"

#include "../net/NetAsDnn.h"
#include "../net/NetKernels.h"
#include "../panel/PanelFiveDetail.h"

#include <opencv2/core.hpp>
#include <opencv2/core/parallel/parallel_backend.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace selftest_detail {

namespace {

namespace five = SCMiner::five_detail;

// Whole numbers from a linear congruential generator: the same on every system
class Made {
public:
    explicit Made(std::uint32_t seed) : state_(seed) {}
    int below(int n) {
        state_ = state_ * 1664525u + 1013904223u;
        return static_cast<int>((static_cast<std::uint64_t>(state_) * static_cast<std::uint64_t>(n)) >> 32);
    }

private:
    std::uint32_t state_;
};

// The nine sizes of a label column a look searches at half size on a screen of so many lines (readPanelFive's scales)
std::vector<cv::Mat> nineSizes(const cv::Mat& column, double lines) {
    std::vector<cv::Mat> sizes;
    for (int k = 0; k < 9; k++) {
        const double s = (0.78 + 0.06 * k) * lines / 1440 / 2;
        cv::Mat shape;
        cv::resize(column, shape, cv::Size((int)std::lround(column.cols * s), (int)std::lround(column.rows * s)), 0, 0,
                   s < 1 ? cv::INTER_AREA : cv::INTER_LINEAR);
        sizes.push_back(shape);
    }
    return sizes;
}

// Ink as a look has it at half size, quarters of a brightness: faint ground, bright strokes and, faded, a column
cv::Mat madeInk(const cv::Size& size, const cv::Mat& column, std::uint32_t seed) {
    Made made(seed);
    cv::Mat ink = cv::Mat::zeros(size, CV_32F);
    for (int y = 0; y < ink.rows; y++) {
        for (int x = 0; x < ink.cols; x++) ink.at<float>(y, x) = made.below(3) ? 0.0f : made.below(48) / 4.0f;
    }
    for (int k = size.area() / 2000; k > 0; k--) {
        const cv::Rect stroke(made.below(size.width), made.below(size.height), 1 + made.below(12), 1 + made.below(5));
        ink(stroke & cv::Rect({0, 0}, size)).setTo((80 + made.below(840)) / 4.0f);
    }
    if (column.cols < size.width && column.rows < size.height) {
        const cv::Rect at(made.below(size.width - column.cols), made.below(size.height - column.rows), column.cols, column.rows);
        ink(at) += 0.4 * column;
    }
    return ink;
}

// How many of the shapes the tiles told, where matchSizes finds each one's best match where cv::matchTemplate and
// cv::minMaxLoc do, at the same score, and leaves those not smaller than the ink alone; -1 where it does not
int toldAsOpenCv(const cv::Mat& ink, const std::vector<cv::Mat>& shapes, bool tiles) {
    std::vector<double> scores;
    std::vector<cv::Point> at;
    std::vector<char> taken;
    const int told = five::matchSizes(ink, shapes, scores, at, taken, tiles);
    if (scores.size() != shapes.size() || at.size() != shapes.size() || taken.size() != shapes.size()) return -1;
    for (size_t i = 0; i < shapes.size(); i++) {
        if (shapes[i].cols >= ink.cols || shapes[i].rows >= ink.rows) {
            if (taken[i]) return -1;
            continue;
        }
        cv::Mat matches;
        double score = 0;
        cv::Point place;
        cv::matchTemplate(ink, shapes[i], matches, cv::TM_CCOEFF_NORMED);
        cv::minMaxLoc(matches, nullptr, &score, nullptr, &place);
        if (!taken[i] || scores[i] != score || at[i] != place) return -1;
    }
    return told;
}

void checkLabelColumnTiles(bool& allPassed) {
    const bool avx = SCMiner::net::cpuHasAvx();
    const std::string noAvx = avx ? "" : " (no AVX on this CPU: cv::matchTemplate itself)";
    // the parts of a frame a look searches, at half size: the band beside the reticle, the turret's, the last place's room
    struct Part {
        cv::Size size;
        double lines;
    };
    const Part parts[] = {{{756, 612}, 1440}, {{216, 216}, 1440}, {{127, 113}, 1440}, {{567, 459}, 1080}, {{1134, 918}, 2160}};
    const cv::Mat columns[] = {five::firstLabels().shape, five::otherLabels().shape};
    int sizes = 0, told = 0, plain = 0;
    std::uint32_t seed = 24;
    for (const Part& part : parts) {
        const std::vector<cv::Mat> shapes = nineSizes(columns[seed % 2], part.lines);
        const cv::Mat ink = madeInk(part.size, shapes[seed % 9], seed);
        sizes += static_cast<int>(shapes.size());
        told += toldAsOpenCv(ink, shapes, avx);
        plain += std::abs(toldAsOpenCv(ink, shapes, false));
        seed++;
    }
    allPassed &= check(told == (avx ? sizes : 0),
                       "the label column's " + std::to_string(sizes) + " sizes in five parts of a screen: the tiles find "
                       "each one's best match where cv::matchTemplate does, at the same score" + noAvx);

    // the same stripes everywhere match alike in thousands of places; a shape past half a tile, one of one brightness and
    // one wider than the ink
    const std::vector<cv::Mat> nine = nineSizes(columns[0], 1440);
    const std::vector<cv::Mat> odd = {nine[4], nineSizes(columns[0], 4320).back(), cv::Mat(20, 30, CV_32F, cv::Scalar(7)),
                                      madeInk({400, 20}, nine[4], 3)};
    cv::Mat stripes(300, 400, CV_32F);
    for (int x = 0; x < stripes.cols; x++) stripes.col(x).setTo(x % 8 < 3 ? 60 : 0);
    const cv::Mat ground = madeInk({300, 240}, nine[4], 7);
    allPassed &= check(toldAsOpenCv(stripes, odd, avx) == 0 && toldAsOpenCv(ground, odd, avx) == (avx ? 1 : 0),
                       "...and the sizes the tiles cannot tell are cv::matchTemplate's own" + noAvx);

    // a match of 1 in two places: the first of them; nothing but black: 0 at the first place
    cv::Mat twice = cv::Mat::zeros(240, 320, CV_32F);
    for (const cv::Point& p : {cv::Point(200, 40), cv::Point(30, 150)}) nine[4].copyTo(twice(cv::Rect(p, nine[4].size())));
    const int all = avx ? static_cast<int>(nine.size()) : 0;
    allPassed &= check(toldAsOpenCv(twice, nine, avx) == all && toldAsOpenCv(cv::Mat::zeros(240, 320, CV_32F), nine, avx) == all,
                       "...the first place of two that match alike, and a black picture" + noAvx);
    allPassed &= check(plain == 0 && toldAsOpenCv(stripes, odd, false) == 0 && toldAsOpenCv(ground, odd, false) == 0,
                       "...and with no AVX every size is cv::matchTemplate's");
}

// The loops OpenCV would deal out to four threads while this lives, counted; each runs here, on the caller's thread
class LoopsDealt {
public:
    LoopsDealt() : before_(cv::getNumThreads()), counting_(std::make_shared<Counting>()) {
        cv::setNumThreads(THREADS);
        cv::parallel::setParallelForBackend(counting_, false);
    }
    ~LoopsDealt() {
        cv::parallel::setParallelForBackend(std::shared_ptr<cv::parallel::ParallelForAPI>(), false);
        cv::setNumThreads(before_);
    }
    LoopsDealt(const LoopsDealt&) = delete;
    LoopsDealt& operator=(const LoopsDealt&) = delete;
    int count() const { return counting_->loops; }

private:
    static constexpr int THREADS = 4;
    struct Counting final : cv::parallel::ParallelForAPI {
        int loops = 0;
        void parallel_for(int tasks, FN_parallel_for_body_cb_t body, void* data) override {
            loops++;
            body(0, tasks, data);
        }
        int getThreadNum() const override { return 0; }
        int getNumThreads() const override { return THREADS; }
        int setNumThreads(int) override { return THREADS; }
        const char* getName() const override { return "counting"; }
    };
    int before_;
    std::shared_ptr<Counting> counting_;
};

bool sameFloats(const cv::Mat& a, const cv::Mat& b) {
    bool same = a.size() == b.size() && a.type() == CV_32F && b.type() == CV_32F;
    for (int y = 0; same && y < a.rows; y++) same = std::memcmp(a.ptr(y), b.ptr(y), a.cols * sizeof(float)) == 0;
    return same;
}

// The half size of ink of many sides, some of them odd, against cv::resize over the whole of it
void checkHalfSize(bool& allPassed) {
    bool same = true;
    std::uint32_t seed = 60;
    for (const cv::Size& size : {cv::Size(1512, 1224), cv::Size(1513, 1225), cv::Size(1511, 1227), cv::Size(1134, 918),
                                 cv::Size(2268, 1835), cv::Size(431, 433), cv::Size(61, 60)}) {
        cv::Mat ink = madeInk(size, cv::Mat::zeros(1, 1, CV_32F), seed++), whole;
        ink += 0.1f;   // (so that a sum's order would show)
        cv::resize(ink, whole, cv::Size(), 0.5, 0.5, cv::INTER_AREA);
        same = same && sameFloats(five::halfSize(ink), whole);
    }
    allPassed &= check(same, "a look's ink at half size, made in pieces, is cv::resize's of the whole, odd sides and all");
}

// A look at a screen with no panel, the finder's look at it, and the finder's net with a thread count and without
void checkLookOnItsThread(bool& allPassed) {
    const bool avx = SCMiner::net::cpuHasAvx(), ready = SCMiner::fiveModelReady();
    cv::Mat grey, screen;
    madeInk({2560, 1440}, cv::Mat::zeros(1, 1, CV_32F), 90).convertTo(grey, CV_8U);
    cv::cvtColor(grey, screen, cv::COLOR_GRAY2BGR);
    int look = 0, finder = 0, alone = 0, dealt = 0;
    {
        const LoopsDealt loops;
        SCMiner::ScanPanel none;
        SCMiner::readPanelFive(screen, none, nullptr);
        look = loops.count();
        SCMiner::FiveModelFind found;
        SCMiner::fiveModelFind(screen, found);
        finder = loops.count() - look;
    }
    // (the finder's picture is cv::resize's, in two pieces)
    allPassed &= check(ready && (avx ? look == 0 : look > 0) && finder <= 1,
                       "a look with no panel keeps to its own thread, but for the finder's picture" +
                           std::string(avx ? "" : " and, on this CPU without AVX, the column's sizes") + " (got " +
                           std::to_string(look) + " loops dealt out, the finder " + std::to_string(finder) + ")");
    const unsigned char* bytes = nullptr;
    size_t size = 0;
    cv::Mat one, all;
    if (SCMiner::embeddedResource("PANEL_FINDER_MODEL", &bytes, &size)) {
        SCMiner::net::as_dnn::Net finder = SCMiner::net::as_dnn::readNetFromONNX(reinterpret_cast<const char*>(bytes), size);
        cv::Mat band(320, 384, CV_8UC3);
        Made made(5);
        for (int k = 0; k < (int)band.total() * 3; k++) band.data[k] = (unsigned char)made.below(256);
        finder.setInput(SCMiner::net::as_dnn::blobFromImage(band));
        const LoopsDealt loops;
        one = finder.forward(1).clone();
        alone = loops.count();
        all = finder.forward().clone();
        dealt = loops.count() - alone;
    }
    const bool same = !one.empty() && one.total() == all.total() && one.isContinuous() && all.isContinuous() &&
                      std::memcmp(one.data, all.data, one.total() * sizeof(float)) == 0;
    allPassed &= check(same && alone == 0 && dealt > 0,
                       "the finder's net on one thread deals no loop out and answers with the same bits (got " +
                           std::to_string(alone) + " loops, " + std::to_string(dealt) + " with no thread count)");
}

// A look's ink picture, written in one part after another: black outside the last one, in the memory of the first; and
// black all over in another size
void checkInkCanvas(bool& allPassed) {
    five::InkCanvas canvas;
    const cv::Size size(640, 360), other(320, 200);
    const cv::Rect first(20, 30, 200, 100), second(150, 90, 300, 200), third(500, 10, 40, 40);
    const float* memory = nullptr;
    bool black = true, kept = true;
    float ink = 1;
    for (const std::vector<cv::Rect>& parts : std::vector<std::vector<cv::Rect>>{{first, third}, {second}, {second}, {first, third}, {}}) {
        cv::Mat picture = canvas.blackBut(size, parts), expected = cv::Mat::zeros(size, CV_32F);
        for (const cv::Rect& part : parts) {
            picture(part).setTo(ink);
            expected(part).setTo(ink++);
        }
        black = black && sameFloats(picture, expected);
        kept = kept && (!memory || picture.ptr<float>() == memory);
        memory = picture.ptr<float>();
    }
    canvas.blackBut(size, {second})(second).setTo(ink);
    const bool anew = sameFloats(canvas.blackBut(other, {}), cv::Mat::zeros(other, CV_32F)) &&
                      sameFloats(canvas.blackBut(size, {}), cv::Mat::zeros(size, CV_32F));
    allPassed &= check(black && kept && anew,
                       "a look's ink picture is black outside the parts the look wrote, whatever the looks before wrote, in "
                       "the same memory" + std::string(black ? "" : " (got ink left over)") + (kept ? "" : " (got new memory)"));
}

// The ink as it was worked out before the strips: every step over the whole picture
cv::Mat inkOfTheWhole(const cv::Mat& bgr, double s) {
    std::vector<cv::Mat> planes;
    cv::split(bgr, planes);
    const cv::Mat high = cv::max(cv::max(planes[0], planes[1]), planes[2]);
    const int k = (std::max)(9, (int)std::lround(15 * s) | 1);
    cv::Mat ground, ink, floats;
    cv::morphologyEx(high, ground, cv::MORPH_OPEN, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(k, k)));
    cv::subtract(high, ground, ink);
    ink.convertTo(floats, CV_32F);
    return floats;
}

void checkInkInStrips(bool& allPassed) {
    bool same = true;
    Made made(7);
    for (const cv::Size& size : {cv::Size(1512, 1224), cv::Size(431, 433), cv::Size(300, 32), cv::Size(97, 65), cv::Size(64, 7)}) {
        cv::Mat bgr(size, CV_8UC3);
        for (int y = 0; y < bgr.rows; y++) {
            for (int x = 0; x < 3 * bgr.cols; x++) bgr.ptr(y)[x] = (unsigned char)(made.below(16) ? made.below(60) : made.below(256));
        }
        for (const double lines : {720.0, 1440.0, 2160.0}) {
            cv::Mat canvas(size.height + 9, size.width + 11, CV_32F, cv::Scalar(-1));
            const cv::Rect part({5, 4}, size);
            five::inkInto(bgr, lines / 1440, canvas(part));
            const cv::Mat whole = inkOfTheWhole(bgr, lines / 1440);
            same = same && sameFloats(canvas(part), whole) && sameFloats(five::inkOf(bgr, lines / 1440), whole);
        }
    }
    allPassed &= check(same, "a look's ink worked out a strip of rows at a time is the whole picture's");
}

}  // namespace

void checkLookCost(bool& allPassed) {
    checkLabelColumnTiles(allPassed);
    checkHalfSize(allPassed);
    checkLookOnItsThread(allPassed);
    checkInkCanvas(allPassed);
    checkInkInStrips(allPassed);
}

}  // namespace selftest_detail
