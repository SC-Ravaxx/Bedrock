// The connected parts of a mask from the runs of its rows: the runs found, joined with the row above, the parts put
// into OpenCV's order and written as OpenCV writes them (MaskParts.h).

#include "MaskParts.h"

#include <opencv2/imgproc.hpp>   // cv::CC_STAT_LEFT and the other columns

#include <emmintrin.h>

#include <algorithm>
#include <bit>
#include <vector>

namespace SCMiner {

namespace {

// Set pixels side by side in one row
struct Run {
    int x0, x1;   // the first and the last
    int joined;   // an earlier run of the same part, itself at the part's first
    int part;     // the part's place in Parts::parts, held by the part's first run
};

struct Part {
    int x0, y0, x1, y1;   // the box, both ends inside
    int area;
    int firstBlock;       // its first block of 2 x 2 pixels, counted along the rows of blocks
    int firstRun;
};

// Kept between the calls: there are hundreds a scan
struct Scratch {
    std::vector<Run> runs;
    std::vector<int> rowStart;   // each row's first run, and one past the last row's
    std::vector<Part> parts;
};

// The first set pixel at or after `x`, `width` where there is none; the ground is passed sixteen pixels at a time
int nextSet(const uchar* row, int x, int width) {
    const __m128i ground = _mm_setzero_si128();
    for (; x + 16 <= width; x += 16) {
        const __m128i sixteen = _mm_loadu_si128(reinterpret_cast<const __m128i*>(row + x));
        const unsigned set = 0xFFFFu ^ static_cast<unsigned>(_mm_movemask_epi8(_mm_cmpeq_epi8(sixteen, ground)));
        if (set != 0) return x + std::countr_zero(set);
    }
    while (x < width && row[x] == 0) x++;
    return x;
}

// The part's first run, the way to it shortened
int firstRunOf(std::vector<Run>& runs, int run) {
    while (runs[run].joined != run) {
        runs[run].joined = runs[runs[run].joined].joined;
        run = runs[run].joined;
    }
    return run;
}

void findRuns(const cv::Mat& mask, Scratch& s) {
    s.runs.clear();
    s.rowStart.assign(static_cast<size_t>(mask.rows) + 1, 0);
    for (int y = 0; y < mask.rows; y++) {
        const uchar* row = mask.ptr<uchar>(y);
        const int aboveEnd = static_cast<int>(s.runs.size());
        int above = y > 0 ? s.rowStart[y - 1] : aboveEnd;
        s.rowStart[y] = aboveEnd;
        for (int x = nextSet(row, 0, mask.cols); x < mask.cols; x = nextSet(row, x, mask.cols)) {
            const int x0 = x;
            while (x < mask.cols && row[x] != 0) x++;
            const int x1 = x - 1, run = static_cast<int>(s.runs.size());
            s.runs.push_back({x0, x1, run, -1});
            // joined with every run of the row above that touches it, corners included
            while (above < aboveEnd && s.runs[above].x1 < x0 - 1) above++;
            for (int a = above; a < aboveEnd && s.runs[a].x0 <= x1 + 1; a++) {
                const int first = firstRunOf(s.runs, a), mine = firstRunOf(s.runs, run);
                s.runs[(std::max)(first, mine)].joined = (std::min)(first, mine);
            }
        }
    }
    s.rowStart[mask.rows] = static_cast<int>(s.runs.size());
}

// The parts, in the order OpenCV numbers them: by the first block of 2 x 2 pixels, the unit its labelling goes by
void gatherParts(const cv::Mat& mask, Scratch& s) {
    s.parts.clear();
    const int blocksARow = (mask.cols + 1) / 2;
    for (int y = 0; y < mask.rows; y++) {
        for (int i = s.rowStart[y]; i < s.rowStart[y + 1]; i++) {
            const Run& run = s.runs[i];
            const int first = firstRunOf(s.runs, i);
            const int block = (y / 2) * blocksARow + run.x0 / 2;
            if (first == i) {
                s.runs[i].part = static_cast<int>(s.parts.size());
                s.parts.push_back({run.x0, y, run.x1, y, 0, block, i});
            }
            Part& part = s.parts[s.runs[first].part];
            part.x0 = (std::min)(part.x0, run.x0);
            part.x1 = (std::max)(part.x1, run.x1);
            part.y1 = y;
            part.area += run.x1 - run.x0 + 1;
            part.firstBlock = (std::min)(part.firstBlock, block);
        }
    }
    std::sort(s.parts.begin(), s.parts.end(),
              [](const Part& a, const Part& b) { return a.firstBlock < b.firstBlock; });
    for (size_t i = 0; i < s.parts.size(); i++) s.runs[s.parts[i].firstRun].part = static_cast<int>(i);
}

void writeStats(const std::vector<Part>& parts, cv::Mat& stats) {
    stats.create(static_cast<int>(parts.size()) + 1, cv::CC_STAT_MAX, CV_32S);
    std::fill_n(stats.ptr<int>(0), static_cast<int>(cv::CC_STAT_MAX), 0);
    for (size_t i = 0; i < parts.size(); i++) {
        int* row = stats.ptr<int>(static_cast<int>(i) + 1);
        row[cv::CC_STAT_LEFT] = parts[i].x0;
        row[cv::CC_STAT_TOP] = parts[i].y0;
        row[cv::CC_STAT_WIDTH] = parts[i].x1 - parts[i].x0 + 1;
        row[cv::CC_STAT_HEIGHT] = parts[i].y1 - parts[i].y0 + 1;
        row[cv::CC_STAT_AREA] = parts[i].area;
    }
}

void writeLabels(const cv::Mat& mask, Scratch& s, cv::Mat& labels) {
    labels.create(mask.size(), CV_32S);
    for (int y = 0; y < mask.rows; y++) {
        int* row = labels.ptr<int>(y);
        std::fill_n(row, mask.cols, 0);
        for (int i = s.rowStart[y]; i < s.rowStart[y + 1]; i++) {
            const Run& run = s.runs[i];
            std::fill(row + run.x0, row + run.x1 + 1, s.runs[firstRunOf(s.runs, i)].part + 1);
        }
    }
}

}  // namespace

int maskParts(const cv::Mat& mask, cv::Mat& stats, cv::Mat* labels) {
    CV_Assert(mask.type() == CV_8U);
    thread_local Scratch scratch;
    findRuns(mask, scratch);
    gatherParts(mask, scratch);
    writeStats(scratch.parts, stats);
    if (labels) writeLabels(mask, scratch, *labels);
    return static_cast<int>(scratch.parts.size()) + 1;
}

}  // namespace SCMiner
