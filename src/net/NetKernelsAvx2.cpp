// The engine's inner loops with AVX2 and FMA (NetKernels.h): compiled with /arch:AVX2 or -mavx2 -mfma, run only where
// cpuHasAvx2Fma() says so. Plain C types, constants and intrinsics only - an inline function of a shared header
// compiled here could be the copy the linker keeps for the plain path too. Every float operation is an intrinsic,
// tails included, and the file is built without contraction of products and sums: a product and its sum are fused
// where the code says fmadd (the tile, the depthwise sum by columns) and nowhere else, so the depthwise sum by taps,
// the post ops and e^x do the plain table's operations one by one and give its bits. A run's tail goes through the
// same operations, so a number does not depend on where in a run it stands.
#include "NetKernels.h"
#include "NetExp.h"

#include <immintrin.h>

#ifdef _MSC_VER
#pragma fp_contract(off)
#endif

namespace SCMiner {
namespace net {

namespace {

void tileAvx2(const float* A, const float* B, int K, float* C, int add) {
    __m256 c00 = _mm256_setzero_ps(), c01 = c00, c10 = c00, c11 = c00, c20 = c00, c21 = c00;
    __m256 c30 = c00, c31 = c00, c40 = c00, c41 = c00, c50 = c00, c51 = c00;
    for (int k = 0; k < K; k++) {
        const float* a = A + TILE_ROWS * k;
        const __m256 b0 = _mm256_loadu_ps(B + TILE_COLS * k), b1 = _mm256_loadu_ps(B + TILE_COLS * k + 8);
        __m256 v = _mm256_broadcast_ss(a + 0);
        c00 = _mm256_fmadd_ps(v, b0, c00);
        c01 = _mm256_fmadd_ps(v, b1, c01);
        v = _mm256_broadcast_ss(a + 1);
        c10 = _mm256_fmadd_ps(v, b0, c10);
        c11 = _mm256_fmadd_ps(v, b1, c11);
        v = _mm256_broadcast_ss(a + 2);
        c20 = _mm256_fmadd_ps(v, b0, c20);
        c21 = _mm256_fmadd_ps(v, b1, c21);
        v = _mm256_broadcast_ss(a + 3);
        c30 = _mm256_fmadd_ps(v, b0, c30);
        c31 = _mm256_fmadd_ps(v, b1, c31);
        v = _mm256_broadcast_ss(a + 4);
        c40 = _mm256_fmadd_ps(v, b0, c40);
        c41 = _mm256_fmadd_ps(v, b1, c41);
        v = _mm256_broadcast_ss(a + 5);
        c50 = _mm256_fmadd_ps(v, b0, c50);
        c51 = _mm256_fmadd_ps(v, b1, c51);
    }
    if (add) {
        c00 = _mm256_add_ps(c00, _mm256_loadu_ps(C));
        c01 = _mm256_add_ps(c01, _mm256_loadu_ps(C + 8));
        c10 = _mm256_add_ps(c10, _mm256_loadu_ps(C + 16));
        c11 = _mm256_add_ps(c11, _mm256_loadu_ps(C + 24));
        c20 = _mm256_add_ps(c20, _mm256_loadu_ps(C + 32));
        c21 = _mm256_add_ps(c21, _mm256_loadu_ps(C + 40));
        c30 = _mm256_add_ps(c30, _mm256_loadu_ps(C + 48));
        c31 = _mm256_add_ps(c31, _mm256_loadu_ps(C + 56));
        c40 = _mm256_add_ps(c40, _mm256_loadu_ps(C + 64));
        c41 = _mm256_add_ps(c41, _mm256_loadu_ps(C + 72));
        c50 = _mm256_add_ps(c50, _mm256_loadu_ps(C + 80));
        c51 = _mm256_add_ps(c51, _mm256_loadu_ps(C + 88));
    }
    _mm256_storeu_ps(C, c00);
    _mm256_storeu_ps(C + 8, c01);
    _mm256_storeu_ps(C + 16, c10);
    _mm256_storeu_ps(C + 24, c11);
    _mm256_storeu_ps(C + 32, c20);
    _mm256_storeu_ps(C + 40, c21);
    _mm256_storeu_ps(C + 48, c30);
    _mm256_storeu_ps(C + 56, c31);
    _mm256_storeu_ps(C + 64, c40);
    _mm256_storeu_ps(C + 72, c41);
    _mm256_storeu_ps(C + 80, c50);
    _mm256_storeu_ps(C + 88, c51);
}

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
void depthwiseTapsAvx2(const float* in, int H, int W, const float* w, int kh, int kw, int sh, int sw, int pt, int pl,
                       float start, float* out, int OH, int OW) {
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

// One output of the sum by columns: r0, r1 and r2 at its window's left column
inline __m128 columnsOne(const float* r0, const float* r1, const float* r2, const float* w, __m128 start) {
    __m128 a = _mm_fmadd_ss(_mm_load_ss(r0), _mm_load_ss(w), start);
    a = _mm_fmadd_ss(_mm_load_ss(r1), _mm_load_ss(w + 3), a);
    a = _mm_fmadd_ss(_mm_load_ss(r2), _mm_load_ss(w + 6), a);
    __m128 b = _mm_mul_ss(_mm_load_ss(r0 + 1), _mm_load_ss(w + 1));
    b = _mm_fmadd_ss(_mm_load_ss(r1 + 1), _mm_load_ss(w + 4), b);
    b = _mm_fmadd_ss(_mm_load_ss(r2 + 1), _mm_load_ss(w + 7), b);
    __m128 c = _mm_mul_ss(_mm_load_ss(r0 + 2), _mm_load_ss(w + 2));
    c = _mm_fmadd_ss(_mm_load_ss(r1 + 2), _mm_load_ss(w + 5), c);
    c = _mm_fmadd_ss(_mm_load_ss(r2 + 2), _mm_load_ss(w + 8), c);
    return _mm_add_ss(_mm_add_ss(a, b), c);
}

void depthwiseColumnsAvx2(const float* r0, const float* r1, const float* r2, const float* w, float start, int step,
                          float* out, int n) {
    int i = 0;
    if (step == 1) {
        const __m256 first = _mm256_set1_ps(start);
        const __m256 w0 = _mm256_broadcast_ss(w), w1 = _mm256_broadcast_ss(w + 1), w2 = _mm256_broadcast_ss(w + 2);
        const __m256 w3 = _mm256_broadcast_ss(w + 3), w4 = _mm256_broadcast_ss(w + 4), w5 = _mm256_broadcast_ss(w + 5);
        const __m256 w6 = _mm256_broadcast_ss(w + 6), w7 = _mm256_broadcast_ss(w + 7), w8 = _mm256_broadcast_ss(w + 8);
        for (; i + 8 <= n; i += 8) {
            __m256 a = _mm256_fmadd_ps(_mm256_loadu_ps(r0 + i), w0, first);
            a = _mm256_fmadd_ps(_mm256_loadu_ps(r1 + i), w3, a);
            a = _mm256_fmadd_ps(_mm256_loadu_ps(r2 + i), w6, a);
            __m256 b = _mm256_mul_ps(_mm256_loadu_ps(r0 + i + 1), w1);
            b = _mm256_fmadd_ps(_mm256_loadu_ps(r1 + i + 1), w4, b);
            b = _mm256_fmadd_ps(_mm256_loadu_ps(r2 + i + 1), w7, b);
            __m256 c = _mm256_mul_ps(_mm256_loadu_ps(r0 + i + 2), w2);
            c = _mm256_fmadd_ps(_mm256_loadu_ps(r1 + i + 2), w5, c);
            c = _mm256_fmadd_ps(_mm256_loadu_ps(r2 + i + 2), w8, c);
            _mm256_storeu_ps(out + i, _mm256_add_ps(_mm256_add_ps(a, b), c));
        }
    }
    const __m128 first = _mm_set_ss(start);
    for (; i < n; i++) {
        const long long x = static_cast<long long>(i) * step;
        _mm_store_ss(out + i, columnsOne(r0 + x, r1 + x, r2 + x, w, first));
    }
}

// Copies only: sixteen values side by side are two loads; sixteen at every second place are four loads of eight
// with every second of each kept - the last load ends at the last value wanted, from[30], and reads nothing behind it
void gatherTapAvx2(const float* from, long long plane, int channels, int step, float* to, int n) {
    if (step == 1 && n == TILE_COLS) {
        for (int c = 0; c < channels; c++, from += plane, to += TILE_COLS) {
            _mm256_storeu_ps(to, _mm256_loadu_ps(from));
            _mm256_storeu_ps(to + 8, _mm256_loadu_ps(from + 8));
        }
        return;
    }
    if (step == 2 && n == TILE_COLS) {
        const __m256i even = _mm256_setr_epi32(0, 2, 4, 6, 0, 2, 4, 6), odd = _mm256_setr_epi32(1, 3, 5, 7, 1, 3, 5, 7);
        for (int c = 0; c < channels; c++, from += plane, to += TILE_COLS) {
            const __m256 first = _mm256_permutevar8x32_ps(_mm256_loadu_ps(from), even);
            const __m256 second = _mm256_permutevar8x32_ps(_mm256_loadu_ps(from + 8), even);
            const __m256 third = _mm256_permutevar8x32_ps(_mm256_loadu_ps(from + 16), even);
            const __m256 fourth = _mm256_permutevar8x32_ps(_mm256_loadu_ps(from + 23), odd);
            _mm_storeu_ps(to, _mm256_castps256_ps128(first));
            _mm_storeu_ps(to + 4, _mm256_castps256_ps128(second));
            _mm_storeu_ps(to + 8, _mm256_castps256_ps128(third));
            _mm_storeu_ps(to + 12, _mm256_castps256_ps128(fourth));
        }
        return;
    }
    for (int c = 0; c < channels; c++, from += plane, to += TILE_COLS) {
        for (int j = 0; j < n; j++) to[j] = from[static_cast<long long>(j) * step];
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

void postOpAvx2(float* x, int rows, int n, int stride, const PostOp* given, int row) {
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

inline __m256 expEight(__m256 given) {
    __m256 x = _mm256_max_ps(given, _mm256_set1_ps(EXP_LOWEST));
    x = _mm256_min_ps(x, _mm256_set1_ps(EXP_HIGHEST));
    const __m256 t = _mm256_mul_ps(x, _mm256_set1_ps(EXP_LOG2E));
    // 0.5 with t's sign: rounds half away from zero when the sum is cut to a whole number
    const __m256 half = _mm256_or_ps(_mm256_and_ps(t, _mm256_set1_ps(-0.0f)), _mm256_set1_ps(0.5f));
    const __m256i n = _mm256_cvttps_epi32(_mm256_add_ps(t, half));
    const __m256 fn = _mm256_cvtepi32_ps(n);
    __m256 r = _mm256_sub_ps(x, _mm256_mul_ps(fn, _mm256_set1_ps(EXP_LN2_HI)));
    r = _mm256_sub_ps(r, _mm256_mul_ps(fn, _mm256_set1_ps(EXP_LN2_LO)));
    __m256 p = _mm256_set1_ps(EXP_C6);
    p = _mm256_add_ps(_mm256_mul_ps(p, r), _mm256_set1_ps(EXP_C5));
    p = _mm256_add_ps(_mm256_mul_ps(p, r), _mm256_set1_ps(EXP_C4));
    p = _mm256_add_ps(_mm256_mul_ps(p, r), _mm256_set1_ps(EXP_C3));
    p = _mm256_add_ps(_mm256_mul_ps(p, r), _mm256_set1_ps(EXP_C2));
    p = _mm256_add_ps(_mm256_mul_ps(p, r), _mm256_set1_ps(EXP_C1));
    p = _mm256_add_ps(_mm256_mul_ps(p, r), _mm256_set1_ps(EXP_C0));
    const __m256i bits = _mm256_slli_epi32(_mm256_add_epi32(n, _mm256_set1_epi32(127)), 23);
    // what is not a number stays what it is
    const __m256 notNumber = _mm256_cmp_ps(given, given, _CMP_UNORD_Q);
    return _mm256_blendv_ps(_mm256_mul_ps(p, _mm256_castsi256_ps(bits)), given, notNumber);
}

void expsAvx2(float* x, int n) {
    int i = 0;
    for (; i + 8 <= n; i += 8) _mm256_storeu_ps(x + i, expEight(_mm256_loadu_ps(x + i)));
    if (i < n) {
        float pad[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        for (int j = 0; i + j < n; j++) pad[j] = x[i + j];
        _mm256_storeu_ps(pad, expEight(_mm256_loadu_ps(pad)));
        for (int j = 0; i + j < n; j++) x[i + j] = pad[j];
    }
}

}  // namespace

const Kernels& avx2Kernels() {
    static const Kernels k = {"avx2",        tileAvx2,   depthwiseTapsAvx2, depthwiseColumnsAvx2,
                              gatherTapAvx2, postOpAvx2, expsAvx2};
    return k;
}

}  // namespace net
}  // namespace SCMiner
