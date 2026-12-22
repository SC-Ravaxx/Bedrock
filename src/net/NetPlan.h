// The plan a model is run by (NetModel.h): the values the graph passes along, the steps that make them and the
// working buffers the steps write into - built once by loadOnnx (NetPlan.cpp), run by a Runner (NetRun.cpp).
#pragma once

#include "NetKernels.h"
#include "NetModel.h"

#include <deque>
#include <vector>

namespace SCMiner {
namespace net {

enum class StepKind {
    Conv,               // a convolution as a matrix product: the packed weights times the gathered picture; its
                        // bias is the first of its post ops
    Depthwise,          // a convolution of each channel on its own
    MatMulConst,        // rows times a constant matrix
    MatMul,             // rows times rows, stack by stack
    Binary,             // + - * / of two values, the smaller spread over the larger
    Sigmoid,            // 1 / (1 + e^-x)
    Sqrt,
    Square,             // x * x (the graphs' Pow with the exponent 2)
    Copy,               // the same numbers in a new shape (Reshape, Squeeze), or for post ops alone
    Transpose,
    Slice,              // a run of one dimension
    Concat,
    GlobalAveragePool,
    AveragePool,
    ReduceMeanLast,     // the mean over the last dimension
    SoftmaxLast,        // softmax over the last dimension
    ResizeNearest,      // every cell repeated a whole number of times down and across
};

enum BinaryOp : int { BIN_ADD, BIN_SUB, BIN_MUL, BIN_DIV };

struct Value {
    std::vector<int> shape;
    size_t count = 0;
    const float* fixed = nullptr;   // a constant's numbers (the model's own)
    int slot = -1;                  // the working buffer a computed value lives in
    bool input = false;             // the graph's input: the caller's numbers
};

struct Step {
    StepKind kind = StepKind::Copy;
    std::vector<int> in;            // the values it reads
    int out = -1;                   // the value it writes
    // On the output's way out, fused into the pass that wrote it. A row is a channel for the convolutions; every
    // other step takes scalars only
    std::vector<PostOp> post;

    // Convolutions and pools: the picture in and out, the window
    int cin = 0, cout = 0, H = 0, W = 0, OH = 0, OW = 0;
    int kh = 1, kw = 1, sh = 1, sw = 1, pt = 0, pl = 0, dh = 1, dw = 1;
    // Products: K terms to a number (Conv: cin * kh * kw; the matrix products: the shared dimension), R rows of
    // the left side and N columns of the right side to a stack, `stacks` of them (the matrix products)
    int K = 0, R = 0, N = 0, stacks = 1;
    const float* weights = nullptr; // packed for the step (the model's own)
    const float* start = nullptr;   // what the sums start from. Depthwise: a channel's bias. MatMulConst: a column's
                                    // bias, in blocks of sixteen as the matrix is (null: 0)
    bool byColumns = false;         // Depthwise: summed by the window's columns (Kernels::depthwiseColumns), not by
                                    // its taps
    int op = 0;                     // Binary: which
    std::vector<int> perm;          // Transpose
    int axis = 0, from = 0;         // Slice: the dimension and its first index taken; Concat: the dimension
};

class Model {
public:
    Model() = default;
    Model(const Model&) = delete;   // the values and steps point into `fixed`
    Model& operator=(const Model&) = delete;

    std::vector<Value> values;
    std::vector<Step> steps;
    std::vector<size_t> slots;              // the working buffers' sizes, in floats
    std::deque<std::vector<float>> fixed;   // constants and packed weights (a deque: growing it moves none of them)
    int input = -1, output = -1;

    const float* keep(std::vector<float>&& numbers) {
        fixed.push_back(std::move(numbers));
        return fixed.back().data();
    }
};

}  // namespace net
}  // namespace SCMiner
