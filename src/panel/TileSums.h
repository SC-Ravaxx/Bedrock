// The label column's window sums by Fourier transforms (TileMatch.cpp): for every place a shape fits in a picture, the
// sum of the shape's numbers times the picture's under them. This header is all the AVX file (TileSumsAvx.cpp) sees -
// plain C types only, as NetKernels.h explains -, and nothing of that file may be called before net::cpuHasAvx() has
// said that the CPU and the OS have it.
#pragma once

#include <cfloat>

namespace SCMiner {
namespace tile_sums {

constexpr int TILE = 256;                  // a tile's rows and columns
constexpr int ABREAST = 8;                 // the transforms done side by side
constexpr int BLOCKS = TILE / ABREAST;
constexpr int PASSES = 4;                  // a transform of 256: four passes of base 4

// cos and sin of 2 pi j m / n for a pass over runs of n = 256, 64, 16 and 4 numbers: j below n / 4, m from 1 to 3
struct Turns {
    float cosine[PASSES][TILE / 4][3], sine[PASSES][TILE / 4][3];
};

// Eight transforms side by side
struct alignas(32) Block {
    float re[TILE][ABREAST], im[TILE][ABREAST];
};

// Two tiles' frequencies: the tiles were transformed as one, the first as its real part, the second as its imaginary
// part. Rows and columns stand in the order the passes leave them, which a product of two such does not mind
struct TilePair {
    Block rows[BLOCKS];
};

// What a transform of a tile pair works in
struct Workspace {
    Block columns[BLOCKS], row;
};

// Numbers of a picture, a row `stride` of them after the row above
struct Numbers {
    const float* at;
    long long stride;
    int cols, rows;
};

struct Corner {
    int x, y;
};

// The places a tile gives the sums of: `cols` x `rows` of them from its corner on
struct Answers {
    Corner from;
    int cols, rows;
};

// Two tiles of a picture to their frequencies, zeros past the picture's edges, each number `times` as large
void toFrequencies(const Turns& turns, const Numbers& picture, Corner first, Corner second, float times,
                   Workspace& work, TilePair& out);

// The window sums of two tiles with a shape - which stands alone in its pair's first tile, 1 / 256^2 as large - to
// their places in `sums`, a row `stride` after the one above
void windowSums(const Turns& turns, const TilePair& tiles, const TilePair& shape, const Answers& first,
                const Answers& second, Workspace& work, float* sums, long long stride);

// A row of places: their window sums, and the picture's running sums and running squares (cv::integral) above the
// windows' first row and under their last
struct PlaceRow {
    const float* sums;
    const double *sumsAbove, *sumsUnder, *squaresAbove, *squaresUnder;
    int places;
    int width;   // of a window
};

// A window is of one brightness to cv::matchTemplate, and matches nothing, where its squares less its mean's come to no
// more than this and to no more than this share of the squares
constexpr double FLAT_SPREAD = 0.5, FLAT_SHARE = 10 * FLT_EPSILON;

// What tells a place's match from above: the shape's mean, 1 / its pixels, and by how much a window sum may be off
struct MatchBound {
    double mean, perPixel, error;
};

// The first four places side by side from `from` on of which one is not flat and may match as well as `least` (a match
// squared, as TileMatch.cpp counts it), which of them in `which`; no bit: from there on fewer than four are left
int nextPlaces(const PlaceRow& row, const MatchBound& bound, double least, int from, int& which);

}  // namespace tile_sums
}  // namespace SCMiner
