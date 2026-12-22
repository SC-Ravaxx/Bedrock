// The engine's inner loops (src/net/), one table per instruction set, picked at run time: one with AVX2 and FMA, one
// for a CPU with AVX alone (Star Citizen itself needs AVX, not AVX2) and a plain one every x64 CPU runs. This header
// is all a fast table's file sees of the engine besides NetExp.h's constants and the loops of NetKernelsEight.h,
// which such a file compiles for itself alone: plain C types only, so no inline code of a shared header is compiled
// for one instruction set and handed to another's path.
//
// What a table's loops promise: every output number is made by the same operations in the same order wherever it
// stands in a tile, a row or a run - so a result depends on the bytes and on the table, never on how the work was cut
// up or on the thread that did it. The AVX2 table differs from the plain one in one thing only: where a loop below
// says "fused", it rounds a product and the sum it goes into once (fused multiply-add) and the plain table twice.
// Everything else - the depthwise sum by taps, the post ops, e^x - is done op for op alike and gives the same bits
// in both. The AVX table fuses nothing: it gives the plain table's bits throughout.
//
// All this is said of results that are numbers. A result that is not a number in the plain table is not a number
// in the AVX table, and not in the AVX2 table where it fuses nothing; in a fused loop, where a product passes the
// largest float, the two tables can end apart - a number, an infinity or what is not a number in the one, another
// of the three in the other. Where two values that are not numbers and have different bits meet in a sum or a
// product, the one that comes out is picked by the order the compiler gave the two operands - it can differ between
// tables, between places in a run and between compilers. A Clip, a ReLU and a hard sigmoid make a number of what
// is not a number, the same one in every table.
//
// The orders of the sums are those of OpenCV's dnn module (4.10) on a CPU with AVX2 and FMA, which read these nets
// before the engine did: given the same numbers in, a tile, a depthwise sum and a post op give dnn's bits for the
// shapes these nets have (for other shapes dnn has loops of its own, which the engine does not follow).
#pragma once

#include <cstddef>

namespace SCMiner {
namespace net {

// The product tile (Kernels::tile): six rows of the left side by sixteen columns of the right side
constexpr int TILE_ROWS = 6, TILE_COLS = 16;

// The ops a step's output goes through on its way out, fused into the pass that wrote it (the graphs' affine
// blocks, hardswish, a bias, ReLU): one kind, with a scalar or a value per row
enum PostKind : int {
    POST_ADD = 0,          // x + v
    POST_MUL = 1,          // x * v
    POST_SUB = 2,          // x - v
    POST_DIV = 3,          // x / v
    POST_CLIP = 4,         // min(max(x, a), b)
    POST_RELU = 5,         // max(x, 0)
    POST_HARDSWISH = 6,    // x * clip(x + 3, 0, 6) / 6, in that order (the graphs' Add, Clip, Mul, Div)
    POST_HARDSIGMOID = 7,  // max(0, min(1, a * x + b))
};

struct PostOp {
    int kind;
    float a, b;            // the scalar (a), or clip's bounds (a, b), or hard sigmoid's alpha and beta
    const float* perRow;   // ADD: a value per output row in place of a - a convolution's bias (null: none)
};

struct Kernels {
    const char* name;
    // S[r][c] = the sum over k of A[k][r] * B[k][c], from 0, the terms added one by one from k = 0 up (fused), for
    // the six rows and sixteen columns of a tile: A packed six to a step ([K][6]), B sixteen to a step ([K][16]),
    // both zero-padded. C, [6][16], becomes S - or S + C where `add` is not 0
    void (*tile)(const float* A, const float* B, int K, float* C, int add);
    // One channel of a depthwise convolution with zero padding, by taps: out = start, then for ky and in it kx from
    // 0 up out = out + w[ky][kx] * in[iy][ix], the taps outside the picture left out. Every product is rounded on
    // its own in every table. The padding above and on the left, pt and pl, is not below zero (the plan refuses a
    // convolution with such a pad)
    void (*depthwiseTaps)(const float* in, int H, int W, const float* w, int kh, int kw, int sh, int sw, int pt,
                          int pl, float start, float* out, int OH, int OW);
    // n outputs side by side of a depthwise window of three by three whose taps all lie inside the three rows
    // given, by the window's columns: output i, its window's left column at x = i * step, is (a + b) + c with
    // a = start + r0[x] * w[0], then + r1[x] * w[3], then + r2[x] * w[6]; b = r0[x + 1] * w[1], then
    // + r1[x + 1] * w[4], then + r2[x + 1] * w[7]; c the same one column on with w[2], w[5], w[8]. Every "+" with
    // its product is fused; the first products of b and c are rounded on their own
    void (*depthwiseColumns)(const float* r0, const float* r1, const float* r2, const float* w, float start, int step,
                             float* out, int n);
    // A convolution's numbers for one tap of n outputs side by side: n values from `from` on, every `step`-th, to
    // `to` - for each of `channels` planes, the planes `plane` values apart in `from`, their rows TILE_COLS in `to`
    void (*gatherTap)(const float* from, long long plane, int channels, int step, float* to, int n);
    // One post op on `rows` runs of n values each, a run `stride` values after the one before it, the first of
    // them output row `row`
    void (*postOp)(float* x, int rows, int n, int stride, const PostOp* op, int row);
    // x[i] = e^x[i] (NetExp.h)
    void (*exps)(float* x, int n);
};

// The plain table and the two fast ones. A fast one's file is compiled for its instruction set: nothing of it, its
// function here included, may be called before cpuHasAvx2Fma() - for the AVX table cpuHasAvx() - has said that the
// CPU and the OS have it
const Kernels& plainKernels();
const Kernels& avxKernels();
const Kernels& avx2Kernels();
bool cpuHasAvx();
bool cpuHasAvx2Fma();

}  // namespace net
}  // namespace SCMiner
