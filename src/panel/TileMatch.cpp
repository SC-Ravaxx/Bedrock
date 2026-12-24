// The sizes of a label column's shape matched in one picture (matchSizes in FiveColumn.cpp), each as cv::matchTemplate
// (TM_CCOEFF_NORMED) and cv::minMaxLoc find it. cv::matchTemplate transforms the picture anew for every size: the nine
// sizes over the band beside the reticle were 72 % of a look with no panel on the screen (93 frames of 5120x1440, 24
// December 2026). Here the picture is transformed once (TileSums.h), in single precision, and its sums only say which
// places can hold the best match, a dozen a size as a rule. Those places' matches are worked out one by one as
// cv::matchTemplate makes them, and the best is the one it finds, bit for bit - but for a sum that lies so close to the
// middle of two floats that its own transform, in double precision, rounds it to the other one.

#include "PanelFiveDetail.h"
#include "TileSums.h"

#include <opencv2/core/utility.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <vector>

namespace SCMiner {

namespace {

// By how much a window's sum may be off, as a share of |picture| |shape|: it was by 1.6e-7 at most where the best
// matches of the bank's 8,871 looks stood (236,079 sizes, 24 December 2026). Off by more, the tiles are not believed
constexpr double SUM_ERROR = 1e-6;
// The places of a size worked out one by one: this many take what cv::matchTemplate does, some 10 ms, and it is asked
constexpr int PLACES_MOST = 4000;
// The largest shape the tiles take, half a tile: each then gives the sums of half its rows and columns at least. The
// game's column is that wide on a screen of 2,900 lines
constexpr int SHAPE_MOST = tile_sums::TILE / 2;

// A place that can hold the best match
struct Place {
    int x, y;
    double most;     // the shape's sum with its window, less the means' part: at most
    double spread;   // the window's squares less its mean's
};

// What a thread's searches work in, kept from one to the next: new memory of this size, 10 MB for the band beside the
// reticle at 1440 lines, costs the first touch of its pages every time
struct Memory {
    std::vector<tile_sums::TilePair> tiles;                            // the picture's frequencies
    std::vector<tile_sums::TilePair> shape = std::vector<tile_sums::TilePair>(1);   // ...and those of the shape in hand
    std::vector<tile_sums::Workspace> work = std::vector<tile_sums::Workspace>(1);
    std::vector<float> windows;          // the shape's sum with each window
    std::vector<double> sums, squares;   // the picture's running ones
    std::vector<Place> places;
};

Memory& memory() {
    thread_local Memory of;
    return of;
}

template <typename T>
cv::Mat keptMat(std::vector<T>& kept, int rows, int cols) {
    if (kept.size() < (size_t)rows * cols) kept.resize((size_t)rows * cols);
    return cv::Mat(rows, cols, cv::DataType<T>::type, kept.data());
}

const tile_sums::Turns& turns() {
    static const tile_sums::Turns made = [] {
        tile_sums::Turns t{};
        for (int pass = 0, n = tile_sums::TILE; pass < tile_sums::PASSES; pass++, n /= 4) {
            for (int j = 0; j < n / 4; j++) {
                for (int m = 1; m <= 3; m++) {
                    t.cosine[pass][j][m - 1] = (float)std::cos(2 * CV_PI * j * m / n);
                    t.sine[pass][j][m - 1] = (float)std::sin(2 * CV_PI * j * m / n);
                }
            }
        }
        return t;
    }();
    return made;
}

tile_sums::Numbers numbersOf(const cv::Mat& m) {
    return {m.ptr<float>(), (long long)m.step1(), m.cols, m.rows};
}

bool fits(const cv::Mat& shape, const cv::Mat& picture) {
    return !shape.empty() && shape.cols < picture.cols && shape.rows < picture.rows && shape.cols <= SHAPE_MOST &&
           shape.rows <= SHAPE_MOST;
}

// The tiles over a picture: so far apart that every window of a shape up to `most` lies whole in one of them
struct Tiling {
    cv::Size step;
    cv::Point last;
    std::vector<tile_sums::Corner> corners;   // two to a pair; an odd one's second lies past the picture

    Tiling(const cv::Size& picture, const cv::Size& most)
        : step(tile_sums::TILE - most.width + 1, tile_sums::TILE - most.height + 1),
          last((picture.width - most.width) / step.width * step.width,
               (picture.height - most.height) / step.height * step.height) {
        for (int y = 0; y <= last.y; y += step.height) {
            for (int x = 0; x <= last.x; x += step.width) corners.push_back({x, y});
        }
        if (corners.size() % 2) corners.push_back({picture.width, picture.height});
    }

    // Which of a shape's places, `all` of them, the tile at a corner gives: those up to the next tile's
    tile_sums::Answers answersOf(const tile_sums::Corner& at, const cv::Size& all) const {
        if (at.x >= all.width || at.y >= all.height) return {at, 0, 0};
        return {at, at.x == last.x ? all.width - at.x : step.width, at.y == last.y ? all.height - at.y : step.height};
    }
};

// A picture ready for a search: its tiles' frequencies and its running sums
struct Searched {
    const cv::Mat& picture;
    const Tiling& tiling;
    const std::vector<tile_sums::TilePair>& tiles;
    cv::Mat sums, squares;
    double length;   // |picture|
};

// A shape's numbers as cv::matchTemplate has them
struct ShapeNumbers {
    double mean, perPixel;
    double norm;     // of the shape less its mean; 0 for one of one brightness
    double length;   // |shape|
};

ShapeNumbers shapeNumbersOf(const cv::Mat& shape) {
    cv::Scalar mean, deviation;
    cv::meanStdDev(shape, mean, deviation);
    const double perPixel = 1. / ((double)shape.rows * shape.cols), variance = deviation[0] * deviation[0];
    return {mean[0], perPixel, variance < DBL_EPSILON ? 0 : std::sqrt(variance) / std::sqrt(perPixel),
            cv::norm(shape, cv::NORM_L2)};
}

// A window's sum off running sums
double windowOf(const cv::Mat& running, const cv::Point& at, const cv::Size& window) {
    const double* above = running.ptr<double>(at.y) + at.x;
    const double* under = running.ptr<double>(at.y + window.height) + at.x;
    return above[0] - above[window.width] - under[0] + under[window.width];
}

// Whether a window is of one brightness (TileSums.h)
bool isFlat(double spread, double squares) {
    return (std::max)(spread, 0.0) <= (std::min)(tile_sums::FLAT_SPREAD, tile_sums::FLAT_SHARE * squares);
}

// The sum of a shape's numbers times the picture's under it
double sumAt(const cv::Mat& picture, const cv::Mat& shape, const cv::Point& at) {
    double sum = 0;
    for (int y = 0; y < shape.rows; y++) {
        const float* a = picture.ptr<float>(at.y + y) + at.x;
        const float* b = shape.ptr<float>(y);
        double row = 0;
        for (int x = 0; x < shape.cols; x++) row += (double)a[x] * b[x];
        sum += row;
    }
    return sum;
}

// A place's match out of that sum, step by step as cv::matchTemplate makes it (common_matchTemplate)
float matchOf(double sum, const Searched& in, const cv::Point& at, const cv::Size& window, const ShapeNumbers& shape) {
    const double inside = windowOf(in.sums, at, window), squares = windowOf(in.squares, at, window);
    const double spread = squares - inside * inside * shape.perPixel;
    double match = (float)sum;
    match -= inside * shape.mean;
    const double whole = isFlat(spread, squares) ? 0 : std::sqrt(spread) * shape.norm;
    if (std::fabs(match) < whole) match /= whole;
    else if (std::fabs(match) < whole * 1.125) match = match > 0 ? 1 : -1;
    else match = 0;
    return (float)match;
}

// The places that can hold a shape's best match, in cv::minMaxLoc's order: those whose sum, off by `error` at most, the
// highest match there is for sure does not rule out. False where they are too many, or no match is for sure above 0
bool placesOfBest(const cv::Mat& windows, const Searched& in, const cv::Size& window, const ShapeNumbers& shape,
                  double error, std::vector<Place>& places) {
    places.clear();
    double least = 0;   // the square of that highest match, times the shape's norm squared
    const auto ruledOut = [&least](const Place& p) { return p.most * p.most < least * p.spread; };
    const tile_sums::MatchBound bound{shape.mean, shape.perPixel, error};
    for (int y = 0; y < windows.rows; y++) {
        const float* sums = windows.ptr<float>(y);
        const auto look = [&](int x) {
            const double inside = windowOf(in.sums, {x, y}, window), squares = windowOf(in.squares, {x, y}, window);
            const Place p{x, y, sums[x] - inside * shape.mean + error, squares - inside * inside * shape.perPixel};
            if (p.most <= 0 || ruledOut(p) || isFlat(p.spread, squares)) return;
            places.push_back(p);
            // (a match is 1 at most)
            const double sure = p.most - 2 * error;
            if (sure > 0) least = (std::max)(least, (std::min)(sure * sure / p.spread, shape.norm * shape.norm));
        };
        const tile_sums::PlaceRow row{sums, in.sums.ptr<double>(y), in.sums.ptr<double>(y + window.height),
                                      in.squares.ptr<double>(y), in.squares.ptr<double>(y + window.height), windows.cols,
                                      window.width};
        for (int x = 0; x < windows.cols; x += 4) {
            int which = 0;
            x = tile_sums::nextPlaces(row, bound, least, x, which);
            for (int k = 0; k < 4 && x + k < windows.cols; k++) {
                if (!which || (which >> k & 1)) look(x + k);   // (none: the row's last ones, fewer than four)
            }
        }
        if (places.size() > 4 * (size_t)PLACES_MOST) std::erase_if(places, ruledOut);
        if (places.size() > 4 * (size_t)PLACES_MOST) return false;
    }
    std::erase_if(places, ruledOut);
    return least > 0 && places.size() <= (size_t)PLACES_MOST;
}

// A shape's best match; not found where the tiles cannot tell it
TileMatch bestMatch(const Searched& in, const cv::Mat& shape) {
    if (in.length == 0) return {true, 0, {0, 0}};   // a black picture: every match is 0
    const ShapeNumbers numbers = shapeNumbersOf(shape);
    if (numbers.norm == 0) return {};
    const cv::Size all(in.picture.cols - shape.cols + 1, in.picture.rows - shape.rows + 1);
    Memory& mine = memory();
    cv::Mat windows = keptMat(mine.windows, all.height, all.width);
    // (a transform there and back makes every number 256^2 as large)
    tile_sums::toFrequencies(turns(), numbersOf(shape), {0, 0}, {shape.cols, shape.rows},
                             1.0f / (tile_sums::TILE * tile_sums::TILE), mine.work[0], mine.shape[0]);
    const std::vector<tile_sums::Corner>& corners = in.tiling.corners;
    for (size_t k = 0; k < corners.size(); k += 2) {
        tile_sums::windowSums(turns(), in.tiles[k / 2], mine.shape[0], in.tiling.answersOf(corners[k], all),
                              in.tiling.answersOf(corners[k + 1], all), mine.work[0], windows.ptr<float>(), all.width);
    }
    const double error = SUM_ERROR * in.length * numbers.length;
    if (!placesOfBest(windows, in, shape.size(), numbers, error, mine.places)) return {};
    TileMatch best;
    for (const Place& p : mine.places) {
        const cv::Point at(p.x, p.y);
        const double sum = sumAt(in.picture, shape, at);
        if (std::fabs(sum - windows.at<float>(at)) > error) return {};
        const float match = matchOf(sum, in, at, shape.size(), numbers);
        if (match > best.score) best = {true, match, at};
    }
    return best;
}

}  // namespace

namespace five_detail {

std::vector<TileMatch> matchByTiles(const cv::Mat& picture, const std::vector<cv::Mat>& shapes) {
    std::vector<TileMatch> found(shapes.size());
    cv::Size most;
    for (const cv::Mat& shape : shapes) {
        if (fits(shape, picture)) most = {(std::max)(most.width, shape.cols), (std::max)(most.height, shape.rows)};
    }
    if (most.empty()) return found;
    const Tiling tiling(picture.size(), most);
    const std::vector<tile_sums::Corner>& corners = tiling.corners;
    Memory& mine = memory();
    if (mine.tiles.size() < corners.size() / 2) mine.tiles.resize(corners.size() / 2);
    for (size_t k = 0; k < corners.size(); k += 2) {
        tile_sums::toFrequencies(turns(), numbersOf(picture), corners[k], corners[k + 1], 1.0f, mine.work[0],
                                 mine.tiles[k / 2]);
    }
    Searched in{picture, tiling, mine.tiles, keptMat(mine.sums, picture.rows + 1, picture.cols + 1),
                keptMat(mine.squares, picture.rows + 1, picture.cols + 1), 0};
    cv::integral(picture, in.sums, in.squares, CV_64F);
    in.length = std::sqrt(in.squares.at<double>(picture.rows, picture.cols));
    cv::parallel_for_(cv::Range(0, (int)shapes.size()), [&](const cv::Range& range) {
        for (int i = range.start; i < range.end; i++) {
            if (fits(shapes[(size_t)i], picture)) found[(size_t)i] = bestMatch(in, shapes[(size_t)i]);
        }
    }, (double)shapes.size());
    return found;
}

}  // namespace five_detail

}  // namespace SCMiner
