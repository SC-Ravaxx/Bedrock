// The inner loops the engine's two fast tables have alike (NetKernels.h): the depthwise sum by taps and the post
// ops - eight floats at a time with the instructions of AVX alone. The file of each fast table includes this header
// and compiles it for its own instruction set; everything in it is local to the file that includes it (an unnamed
// namespace), so the linker never hands one file's copy to another path. No other file may include it. Plain C
// types, constants and intrinsics only; every float operation is an intrinsic, tails included, and both files are
// built without contraction of products and sums: each loop here does the plain table's operations one by one and
// gives its bits, and a number does not depend on where in a run it stands.
#pragma once

#include "NetKernels.h"

#include <immintrin.h>

namespace SCMiner {
namespace net {

namespace {

// One output of the sum by taps: the window's first row and column in the picture are iy and ix, the taps outside
// the picture left out
inline __m128 tapsOne(const float* in, int H, int W, const float* w, int kh, int kw, int iy, int ix, __m128 start) {
    __m128 sum = start;
    for (int ky = 0; ky < kh; ky++) {
        if (iy + ky < 0 || iy + ky >= H) continue;
        const float* row = in + static_cast<long long>(iy + ky) * W;
        for (int kx = 0; kx < kw; kx++) {
            if (ix + kx < 0 || ix + kx >= W) continue;
            sum = _mm_add_ss(sum, _mm_mul_ss(_mm_load_ss(w + ky * kw + kx), _mm_load_ss(row + ix + kx)));
        }
    }
    return sum;
}

// Eight outputs side by side whose taps all lie inside the picture's width: `rows` rows of the window from `row`
// on (the window's left column for the first of the eight), their weights from w on
inline __m256 tapsEight(const float* row, int W, const float* w, int rows, int kw, __m256 start) {
    __m256 sum = start;
    for (int ky = 0; ky < rows; ky++, row += W, w += kw) {
        for (int kx = 0; kx < kw; kx++) {
            sum = _mm256_add_ps(sum, _mm256_mul_ps(_mm256_broadcast_ss(w + kx), _mm256_loadu_ps(row + kx)));
        }
    }
    return sum;
}

// The sums are kept in registers while the taps go by, thirty-two outputs at a time - four sums that do not wait
// for one another - then eight at a time; the last eight of a row end at its last output with all taps inside
// (a few outputs made twice, the same way); the outputs at the row's edges, and every output where the step across
// is not 1, are made one at a time. Each output takes its taps in the same order whichever way it is made
inline void depthwiseTapsEight(const float* in, int H, int W, const float* w, int kh, int kw, int sh, int sw, int pt,
                               int pl, float start, float* out, int OH, int OW) {
    const __m256 first = _mm256_set1_ps(start);
    const __m128 firstOne = _mm_set_ss(start);
    // the outputs of a row whose taps all lie inside the picture's width: from `inside` up to `insideEnd`
    int inside = 0, insideEnd = 0;
    if (sw == 1) {
        inside = pl < OW ? pl : OW;
        insideEnd = W - kw + pl + 1 < OW ? W - kw + pl + 1 : OW;
        if (insideEnd < inside) insideEnd = inside;
    }
    for (int oy = 0; oy < OH; oy++) {
        float* o = out + static_cast<long long>(oy) * OW;
        // the window's rows inside the picture: from kyFirst up to kyEnd
        const int iy = oy * sh - pt;
        const int kyFirst = iy < 0 ? -iy : 0, kyEnd = H - iy < kh ? H - iy : kh;
        const int rows = kyEnd > kyFirst ? kyEnd - kyFirst : 0;
        // the picture's row under the window's first row inside it, and that row's weights
        const float* top = in + (rows > 0 ? static_cast<long long>(iy + kyFirst) * W : 0);
        const float* weights = w + (rows > 0 ? kyFirst * kw : 0);
        int ox = inside;
        for (; ox + 32 <= insideEnd; ox += 32) {
            __m256 s0 = first, s1 = first, s2 = first, s3 = first;
            const float* row = top + (ox - pl);
            const float* wRow = weights;
            for (int ky = 0; ky < rows; ky++, row += W, wRow += kw) {
                for (int kx = 0; kx < kw; kx++) {
                    const __m256 wide = _mm256_broadcast_ss(wRow + kx);
                    s0 = _mm256_add_ps(s0, _mm256_mul_ps(wide, _mm256_loadu_ps(row + kx)));
                    s1 = _mm256_add_ps(s1, _mm256_mul_ps(wide, _mm256_loadu_ps(row + kx + 8)));
                    s2 = _mm256_add_ps(s2, _mm256_mul_ps(wide, _mm256_loadu_ps(row + kx + 16)));
                    s3 = _mm256_add_ps(s3, _mm256_mul_ps(wide, _mm256_loadu_ps(row + kx + 24)));
                }
            }
            _mm256_storeu_ps(o + ox, s0);
            _mm256_storeu_ps(o + ox + 8, s1);
            _mm256_storeu_ps(o + ox + 16, s2);
            _mm256_storeu_ps(o + ox + 24, s3);
        }
        for (; ox + 8 <= insideEnd; ox += 8) {
            _mm256_storeu_ps(o + ox, tapsEight(top + (ox - pl), W, weights, rows, kw, first));
        }
        if (ox < insideEnd && insideEnd - inside >= 8) {
            ox = insideEnd;
            _mm256_storeu_ps(o + ox - 8, tapsEight(top + (ox - 8 - pl), W, weights, rows, kw, first));
        }
        for (int x = 0; x < inside; x++) {
            _mm_store_ss(o + x, tapsOne(in, H, W, w, kh, kw, iy, x * sw - pl, firstOne));
        }
        for (int x = ox; x < OW; x++) {
            _mm_store_ss(o + x, tapsOne(in, H, W, w, kh, kw, iy, x * sw - pl, firstOne));
        }
    }
}

// One op on every value of `rows` runs of n values, a run `stride` after the one before: `eight` makes eight results
// from eight values and the op's number for their row. A run's last values, fewer than eight, go through it too
template <class Eight>
inline void overRuns(float* x, int rows, int n, int stride, const PostOp& op, int row, Eight eight) {
    for (int r = 0; r < rows; r++) {
        float* run = x + static_cast<long long>(r) * stride;
        const __m256 v = _mm256_set1_ps(op.perRow ? op.perRow[row + r] : op.a);
        int i = 0;
        for (; i + 8 <= n; i += 8) _mm256_storeu_ps(run + i, eight(_mm256_loadu_ps(run + i), v));
        if (i < n) {
            float pad[8] = {0, 0, 0, 0, 0, 0, 0, 0};
            for (int j = 0; i + j < n; j++) pad[j] = run[i + j];
            _mm256_storeu_ps(pad, eight(_mm256_loadu_ps(pad), v));
            for (int j = 0; i + j < n; j++) run[i + j] = pad[j];
        }
    }
}

inline void postOpEight(float* x, int rows, int n, int stride, const PostOp* given, int row) {
    const PostOp& op = *given;
    const __m256 zero = _mm256_setzero_ps();
    switch (op.kind) {
        case POST_ADD:
            overRuns(x, rows, n, stride, op, row, [](__m256 a, __m256 v) { return _mm256_add_ps(a, v); });
            break;
        case POST_MUL:
            overRuns(x, rows, n, stride, op, row, [](__m256 a, __m256 v) { return _mm256_mul_ps(a, v); });
            break;
        case POST_SUB:
            overRuns(x, rows, n, stride, op, row, [](__m256 a, __m256 v) { return _mm256_sub_ps(a, v); });
            break;
        case POST_DIV:
            overRuns(x, rows, n, stride, op, row, [](__m256 a, __m256 v) { return _mm256_div_ps(a, v); });
            break;
        case POST_CLIP: {
            const __m256 low = _mm256_set1_ps(op.a), high = _mm256_set1_ps(op.b);
            overRuns(x, rows, n, stride, op, row,
                     [low, high](__m256 a, __m256) { return _mm256_min_ps(_mm256_max_ps(a, low), high); });
            break;
        }
        case POST_RELU:
            overRuns(x, rows, n, stride, op, row, [zero](__m256 a, __m256) { return _mm256_max_ps(a, zero); });
            break;
        case POST_HARDSWISH: {
            const __m256 three = _mm256_set1_ps(3.0f), six = _mm256_set1_ps(6.0f);
            overRuns(x, rows, n, stride, op, row, [zero, three, six](__m256 a, __m256) {
                const __m256 t = _mm256_min_ps(_mm256_max_ps(_mm256_add_ps(a, three), zero), six);
                return _mm256_div_ps(_mm256_mul_ps(a, t), six);
            });
            break;
        }
        case POST_HARDSIGMOID: {
            const __m256 alpha = _mm256_set1_ps(op.a), beta = _mm256_set1_ps(op.b), one = _mm256_set1_ps(1.0f);
            overRuns(x, rows, n, stride, op, row, [zero, alpha, beta, one](__m256 a, __m256) {
                const __m256 t = _mm256_add_ps(_mm256_mul_ps(alpha, a), beta);
                return _mm256_max_ps(_mm256_min_ps(t, one), zero);
            });
            break;
        }
        default: break;
    }
}

}  // namespace

}  // namespace net
}  // namespace SCMiner
