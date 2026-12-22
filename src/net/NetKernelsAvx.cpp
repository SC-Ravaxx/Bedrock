// The engine's inner loops for a CPU that has AVX but not AVX2 with FMA (NetKernels.h) - Star Citizen needs AVX, so
// this is the table of every player's CPU that the AVX2 table does not serve. It is the plain table with loops that
// work eight numbers at a time put in for the plain ones - this file's and those of NetKernelsEight.h, as the table
// at the end lists them. Each does the plain loop's operations in the plain loop's order - a product is rounded,
// then the sum it goes into - so the table gives the plain table's bits, and the self-test holds it to that.
// The file is compiled for AVX and without contraction (CMakeLists.txt): nothing of it may be called before
// cpuHasAvx() has said that the CPU and the OS have it.
// Above the includes: the loops of NetKernelsEight.h are compiled in this file and stand under it as well
#ifdef _MSC_VER
#pragma fp_contract(off)
#endif

#include "NetKernels.h"
#include "NetKernelsEight.h"

#include <immintrin.h>

namespace SCMiner {
namespace net {

namespace {

// One number of the tile's left side times sixteen of its right side, added to that row's two sums of eight
inline void addRow(const float* a, __m256 b0, __m256 b1, __m256& sum0, __m256& sum1) {
    const __m256 v = _mm256_broadcast_ss(a);
    sum0 = _mm256_add_ps(sum0, _mm256_mul_ps(v, b0));
    sum1 = _mm256_add_ps(sum1, _mm256_mul_ps(v, b1));
}

// A row's two sums to their place in C, with what stands there added first where the tile adds
inline void rowOut(float* c, int add, __m256 sum0, __m256 sum1) {
    if (add) {
        sum0 = _mm256_add_ps(sum0, _mm256_loadu_ps(c));
        sum1 = _mm256_add_ps(sum1, _mm256_loadu_ps(c + 8));
    }
    _mm256_storeu_ps(c, sum0);
    _mm256_storeu_ps(c + 8, sum1);
}

void tileAvx(const float* A, const float* B, int K, float* C, int add) {
    __m256 c00 = _mm256_setzero_ps(), c01 = c00, c10 = c00, c11 = c00, c20 = c00, c21 = c00;
    __m256 c30 = c00, c31 = c00, c40 = c00, c41 = c00, c50 = c00, c51 = c00;
    for (int k = 0; k < K; k++) {
        const float* a = A + TILE_ROWS * k;
        const __m256 b0 = _mm256_loadu_ps(B + TILE_COLS * k), b1 = _mm256_loadu_ps(B + TILE_COLS * k + 8);
        addRow(a + 0, b0, b1, c00, c01);
        addRow(a + 1, b0, b1, c10, c11);
        addRow(a + 2, b0, b1, c20, c21);
        addRow(a + 3, b0, b1, c30, c31);
        addRow(a + 4, b0, b1, c40, c41);
        addRow(a + 5, b0, b1, c50, c51);
    }
    rowOut(C, add, c00, c01);
    rowOut(C + TILE_COLS, add, c10, c11);
    rowOut(C + 2 * TILE_COLS, add, c20, c21);
    rowOut(C + 3 * TILE_COLS, add, c30, c31);
    rowOut(C + 4 * TILE_COLS, add, c40, c41);
    rowOut(C + 5 * TILE_COLS, add, c50, c51);
}

// Copies only: sixteen values side by side are two loads; sixteen at every second place are eight loads of four with
// every second of each pair of loads kept - the last two loads end at the last value wanted, from[30], and read
// nothing behind it
void gatherTapAvx(const float* from, long long plane, int channels, int step, float* to, int n) {
    if (step == 1 && n == TILE_COLS) {
        for (int c = 0; c < channels; c++, from += plane, to += TILE_COLS) {
            _mm256_storeu_ps(to, _mm256_loadu_ps(from));
            _mm256_storeu_ps(to + 8, _mm256_loadu_ps(from + 8));
        }
        return;
    }
    if (step == 2 && n == TILE_COLS) {
        constexpr int first = _MM_SHUFFLE(2, 0, 2, 0), second = _MM_SHUFFLE(3, 1, 3, 1);
        for (int c = 0; c < channels; c++, from += plane, to += TILE_COLS) {
            _mm_storeu_ps(to, _mm_shuffle_ps(_mm_loadu_ps(from), _mm_loadu_ps(from + 4), first));
            _mm_storeu_ps(to + 4, _mm_shuffle_ps(_mm_loadu_ps(from + 8), _mm_loadu_ps(from + 12), first));
            _mm_storeu_ps(to + 8, _mm_shuffle_ps(_mm_loadu_ps(from + 16), _mm_loadu_ps(from + 20), first));
            _mm_storeu_ps(to + 12, _mm_shuffle_ps(_mm_loadu_ps(from + 23), _mm_loadu_ps(from + 27), second));
        }
        return;
    }
    for (int c = 0; c < channels; c++, from += plane, to += TILE_COLS) {
        for (int j = 0; j < n; j++) to[j] = from[static_cast<long long>(j) * step];
    }
}

// The plain table with the loops for eight numbers at a time in it; e^x stays the plain one
Kernels avxTable() {
    Kernels table = plainKernels();
    table.name = "avx";
    table.tile = tileAvx;
    table.depthwiseTaps = depthwiseTapsEight;
    table.gatherTap = gatherTapAvx;
    table.postOp = postOpEight;
    return table;
}

}  // namespace

const Kernels& avxKernels() {
    static const Kernels k = avxTable();
    return k;
}

}  // namespace net
}  // namespace SCMiner
