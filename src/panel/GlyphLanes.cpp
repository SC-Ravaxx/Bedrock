// Dot products of one row of figures against eight templates at a time (GlyphLanes.h).

#include "GlyphLanes.h"

#include <opencv2/core.hpp>

#include <emmintrin.h>

#include <algorithm>

namespace SCMiner {

namespace {

// Eight running sums, a template each
struct EightSums {
    __m128d a = _mm_setzero_pd(), b = _mm_setzero_pd(), c = _mm_setzero_pd(), d = _mm_setzero_pd();

    // One figure times the eight templates' values at its place
    void add(float figure, const float* values) {
        const __m128d f = _mm_set1_pd(static_cast<double>(figure));
        const __m128 low = _mm_loadu_ps(values), high = _mm_loadu_ps(values + 4);
        a = _mm_add_pd(a, _mm_mul_pd(f, _mm_cvtps_pd(low)));
        b = _mm_add_pd(b, _mm_mul_pd(f, _mm_cvtps_pd(_mm_movehl_ps(low, low))));
        c = _mm_add_pd(c, _mm_mul_pd(f, _mm_cvtps_pd(high)));
        d = _mm_add_pd(d, _mm_mul_pd(f, _mm_cvtps_pd(_mm_movehl_ps(high, high))));
    }
    void add(const EightSums& row) {
        a = _mm_add_pd(a, row.a);
        b = _mm_add_pd(b, row.b);
        c = _mm_add_pd(c, row.c);
        d = _mm_add_pd(d, row.d);
    }
    // The first `count` of them
    void store(double* sums, int count) const {
        double all[8];
        _mm_storeu_pd(all, a);
        _mm_storeu_pd(all + 2, b);
        _mm_storeu_pd(all + 4, c);
        _mm_storeu_pd(all + 6, d);
        std::copy_n(all, (std::min)(count, 8), sums);
    }
};

}  // namespace

void GlyphLanes::add(const std::vector<float>& values) {
    CV_Assert(!values.empty() && (count_ == 0 || static_cast<int>(values.size()) == length_));
    length_ = static_cast<int>(values.size());
    const int lane = count_ % LANES;
    if (lane == 0) values_.resize(values_.size() + static_cast<size_t>(length_) * LANES, 0.0f);
    float* eight = values_.data() + static_cast<size_t>(count_ - lane) * length_;
    for (int i = 0; i < length_; i++) eight[i * LANES + lane] = values[i];
    count_++;
}

void GlyphLanes::clear() {
    values_.clear();
    count_ = length_ = 0;
}

void GlyphLanes::dots(const float* probe, double* sums) const {
    for (int first = 0; first < count_; first += LANES) {
        const float* values = eightFrom(first);
        EightSums s;
        for (int i = 0; i < length_; i++, values += LANES) s.add(probe[i], values);
        s.store(sums + first, count_ - first);
    }
}

void GlyphLanes::windowDots(const float* window, size_t step, int rows, int cols, double* sums) const {
    CV_Assert(rows * cols == length_ || count_ == 0);
    for (int first = 0; first < count_; first += LANES) {
        const float* values = eightFrom(first);
        EightSums s;
        for (int y = 0; y < rows; y++) {
            const float* row = window + static_cast<size_t>(y) * step;
            EightSums ofRow;
            for (int x = 0; x < cols; x++, values += LANES) ofRow.add(row[x], values);
            s.add(ofRow);
        }
        s.store(sums + first, count_ - first);
    }
}

}  // namespace SCMiner
