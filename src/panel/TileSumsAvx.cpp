// The transforms and the look along a row of places behind the label column's search (TileSums.h), eight floats or four
// doubles at a time. Compiled for AVX (CMakeLists.txt): nothing of it may be called before net::cpuHasAvx() has said
// that the CPU and the OS have it.
#include "TileSums.h"

#include <immintrin.h>

namespace SCMiner {
namespace tile_sums {

namespace {

// Eight complex numbers
struct Eight {
    __m256 re, im;
};

inline Eight load(const Block& b, int k) {
    return {_mm256_load_ps(b.re[k]), _mm256_load_ps(b.im[k])};
}
inline void store(Block& b, int k, const Eight& x) {
    _mm256_store_ps(b.re[k], x.re);
    _mm256_store_ps(b.im[k], x.im);
}
inline Eight sum(const Eight& a, const Eight& b) {
    return {_mm256_add_ps(a.re, b.re), _mm256_add_ps(a.im, b.im)};
}
inline Eight difference(const Eight& a, const Eight& b) {
    return {_mm256_sub_ps(a.re, b.re), _mm256_sub_ps(a.im, b.im)};
}

// e^(-i angle) of a pass
struct Turn {
    __m256 cosine, sine;
};
inline Turn turnOf(const Turns& turns, int pass, int j, int m) {
    return {_mm256_set1_ps(turns.cosine[pass][j][m - 1]), _mm256_set1_ps(turns.sine[pass][j][m - 1])};
}
inline Eight turned(const Eight& x, const Turn& t) {
    return {_mm256_add_ps(_mm256_mul_ps(x.re, t.cosine), _mm256_mul_ps(x.im, t.sine)),
            _mm256_sub_ps(_mm256_mul_ps(x.im, t.cosine), _mm256_mul_ps(x.re, t.sine))};
}
inline Eight turnedBack(const Eight& x, const Turn& t) {
    return {_mm256_sub_ps(_mm256_mul_ps(x.re, t.cosine), _mm256_mul_ps(x.im, t.sine)),
            _mm256_add_ps(_mm256_mul_ps(x.im, t.cosine), _mm256_mul_ps(x.re, t.sine))};
}

// The transform of four numbers: a + b + c + d, a - ib - c + id, a - b + c - d and a + ib - c - id in their places
inline void ofFour(Eight& a, Eight& b, Eight& c, Eight& d) {
    const Eight ac = sum(a, c), acLess = difference(a, c), bd = sum(b, d), bdLess = difference(b, d);
    a = sum(ac, bd);
    b = {_mm256_add_ps(acLess.re, bdLess.im), _mm256_sub_ps(acLess.im, bdLess.re)};
    c = difference(ac, bd);
    d = {_mm256_sub_ps(acLess.re, bdLess.im), _mm256_add_ps(acLess.im, bdLess.re)};
}

// Eight transforms of 256, their frequencies in the order the last pass leaves them (their base 4 numerals reversed)
void there(Block& b, const Turns& turns) {
    for (int pass = 0, n = TILE; n > 1; pass++, n /= 4) {
        const int q = n / 4;
        for (int j = 0; j < q; j++) {
            const Turn one = turnOf(turns, pass, j, 1), two = turnOf(turns, pass, j, 2), three = turnOf(turns, pass, j, 3);
            for (int g = j; g < TILE; g += n) {
                Eight x0 = load(b, g), x1 = load(b, g + q), x2 = load(b, g + 2 * q), x3 = load(b, g + 3 * q);
                ofFour(x0, x1, x2, x3);
                store(b, g, x0);
                store(b, g + q, q > 1 ? turned(x1, one) : x1);
                store(b, g + 2 * q, q > 1 ? turned(x2, two) : x2);
                store(b, g + 3 * q, q > 1 ? turned(x3, three) : x3);
            }
        }
    }
}

// ...and back from that order, the numbers 256 times as large
void back(Block& b, const Turns& turns) {
    for (int pass = PASSES - 1, n = 4; n <= TILE; pass--, n *= 4) {
        const int q = n / 4;
        for (int j = 0; j < q; j++) {
            const Turn one = turnOf(turns, pass, j, 1), two = turnOf(turns, pass, j, 2), three = turnOf(turns, pass, j, 3);
            for (int g = j; g < TILE; g += n) {
                Eight y0 = load(b, g), y1 = load(b, g + q), y2 = load(b, g + 2 * q), y3 = load(b, g + 3 * q);
                if (q > 1) {
                    y1 = turnedBack(y1, one);
                    y2 = turnedBack(y2, two);
                    y3 = turnedBack(y3, three);
                }
                ofFour(y0, y3, y2, y1);   // (back is there with the second and the fourth changed about)
                store(b, g, y0);
                store(b, g + q, y3);
                store(b, g + 2 * q, y2);
                store(b, g + 3 * q, y1);
            }
        }
    }
}

// Eight rows of eight numbers, rows and columns changed about
inline void crosswise(const float (*from)[ABREAST], float (*to)[ABREAST]) {
    __m256 r[8], pairs[8], fours[8];
    for (int k = 0; k < 8; k++) r[k] = _mm256_load_ps(from[k]);
    for (int k = 0; k < 8; k += 2) {
        pairs[k] = _mm256_unpacklo_ps(r[k], r[k + 1]);
        pairs[k + 1] = _mm256_unpackhi_ps(r[k], r[k + 1]);
    }
    for (int k = 0; k < 8; k += 4) {
        fours[k] = _mm256_shuffle_ps(pairs[k], pairs[k + 2], 0x44);
        fours[k + 1] = _mm256_shuffle_ps(pairs[k], pairs[k + 2], 0xee);
        fours[k + 2] = _mm256_shuffle_ps(pairs[k + 1], pairs[k + 3], 0x44);
        fours[k + 3] = _mm256_shuffle_ps(pairs[k + 1], pairs[k + 3], 0xee);
    }
    for (int k = 0; k < 4; k++) {
        _mm256_store_ps(to[k], _mm256_permute2f128_ps(fours[k], fours[k + 4], 0x20));
        _mm256_store_ps(to[k + 4], _mm256_permute2f128_ps(fours[k], fours[k + 4], 0x31));
    }
}

// Eight numbers of a picture's row from column x on, zeros past its edges
inline __m256 eightAt(const Numbers& picture, int x, int y) {
    if (y >= picture.rows || x >= picture.cols) return _mm256_setzero_ps();
    const float* p = picture.at + y * picture.stride + x;
    if (x + ABREAST <= picture.cols) return _mm256_loadu_ps(p);
    alignas(32) float last[ABREAST] = {};
    for (int k = 0; x + k < picture.cols; k++) last[k] = p[k];
    return _mm256_load_ps(last);
}

// The sums of one tile in eight columns from its column x on to their places
void eightOut(const float (*columns)[ABREAST], int x, const Answers& to, float* sums, long long stride) {
    const int wide = to.cols - x < ABREAST ? to.cols - x : ABREAST;
    if (wide <= 0) return;
    for (int y = 0; y < to.rows; y++) {
        float* out = sums + (to.from.y + y) * stride + to.from.x + x;
        if (wide == ABREAST) {
            _mm256_storeu_ps(out, _mm256_load_ps(columns[y]));
        } else {
            for (int k = 0; k < wide; k++) out[k] = columns[y][k];
        }
    }
}

}  // namespace

void toFrequencies(const Turns& turns, const Numbers& picture, Corner first, Corner second, float times,
                   Workspace& work, TilePair& out) {
    const __m256 all = _mm256_set1_ps(times);
    for (int block = 0; block < BLOCKS; block++) {
        Block& columns = work.columns[block];
        const int x = block * ABREAST;
        for (int y = 0; y < TILE; y++) {
            store(columns, y, {_mm256_mul_ps(eightAt(picture, first.x + x, first.y + y), all),
                               _mm256_mul_ps(eightAt(picture, second.x + x, second.y + y), all)});
        }
        // (nothing but zeros right of the picture: their transform is as it is)
        if (first.x + x < picture.cols || second.x + x < picture.cols) there(columns, turns);
    }
    for (int down = 0; down < BLOCKS; down++) {
        for (int block = 0; block < BLOCKS; block++) {
            crosswise(work.columns[block].re + down * ABREAST, out.rows[down].re + block * ABREAST);
            crosswise(work.columns[block].im + down * ABREAST, out.rows[down].im + block * ABREAST);
        }
        there(out.rows[down], turns);
    }
    _mm256_zeroupper();
}

void windowSums(const Turns& turns, const TilePair& tiles, const TilePair& shape, const Answers& first,
                const Answers& second, Workspace& work, float* sums, long long stride) {
    const int wide = first.cols > second.cols ? first.cols : second.cols;
    for (int down = 0; down < BLOCKS; down++) {
        // the tiles' frequencies times the shape's turned about: the shape is real, so its sums with the first tile
        // stay the real part and those with the second the imaginary one
        for (int k = 0; k < TILE; k++) {
            const Eight t = load(tiles.rows[down], k), s = load(shape.rows[down], k);
            store(work.row, k, {_mm256_add_ps(_mm256_mul_ps(t.re, s.re), _mm256_mul_ps(t.im, s.im)),
                                _mm256_sub_ps(_mm256_mul_ps(t.im, s.re), _mm256_mul_ps(t.re, s.im))});
        }
        back(work.row, turns);
        for (int block = 0; block * ABREAST < wide; block++) {
            crosswise(work.row.re + block * ABREAST, work.columns[block].re + down * ABREAST);
            crosswise(work.row.im + block * ABREAST, work.columns[block].im + down * ABREAST);
        }
    }
    for (int block = 0; block * ABREAST < wide; block++) {
        back(work.columns[block], turns);
        eightOut(work.columns[block].re, block * ABREAST, first, sums, stride);
        eightOut(work.columns[block].im, block * ABREAST, second, sums, stride);
    }
    _mm256_zeroupper();
}

int nextPlaces(const PlaceRow& row, const MatchBound& bound, double least, int from, int& which) {
    const __m256d mean = _mm256_set1_pd(bound.mean), perPixel = _mm256_set1_pd(bound.perPixel);
    const __m256d error = _mm256_set1_pd(bound.error), low = _mm256_set1_pd(least), zero = _mm256_setzero_pd();
    const __m256d flat = _mm256_set1_pd(FLAT_SPREAD), flatShare = _mm256_set1_pd(FLAT_SHARE);
    // a window's sum off the running sums above it and under it
    auto windowOf = [&row](const double* above, const double* under, int x) {
        return _mm256_add_pd(_mm256_sub_pd(_mm256_sub_pd(_mm256_loadu_pd(above + x), _mm256_loadu_pd(above + x + row.width)),
                                           _mm256_loadu_pd(under + x)),
                             _mm256_loadu_pd(under + x + row.width));
    };
    int x = from;
    for (which = 0; x + 4 <= row.places; x += 4) {
        const __m256d all = windowOf(row.sumsAbove, row.sumsUnder, x), squares = windowOf(row.squaresAbove, row.squaresUnder, x);
        const __m256d sums = _mm256_cvtps_pd(_mm_loadu_ps(row.sums + x));
        const __m256d most = _mm256_add_pd(_mm256_sub_pd(sums, _mm256_mul_pd(all, mean)), error);
        const __m256d spread = _mm256_sub_pd(squares, _mm256_mul_pd(_mm256_mul_pd(all, all), perPixel));
        const __m256d high = _mm256_cmp_pd(_mm256_mul_pd(most, most), _mm256_mul_pd(low, spread), _CMP_GE_OQ);
        const __m256d uneven = _mm256_cmp_pd(spread, _mm256_min_pd(flat, _mm256_mul_pd(flatShare, squares)), _CMP_GT_OQ);
        which = _mm256_movemask_pd(_mm256_and_pd(_mm256_and_pd(_mm256_cmp_pd(most, zero, _CMP_GT_OQ), high), uneven));
        if (which) break;
    }
    _mm256_zeroupper();
    return x;
}

}  // namespace tile_sums
}  // namespace SCMiner
