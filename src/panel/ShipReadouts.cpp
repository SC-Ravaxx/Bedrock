// The ship's own emission readouts are no signature (ShipReadouts.h).
#include "ShipReadouts.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <opencv2/imgproc.hpp>

namespace SCMiner {

namespace {

// numpy's percentile (linear between the two nearest ranks)
double percentile(std::vector<double> values, double q) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const double at = q / 100.0 * static_cast<double>(values.size() - 1);
    const size_t below = static_cast<size_t>(std::floor(at));
    const size_t above = (std::min)(below + 1, values.size() - 1);
    return values[below] + (values[above] - values[below]) * (at - static_cast<double>(below));
}

double median(std::vector<double> values) {
    std::sort(values.begin(), values.end());
    const size_t n = values.size();
    return n % 2 ? values[n / 2] : (values[n / 2 - 1] + values[n / 2]) / 2.0;
}

struct Piece {
    int x0 = 0, x1 = 0;    // first and last column, region pixels
    int top = 0;           // first row
    double colour = 0.0;   // the mean of its pixels' greatest less least channel
    bool figure = false;   // of the row's figure height and colour, on a line through the row's foot
    double slope = 0.0;    // rise of that line per column
};

// Neighbour rows: the figure pieces of one side in the order they leave the
// box, each joining the first group whose last piece is under 0.9 box heights
// away and whose first piece's line has its slope (within 0.06); true when a
// group is a row (two or more pieces, READOUT_SPAN long) starting `nearest` to
// `farthest` box heights from the box
bool rowBeside(const std::vector<const Piece*>& side, bool rightward, double h, double edge, double nearest,
               double farthest) {
    std::vector<std::vector<const Piece*>> runs;
    for (const Piece* p : side) {
        bool joined = false;
        for (auto& run : runs) {
            const Piece* last = run.back();
            const int gap = rightward ? p->x0 - last->x1 - 1 : last->x0 - p->x1 - 1;
            if (gap <= 0.9 * h && std::abs(p->slope - run.front()->slope) <= 0.06) {
                run.push_back(p);
                joined = true;
                break;
            }
        }
        if (!joined) runs.push_back({p});
    }
    for (const auto& run : runs) {
        const double gap = rightward ? (run.front()->x0 - edge) / h : (edge - 1 - run.front()->x1) / h;
        const double span =
            rightward ? (run.back()->x1 - run.front()->x0 + 1) / h : (run.front()->x1 - run.back()->x0 + 1) / h;
        if (run.size() >= 2 && span >= READOUT_SPAN && gap >= nearest && gap <= farthest) return true;
    }
    return false;
}

}  // namespace

bool amongShipReadouts(const cv::Mat& picture, const cv::Rect& digits) {
    if (picture.empty() || picture.type() != CV_8UC3 || digits.width < 4 || digits.height < 6) return false;
    const double h = digits.height, w = digits.width;
    constexpr double REACH = 10.0;   // box heights looked at on either side
    const int k = (std::max)(3, static_cast<int>(std::lround(0.5 * h)) | 1);
    const int lift = static_cast<int>(READOUT_TILT * REACH * h) + 1;
    const int X0 = (std::max)(0, static_cast<int>(digits.x - REACH * h) - k);
    const int X1 = (std::min)(picture.cols, static_cast<int>(digits.x + w + REACH * h) + k);
    const int Y0 = (std::max)(0, static_cast<int>(digits.y + h - 1.6 * h) - k - lift);
    const int Y1 = (std::min)(picture.rows, static_cast<int>(digits.y + h + 0.6 * h) + k + lift);
    if (X1 - X0 < 2 || Y1 - Y0 < 2) return false;
    const cv::Rect region(X0, Y0, X1 - X0, Y1 - Y0);
    std::vector<cv::Mat> planes;
    cv::split(picture(region), planes);
    cv::Mat white, top;
    cv::min(planes[0], planes[1], white);
    cv::min(white, planes[2], white);
    cv::morphologyEx(white, top, cv::MORPH_TOPHAT, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(k, k)));
    // the box in region pixels
    const int dx0 = digits.x - X0, dx1 = digits.x + digits.width - X0;
    const int dy0 = digits.y - Y0, dy1 = digits.y + digits.height - Y0;
    std::vector<double> inside;
    for (int r = (std::max)(0, dy0); r < (std::min)(top.rows, dy1); ++r) {
        for (int c = (std::max)(0, dx0); c < (std::min)(top.cols, dx1); ++c) inside.push_back(top.at<uchar>(r, c));
    }
    if (inside.empty()) return false;
    const double t = (std::max)(12.0, 0.5 * percentile(inside, 95.0));
    const cv::Mat ink = top >= static_cast<int>(std::ceil(t));   // the top-hat is whole numbers
    // the row's foot: the lowest ink of each column of the box
    std::vector<double> feet;
    const int yLo = (std::max)(0, static_cast<int>(dy0 - 0.2 * h));
    const int yHi = (std::min)(top.rows, static_cast<int>(dy1 + 0.3 * h) + 1);
    for (int c = (std::max)(0, dx0); c < (std::min)(top.cols, dx1); ++c) {
        for (int r = yHi - 1; r >= yLo; --r) {
            if (ink.at<uchar>(r, c)) {
                feet.push_back(r + 1);
                break;
            }
        }
    }
    if (feet.size() < 4) return false;
    const double foot0 = percentile(feet, 70.0);
    const double xc = (dx0 + dx1) / 2.0;
    // the band a tilted row can reach: from 1.6 box heights over the foot to 0.6 under it, widening sideways
    cv::Mat band = cv::Mat::zeros(ink.size(), CV_8U);
    for (int c = 0; c < ink.cols; ++c) {
        const double reach = READOUT_TILT * (std::max)(0.0, std::abs(c - xc) - w / 2.0);
        for (int r = 0; r < ink.rows; ++r) {
            if (ink.at<uchar>(r, c) && r >= foot0 - 1.6 * h - reach && r < foot0 + 0.6 * h + reach) {
                band.at<uchar>(r, c) = 1;
            }
        }
    }
    cv::Mat labels, stats, centroids;
    const int n = cv::connectedComponentsWithStats(band, labels, stats, centroids, 8, CV_32S);
    // each piece's colourfulness: the mean of its pixels' greatest less least channel
    cv::Mat most, chroma;
    cv::max(planes[0], planes[1], most);
    cv::max(most, planes[2], most);
    cv::subtract(most, white, chroma);
    std::vector<double> colour(n > 0 ? n : 0, 0.0);
    for (int r = 0; r < labels.rows; ++r) {
        for (int c = 0; c < labels.cols; ++c) {
            const int l = labels.at<int>(r, c);
            if (l > 0) colour[l] += chroma.at<uchar>(r, c);
        }
    }
    std::vector<Piece> pieces(n > 0 ? n - 1 : 0);
    std::vector<int> bottom(pieces.size()), area(pieces.size());
    for (int i = 1; i < n; ++i) {
        Piece& p = pieces[i - 1];
        p.x0 = stats.at<int>(i, cv::CC_STAT_LEFT);
        p.x1 = p.x0 + stats.at<int>(i, cv::CC_STAT_WIDTH) - 1;
        p.top = stats.at<int>(i, cv::CC_STAT_TOP);
        bottom[i - 1] = p.top + stats.at<int>(i, cv::CC_STAT_HEIGHT);   // one below its last row
        area[i - 1] = stats.at<int>(i, cv::CC_STAT_AREA);
        p.colour = colour[i] / (std::max)(1, area[i - 1]);
    }
    // the row's own figures: the pieces inside the box, half a box high or more, standing on the foot; their
    // height from their tops (a comma never reaches the top) down to the foot, their colour weighed by area
    std::vector<double> tops;
    double inkArea = 0.0, inkColour = 0.0;
    for (size_t i = 0; i < pieces.size(); ++i) {
        const Piece& p = pieces[i];
        if (p.x0 >= dx0 - 1 && p.x1 <= dx1 && bottom[i] - p.top >= 0.5 * h && p.top >= foot0 - 1.5 * h) {
            tops.push_back(p.top);
            inkArea += area[i];
            inkColour += p.colour * area[i];
        }
    }
    const double tall = tops.empty() ? 0.8 * h : foot0 - median(tops);
    const double colour0 = inkArea > 0 ? inkColour / inkArea : 0.0;
    std::vector<const Piece*> right, left;
    for (size_t i = 0; i < pieces.size(); ++i) {
        Piece& p = pieces[i];
        const double centre = (p.x0 + p.x1) / 2.0;
        const double away = (std::max)(0.0, std::abs(centre - xc) - w / 2.0);
        const double level = p.top + tall;   // its foot, were it a figure of the row's height
        p.slope = std::abs(centre - xc) > 1e-6 ? (level - foot0) / (centre - xc) : 0.0;
        const bool onLine = std::abs(level - foot0) <= 0.3 * h + READOUT_TILT * away;
        // down to that foot, a comma's tail under it
        const bool reaches = bottom[i] - level >= -READOUT_TALL * tall && bottom[i] - level <= 2 * READOUT_TALL * tall;
        p.figure = reaches && onLine && (p.x1 - p.x0 + 1) <= 4.5 * h && p.colour <= colour0 + READOUT_HUE;
        if (!p.figure) continue;
        if (p.x0 >= dx1) right.push_back(&p);
        if (p.x1 < dx0) left.push_back(&p);
    }
    std::stable_sort(right.begin(), right.end(), [](const Piece* a, const Piece* b) { return a->x0 < b->x0; });
    std::stable_sort(left.begin(), left.end(), [](const Piece* a, const Piece* b) { return a->x1 > b->x1; });
    return rowBeside(right, true, h, dx1, 1.2, 5.5) || rowBeside(left, false, h, dx0, 1.2, 7.0);
}

bool writtenAsUiText(const std::string& line) {
    std::string t;   // the full-width comma and full stop of the reader's alphabet as ',' and '.'
    for (size_t i = 0; i < line.size(); ++i) {
        const bool wide = line.compare(i, 2, "\xEF\xBC") == 0 && i + 2 < line.size();
        if (wide && (line[i + 2] == '\x8C' || line[i + 2] == '\x8E')) {
            t += line[i + 2] == '\x8C' ? ',' : '.';
            i += 2;
        } else {
            t += line[i];
        }
    }
    // the reader's letters for figures as TextLineReader::signatureIn takes them: o O for 0, l I | for 1
    auto figureLetter = [](char c) { return c == 'o' || c == 'O' || c == 'l' || c == 'I' || c == '|'; };
    auto digit = [&](size_t i) { return i < t.size() && t[i] >= '0' && t[i] <= '9'; };
    auto figure = [&](size_t i) { return digit(i) || (i < t.size() && figureLetter(t[i])); };
    auto letter = [&](size_t i) {
        return i < t.size() && ((t[i] >= 'a' && t[i] <= 'z') || (t[i] >= 'A' && t[i] <= 'Z'));
    };
    auto joins = [&](size_t i) { return i < t.size() && (t[i] == ',' || t[i] == '.' || t[i] == ':'); };
    // ...or a separator misread as up to UI_TEXT_MARKS signs, no space, before its group of three figures
    constexpr size_t THOUSANDS = 3;
    const size_t marks = static_cast<size_t>(UI_TEXT_MARKS);
    auto mark = [&](size_t i) { return i < t.size() && t[i] != ' ' && !figure(i); };
    auto run = [&](size_t i) {
        size_t j = i;
        while (figure(j)) ++j;
        return j - i;
    };
    auto groupAfter = [&](size_t j, size_t length) {   // the figures [j - length, j) with a group after them
        if (joins(j) && figure(j + 1)) return true;
        for (size_t k = j; length <= THOUSANDS && k < j + marks && mark(k); ++k) {
            if (run(k + 1) == THOUSANDS) return true;
        }
        return false;
    };
    auto groupBefore = [&](size_t i, size_t length) {   // the figures [i, i + length) with a group before them
        if (i >= 2 && joins(i - 1) && figure(i - 2)) return true;
        for (size_t k = 1; length == THOUSANDS && k <= marks && k < i && mark(i - k); ++k) {
            if (figure(i - k - 1)) return true;
        }
        return false;
    };
    for (size_t i = 0; i < t.size();) {
        size_t j = i + 1;
        if (digit(i)) {
            while (figure(j)) ++j;
            const bool joined = groupBefore(i, j - i) || groupAfter(j, j - i);
            if (!joined && static_cast<int>(j - i) >= UI_TEXT_FIGURES) return true;
        } else if (letter(i)) {
            int letters = figureLetter(t[i]) ? 0 : 1;
            for (; letter(j); ++j) letters += figureLetter(t[j]) ? 0 : 1;
            if (letters >= UI_TEXT_LETTERS) return true;
        }
        i = j;
    }
    return false;
}

}  // namespace SCMiner
