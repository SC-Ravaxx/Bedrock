// Bedrock's own inference engine for its three nets (resources/textline.onnx, textline_five.onnx,
// panel_finder.onnx) in place of OpenCV's dnn module: fp32, the ops these graphs use and no others, read straight
// from the .onnx files the exe carries. A model is loaded once and shared; each Runner has its own working memory, so
// copies of a net cost no second set of weights.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace SCMiner {
namespace net {

// Which inner loops a runner takes: the fastest the CPU has (those with AVX2 and FMA, else those with AVX alone,
// else the plain ones every x64 CPU runs), or by name the ones for AVX alone or the plain ones - the self-test
// checks all three. A CPU without AVX gets the plain ones whatever is asked for
enum class Isa { Best, Avx, Plain };

// A net as loaded: its plan of steps for the input shape the file fixes, its weights packed for them. Immutable.
class Model;

// The model in ONNX bytes, or null with the reason in `error` (an op, an attribute or a shape the engine does not
// take - it never guesses)
std::shared_ptr<const Model> loadOnnx(const void* bytes, size_t size, std::string& error);

// The input and output shapes of a model, and its count of steps (for the log)
const std::vector<int>& inputShape(const Model& model);
const std::vector<int>& outputShape(const Model& model);
size_t stepCount(const Model& model);

// One forward pass at a time on a model, with its own working memory. Its loops run on OpenCV's thread pool
// (cv::parallel_for_), so the app's thread count holds; while that pool is busy with another loop - the readers'
// rows side by side, or a pass on another thread - a runner's loops run on the thread that called it, as they do where
// run() is given one thread. A run's answer does not depend on the number of threads, on the thread, or on how the
// pool cut a loop up.
class Runner {
public:
    explicit Runner(std::shared_ptr<const Model> model, Isa isa = Isa::Best);
    ~Runner();
    Runner(const Runner&) = delete;
    Runner& operator=(const Runner&) = delete;
    // The input in the model's input shape, row-major floats (NCHW); the output in outputShape(), valid until the
    // next run. `threads`: on so many of the pool at most, 1 the caller's own; 0 on as many as the pool has
    const float* run(const float* input, int threads = 0);
    const char* kernels() const;   // "avx2", "avx" or "plain"

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace net
}  // namespace SCMiner
