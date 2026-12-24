// Runner (NetModel.h): one forward pass, step by step over the plan (NetPlan.h). The products - convolutions and
// matrix products, nearly all of a pass - go through the kernel table's tile; the loops over them run on OpenCV's
// thread pool, cut into stripes of whole units (a block of sixteen output cells, a channel, a row), and every unit
// is worked out the same way whichever stripe or thread takes it. What is left is written here once, one IEEE
// operation at a time, and is the same for every table.
#include "NetFloatMode.h"
#include "NetModel.h"
#include "NetPlan.h"

#include <opencv2/core.hpp>
#include <opencv2/core/utility.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

namespace SCMiner {
namespace net {

namespace {

// dnn's convolution starts its sum anew every 256 terms and adds the partial sums in order; so does this one - the
// two then round alike - and a block of that many terms stays in the first-level cache while every output channel
// takes its turn at it
constexpr int CONV_TERMS_A_SUM = 256;
// dnn's matrix product starts anew every 128 terms and adds each partial sum to the output, which begins at the
// bias: of these nets' products only the two with 240 terms have a second sum
constexpr int MATMUL_TERMS_A_SUM = 128;

// A loop is cut into a stripe for about every this many multiply-adds, and stays on its thread below two of them.
// Measured on 4 cores (Xeon 2.3 GHz) at 2 and 4 threads, both kinds of net, three rounds each: from 8,192 to 262,144
// the time of a pass is the same within the machine's noise; from 524,288 on it rises (line net, 4 threads: 11.0 ms,
// then 12.6 ms, 16.6 ms at 1,048,576). The value lies in the flat range, well away from its slow end
constexpr double WORK_A_STRIPE = 32768.0;
// The work of one number of a softmax, counted in a simple loop's numbers: on one thread the line net's last step
// takes 1.2 ns a number (0.33 ms for its 265,000), a Copy step 0.18 ns a number for each thing done to it (the
// finder's first: 0.197 ms for 368,640 numbers copied and worked by two ops)
constexpr double SOFTMAX_WORK_A_NUMBER = 8.0;

// Floats on a cache line's boundary
class Floats {
public:
    explicit Floats(size_t count)
        : memory_(static_cast<float*>(cv::fastMalloc((count ? count : 1) * sizeof(float)))) {}
    ~Floats() { cv::fastFree(memory_); }
    Floats(const Floats&) = delete;
    Floats& operator=(const Floats&) = delete;
    float* data() const { return memory_; }

private:
    float* memory_;
};

// Working memory for a stripe of a loop: taken for the stripe and given back, so there are as many blocks as
// stripes ever ran at once
class StripeMemory {
public:
    void size(size_t floats) { floats_ = floats; }
    float* take() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (free_.empty()) {
            blocks_.push_back(std::make_unique<Floats>(floats_));
            return blocks_.back()->data();
        }
        float* block = free_.back();
        free_.pop_back();
        return block;
    }
    void give(float* block) {
        std::lock_guard<std::mutex> lock(mutex_);
        free_.push_back(block);
    }

private:
    std::mutex mutex_;
    size_t floats_ = 0;
    std::vector<std::unique_ptr<Floats>> blocks_;
    std::vector<float*> free_;
};

// A loop over `units`, each of about `work` multiply-adds: body(first, end) for stripes of them, on OpenCV's thread
// pool where the loop is worth it - in `threads` stripes at most, where that is not 0
template <typename Body>
void inStripes(int units, double work, int threads, const Body& body) {
    double stripes = (std::min)(static_cast<double>(units), units * work / WORK_A_STRIPE);
    if (threads > 0) stripes = (std::min)(stripes, static_cast<double>(threads));
    if (stripes < 2.0) {
        FloatMode mode;
        body(0, units);
        return;
    }
    cv::parallel_for_(cv::Range(0, units), [&body](const cv::Range& range) {
        FloatMode mode;
        body(range.start, range.end);
    }, stripes);
}

// The picture's numbers under the windows of n outputs from output `first` on, a row of sixteen for every term of
// the sum: B[k][j] with k = (ky * kw + kx) * cin + ci, zero outside the picture and past the n outputs. The outputs
// are taken run by run - those of the block that lie in one row of the output: a tap of a run is one stretch of a
// row of the picture, every s.sw-th number of it
void gather(const Step& s, const Kernels& kernels, const float* in, int first, int n, float* B) {
    const long long plane = static_cast<long long>(s.H) * s.W;
    for (int k = 0; n < TILE_COLS && k < s.K; k++) std::fill(B + k * TILE_COLS + n, B + (k + 1) * TILE_COLS, 0.0f);
    int oy = first / s.OW, ox = first % s.OW;
    for (int j = 0; j < n; oy++, ox = 0) {
        const int run = (std::min)(n - j, s.OW - ox);
        for (int ky = 0; ky < s.kh; ky++) {
            const int iy = oy * s.sh - s.pt + ky * s.dh;
            for (int kx = 0; kx < s.kw; kx++) {
                // the run's outputs whose tap lies inside the picture: from `inside` up to `end`; the tap of the
                // run's first output is at column ix
                const int ix = ox * s.sw - s.pl + kx * s.dw;
                int inside = ix < 0 ? (-ix + s.sw - 1) / s.sw : 0, end = run;
                if (ix + (run - 1) * s.sw >= s.W) end = ix >= s.W ? 0 : (s.W - 1 - ix) / s.sw + 1;
                if (iy < 0 || iy >= s.H || inside > end) inside = end = 0;
                float* rows = B + static_cast<size_t>(ky * s.kw + kx) * s.cin * TILE_COLS + j;
                if (inside > 0 || end < run) {
                    for (int ci = 0; ci < s.cin; ci++) std::fill_n(rows + ci * TILE_COLS, run, 0.0f);
                }
                if (end > inside) {
                    kernels.gatherTap(in + (static_cast<long long>(iy) * s.W + ix + inside * s.sw), plane, s.cin, s.sw,
                                      rows + inside, end - inside);
                }
            }
        }
        j += run;
    }
}

// Rows of a matrix, [rows][K], six to a tile for the tile's left side: A[tile][k][6], the rows past the last zero
void packRows(const float* matrix, int rows, int K, float* A) {
    const int tiles = (rows + TILE_ROWS - 1) / TILE_ROWS;
    std::fill(A, A + static_cast<size_t>(tiles) * K * TILE_ROWS, 0.0f);
    for (int r = 0; r < rows; r++) {
        float* tile = A + static_cast<size_t>(r / TILE_ROWS) * K * TILE_ROWS + r % TILE_ROWS;
        const float* from = matrix + static_cast<size_t>(r) * K;
        for (int k = 0; k < K; k++) tile[static_cast<size_t>(k) * TILE_ROWS] = from[k];
    }
}

// Columns of a matrix, [K][N], sixteen to a block for the tile's right side: B[block][k][16], the columns past the
// last zero
void packColumns(const float* matrix, int K, int N, float* B) {
    const int blocks = (N + TILE_COLS - 1) / TILE_COLS;
    std::fill(B, B + static_cast<size_t>(blocks) * K * TILE_COLS, 0.0f);
    for (int k = 0; k < K; k++) {
        const float* from = matrix + static_cast<size_t>(k) * N;
        for (int n = 0; n < N; n++) {
            B[(static_cast<size_t>(n / TILE_COLS) * K + k) * TILE_COLS + n % TILE_COLS] = from[n];
        }
    }
}

// The largest of n numbers. Eight running maxima side by side, so the loop is not one long chain; the largest is
// the same whichever way it is found
float largest(const float* x, int n) {
    float most[8];
    for (int j = 0; j < 8; j++) most[j] = x[0];
    int i = 0;
    for (; i + 8 <= n; i += 8) {
        for (int j = 0; j < 8; j++) most[j] = x[i + j] > most[j] ? x[i + j] : most[j];
    }
    for (; i < n; i++) most[0] = x[i] > most[0] ? x[i] : most[0];
    for (int j = 1; j < 8; j++) most[0] = most[j] > most[0] ? most[j] : most[0];
    return most[0];
}

// The sum of n numbers in the order dnn's softmax adds them: four sums side by side, number i into sum i mod 4,
// then (first + third) + (second + fourth). The order matters more than any last bit of an e^x: thousands of small
// numbers added to a large one round differently in every order, by up to 1e-6 of the sum
float sumOfFour(const float* x, int n) {
    float sum[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    int i = 0;
    for (; i + 4 <= n; i += 4) {
        for (int j = 0; j < 4; j++) sum[j] += x[i + j];
    }
    for (int j = 0; i < n; i++, j++) sum[j] += x[i];
    return (sum[0] + sum[2]) + (sum[1] + sum[3]);
}

// One tile of a matrix product in dnn's order: the sums begin at `start` - a row of sixteen for each of the tile's
// rows, null for 0 - and take at most MATMUL_TERMS_A_SUM terms at a time
void productTile(const Kernels& kernels, const float* A, const float* B, int K, const float* start, float* sums) {
    for (int r = 0; start && r < TILE_ROWS; r++) std::memcpy(sums + r * TILE_COLS, start, TILE_COLS * sizeof(float));
    for (int k = 0; k < K; k += MATMUL_TERMS_A_SUM) {
        kernels.tile(A + static_cast<size_t>(k) * TILE_ROWS, B + static_cast<size_t>(k) * TILE_COLS,
                     (std::min)(MATMUL_TERMS_A_SUM, K - k), sums, start || k > 0);
    }
}

// One output of a three-by-three depthwise window that is summed term by term, the window's left column at column x
// of a picture W wide: the nine products in reading order, every one rounded on its own, then the bias. A column
// left of the picture has no term. A column right of it has the term dnn gives it: the row's first number times the
// weight times 0 - a zero with that product's sign, so that also a sum of nothing but zeros gets dnn's sign
float termByTerm(const float* const rows[3], const float* w, int x, int W, float bias) {
    float sum = 0.0f;
    bool begun = false;
    for (int k = 0; k < 9; k++) {
        const float* row = rows[k / 3];
        const int column = x + k % 3;
        if (column < 0) continue;
        const float product = column < W ? row[column] * w[k] : row[0] * w[k] * 0.0f;
        sum = begun ? sum + product : product;
        begun = true;
    }
    return sum + bias;
}

// One channel of a depthwise convolution of three by three in dnn's order (its loop for CPUs with AVX): a row of
// the window above or below the picture keeps its place with weights of 0; the outputs whose window lies inside the
// picture's width are summed by the window's columns (Kernels::depthwiseColumns); the output at a padded left edge
// and those from dnn's last full window on, which dnn works out one at a time, are summed term by term
// (termByTerm) - the same in every table
void depthwiseByColumns(const Step& s, const Kernels& kernels, const float* in, const float* weights, float bias,
                        float* out) {
    const int first = s.pl > 0 ? 1 : 0;
    const int inside = (std::min)(s.OW, (s.W - 2 + s.pl) / s.sw);   // dnn's count of outputs before its right edge
    for (int oy = 0; oy < s.OH; oy++) {
        const int iy = oy * s.sh - s.pt;
        const float* r[3];
        float w[9];
        for (int ky = 0; ky < 3; ky++) {
            const bool inPicture = iy + ky >= 0 && iy + ky < s.H;
            // outside: the numbers of the window's middle row, times 0
            r[ky] = in + static_cast<size_t>(inPicture ? iy + ky : std::clamp(iy + 1, 0, s.H - 1)) * s.W;
            for (int kx = 0; kx < 3; kx++) w[ky * 3 + kx] = inPicture ? weights[ky * 3 + kx] : 0.0f;
        }
        float* o = out + static_cast<size_t>(oy) * s.OW;
        if (first) o[0] = termByTerm(r, w, -s.pl, s.W, bias);
        const int x = first * s.sw - s.pl;
        kernels.depthwiseColumns(r[0] + x, r[1] + x, r[2] + x, w, bias, s.sw, o + first, inside - first);
        for (int ox = inside; ox < s.OW; ox++) o[ox] = termByTerm(r, w, ox * s.sw - s.pl, s.W, bias);
    }
}

// One run of the last dimension of a + - * / step: each side either moves along with the output or stays on its one
// number
template <typename Op>
void binaryRun(const float* a, bool moveA, const float* b, bool moveB, float* out, int n, Op op) {
    if (moveA && moveB) {
        for (int i = 0; i < n; i++) out[i] = op(a[i], b[i]);
    } else if (moveA) {
        const float right = *b;
        for (int i = 0; i < n; i++) out[i] = op(a[i], right);
    } else if (moveB) {
        const float left = *a;
        for (int i = 0; i < n; i++) out[i] = op(left, b[i]);
    } else {
        const float both = op(*a, *b);
        for (int i = 0; i < n; i++) out[i] = both;
    }
}

// A block's sums, a row of sixteen for each of `rows` output rows, to their n places in the output, whose rows lie
// `apart` values from one another. A whole block's sixteen are a count the compiler knows: moved in place, no call
void sumsOut(const float* sums, int rows, int n, float* out, size_t apart) {
    if (n == TILE_COLS) {
        for (int r = 0; r < rows; r++) std::memcpy(out + r * apart, sums + r * TILE_COLS, TILE_COLS * sizeof(float));
        return;
    }
    for (int r = 0; r < rows; r++) std::memcpy(out + r * apart, sums + r * TILE_COLS, n * sizeof(float));
}

// The post ops on `rows` runs of n values each, a run `stride` values after the one before it, the first of them
// output row `row`: every op over all of them before the next op
void postOps(const Kernels& kernels, const std::vector<PostOp>& ops, float* x, int rows, int n, int stride, int row) {
    for (const PostOp& op : ops) kernels.postOp(x, rows, n, stride, &op, row);
}

// How far a value of `shape` moves in its numbers for one step along each of the output's `rank` dimensions: its
// own stride where it has the dimension in full, 0 where it has one index there (or no such dimension) and is
// spread over the output's
std::vector<size_t> spreadStrides(const std::vector<int>& shape, size_t rank) {
    std::vector<size_t> strides(rank, 0);
    size_t stride = 1;
    for (size_t d = 0; d < shape.size(); d++) {
        const size_t mine = shape.size() - 1 - d;
        strides[rank - 1 - d] = shape[mine] == 1 ? 0 : stride;
        stride *= static_cast<size_t>(shape[mine]);
    }
    return strides;
}

}  // namespace

struct Runner::Impl {
    std::shared_ptr<const Model> model;
    const Kernels* kernels = nullptr;
    std::vector<std::unique_ptr<Floats>> slots;
    StripeMemory stripeMemory;          // a convolution's gathered block and its sums
    std::unique_ptr<Floats> rows, columns;   // a matrix product's packed sides
    const float* input = nullptr;
    int threads = 0;                    // of the run in hand (Runner::run)

    const float* numbers(int value) const {
        const Value& v = model->values[value];
        if (v.input) return input;
        return v.fixed ? v.fixed : slots[v.slot]->data();
    }
    float* target(int value) const { return slots[model->values[value].slot]->data(); }

    void run(const Step& step);
    void conv(const Step& s, const float* in, float* out);
    void depthwise(const Step& s, const float* in, float* out);
    void matMulConst(const Step& s, const float* in, float* out);
    void matMul(const Step& s, const float* a, const float* b, float* out);
    void binary(const Step& s, float* out);
    void sigmoid(const float* in, float* out, size_t count);
    void softmaxLast(const Step& s, const float* in, float* out);
    void copy(const Step& s, const float* in, float* out, size_t count);
    void transpose(const Step& s, const float* in, float* out);
    void slice(const Step& s, const float* in, float* out);
    void concat(const Step& s, float* out);
    void averagePool(const Step& s, const float* in, float* out);
    void globalAveragePool(const Step& s, const float* in, float* out);
    void reduceMeanLast(const Step& s, const float* in, float* out);
    void resizeNearest(const Step& s, const float* in, float* out);
};

void Runner::Impl::conv(const Step& s, const float* in, float* out) {
    const int plane = s.OH * s.OW, blocks = (plane + TILE_COLS - 1) / TILE_COLS;
    const int tiles = (s.cout + TILE_ROWS - 1) / TILE_ROWS;
    const size_t tileFloats = static_cast<size_t>(TILE_ROWS) * TILE_COLS;
    inStripes(blocks, static_cast<double>(s.K) * TILE_COLS * s.cout, threads, [&](int firstBlock, int endBlock) {
        float* B = stripeMemory.take();
        float* sums = B + static_cast<size_t>(s.K) * TILE_COLS;
        for (int block = firstBlock; block < endBlock; block++) {
            const int first = block * TILE_COLS, n = (std::min<int>)(TILE_COLS, plane - first);
            gather(s, *kernels, in, first, n, B);
            for (int k = 0; k < s.K; k += CONV_TERMS_A_SUM) {
                const int terms = (std::min)(CONV_TERMS_A_SUM, s.K - k);
                for (int t = 0; t < tiles; t++) {
                    kernels->tile(s.weights + (static_cast<size_t>(t) * s.K + k) * TILE_ROWS,
                                  B + static_cast<size_t>(k) * TILE_COLS, terms, sums + t * tileFloats, k > 0);
                }
            }
            postOps(*kernels, s.post, sums, s.cout, n, TILE_COLS, 0);
            sumsOut(sums, s.cout, n, out + first, plane);
        }
        stripeMemory.give(B);
    });
}

void Runner::Impl::depthwise(const Step& s, const float* in, float* out) {
    const size_t planeIn = static_cast<size_t>(s.H) * s.W, planeOut = static_cast<size_t>(s.OH) * s.OW;
    inStripes(s.cout, static_cast<double>(s.K) * static_cast<double>(planeOut), threads, [&](int firstChannel, int endChannel) {
        for (int c = firstChannel; c < endChannel; c++) {
            float* plane = out + c * planeOut;
            const float* weights = s.weights + static_cast<size_t>(c) * s.K;
            if (s.byColumns) {
                depthwiseByColumns(s, *kernels, in + c * planeIn, weights, s.start[c], plane);
            } else {
                kernels->depthwiseTaps(in + c * planeIn, s.H, s.W, weights, s.kh, s.kw, s.sh, s.sw, s.pt, s.pl,
                                       s.start[c], plane, s.OH, s.OW);
            }
            postOps(*kernels, s.post, plane, 1, static_cast<int>(planeOut), 0, c);
        }
    });
}

// Rows times a constant matrix: the rows packed six to a tile here, the matrix sixteen columns to a block at load
void Runner::Impl::matMulConst(const Step& s, const float* in, float* out) {
    const int rowTiles = (s.R + TILE_ROWS - 1) / TILE_ROWS, blocks = (s.N + TILE_COLS - 1) / TILE_COLS;
    float* A = rows->data();
    packRows(in, s.R, s.K, A);
    inStripes(blocks, static_cast<double>(s.K) * TILE_COLS * s.R, threads, [&](int firstBlock, int endBlock) {
        float sums[TILE_ROWS * TILE_COLS];
        for (int block = firstBlock; block < endBlock; block++) {
            const int first = block * TILE_COLS, n = (std::min<int>)(TILE_COLS, s.N - first);
            const float* B = s.weights + static_cast<size_t>(block) * s.K * TILE_COLS;
            for (int t = 0; t < rowTiles; t++) {
                const int firstRow = t * TILE_ROWS, rowsHere = (std::min)(TILE_ROWS, s.R - firstRow);
                productTile(*kernels, A + static_cast<size_t>(t) * s.K * TILE_ROWS, B, s.K,
                            s.start ? s.start + first : nullptr, sums);
                postOps(*kernels, s.post, sums, rowsHere, n, TILE_COLS, firstRow);
                sumsOut(sums, rowsHere, n, out + static_cast<size_t>(firstRow) * s.N + first, s.N);
            }
        }
    });
}

// Rows times rows, stack by stack: both sides packed here
void Runner::Impl::matMul(const Step& s, const float* a, const float* b, float* out) {
    const int rowTiles = (s.R + TILE_ROWS - 1) / TILE_ROWS, blocks = (s.N + TILE_COLS - 1) / TILE_COLS;
    float* A = rows->data();
    float* B = columns->data();
    float sums[TILE_ROWS * TILE_COLS];
    for (int stack = 0; stack < s.stacks; stack++) {
        packRows(a + static_cast<size_t>(stack) * s.R * s.K, s.R, s.K, A);
        packColumns(b + static_cast<size_t>(stack) * s.K * s.N, s.K, s.N, B);
        float* to = out + static_cast<size_t>(stack) * s.R * s.N;
        for (int block = 0; block < blocks; block++) {
            const int first = block * TILE_COLS, n = (std::min<int>)(TILE_COLS, s.N - first);
            for (int t = 0; t < rowTiles; t++) {
                const int firstRow = t * TILE_ROWS, rowsHere = (std::min)(TILE_ROWS, s.R - firstRow);
                productTile(*kernels, A + static_cast<size_t>(t) * s.K * TILE_ROWS,
                            B + static_cast<size_t>(block) * s.K * TILE_COLS, s.K, nullptr, sums);
                sumsOut(sums, rowsHere, n, to + static_cast<size_t>(firstRow) * s.N + first, s.N);
            }
        }
    }
}

// a + - * / b, the smaller spread over the larger: the output's last dimension run by run, the dimensions before
// it counted up like a mileage counter
void Runner::Impl::binary(const Step& s, float* out) {
    const Value& va = model->values[s.in[0]];
    const Value& vb = model->values[s.in[1]];
    const std::vector<int>& shape = model->values[s.out].shape;
    const size_t rank = shape.size();
    const std::vector<size_t> stridesA = spreadStrides(va.shape, rank), stridesB = spreadStrides(vb.shape, rank);
    const float* a = numbers(s.in[0]);
    const float* b = numbers(s.in[1]);
    const int n = rank ? shape[rank - 1] : 1;
    const bool moveA = rank && stridesA[rank - 1], moveB = rank && stridesB[rank - 1];
    std::vector<int> index(rank, 0);
    size_t atA = 0, atB = 0;
    const size_t runs = model->values[s.out].count / n;
    for (size_t run = 0; run < runs; run++, out += n) {
        switch (s.op) {
            case BIN_ADD: binaryRun(a + atA, moveA, b + atB, moveB, out, n, [](float x, float y) { return x + y; });
                break;
            case BIN_SUB: binaryRun(a + atA, moveA, b + atB, moveB, out, n, [](float x, float y) { return x - y; });
                break;
            case BIN_MUL: binaryRun(a + atA, moveA, b + atB, moveB, out, n, [](float x, float y) { return x * y; });
                break;
            default: binaryRun(a + atA, moveA, b + atB, moveB, out, n, [](float x, float y) { return x / y; });
                break;
        }
        // one further in the dimensions before the last
        for (size_t d = rank < 2 ? 0 : rank - 1; d-- > 0;) {
            atA += stridesA[d], atB += stridesB[d];
            if (++index[d] < shape[d]) break;
            atA -= stridesA[d] * shape[d], atB -= stridesB[d] * shape[d];
            index[d] = 0;
        }
    }
}

// 1 / (1 + e^-x) the way dnn takes it: from e^-|x|, which never overflows - 1 / (1 + e) for x >= 0, e / (1 + e)
// below
void Runner::Impl::sigmoid(const float* in, float* out, size_t count) {
    for (size_t i = 0; i < count; i++) out[i] = in[i] < 0.0f ? in[i] : -in[i];
    kernels->exps(out, static_cast<int>(count));
    for (size_t i = 0; i < count; i++) {
        const float e = out[i];
        const float over = in[i] >= 0.0f ? 1.0f : e;
        out[i] = over / (1.0f + e);
    }
}

// Softmax over the last dimension, in dnn's steps: every number less the row's largest, e^ of that, and each times
// one over their sum
void Runner::Impl::softmaxLast(const Step& s, const float* in, float* out) {
    const std::vector<int>& shape = model->values[s.out].shape;
    const int n = shape.back();
    const int runs = static_cast<int>(model->values[s.out].count / n);
    inStripes(runs, n * SOFTMAX_WORK_A_NUMBER, threads, [&](int firstRow, int endRow) {
        for (int row = firstRow; row < endRow; row++) {
            const float* x = in + static_cast<size_t>(row) * n;
            float* y = out + static_cast<size_t>(row) * n;
            const float top = largest(x, n);
            for (int i = 0; i < n; i++) y[i] = x[i] - top;
            kernels->exps(y, n);
            const float scale = 1.0f / sumOfFour(y, n);
            for (int i = 0; i < n; i++) y[i] = y[i] * scale;
        }
    });
}

// A copy of the input that goes through the step's post ops, stripe by stripe: a stripe is copied and worked while
// it is in the cache, and the stripes share the threads
void Runner::Impl::copy(const Step& s, const float* in, float* out, size_t count) {
    inStripes(static_cast<int>(count), 1.0 + static_cast<double>(s.post.size()), threads, [&](int first, int end) {
        std::memcpy(out + first, in + first, (end - first) * sizeof(float));
        postOps(*kernels, s.post, out + first, 1, end - first, 0, 0);
    });
}

void Runner::Impl::transpose(const Step& s, const float* in, float* out) {
    const std::vector<int>& from = model->values[s.in[0]].shape;
    const std::vector<int>& shape = model->values[s.out].shape;
    const size_t rank = shape.size();
    // how far the input moves for one step along each of the output's dimensions
    std::vector<size_t> inStride(rank, 1), moves(rank);
    for (size_t d = rank - 1; d-- > 0;) inStride[d] = inStride[d + 1] * from[d + 1];
    for (size_t d = 0; d < rank; d++) moves[d] = inStride[s.perm[d]];
    const int n = shape[rank - 1];
    const size_t last = moves[rank - 1], runs = model->values[s.out].count / n;
    std::vector<int> index(rank, 0);
    size_t at = 0;
    for (size_t run = 0; run < runs; run++, out += n) {
        for (int i = 0; i < n; i++) out[i] = in[at + i * last];
        for (size_t d = rank - 1; d-- > 0;) {
            at += moves[d];
            if (++index[d] < shape[d]) break;
            at -= moves[d] * shape[d];
            index[d] = 0;
        }
    }
}

void Runner::Impl::slice(const Step& s, const float* in, float* out) {
    const std::vector<int>& from = model->values[s.in[0]].shape;
    const std::vector<int>& shape = model->values[s.out].shape;
    size_t outer = 1, inner = 1;
    for (int d = 0; d < s.axis; d++) outer *= from[d];
    for (size_t d = s.axis + 1; d < from.size(); d++) inner *= from[d];
    const size_t taken = shape[s.axis] * inner;
    for (size_t o = 0; o < outer; o++) {
        std::memcpy(out + o * taken, in + (o * from[s.axis] + s.from) * inner, taken * sizeof(float));
    }
}

void Runner::Impl::concat(const Step& s, float* out) {
    const std::vector<int>& shape = model->values[s.out].shape;
    size_t outer = 1, inner = 1;
    for (int d = 0; d < s.axis; d++) outer *= shape[d];
    for (size_t d = s.axis + 1; d < shape.size(); d++) inner *= shape[d];
    for (size_t o = 0; o < outer; o++) {
        for (int v : s.in) {
            const size_t part = model->values[v].shape[s.axis] * inner;
            std::memcpy(out, numbers(v) + o * part, part * sizeof(float));
            out += part;
        }
    }
}

// The mean of each window, in dnn's steps: the window's numbers added row by row from 0, the sum times one over
// their count (that one-over worked out in double and rounded, as dnn has it)
void Runner::Impl::averagePool(const Step& s, const float* in, float* out) {
    const float perWindow = static_cast<float>(1.0 / static_cast<float>(s.kh * s.kw));
    for (int c = 0; c < s.cin; c++) {
        const float* plane = in + static_cast<size_t>(c) * s.H * s.W;
        for (int oy = 0; oy < s.OH; oy++) {
            for (int ox = 0; ox < s.OW; ox++) {
                float sum = 0.0f;
                for (int ky = 0; ky < s.kh; ky++) {
                    const float* row = plane + static_cast<size_t>(oy * s.sh + ky) * s.W + ox * s.sw;
                    for (int kx = 0; kx < s.kw; kx++) sum += row[kx];
                }
                *out++ = sum * perWindow;
            }
        }
    }
}

// The same over a whole plane. Eight channels side by side, each its own sum in the plane's order
void Runner::Impl::globalAveragePool(const Step& s, const float* in, float* out) {
    const size_t plane = static_cast<size_t>(s.H) * s.W;
    const float perPlane = static_cast<float>(1.0 / static_cast<float>(plane));
    for (int c = 0; c < s.cin; c += 8) {
        const int together = (std::min)(8, s.cin - c);
        float sum[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        const float* first = in + c * plane;
        for (size_t i = 0; i < plane; i++) {
            for (int j = 0; j < together; j++) sum[j] += first[j * plane + i];
        }
        for (int j = 0; j < together; j++) out[c + j] = sum[j] * perPlane;
    }
}

// The mean over the last dimension, in dnn's steps: added in order from 0, the sum divided by the count
void Runner::Impl::reduceMeanLast(const Step& s, const float* in, float* out) {
    const int n = model->values[s.in[0]].shape.back();
    const size_t runs = model->values[s.out].count;
    const float count = static_cast<float>(n);
    for (size_t row = 0; row < runs; row++, in += n) {
        float sum = 0.0f;
        for (int i = 0; i < n; i++) sum += in[i];
        out[row] = sum / count;
    }
}

// Every number of the picture s.sw times across and s.sh times down: a row of the output is written once and
// copied to the rows below it that show the same row of the picture
void Runner::Impl::resizeNearest(const Step& s, const float* in, float* out) {
    for (int c = 0; c < s.cin; c++) {
        const float* row = in + static_cast<size_t>(c) * s.H * s.W;
        for (int y = 0; y < s.H; y++, row += s.W) {
            const float* written = out;
            for (int x = 0; x < s.W; x++) {
                for (int k = 0; k < s.sw; k++) *out++ = row[x];
            }
            for (int k = 1; k < s.sh; k++, out += s.OW) std::memcpy(out, written, s.OW * sizeof(float));
        }
    }
}

void Runner::Impl::run(const Step& s) {
    const float* in = numbers(s.in[0]);
    float* out = target(s.out);
    const size_t count = model->values[s.out].count;
    switch (s.kind) {
        case StepKind::Conv: conv(s, in, out); return;            // a step that returns here does its post ops
        case StepKind::Depthwise: depthwise(s, in, out); return;  // itself, on the numbers it has just written
        case StepKind::MatMulConst: matMulConst(s, in, out); return;
        case StepKind::MatMul: matMul(s, in, numbers(s.in[1]), out); break;
        case StepKind::Binary: binary(s, out); break;
        case StepKind::Sigmoid: sigmoid(in, out, count); break;
        case StepKind::Sqrt:
            for (size_t i = 0; i < count; i++) out[i] = std::sqrt(in[i]);
            break;
        case StepKind::Square:
            for (size_t i = 0; i < count; i++) out[i] = in[i] * in[i];
            break;
        case StepKind::Copy: copy(s, in, out, count); return;
        case StepKind::Transpose: transpose(s, in, out); break;
        case StepKind::Slice: slice(s, in, out); break;
        case StepKind::Concat: concat(s, out); break;
        case StepKind::GlobalAveragePool: globalAveragePool(s, in, out); break;
        case StepKind::AveragePool: averagePool(s, in, out); break;
        case StepKind::ReduceMeanLast: reduceMeanLast(s, in, out); break;
        case StepKind::SoftmaxLast: softmaxLast(s, in, out); break;
        case StepKind::ResizeNearest: resizeNearest(s, in, out); break;
    }
    postOps(*kernels, s.post, out, 1, static_cast<int>(count), 0, 0);
}

namespace {

// The table of loops for what a runner is asked to take. The check of the CPU comes first each time: nothing of the
// AVX2 file or of the AVX file is touched on a CPU without their instructions
const Kernels& kernelsFor(Isa isa) {
    if (isa == Isa::Best && cpuHasAvx2Fma()) return avx2Kernels();
    if (isa != Isa::Plain && cpuHasAvx()) return avxKernels();
    return plainKernels();
}

}  // namespace

Runner::Runner(std::shared_ptr<const Model> model, Isa isa) : impl_(std::make_unique<Impl>()) {
    impl_->model = std::move(model);
    impl_->kernels = &kernelsFor(isa);
    const Model& m = *impl_->model;
    for (size_t floats : m.slots) impl_->slots.push_back(std::make_unique<Floats>(floats));
    size_t stripe = 0, rows = 0, columns = 0;
    for (const Step& s : m.steps) {
        const size_t rowTiles = (s.R + TILE_ROWS - 1) / TILE_ROWS, blocks = (s.N + TILE_COLS - 1) / TILE_COLS;
        if (s.kind == StepKind::Conv) {
            const size_t tiles = (s.cout + TILE_ROWS - 1) / TILE_ROWS;
            stripe = (std::max)(stripe, static_cast<size_t>(s.K) * TILE_COLS + tiles * TILE_ROWS * TILE_COLS);
        } else if (s.kind == StepKind::MatMulConst || s.kind == StepKind::MatMul) {
            rows = (std::max)(rows, rowTiles * s.K * TILE_ROWS);
            if (s.kind == StepKind::MatMul) columns = (std::max)(columns, blocks * s.K * TILE_COLS);
        }
    }
    impl_->stripeMemory.size(stripe);
    impl_->rows = std::make_unique<Floats>(rows);
    impl_->columns = std::make_unique<Floats>(columns);
}

Runner::~Runner() = default;

const float* Runner::run(const float* input, int threads) {
    FloatMode mode;
    impl_->input = input;
    impl_->threads = threads;
    for (const Step& step : impl_->model->steps) impl_->run(step);
    return impl_->numbers(impl_->model->output);
}

const char* Runner::kernels() const { return impl_->kernels->name; }

}  // namespace net
}  // namespace SCMiner
