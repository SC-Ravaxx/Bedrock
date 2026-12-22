// The engine's inner loops for a CPU that has AVX but not AVX2 with FMA (NetKernels.h) - Star Citizen needs AVX, so
// this is the table of every player's CPU that the AVX2 table does not serve. It is the plain table with the product
// tile eight numbers at a time: each product is rounded, then the sum it goes into, number for number what the plain
// tile does in the same order - so the table gives the plain table's bits, and the self-test holds it to that.
// The file is compiled for AVX and without contraction (CMakeLists.txt): nothing of it may be called before
// cpuHasAvx() has said that the CPU and the OS have it.
#include "NetKernels.h"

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

// The plain table with this file's tile in it
Kernels plainWithTile() {
    Kernels table = plainKernels();
    table.name = "avx";
    table.tile = tileAvx;
    return table;
}

}  // namespace

const Kernels& avxKernels() {
    static const Kernels k = plainWithTile();
    return k;
}

}  // namespace net
}  // namespace SCMiner
