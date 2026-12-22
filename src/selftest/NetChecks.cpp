// The self-test of Bedrock's own inference engine (src/net/), which runs the three nets the program carries: each
// net on a picture made in code against the numbers OpenCV's dnn module gave for that picture, the same bits on one
// thread and on several, the plain inner loops against the AVX2 ones and against the ones for AVX alone, the
// engine's e^x against the true value, the loops both fast tables have alike against the plain ones bit for bit,
// a small graph made in code whose answer is worked out here in whole numbers,
// and files the engine has to refuse with a reason that names what it does not know; and the engine under the names
// the readers call a net by (src/net/NetAsDnn.h).
#include "SelfTestSupport.h"

#include "../dev/NetAgainstDnn.h"
#include "../net/NetAsDnn.h"
#include "../net/NetKernels.h"
#include "../net/NetModel.h"

#include <opencv2/core.hpp>
#include <opencv2/core/utility.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <memory>
#include <string>
#include <vector>

namespace selftest_detail {

namespace {

namespace net = SCMiner::net;

// --- the pictures made in code ---

// A line reader's row is 48 x 320 pixels, the finder's band 320 x 384, three colours each
constexpr int ROW_H = 48, ROW_W = 320, BAND_H = 320, BAND_W = 384, COLOURS = 3;
constexpr int ROW_STEPS = 40, ROW_CLASSES = 6625;      // a line net's answer: steps x classes
constexpr int FINDER_MAPS = 4, FINDER_CELLS = 40 * 48;  // the finder's answer: maps of 40 x 48 cells

// Bytes from a linear congruential generator: the same on every system
std::vector<unsigned char> madeBytes(size_t count, std::uint32_t seed) {
    std::vector<unsigned char> bytes(count);
    std::uint32_t state = seed;
    for (unsigned char& b : bytes) {
        state = state * 1664525u + 1013904223u;
        b = static_cast<unsigned char>(state >> 24);
    }
    return bytes;
}

// Whether a pixel of a row lies on the seven-segment figure `digit`, whose box begins at column `left`: 18 wide,
// lines 8 to 39, strokes 4 thick
bool inDigit(int digit, int left, int y, int x) {
    // per figure its segments: bit 0 the top one, then clockwise, bit 6 the middle
    static const int SEGMENTS[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
    const int u = x - left, v = y - 8;
    if (u < 0 || u >= 18 || v < 0 || v >= 32) return false;
    const int s = SEGMENTS[digit];
    const bool leftSide = u < 4, rightSide = u >= 14, upper = v < 16;
    return ((s & 0x01) && v < 4) || ((s & 0x02) && rightSide && upper) || ((s & 0x04) && rightSide && !upper) ||
           ((s & 0x08) && v >= 28) || ((s & 0x10) && leftSide && !upper) || ((s & 0x20) && leftSide && upper) ||
           ((s & 0x40) && v >= 14 && v < 18);
}

// A row for the line nets, plane by plane (blue, green, red): the figures 0 to 9 in light strokes on a dark ground,
// every byte with a little grain
std::vector<unsigned char> madeRow() {
    static const int INK[COLOURS] = {235, 225, 180}, GROUND[COLOURS] = {40, 30, 20};
    std::vector<unsigned char> row = madeBytes(static_cast<size_t>(COLOURS) * ROW_H * ROW_W, 1);
    for (int c = 0; c < COLOURS; c++) {
        for (int y = 0; y < ROW_H; y++) {
            for (int x = 0; x < ROW_W; x++) {
                bool ink = false;
                for (int d = 0; d < 10; d++) ink = ink || inDigit(d, 12 + 30 * d, y, x);
                unsigned char& b = row[(static_cast<size_t>(c) * ROW_H + y) * ROW_W + x];
                b = static_cast<unsigned char>((ink ? INK[c] : GROUND[c]) + (b >> 5));
            }
        }
    }
    return row;
}

// What a line net is given for a row's bytes: (v - 127.5) / 127.5, worked out as OpenCV's dnn up to 4.10 lays out
// the line reader's blob - the difference in float, the scaling in double (from 4.11 on: rowInputInFloat)
std::vector<float> rowInput() {
    const std::vector<unsigned char> row = madeRow();
    std::vector<float> input(row.size());
    for (size_t i = 0; i < row.size(); i++) {
        input[i] = static_cast<float>(static_cast<double>(static_cast<float>(row[i]) - 127.5f) * (1.0 / 127.5));
    }
    return input;
}

// What the finder is given: a band's bytes as they are (the net itself scales them) - here grain alone
std::vector<float> bandInput() {
    const std::vector<unsigned char> band = madeBytes(static_cast<size_t>(COLOURS) * BAND_H * BAND_W, 1);
    return std::vector<float>(band.begin(), band.end());
}

// --- what dnn gave for them ---

// OpenCV dnn 4.10.0 (Linux, gcc, its AVX2 path) on rowInput(): the likeliest class of every step - both line nets
// read 0123456789 - and that class's probability, for textline.onnx and for textline_five.onnx
constexpr int ROW_BEST[ROW_STEPS] = {0, 0, 26, 0, 0, 0, 0, 93, 0, 25, 0, 0, 0, 94, 0, 0, 0, 632, 0, 0,
                                     0, 631, 0, 0, 933, 0, 0, 0, 0, 29, 0, 0, 27, 0, 0, 0, 1109, 0, 0, 0};
constexpr float TEXTLINE_BEST_P[ROW_STEPS] = {
    0.958685875f, 0.994944394f, 0.997340858f, 0.997891843f, 0.802938998f, 0.581982255f, 0.997389495f, 0.998863101f,
    0.999288559f, 0.999418974f, 0.985122859f, 0.998257816f, 0.999245882f, 0.996738255f, 0.991954744f, 0.993321002f,
    0.996906221f, 0.995886028f, 0.978318214f, 0.996520638f, 0.998107553f, 0.997383296f, 0.987405956f, 0.976132929f,
    0.998263776f, 0.941375434f, 0.996315658f, 0.97393024f,  0.999769628f, 0.968896389f, 0.993522108f, 0.994514465f,
    0.998057425f, 0.997643054f, 0.992099702f, 0.999382019f, 0.99667275f,  0.996012807f, 0.932664752f, 0.937320173f};
constexpr float TEXTLINE_FIVE_BEST_P[ROW_STEPS] = {
    0.997731149f, 0.996246159f, 0.995288849f, 0.998737514f, 0.974952102f, 0.874862254f, 0.989300907f, 0.996848047f,
    0.999373496f, 0.999158859f, 0.898210406f, 0.999567211f, 0.998427272f, 0.99895823f,  0.991345644f, 0.999075413f,
    0.99859339f,  0.99855262f,  0.987846553f, 0.999493003f, 0.956730247f, 0.997075081f, 0.9980793f,   0.99871707f,
    0.996599495f, 0.641207695f, 0.998179674f, 0.985265672f, 0.977096617f, 0.725497663f, 0.998985827f, 0.99622786f,
    0.999278009f, 0.997060835f, 0.999416232f, 0.98375237f,  0.998842418f, 0.998840511f, 0.995052397f, 0.997180939f};
const char* const ROW_TEXT = "0123456789";
// How far a line net's probability may lie from the stored one, and the plain loops' from the AVX2 loops'.
// Measured over all 265,000 numbers of an answer to rowInput(): against that dnn 7.75e-07 (AVX2 loops) and 1.47e-06
// (plain) for textline.onnx, 6.56e-07 and 1.19e-06 for textline_five.onnx; plain against AVX2 1.43e-06 and 1.04e-06
constexpr float LINE_TOLERANCE = 1.0e-5f;

// The same dnn on bandInput() with its Winograd convolutions switched off, which leaves the order of sums the
// engine follows: the best cell of the first map, the four maps at that cell, the first map at every 160th cell
constexpr int BAND_BEST_CELL = 703;
constexpr float BAND_AT_BEST[FINDER_MAPS] = {-1.67877078f, 0.215047747f, -0.416334897f, -0.0451334715f};
constexpr int BAND_EVERY = 160;
constexpr float BAND_FIRST_MAP[FINDER_CELLS / BAND_EVERY] = {
    -9.07790184f, -7.53666782f, -5.65962029f, -8.93175125f, -5.16521597f, -4.66084623f,
    -9.00414848f, -4.14418745f, -5.12714481f, -9.66249943f, -6.95140553f, -8.20522404f};
// How far a number of the finder's maps may lie from the stored one, and the plain loops' from the AVX2 loops'.
// Measured over all 7,680 numbers of the answer to bandInput(), which reach 10 in size: the AVX2 loops give that
// dnn's bits, the plain loops lie within 1.91e-06 of them
constexpr float FINDER_TOLERANCE = 2.0e-5f;

// --- running a net ---

std::shared_ptr<const net::Model> carriedNet(const char* resource, std::string& error) {
    const unsigned char* bytes = nullptr;
    size_t size = 0;
    if (!SCMiner::embeddedResource(resource, &bytes, &size) || !bytes || size == 0) {
        error = "the program does not carry it";
        return nullptr;
    }
    return net::loadOnnx(bytes, size, error);
}

std::vector<float> pass(const std::shared_ptr<const net::Model>& model, net::Isa isa,
                        const std::vector<float>& input) {
    net::Runner runner(model, isa);
    size_t count = 1;
    for (int d : net::outputShape(*model)) count *= static_cast<size_t>(d);
    const float* out = runner.run(input.data());
    return std::vector<float>(out, out + count);
}

// One pass on the calling thread alone: inside a loop of OpenCV's pool the engine's own loops stay on their thread
std::vector<float> passOnOneThread(const std::shared_ptr<const net::Model>& model, net::Isa isa,
                                   const std::vector<float>& input) {
    std::vector<float> out;
    cv::parallel_for_(cv::Range(0, 1), [&](const cv::Range&) { out = pass(model, isa, input); });
    return out;
}

bool sameBits(const std::vector<float>& a, const std::vector<float>& b) {
    return a.size() == b.size() && !a.empty() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

// The bits of an answer in eight hex digits (FNV-1a), for the label: two systems that print the same have worked
// out the same numbers
std::string bitsOf(const std::vector<float>& values) {
    std::uint32_t h = 2166136261u;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(values.data());
    for (size_t i = 0; i < values.size() * sizeof(float); i++) h = (h ^ p[i]) * 16777619u;
    char text[16];
    std::snprintf(text, sizeof(text), "%08x", h);
    return text;
}

double largestDifference(const std::vector<float>& a, const std::vector<float>& b) {
    if (a.size() != b.size() || a.empty()) return std::numeric_limits<double>::infinity();
    double most = 0;
    for (size_t i = 0; i < a.size(); i++) {
        const double d = std::fabs(static_cast<double>(a[i]) - static_cast<double>(b[i]));
        most = d > most || d != d ? d : most;
    }
    return most;
}

std::string shortNumber(double v) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.3g", v);
    return text;
}

// The kernel tables of this CPU: the plain one, and before it the AVX2 one and the one for AVX alone where the CPU
// has their instructions
std::vector<const net::Kernels*> tablesHere() {
    std::vector<const net::Kernels*> tables;
    if (net::cpuHasAvx2Fma()) tables.push_back(&net::avx2Kernels());
    if (net::cpuHasAvx()) tables.push_back(&net::avxKernels());
    tables.push_back(&net::plainKernels());
    return tables;
}

// OpenCV's thread count, put back when the check that changes it is over
class ThreadCountKept {
public:
    ThreadCountKept() : before_(cv::getNumThreads()) {}
    ~ThreadCountKept() { cv::setNumThreads(before_); }
    ThreadCountKept(const ThreadCountKept&) = delete;
    ThreadCountKept& operator=(const ThreadCountKept&) = delete;

private:
    int before_;
};

// --- the checks of a net ---

// The same bits whatever the threads. The fastest loops of this CPU: on one thread, on 2, 3, 4 and 8 threads of
// OpenCV's pool and on four runners side by side in one loop of that pool. The plain loops, which take longer:
// on one thread and on three.
void checkNetThreads(bool& allPassed, const char* file, const std::shared_ptr<const net::Model>& model,
                     const std::vector<float>& input, const std::vector<float>& best,
                     const std::vector<float>& plain) {
    int same = 0, runs = 0;
    {
        const ThreadCountKept kept;
        for (int threads : {2, 3, 4, 8}) {
            cv::setNumThreads(threads);
            runs++;
            same += sameBits(pass(model, net::Isa::Best, input), best);
        }
        cv::setNumThreads(3);
        runs++;
        same += sameBits(pass(model, net::Isa::Plain, input), plain);
    }
    constexpr int SIDE_BY_SIDE = 4;
    std::vector<int> sideBySide(SIDE_BY_SIDE, 0);
    cv::parallel_for_(cv::Range(0, SIDE_BY_SIDE), [&](const cv::Range& range) {
        for (int i = range.start; i < range.end; i++) {
            sideBySide[i] = sameBits(pass(model, net::Isa::Best, input), best);
        }
    }, SIDE_BY_SIDE);
    for (int ok : sideBySide) runs++, same += ok;
    allPassed &= check(!best.empty() && same == runs,
                       std::string("net kernel: ") + file + " gives the same bits on one thread, on 2, 3, 4 and 8 "
                           "threads and on four runners side by side; the plain loops on one thread and on three "
                           "(got " + std::to_string(same) + " of " + std::to_string(runs) + " runs as on one thread)");
}

// The plain loops against the AVX2 loops: the two differ only where a sum is a fused multiply-add
void checkNetTables(bool& allPassed, const char* file, float tolerance, const std::vector<float>& best,
                    const std::vector<float>& plain) {
    const std::string label = std::string("net kernel: ") + file + " with the plain loops lies within " +
                              shortNumber(tolerance) + " of the AVX2 loops in every number ";
    if (!net::cpuHasAvx2Fma()) {
        allPassed &= check(sameBits(best, plain),
                           label + "(got no AVX2 on this CPU: the plain loops are its only ones)");
        return;
    }
    const double most = largestDifference(best, plain);
    allPassed &= check(most <= tolerance, label + "(got largest difference " + shortNumber(most) + ")");
}

// The loops for a CPU with AVX alone against the plain loops: they do the plain loops' operations in the plain
// loops' order, eight numbers at a time, so they give the same bits - on one thread and on three
void checkNetAvxTable(bool& allPassed, const char* file, const std::shared_ptr<const net::Model>& model,
                      const std::vector<float>& input, const std::vector<float>& plain) {
    int same = sameBits(passOnOneThread(model, net::Isa::Avx, input), plain);
    {
        const ThreadCountKept kept;
        cv::setNumThreads(3);
        same += sameBits(pass(model, net::Isa::Avx, input), plain);
    }
    allPassed &= check(same == 2,
                       std::string("net kernel: ") + file + " with the loops for AVX alone gives the plain loops' "
                           "bits, on one thread and on three (got " + std::to_string(same) + " of 2 runs the same" +
                           (net::cpuHasAvx() ? "" : "; no AVX on this CPU: the plain loops are its only ones") + ")");
}

// A line net's reading of an answer: per step the likeliest class, and the text those classes spell through the
// program's alphabet - class 0 is "nothing", a class repeated in the next step counts once
struct RowReading {
    std::vector<int> best;
    std::string text;
};

RowReading rowReading(const std::vector<float>& answer) {
    RowReading reading;
    if (answer.size() != static_cast<size_t>(ROW_STEPS) * ROW_CLASSES) return reading;
    const unsigned char* keys = nullptr;
    size_t keyBytes = 0;
    std::vector<std::string> alphabet;
    if (SCMiner::embeddedResource("TEXTLINE_KEYS", &keys, &keyBytes) && keys) {
        const std::string all(reinterpret_cast<const char*>(keys), keyBytes);
        for (size_t start = 0; start < all.size();) {
            size_t end = all.find('\n', start);
            if (end == std::string::npos) end = all.size();
            std::string key = all.substr(start, end - start);
            if (!key.empty() && key.back() == '\r') key.pop_back();
            alphabet.push_back(key);
            start = end + 1;
        }
    }
    for (int s = 0; s < ROW_STEPS; s++) {
        const float* row = answer.data() + static_cast<size_t>(s) * ROW_CLASSES;
        const int best = static_cast<int>(std::max_element(row, row + ROW_CLASSES) - row);
        const bool repeated = !reading.best.empty() && reading.best.back() == best;
        reading.best.push_back(best);
        if (best > 0 && !repeated && static_cast<size_t>(best) <= alphabet.size()) reading.text += alphabet[best - 1];
    }
    return reading;
}

// One table's answer to the row made in code against what dnn gave: the steps with the stored class, and the
// largest distance of such a class's probability from the stored one
struct RowAgainstStored {
    int steps = 0;
    double most = 0;
    std::string text;
};

RowAgainstStored rowAgainstStored(const std::vector<float>& answer, const float* storedP) {
    RowAgainstStored result;
    const RowReading reading = rowReading(answer);
    result.text = reading.text;
    result.most = reading.best.empty() ? std::numeric_limits<double>::infinity() : 0;
    for (size_t s = 0; s < reading.best.size(); s++) {
        if (reading.best[s] != ROW_BEST[s]) continue;
        result.steps++;
        const double p = answer[s * ROW_CLASSES + reading.best[s]];
        result.most = (std::max)(result.most, std::fabs(p - static_cast<double>(storedP[s])));
    }
    return result;
}

void checkLineNet(bool& allPassed, const char* file, const char* resource, const float* storedP) {
    std::string error;
    const std::shared_ptr<const net::Model> model = carriedNet(resource, error);
    const std::vector<float> input = rowInput();
    const std::vector<float> best = model ? passOnOneThread(model, net::Isa::Best, input) : std::vector<float>();
    const std::vector<float> plain = model ? passOnOneThread(model, net::Isa::Plain, input) : std::vector<float>();
    const RowAgainstStored a = rowAgainstStored(best, storedP), p = rowAgainstStored(plain, storedP);
    allPassed &= check(model && a.text == ROW_TEXT && p.text == ROW_TEXT && a.steps == ROW_STEPS &&
                           p.steps == ROW_STEPS && a.most <= LINE_TOLERANCE && p.most <= LINE_TOLERANCE,
                       std::string("net kernel: ") + file + " reads the row made in code as dnn did - " + ROW_TEXT +
                           ", in every step the stored class with its probability within " +
                           shortNumber(LINE_TOLERANCE) + " - with this CPU's fastest loops and with the plain ones "
                           "(got '" + a.text + "' / '" + p.text + "', " + std::to_string(a.steps) + " / " +
                           std::to_string(p.steps) + " steps, largest difference " + shortNumber(a.most) + " / " +
                           shortNumber(p.most) + ", bits " + bitsOf(best) + " / " + bitsOf(plain) +
                           (model ? "" : ", " + error) + ")");
    if (!model) return;
    checkNetThreads(allPassed, file, model, input, best, plain);
    checkNetTables(allPassed, file, LINE_TOLERANCE, best, plain);
    checkNetAvxTable(allPassed, file, model, input, plain);
}

// One table's answer to the band made in code against what dnn gave: its best cell, and the largest distance of
// the stored numbers from the answer's
struct BandAgainstStored {
    int bestCell = -1;
    double most = std::numeric_limits<double>::infinity();
};

BandAgainstStored bandAgainstStored(const std::vector<float>& answer) {
    BandAgainstStored result;
    if (answer.size() != static_cast<size_t>(FINDER_MAPS) * FINDER_CELLS) return result;
    const auto firstMapEnd = answer.begin() + FINDER_CELLS;
    result.bestCell = static_cast<int>(std::max_element(answer.begin(), firstMapEnd) - answer.begin());
    result.most = 0;
    for (int m = 0; m < FINDER_MAPS; m++) {
        const double v = answer[static_cast<size_t>(m) * FINDER_CELLS + BAND_BEST_CELL];
        result.most = (std::max)(result.most, std::fabs(v - static_cast<double>(BAND_AT_BEST[m])));
    }
    for (int k = 0; k < FINDER_CELLS / BAND_EVERY; k++) {
        const double v = answer[static_cast<size_t>(k) * BAND_EVERY];
        result.most = (std::max)(result.most, std::fabs(v - static_cast<double>(BAND_FIRST_MAP[k])));
    }
    return result;
}

void checkFinderNet(bool& allPassed) {
    const char* file = "panel_finder.onnx";
    std::string error;
    const std::shared_ptr<const net::Model> model = carriedNet("PANEL_FINDER_MODEL", error);
    const std::vector<float> input = bandInput();
    const std::vector<float> best = model ? passOnOneThread(model, net::Isa::Best, input) : std::vector<float>();
    const std::vector<float> plain = model ? passOnOneThread(model, net::Isa::Plain, input) : std::vector<float>();
    const BandAgainstStored a = bandAgainstStored(best), p = bandAgainstStored(plain);
    allPassed &= check(model && a.bestCell == BAND_BEST_CELL && p.bestCell == BAND_BEST_CELL &&
                           a.most <= FINDER_TOLERANCE && p.most <= FINDER_TOLERANCE,
                       std::string("net kernel: ") + file + " answers the band made in code as dnn did - the best "
                           "cell " + std::to_string(BAND_BEST_CELL) + ", the four maps there and the first map at "
                           "every " + std::to_string(BAND_EVERY) + "th cell within " + shortNumber(FINDER_TOLERANCE) +
                           " - with this CPU's fastest loops and with the plain ones (got cell " +
                           std::to_string(a.bestCell) + " / " + std::to_string(p.bestCell) + ", largest difference " +
                           shortNumber(a.most) + " / " + shortNumber(p.most) + ", bits " + bitsOf(best) + " / " +
                           bitsOf(plain) + (model ? "" : ", " + error) + ")");
    if (!model) return;
    checkNetThreads(allPassed, file, model, input, best, plain);
    checkNetTables(allPassed, file, FINDER_TOLERANCE, best, plain);
    checkNetAvxTable(allPassed, file, model, input, plain);
}

// --- the engine's e^x ---

// The largest relative error the engine's e^x may have against the true value. Measured over EXP_POINTS numbers
// from -87 to 87: 1.07e-07, where a float's last bit is 1.19e-07 of its value at most
constexpr double EXP_ERROR_MOST = 2.0e-7;
constexpr int EXP_POINTS = 174001;
constexpr float EXP_FROM = -87.0f, EXP_TO = 87.0f;   // src/net/NetExp.h holds x inside these

// e^x of one table for the numbers given, asked in runs of 1, 2, 3 ... 17 numbers so that a table's loop of eight
// and what is left over after it are both met at every place
std::vector<float> expsOf(const net::Kernels& table, std::vector<float> x) {
    size_t at = 0;
    for (int run = 1; at < x.size(); run = run % 17 + 1) {
        const size_t n = (std::min)(static_cast<size_t>(run), x.size() - at);
        table.exps(x.data() + at, static_cast<int>(n));
        at += n;
    }
    return x;
}

void checkNetExp(bool& allPassed) {
    std::vector<float> x(EXP_POINTS);
    for (int i = 0; i < EXP_POINTS; i++) {
        x[i] = static_cast<float>(EXP_FROM + (static_cast<double>(EXP_TO) - EXP_FROM) * i / (EXP_POINTS - 1));
    }
    // past the ends, and what is no number
    const float inf = std::numeric_limits<float>::infinity(), nan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<float> outside = {EXP_FROM, -100.0f, -inf, EXP_TO, 100.0f, inf, nan, 0.0f};
    const std::vector<const net::Kernels*> tables = tablesHere();
    double worst = 0;
    bool alike = true, ends = true;
    std::vector<float> first;
    for (const net::Kernels* table : tables) {
        const std::vector<float> e = expsOf(*table, x);
        for (int i = 0; i < EXP_POINTS; i++) {
            const double truth = std::exp(static_cast<double>(x[i]));
            const double error = std::fabs(static_cast<double>(e[i]) - truth) / truth;
            worst = error > worst || error != error ? error : worst;
        }
        const std::vector<float> o = expsOf(*table, outside);
        ends = ends && o[1] == o[0] && o[2] == o[0] && o[4] == o[3] && o[5] == o[3] && o[6] != o[6] && o[7] == 1.0f &&
               o[0] > 0.0f && o[3] < inf;
        if (first.empty()) first = e;
        alike = alike && sameBits(e, first);
    }
    allPassed &= check(worst <= EXP_ERROR_MOST && ends && alike,
                       "net kernel: the engine's e^x lies within " + shortNumber(EXP_ERROR_MOST) + " of the true "
                           "value, relative, from -87 to 87, stays at its ends beyond them, leaves what is no number "
                           "alone, and is the same bits in every kernel table (got largest error " +
                           shortNumber(worst) + " over " + std::to_string(EXP_POINTS) + " numbers, ends " +
                           (ends ? "held" : "NOT held") + ", " + std::to_string(tables.size()) +
                           (alike ? " tables alike)" : " tables NOT alike)"));
}

// --- the loops both fast tables have alike ---

// Numbers from -2 up to 2 with up to 23 significant bits, three of the generator's bytes each: the product of two
// of them does not fit a float, so a sum that took its product unrounded - a fused multiply-add - shows in a last bit
std::vector<float> madeNumbers(size_t count, std::uint32_t seed) {
    const std::vector<unsigned char> bytes = madeBytes(count * 3, seed);
    std::vector<float> numbers(count);
    for (size_t i = 0; i < count; i++) {
        const int whole = (bytes[3 * i] << 16) | (bytes[3 * i + 1] << 8) | bytes[3 * i + 2];
        numbers[i] = static_cast<float>(whole - (1 << 23)) / static_cast<float>(1 << 22);
    }
    return numbers;
}

// A depthwise sum by taps the check asks for: a picture of H x W, a window of kh x kw, its steps down and across,
// and the padding above, on the left, below and on the right
struct TapsCase {
    int H, W, kh, kw, sh, sw, pt, pl, pb, pr;
};

// Rows of 77 outputs whose 73 inside ones the fast loops' thirty-two and eight at a time do not divide, with a step
// of one and of two down; a step of two across, where every output is made one at a time; and a row of one output,
// narrower than the padding on its left
constexpr TapsCase TAPS_CASES[] = {
    {12, 77, 5, 5, 1, 1, 2, 2, 2, 2},
    {12, 77, 5, 5, 2, 1, 2, 2, 2, 2},
    {12, 77, 3, 3, 1, 2, 1, 1, 1, 1},
    {6, 1, 5, 5, 1, 1, 2, 2, 2, 2},
};

// One table's sums for a case, the picture and the window made from `seed`; the sum starts at the first weight
std::vector<float> tapsOf(const net::Kernels& table, const TapsCase& c, std::uint32_t seed) {
    const std::vector<float> in = madeNumbers(static_cast<size_t>(c.H) * c.W, seed);
    const std::vector<float> w = madeNumbers(static_cast<size_t>(c.kh) * c.kw, seed + 1);
    const int OH = (c.H + c.pt + c.pb - c.kh) / c.sh + 1, OW = (c.W + c.pl + c.pr - c.kw) / c.sw + 1;
    std::vector<float> out(static_cast<size_t>(OH) * OW);
    table.depthwiseTaps(in.data(), c.H, c.W, w.data(), c.kh, c.kw, c.sh, c.sw, c.pt, c.pl, w[0], out.data(), OH, OW);
    return out;
}

// A post op the check asks for: its kind, its two numbers, and whether an ADD takes a number per row
struct PostCase {
    int kind;
    float a, b;
    bool perRow;
};

// Every kind once, ADD with one number and with a number per row; the hard sigmoid with the line nets' own slope
// (0x3E2AAAAD) and shift - the one post op that has a product and a sum side by side
constexpr PostCase POST_CASES[] = {
    {net::POST_ADD, 0.7310791f, 0.0f, false},    {net::POST_ADD, 0.0f, 0.0f, true},
    {net::POST_MUL, 1.3183594f, 0.0f, false},    {net::POST_SUB, 0.7310791f, 0.0f, false},
    {net::POST_DIV, 1.3183594f, 0.0f, false},    {net::POST_CLIP, -0.75f, 0.5f, false},
    {net::POST_RELU, 0.0f, 0.0f, false},         {net::POST_HARDSWISH, 0.0f, 0.0f, false},
    {net::POST_HARDSIGMOID, 0.1666667f, 0.5f, false},
};
constexpr int POST_ROWS = 3, POST_N = 77;   // three runs of 77 numbers: nine eights and five left over

// One table's numbers after a post op, the runs made from `seed`
std::vector<float> postOpOf(const net::Kernels& table, const PostCase& c, std::uint32_t seed) {
    std::vector<float> x = madeNumbers(static_cast<size_t>(POST_ROWS) * POST_N, seed);
    const std::vector<float> perRow = madeNumbers(POST_ROWS, seed + 1);
    const net::PostOp op{c.kind, c.a, c.b, c.perRow ? perRow.data() : nullptr};
    table.postOp(x.data(), POST_ROWS, POST_N, POST_N, &op, 0);
    return x;
}

// The depthwise sum by taps and the post ops are written once for both fast tables (src/net/NetKernelsEight.h) and
// compiled by each table's file for its instruction set. They promise the plain table's bits: every product rounded
// on its own, then the sum it goes into. A build that fused the two there moves a line net's answer in its last bits
// only - tried with gcc: the row's largest distance to the stored numbers goes from 7.75e-07 to 1.91e-06, where
// 1e-05 is allowed, and this check alone fails (23 of 26) - so the loops themselves are held to the plain ones
void checkNetSharedLoops(bool& allPassed) {
    const std::vector<const net::Kernels*> tables = tablesHere();
    const net::Kernels& plain = *tables.back();
    int runs = 0, same = 0;
    for (size_t t = 0; t + 1 < tables.size(); t++) {
        std::uint32_t seed = 1;
        for (const TapsCase& c : TAPS_CASES) {
            runs++, same += sameBits(tapsOf(*tables[t], c, seed), tapsOf(plain, c, seed));
            seed += 2;
        }
        for (const PostCase& c : POST_CASES) {
            runs++, same += sameBits(postOpOf(*tables[t], c, seed), postOpOf(plain, c, seed));
            seed += 2;
        }
    }
    allPassed &= check(same == runs,
                       "net kernel: the depthwise sum by taps and the post ops of the fast kernel tables give the "
                       "plain loops' bits (got " + std::to_string(same) + " of " + std::to_string(runs) +
                           " runs the same; fast tables on this CPU: " + std::to_string(tables.size() - 1) + ")");
}

// --- a small .onnx file made in code ---

// The protobuf wire format as far as such a file needs it: a field is its number and its kind, then a varint
// (kind 0), four bytes (kind 5) or a length and that many bytes (kind 2)
void putVarint(std::string& out, std::uint64_t v) {
    for (; v >= 0x80; v >>= 7) out.push_back(static_cast<char>((v & 0x7F) | 0x80));
    out.push_back(static_cast<char>(v));
}

void putWhole(std::string& out, int field, std::int64_t v) {
    putVarint(out, static_cast<std::uint64_t>(field) << 3);
    putVarint(out, static_cast<std::uint64_t>(v));
}

void putFloat(std::string& out, int field, float v) {
    putVarint(out, (static_cast<std::uint64_t>(field) << 3) | 5);
    char bytes[sizeof(float)];
    std::memcpy(bytes, &v, sizeof(float));
    out.append(bytes, sizeof(float));
}

void putBytes(std::string& out, int field, const std::string& bytes) {
    putVarint(out, (static_cast<std::uint64_t>(field) << 3) | 2);
    putVarint(out, bytes.size());
    out += bytes;
}

// ONNX's AttributeProto: 1 name, 20 the kind of value (1 a float, 2 a whole number, 3 text, 7 whole numbers) and
// the value in the field of its kind (2, 3, 4, 8)
std::string floatAttribute(const char* name, float v) {
    std::string a;
    putBytes(a, 1, name);
    putFloat(a, 2, v);
    putWhole(a, 20, 1);
    return a;
}

std::string wholeAttribute(const char* name, std::int64_t v) {
    std::string a;
    putBytes(a, 1, name);
    putWhole(a, 3, v);
    putWhole(a, 20, 2);
    return a;
}

std::string textAttribute(const char* name, const char* v) {
    std::string a;
    putBytes(a, 1, name);
    putBytes(a, 4, v);
    putWhole(a, 20, 3);
    return a;
}

std::string wholesAttribute(const char* name, std::initializer_list<int> values) {
    std::string a;
    putBytes(a, 1, name);
    for (int v : values) putWhole(a, 8, v);
    putWhole(a, 20, 7);
    return a;
}

// NodeProto: 1 its inputs, 2 its output, 4 the operator, 5 its attributes
std::string nodeOf(const char* op, std::initializer_list<const char*> inputs, const char* output,
                   const std::vector<std::string>& attributes) {
    std::string node;
    for (const char* input : inputs) putBytes(node, 1, input);
    putBytes(node, 2, output);
    putBytes(node, 4, op);
    for (const std::string& a : attributes) putBytes(node, 5, a);
    return node;
}

// TensorProto: 1 its dimensions, 2 the type of its numbers (1 float, 11 double), 8 its name, 9 the numbers' bytes
std::string tensorOf(const char* name, std::initializer_list<int> shape, const std::vector<float>& values,
                     int dataType) {
    std::string tensor;
    for (int d : shape) putWhole(tensor, 1, d);
    putWhole(tensor, 2, dataType);
    putBytes(tensor, 8, name);
    putBytes(tensor, 9, std::string(reinterpret_cast<const char*>(values.data()), values.size() * sizeof(float)));
    return tensor;
}

// ValueInfoProto of floats in a fixed shape: 1 name, 2 type { 1 tensor { 1 float, 2 shape { 1 dimension { 1 size }}}}
std::string valueOf(const char* name, std::initializer_list<int> shape) {
    std::string dimensions;
    for (int d : shape) {
        std::string dimension;
        putWhole(dimension, 1, d);
        putBytes(dimensions, 1, dimension);
    }
    std::string tensor, type, value;
    putWhole(tensor, 1, 1);
    putBytes(tensor, 2, dimensions);
    putBytes(type, 1, tensor);
    putBytes(value, 1, name);
    putBytes(value, 2, type);
    return value;
}

// The small graph: x, 2 x 5 x 7 whole numbers, through a 3 x 3 convolution with a bias into three maps, a clip and
// a division by four. Every number in it is small and whole, so every sum is exact in whatever order it is taken,
// and both kinds of loops have to give the very numbers worked out below. Clip and division stand alone here; in
// the three nets they only come inside a hardswish.
constexpr int SMALL_IN = 2, SMALL_OUT = 3, SMALL_H = 5, SMALL_W = 7;
constexpr int SMALL_LOW = -20, SMALL_HIGH = 20, SMALL_DIVISOR = 4;

std::vector<float> smallInput() {
    std::vector<float> x(SMALL_IN * SMALL_H * SMALL_W);
    for (size_t i = 0; i < x.size(); i++) x[i] = static_cast<float>(static_cast<int>(i * 5 % 9) - 4);
    return x;
}

std::vector<float> smallWeights() {
    std::vector<float> w(SMALL_OUT * SMALL_IN * 3 * 3);
    for (size_t k = 0; k < w.size(); k++) w[k] = static_cast<float>(static_cast<int>(k * 7 % 5) - 2);
    return w;
}

std::vector<float> smallBias() { return {1.0f, -3.0f, 5.0f}; }

// The small graph's answer by the operators' definitions, in whole numbers until the division
std::vector<float> smallAnswer() {
    const std::vector<float> x = smallInput(), w = smallWeights(), b = smallBias();
    std::vector<float> y(SMALL_OUT * SMALL_H * SMALL_W);
    for (int co = 0; co < SMALL_OUT; co++) {
        for (int oy = 0; oy < SMALL_H; oy++) {
            for (int ox = 0; ox < SMALL_W; ox++) {
                int sum = static_cast<int>(b[co]);
                for (int ci = 0; ci < SMALL_IN; ci++) {
                    for (int ky = 0; ky < 3; ky++) {
                        for (int kx = 0; kx < 3; kx++) {
                            const int iy = oy + ky - 1, ix = ox + kx - 1;
                            if (iy < 0 || iy >= SMALL_H || ix < 0 || ix >= SMALL_W) continue;
                            sum += static_cast<int>(w[((co * SMALL_IN + ci) * 3 + ky) * 3 + kx]) *
                                   static_cast<int>(x[(ci * SMALL_H + iy) * SMALL_W + ix]);
                        }
                    }
                }
                const int held = (std::min)((std::max)(sum, SMALL_LOW), SMALL_HIGH);
                y[(co * SMALL_H + oy) * SMALL_W + ox] = static_cast<float>(held) / static_cast<float>(SMALL_DIVISOR);
            }
        }
    }
    return y;
}

// What a small file is given wrong, to see it refused
enum class Wrong {
    Nothing,
    Operator,
    AttributeNotKnown,
    AttributeMissing,
    AttributeKind,
    DataType,
    OperatorSet,
    CutShort
};

// The small graph as an .onnx file - ModelProto: 1 the format's version, 8 the operator set { 2 its version }, 7 the
// graph { 1 nodes, 5 weights, 11 input, 12 output } - with one thing wrong where asked
std::string smallFile(Wrong wrong) {
    std::vector<std::string> window = {wholesAttribute("dilations", {1, 1}), wholeAttribute("group", 1),
                                       wholesAttribute("kernel_shape", {3, 3}), wholesAttribute("pads", {1, 1, 1, 1})};
    if (wrong != Wrong::AttributeMissing) window.push_back(wholesAttribute("strides", {1, 1}));
    if (wrong == Wrong::AttributeNotKnown) window.push_back(textAttribute("auto_pad", "NOTSET"));
    const std::string low = wrong == Wrong::AttributeKind ? wholeAttribute("min", SMALL_LOW)
                                                           : floatAttribute("min", static_cast<float>(SMALL_LOW));
    std::string graph;
    putBytes(graph, 1, nodeOf("Conv", {"x", "w", "b"}, "c", window));
    putBytes(graph, 1, nodeOf(wrong == Wrong::Operator ? "Gather" : "Clip", {"c"}, "k",
                              {low, floatAttribute("max", static_cast<float>(SMALL_HIGH))}));
    putBytes(graph, 1, nodeOf("Div", {"k", "four"}, "y", {}));
    putBytes(graph, 5, tensorOf("w", {SMALL_OUT, SMALL_IN, 3, 3}, smallWeights(), wrong == Wrong::DataType ? 11 : 1));
    putBytes(graph, 5, tensorOf("b", {SMALL_OUT}, smallBias(), 1));
    putBytes(graph, 5, tensorOf("four", {1}, {static_cast<float>(SMALL_DIVISOR)}, 1));
    putBytes(graph, 11, valueOf("x", {1, SMALL_IN, SMALL_H, SMALL_W}));
    putBytes(graph, 12, valueOf("y", {1, SMALL_OUT, SMALL_H, SMALL_W}));
    std::string operatorSet, file;
    putWhole(operatorSet, 2, wrong == Wrong::OperatorSet ? 14 : 9);
    putWhole(file, 1, 8);
    putBytes(file, 8, operatorSet);
    putBytes(file, 7, graph);
    if (wrong == Wrong::CutShort) file.resize(file.size() - 9);
    return file;
}

void checkNetSmallGraph(bool& allPassed) {
    const std::string file = smallFile(Wrong::Nothing);
    std::string error;
    const std::shared_ptr<const net::Model> model = net::loadOnnx(file.data(), file.size(), error);
    const std::vector<float> truth = smallAnswer(), input = smallInput();
    const std::vector<float> best = model ? pass(model, net::Isa::Best, input) : std::vector<float>();
    const std::vector<float> plain = model ? pass(model, net::Isa::Plain, input) : std::vector<float>();
    auto alike = [&](const std::vector<float>& answer) {
        size_t n = 0;
        for (size_t i = 0; i < answer.size() && i < truth.size(); i++) n += answer[i] == truth[i];
        return n;
    };
    allPassed &= check(model && best.size() == truth.size() && plain.size() == truth.size() &&
                           alike(best) == truth.size() && alike(plain) == truth.size(),
                       "net kernel: a graph made in code - a 3x3 convolution with a bias, a clip and a division, all "
                           "in small whole numbers - gives the numbers worked out by the operators' definitions, "
                           "with this CPU's fastest loops and with the plain ones (got " +
                           std::to_string(alike(best)) + " / " + std::to_string(alike(plain)) + " of " +
                           std::to_string(truth.size()) + (model ? "" : ", " + error) + ")");
}

// A file with one thing wrong is refused, and the reason names the thing (`named`; none for a file cut short,
// whose reason only says that no model is in the bytes)
void checkNetRefusal(bool& allPassed, Wrong wrong, const char* what, const char* named) {
    const std::string file = smallFile(wrong);
    std::string error;
    const std::shared_ptr<const net::Model> model = net::loadOnnx(file.data(), file.size(), error);
    allPassed &= check(!model && !error.empty() && (!named || error.find(named) != std::string::npos),
                       std::string("net kernel: a file with ") + what + " is refused" +
                           (named ? ", and the reason names it" : " with a reason") + " (got '" + error + "')");
}

// --- the engine under the names the readers call a net by ---

// Planes of bytes (as madeRow and madeBytes give them) as a picture of three colours a pixel
cv::Mat pictureOf(const std::vector<unsigned char>& planes, int rows, int columns) {
    std::vector<cv::Mat> colours;
    for (int c = 0; c < COLOURS; c++) {
        const unsigned char* plane = planes.data() + static_cast<size_t>(c) * rows * columns;
        colours.push_back(cv::Mat(rows, columns, CV_8UC1, const_cast<unsigned char*>(plane)));
    }
    cv::Mat picture;
    cv::merge(colours, picture);
    return picture;
}

std::vector<float> floatsOf(const cv::Mat& blob) {
    if (blob.empty() || blob.type() != CV_32FC1 || !blob.isContinuous()) return {};
    return std::vector<float>(blob.ptr<float>(), blob.ptr<float>() + blob.total());
}

// Whether a call throws OpenCV's exception with `named` in its reason
template <typename Call>
bool throwsNaming(const char* named, std::string& reason, Call call) {
    try {
        call();
    } catch (const cv::Exception& e) {
        reason = e.err;
        return reason.find(named) != std::string::npos;
    }
    reason = "nothing thrown";
    return false;
}

// The row's floats as dnn from OpenCV 4.11 on lays them out: the difference and the product in float (rowInput
// has them as dnn up to 4.10 did, the product in double)
std::vector<float> rowInputInFloat() {
    const std::vector<unsigned char> row = madeRow();
    std::vector<float> input(row.size());
    const float scale = static_cast<float>(1.0 / 127.5);
    for (size_t i = 0; i < row.size(); i++) input[i] = (static_cast<float>(row[i]) - 127.5f) * scale;
    return input;
}

// A picture's blob: laid out plane by plane, the finder's the pixels themselves, the line reader's each
// (pixel - 127.5) / 127.5 with the product made as the dnn of the OpenCV in this build makes it
void checkNetAsDnnBlob(bool& allPassed) {
    const cv::Mat row = pictureOf(madeRow(), ROW_H, ROW_W);
    const cv::Mat band = pictureOf(madeBytes(static_cast<size_t>(COLOURS) * BAND_H * BAND_W, 1), BAND_H, BAND_W);
    const cv::Mat rowBlob = net::as_dnn::blobFromImage(row, 1.0 / 127.5, cv::Size(), cv::Scalar::all(127.5), false,
                                                       false);
    const cv::Mat bandBlob = net::as_dnn::blobFromImage(band);
    const bool shapes = rowBlob.dims == 4 && rowBlob.size[0] == 1 && rowBlob.size[1] == COLOURS &&
                        rowBlob.size[2] == ROW_H && rowBlob.size[3] == ROW_W && bandBlob.dims == 4 &&
                        bandBlob.size[2] == BAND_H && bandBlob.size[3] == BAND_W;
    const bool inDouble = sameBits(floatsOf(rowBlob), rowInput());
    const bool inFloat = sameBits(floatsOf(rowBlob), rowInputInFloat());
    const bool fromFloatOn = CV_VERSION_MAJOR > 4 || (CV_VERSION_MAJOR == 4 && CV_VERSION_MINOR >= 11);
    const bool bandSame = sameBits(floatsOf(bandBlob), bandInput());
    allPassed &= check(shapes && (fromFloatOn ? inFloat : inDouble) && bandSame,
                       std::string("net kernel: under dnn's names a picture's blob is 1 x 3 x rows x columns floats, "
                                   "plane by plane - the finder's the pixels themselves, the line reader's each "
                                   "(pixel - mean) * scale with the product as the dnn of this build's OpenCV makes "
                                   "it, in double up to 4.10 and in float from 4.11 on (got shapes ") +
                           (shapes ? "right" : "WRONG") + ", OpenCV " + CV_VERSION + ", the row's product " +
                           (inDouble ? "in double" : inFloat ? "in float" : "NEITHER way") + ", the band's floats " +
                           (bandSame ? "the same" : "NOT the same") + ")");
}

// A net read under dnn's names answers with the engine's bits, in the shape of the net's output
void checkNetAsDnnNet(bool& allPassed, const char* file, const char* resource, const std::vector<float>& input) {
    const unsigned char* bytes = nullptr;
    size_t size = 0;
    std::string error;
    const std::shared_ptr<const net::Model> model = carriedNet(resource, error);
    bool same = false, shape = false, copySame = false;
    std::string got;
    if (model && SCMiner::embeddedResource(resource, &bytes, &size)) {
        const std::vector<float> engine = pass(model, net::Isa::Best, input);
        const std::vector<int>& in = net::inputShape(*model);
        const std::vector<int>& out = net::outputShape(*model);
        std::vector<float> held = input;
        const cv::Mat blob(static_cast<int>(in.size()), in.data(), CV_32F, held.data());
        try {
            net::as_dnn::Net read = net::as_dnn::readNetFromONNX(reinterpret_cast<const char*>(bytes), size);
            read.setPreferableBackend(net::as_dnn::DNN_BACKEND_OPENCV);
            read.setPreferableTarget(net::as_dnn::DNN_TARGET_CPU);
            read.setInput(blob);
            const cv::Mat answer = read.forward();
            shape = answer.dims == static_cast<int>(out.size());
            for (int d = 0; shape && d < answer.dims; d++) shape = answer.size[d] == out[static_cast<size_t>(d)];
            same = sameBits(floatsOf(answer), engine);
            net::as_dnn::Net copy = read;   // one net under two names
            copySame = !copy.empty() && sameBits(floatsOf(copy.forward()), engine);
            for (int d = 0; d < answer.dims; d++) got += (d ? "x" : "") + std::to_string(answer.size[d]);
        } catch (const cv::Exception& e) {
            got = e.err;
        }
    } else {
        got = error;
    }
    allPassed &= check(net::as_dnn::Net().empty() && same && shape && copySame,
                       std::string("net kernel: under dnn's names ") + file + " is read from the program's bytes "
                           "and answers with the engine's bits in the shape of the net's output, its copy as well "
                           "(got " + got + ", bits " + (same ? "the same" : "NOT the same") + ", the copy's " +
                           (copySame ? "the same" : "NOT the same") + ")");
}

// What dnn's calls refuse by throwing, these refuse by throwing, with the reason
void checkNetAsDnnRefusals(bool& allPassed) {
    const std::string unknown = smallFile(Wrong::Operator), small = smallFile(Wrong::Nothing);
    std::string file, blob, picture, none;
    const bool a = throwsNaming("Gather", file, [&] { net::as_dnn::readNetFromONNX(unknown.data(), unknown.size()); });
    const bool b = throwsNaming("1x2x5x7", blob, [&] {
        net::as_dnn::Net read = net::as_dnn::readNetFromONNX(small.data(), small.size());
        read.setInput(cv::Mat(3, 3, CV_32F, cv::Scalar(0)));
        read.forward();
    });
    const bool c = throwsNaming("three colours", picture,
                                [&] { net::as_dnn::blobFromImage(cv::Mat(4, 4, CV_8UC1, cv::Scalar(0))); });
    const bool d = throwsNaming("not read", none, [&] { net::as_dnn::Net().forward(); });
    allPassed &= check(a && b && c && d,
                       "net kernel: under dnn's names a file the engine does not take, a blob that is not the "
                       "net's input, a picture that is not three colours and a pass through no net each throw "
                       "with the reason (got '" + file + "' / '" + blob + "' / '" + picture + "' / '" + none + "')");
}

}  // namespace

void checkNet(bool& allPassed) {
    checkNetExp(allPassed);
    checkNetSharedLoops(allPassed);
    checkLineNet(allPassed, "textline.onnx", "TEXTLINE_MODEL", TEXTLINE_BEST_P);
    checkLineNet(allPassed, "textline_five.onnx", "TEXTLINE_MODEL_FIVE", TEXTLINE_FIVE_BEST_P);
    checkFinderNet(allPassed);
    checkNetSmallGraph(allPassed);
    checkNetRefusal(allPassed, Wrong::Operator, "an operator the engine does not know", "Gather");
    checkNetRefusal(allPassed, Wrong::AttributeNotKnown, "an attribute the engine does not know", "auto_pad");
    checkNetRefusal(allPassed, Wrong::AttributeMissing, "an attribute left out", "strides");
    checkNetRefusal(allPassed, Wrong::AttributeKind, "a whole number where an attribute is a float", "min");
    checkNetRefusal(allPassed, Wrong::DataType, "weights in doubles", "data type 11");
    checkNetRefusal(allPassed, Wrong::OperatorSet, "an operator set past the ones it knows", "14");
    checkNetRefusal(allPassed, Wrong::CutShort, "its last bytes missing", nullptr);
    checkNetAsDnnBlob(allPassed);
    checkNetAsDnnNet(allPassed, "textline.onnx", "TEXTLINE_MODEL", rowInput());
    checkNetAsDnnNet(allPassed, "panel_finder.onnx", "PANEL_FINDER_MODEL", bandInput());
    checkNetAsDnnRefusals(allPassed);
}

// --- against dnn, while it is linked. What follows leaves the program together with dnn: with it the include of
// --- NetAgainstDnn.h above, checkNetAgainstDnn's line in SelfTestSupport.h and its call in SelfTest.cpp, and
// --- src/dev/NetAgainstDnn.h and .cpp

namespace {

namespace against = SCMiner::against_dnn;

// The most a probability of a line net and a number of the finder's maps may differ between dnn and the engine on
// the self-test's pictures. Measured against dnn 4.10.0 (gcc 13, AVX2) on 22 December 2026: 3.28e-05 on the label
// rows, 3.01e-05 on the panels' rows, 1.14e-05 on the bands - last bits that 150 steps carry to a probability near
// one half. Fifteen times that is allowed; a broken operator moves a probability by 0.05 and more.
constexpr double AGAINST_DNN_LINE_MOST = 5.0e-4, AGAINST_DNN_FINDER_MOST = 2.0e-4;
// The fewest rows the pictures must give: they gave 12 (two of the 14 label pictures have no figures the glyph
// reader finds) and 217 that day; with fewer, the checks no longer look at what they were made on
constexpr int LABEL_ROWS_LEAST = 10, PANEL_ROWS_LEAST = 180;

// What rows gave through dnn and through the engine, taken together
struct RowsAgainstDnn {
    int rows = 0, sameText = 0, steps = 0, stepsDiffering = 0, sameFloats = 0, readersOwn = 0;
    double largest = 0;

    void add(const against::RowCompared& row) {
        rows++;
        sameText += row.steps > 0 && row.dnnText == row.engineText;
        steps += row.steps;
        stepsDiffering += row.stepsDiffering;
        sameFloats += row.sameFloats;
        readersOwn += row.readersOwn;
        largest = (std::max)(largest, row.largest);
    }
};

// A line net on rows: the same text and the same class at every step; the largest difference of a probability
// stated and small; and the rows the reader's - their floats dnn's, the reader's own answer one of the two nets'
void checkRowsAgainstDnn(bool& allPassed, const char* file, const RowsAgainstDnn& seen, int rowsLeast,
                         const std::string& rowsOf) {
    const std::string on = std::string("net kernel against dnn: ") + file + " on " + rowsOf;
    const std::string rows = std::to_string(seen.rows);
    allPassed &= check(seen.rows >= rowsLeast && seen.sameText == seen.rows && seen.stepsDiffering == 0,
                       on + " decodes to the same text and has the same likeliest class at every step (got " +
                           std::to_string(seen.sameText) + " of " + rows + " texts, " +
                           std::to_string(seen.steps - seen.stepsDiffering) + " of " + std::to_string(seen.steps) +
                           " steps; at least " + std::to_string(rowsLeast) + " rows)");
    allPassed &= check(seen.rows > 0 && seen.largest <= AGAINST_DNN_LINE_MOST,
                       on + " differs in a probability by " + shortNumber(AGAINST_DNN_LINE_MOST) +
                           " at most (got " + shortNumber(seen.largest) + ")");
    allPassed &= check(seen.rows > 0 && seen.sameFloats == seen.rows && seen.readersOwn == seen.rows,
                       on + " runs on the reader's own rows: the floats laid out for the engine have the bits of "
                            "dnn's, and the reader's own answer is one of the two nets' bit for bit (got " +
                           std::to_string(seen.sameFloats) + " and " + std::to_string(seen.readersOwn) + " of " + rows +
                           ")");
}

// One of the self-test's pictures; where it is not there, a failed check that names it
cv::Mat pictureOrFail(bool& allPassed, const char* underTests, const wchar_t* resource) {
    const cv::Mat picture = testPicture(underTests, resource);
    if (picture.empty()) {
        allPassed &= check(false, std::string("tests/") + underTests + " is beside the build or inside the exe");
    }
    return picture;
}

// textline.onnx on the rows of the self-test's label pictures: each picture one label's cut, its figures found by
// the glyph reader and cut round as the scan's second reader is given them
void checkLabelRowsAgainstDnn(bool& allPassed) {
    [&] {
        static const struct {
            const char* file;
            const wchar_t* resource;
        } LABELS[] = {
            {"canopy_marker_60000.png", L"SELFTEST_MARKER_CANOPY"},
            {"five_marker_17080_stop.png", L"SELFTEST_FIVE_MARKER_17080"},
            {"five_marker_22000.png", L"SELFTEST_FIVE_MARKER_22000"},
            {"five_marker_6000.png", L"SELFTEST_FIVE_MARKER_6000"},
            {"five_marker_7200_stop.png", L"SELFTEST_FIVE_MARKER_7200"},
            {"five_queue_100000.png", L"SELFTEST_FIVE_QUEUE"},
            {"five_queue_cut_100000.png", L"SELFTEST_FIVE_QUEUE_CUT"},
            {"five_tag_290m.png", L"SELFTEST_FIVE_TAG"},
            {"ship_readouts_marker_2000.png", L"SELFTEST_READOUTS_MARKER_2000"},
            {"ship_readouts_marker_specks.png", L"SELFTEST_READOUTS_MARKER_SPECKS"},
            {"ship_readouts_marker_tape.png", L"SELFTEST_READOUTS_MARKER_TAPE"},
            {"ui_text_counter_8000.png", L"SELFTEST_UI_TEXT_COUNTER"},
            {"ui_text_price_248.png", L"SELFTEST_UI_TEXT_PRICE"},
            {"ui_text_tooltip_150000.png", L"SELFTEST_UI_TEXT_TOOLTIP"},
        };
        against::LineNets nets(SCMiner::TextLineReader::Model::Shipped);
        if (!nets.ready()) {
            allPassed &= check(false, "net kernel against dnn: textline.onnx loads in a reader, in dnn and in the "
                                      "engine (" + nets.why() + ")");
            return;
        }
        against::MarkerRows labels;
        RowsAgainstDnn seen;
        int pictures = 0;
        for (const auto& label : LABELS) {
            const cv::Mat picture = pictureOrFail(allPassed, label.file, label.resource);
            if (picture.empty()) continue;
            pictures++;
            for (const against::CutRow& row : labels.ofLabel(picture)) seen.add(nets.compare(row.picture));
        }
        checkRowsAgainstDnn(allPassed, "textline.onnx", seen, LABEL_ROWS_LEAST,
                            "the rows of " + std::to_string(pictures) + " label pictures");
    }();
}

// textline_five.onnx on every row the looks at the self-test's 5.0 panels cut, and panel_finder.onnx on the band
// of each of their screens: each cut put back where it stood, as the panel's own checks look at it
void checkPanelsAgainstDnn(bool& allPassed) {
    [&] {
        static const struct {
            const char* file;
            const wchar_t* resource;
            cv::Point at;      // where the cut stood...
            cv::Size screen;   // ...on a screen of this size
        } PANELS[] = {
            {"scanpanel/panel5_golem.png", L"SELFTEST_FIVE_GOLEM", {3086, 413}, {5120, 1440}},
            {"scanpanel/panel5_mole_pilot.png", L"SELFTEST_FIVE_MOLE", {3018, 582}, {5120, 1440}},
            {"scanpanel/panel5_turret.png", L"SELFTEST_FIVE_TURRET", {2311, 1056}, {5120, 1440}},
            {"scanpanel/panel5_turret_short.png", L"SELFTEST_FIVE_TURRET_SHORT", {1086, 1048}, {2560, 1440}},
            {"scanpanel/panel5_turret_1218.png", L"SELFTEST_FIVE_TURRET_1218", {2300, 1090}, {5120, 1440}},
            {"scanpanel/panel5_torite.png", L"SELFTEST_FIVE_TORITE", {3001, 596}, {5120, 1440}},
            {"scanpanel/panel5_golem_app.png", L"SELFTEST_FIVE_GOLEM_APP", {3133, 462}, {5120, 1440}},
            {"scanpanel/panel5_hyun_ground.png", L"SELFTEST_FIVE_HYUN", {3015, 525}, {5120, 1440}},
            {"scanpanel/panel5_hyun_bright.png", L"SELFTEST_FIVE_HYUN_BRIGHT", {2950, 510}, {5120, 1440}},
        };
        against::LineNets lines(SCMiner::TextLineReader::Model::Five);
        against::FinderNets finder;
        if (!lines.ready() || !finder.ready()) {
            allPassed &= check(false, "net kernel against dnn: textline_five.onnx and panel_finder.onnx load in "
                                      "their readers, in dnn and in the engine (" + lines.why() + finder.why() + ")");
            return;
        }
        const PanelSwitches keep;
        SCMiner::setPanelToneMapped(false);
        RowsAgainstDnn seen;
        int looks = 0, bands = 0, sameCell = 0, bandsOwn = 0;
        double largest = 0;
        for (const auto& panel : PANELS) {
            const cv::Mat cut = pictureOrFail(allPassed, panel.file, panel.resource);
            if (cut.empty()) continue;
            const cv::Mat screen = onBlackScreen(cut, panel.at.x, panel.at.y, panel.screen);
            const against::BandCompared band = finder.compare(screen);
            bands += band.has;
            sameCell += band.has && band.dnnCell >= 0 && band.dnnCell == band.engineCell;
            bandsOwn += band.has && band.sameFloats && band.readersOwn;
            largest = (std::max)(largest, band.largest);
            SCMiner::ScanPanel read;
            SCMiner::FiveLook look;
            SCMiner::readPanelFive(screen, read, &lines.reader(), &look);
            looks += look.seen;
            for (const against::CutRow& row : against::rowsOf(look)) seen.add(lines.compare(row.picture));
        }
        const int screens = static_cast<int>(std::size(PANELS));
        checkRowsAgainstDnn(allPassed, "textline_five.onnx", seen, PANEL_ROWS_LEAST,
                            "the rows of " + std::to_string(looks) + " looks at 5.0 panels");
        const std::string on = "net kernel against dnn: panel_finder.onnx on the bands of " +
                               std::to_string(screens) + " screens";
        allPassed &= check(bands == screens && sameCell == bands,
                           on + " picks the same cell (got " + std::to_string(sameCell) + " of " +
                               std::to_string(bands) + " bands)");
        allPassed &= check(bands > 0 && largest <= AGAINST_DNN_FINDER_MOST,
                           on + " differs in a number of its maps by " + shortNumber(AGAINST_DNN_FINDER_MOST) +
                               " at most (got " + shortNumber(largest) + ")");
        allPassed &= check(bands > 0 && bandsOwn == bands,
                           on + " runs on the finder's own bands: the floats laid out for the engine have the bits "
                                "of dnn's, and the finder's own find is what one of the two nets' maps give (got " +
                               std::to_string(bandsOwn) + " of " + std::to_string(bands) + ")");
    }();
}

}  // namespace

void checkNetAgainstDnn(bool& allPassed) {
    checkLabelRowsAgainstDnn(allPassed);
    checkPanelsAgainstDnn(allPassed);
}

}  // namespace selftest_detail
