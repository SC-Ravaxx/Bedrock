// The engine's inner loops, plain: what every x64 CPU runs, and the choice of table at run time (NetKernels.h).
// Every operation here is one IEEE operation written out - a product, a sum, a comparison - so a number's bits do
// not depend on the compiler or on a C library (NetKernels.h: what is not a number is another matter); the file is
// built without contraction of products and sums (CMakeLists.txt).
#include "NetKernels.h"
#include "NetExp.h"

#include <cmath>
#include <cstdint>
#include <cstring>

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <intrin.h>
#endif

namespace SCMiner {
namespace net {

namespace {

// e^x as every table makes it (NetExp.h has the constants): x held inside the range whose results are ordinary
// floats, n = x / ln 2 rounded half away from zero, r = x - n ln 2 in two steps, the polynomial in r by Horner's
// rule, times 2^n
inline float expOne(float given) {
    float x = given > EXP_LOWEST ? given : EXP_LOWEST;
    x = x < EXP_HIGHEST ? x : EXP_HIGHEST;
    const float t = x * EXP_LOG2E;
    const int n = static_cast<int>(t + std::copysign(0.5f, t));
    const float fn = static_cast<float>(n);
    float r = x - fn * EXP_LN2_HI;
    r = r - fn * EXP_LN2_LO;
    float p = EXP_C6;
    p = p * r + EXP_C5;
    p = p * r + EXP_C4;
    p = p * r + EXP_C3;
    p = p * r + EXP_C2;
    p = p * r + EXP_C1;
    p = p * r + EXP_C0;
    const std::uint32_t bits = static_cast<std::uint32_t>(n + 127) << 23;
    float scale;
    std::memcpy(&scale, &bits, 4);
    return given != given ? given : p * scale;   // what is not a number stays what it is
}

void expsPlain(float* x, int n) {
    for (int i = 0; i < n; i++) x[i] = expOne(x[i]);
}

void tilePlain(const float* A, const float* B, int K, float* C, int add) {
    float acc[TILE_ROWS][TILE_COLS];
    for (int r = 0; r < TILE_ROWS; r++) {
        for (int c = 0; c < TILE_COLS; c++) acc[r][c] = 0.0f;
    }
    for (int k = 0; k < K; k++) {
        const float* a = A + TILE_ROWS * k;
        const float* b = B + TILE_COLS * k;
        for (int r = 0; r < TILE_ROWS; r++) {
            const float ar = a[r];
            for (int c = 0; c < TILE_COLS; c++) acc[r][c] += ar * b[c];
        }
    }
    if (!add) {
        std::memcpy(C, acc, sizeof(acc));
        return;
    }
    for (int r = 0; r < TILE_ROWS; r++) {
        for (int c = 0; c < TILE_COLS; c++) C[r * TILE_COLS + c] = acc[r][c] + C[r * TILE_COLS + c];
    }
}

// The outputs of a row whose tap `off` columns from the window's left edge lies inside the picture:
// 0 <= ox * sw + off < W, cut to the row
inline void tapRange(int off, int sw, int W, int OW, int& lo, int& hi) {
    lo = off < 0 ? (-off + sw - 1) / sw : 0;
    hi = W - 1 - off < 0 ? 0 : (W - 1 - off) / sw + 1;
    if (hi > OW) hi = OW;
    if (lo > hi) lo = hi;
}

void depthwiseTapsPlain(const float* in, int H, int W, const float* w, int kh, int kw, int sh, int sw, int pt,
                        int pl, float start, float* out, int OH, int OW) {
    for (int oy = 0; oy < OH; oy++) {
        float* o = out + static_cast<size_t>(oy) * OW;
        for (int ox = 0; ox < OW; ox++) o[ox] = start;
        for (int ky = 0; ky < kh; ky++) {
            const int iy = oy * sh - pt + ky;
            if (iy < 0 || iy >= H) continue;
            const float* row = in + static_cast<size_t>(iy) * W;
            for (int kx = 0; kx < kw; kx++) {
                const float wv = w[ky * kw + kx];
                int lo, hi;
                const int off = kx - pl;
                tapRange(off, sw, W, OW, lo, hi);
                for (int ox = lo; ox < hi; ox++) o[ox] += wv * row[ox * sw + off];
            }
        }
    }
}

inline float columnsOne(const float* r0, const float* r1, const float* r2, const float* w, float start) {
    float a = r0[0] * w[0] + start;
    a = r1[0] * w[3] + a;
    a = r2[0] * w[6] + a;
    float b = r0[1] * w[1];
    b = r1[1] * w[4] + b;
    b = r2[1] * w[7] + b;
    float c = r0[2] * w[2];
    c = r1[2] * w[5] + c;
    c = r2[2] * w[8] + c;
    return (a + b) + c;
}

void depthwiseColumnsPlain(const float* r0, const float* r1, const float* r2, const float* w, float start, int step,
                           float* out, int n) {
    if (step == 1) {   // a loop of its own, which the compiler turns into four outputs at a time
        for (int i = 0; i < n; i++) out[i] = columnsOne(r0 + i, r1 + i, r2 + i, w, start);
        return;
    }
    for (int i = 0; i < n; i++) out[i] = columnsOne(r0 + i * step, r1 + i * step, r2 + i * step, w, start);
}

void gatherTapPlain(const float* from, long long plane, int channels, int step, float* to, int n) {
    for (int c = 0; c < channels; c++, from += plane, to += TILE_COLS) {
        for (int j = 0; j < n; j++) to[j] = from[static_cast<long long>(j) * step];
    }
}

void postOpPlain(float* x, int rows, int n, int stride, const PostOp* given, int row) {
    const PostOp& op = *given;
    for (int r = 0; r < rows; r++) {
        float* run = x + static_cast<size_t>(r) * stride;
        const float v = op.perRow ? op.perRow[row + r] : op.a;
        switch (op.kind) {
            case POST_ADD: for (int i = 0; i < n; i++) run[i] = run[i] + v; break;
            case POST_MUL: for (int i = 0; i < n; i++) run[i] = run[i] * v; break;
            case POST_SUB: for (int i = 0; i < n; i++) run[i] = run[i] - v; break;
            case POST_DIV: for (int i = 0; i < n; i++) run[i] = run[i] / v; break;
            case POST_CLIP:
                for (int i = 0; i < n; i++) {
                    const float t = run[i] > op.a ? run[i] : op.a;
                    run[i] = t < op.b ? t : op.b;
                }
                break;
            case POST_RELU: for (int i = 0; i < n; i++) run[i] = run[i] > 0.0f ? run[i] : 0.0f; break;
            case POST_HARDSWISH:
                for (int i = 0; i < n; i++) {
                    float t = run[i] + 3.0f;
                    t = t > 0.0f ? t : 0.0f;
                    t = t < 6.0f ? t : 6.0f;
                    run[i] = (run[i] * t) / 6.0f;
                }
                break;
            case POST_HARDSIGMOID:
                for (int i = 0; i < n; i++) {
                    float t = op.a * run[i];
                    t = t + op.b;
                    t = t < 1.0f ? t : 1.0f;
                    run[i] = t > 0.0f ? t : 0.0f;
                }
                break;
        }
    }
}

}  // namespace

const Kernels& plainKernels() {
    static const Kernels k = {"plain",       tilePlain,   depthwiseTapsPlain, depthwiseColumnsPlain,
                              gatherTapPlain, postOpPlain, expsPlain};
    return k;
}

bool cpuHasAvx() {
#if defined(_MSC_VER) && defined(_M_X64)
    int r[4];
    __cpuid(r, 1);
    const bool osxsave = (r[2] >> 27) & 1, avx = (r[2] >> 28) & 1;
    return osxsave && avx && (_xgetbv(0) & 6) == 6;   // the OS keeps the YMM registers
#elif defined(__GNUC__) && defined(__x86_64__)
    __builtin_cpu_init();
    return __builtin_cpu_supports("avx");
#else
    return false;
#endif
}

bool cpuHasAvx2Fma() {
#if defined(_MSC_VER) && defined(_M_X64)
    int r[4];
    __cpuid(r, 0);
    if (r[0] < 7) return false;
    __cpuid(r, 1);
    const bool fma = (r[2] >> 12) & 1, osxsave = (r[2] >> 27) & 1, avx = (r[2] >> 28) & 1;
    if (!fma || !osxsave || !avx) return false;
    if ((_xgetbv(0) & 6) != 6) return false;   // the OS keeps the YMM registers
    __cpuidex(r, 7, 0);
    return (r[1] >> 5) & 1;
#elif defined(__GNUC__) && defined(__x86_64__)
    __builtin_cpu_init();
    return __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma");
#else
    return false;
#endif
}

}  // namespace net
}  // namespace SCMiner
