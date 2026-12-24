// The engine under the names of OpenCV's dnn module, which the two readers still call a net by
// (src/TextLineReader.cpp and src/panel/FiveModel.cpp; dnn itself is not in the program): a net read from the bytes
// of an .onnx file, given its input as a blob and asked for its answer, and a picture's bytes laid out as such a
// blob. Only what those two files call is here. Where the engine does not do what is asked, a call throws a
// cv::Exception that says why.
#pragma once

#include <opencv2/core.hpp>

#include <cstddef>
#include <memory>

namespace SCMiner {
namespace net {
namespace as_dnn {

// dnn's names for the one way the engine runs: its own code, on the CPU
enum Backend { DNN_BACKEND_OPENCV };
enum Target { DNN_TARGET_CPU };

// A net. Copies of a Net are one net, as dnn's are; two nets read from the same bytes are two, each with its own
// working memory, and run side by side.
class Net {
public:
    Net();
    // No net: one that was not read from a file
    bool empty() const;
    void setPreferableBackend(Backend) {}
    void setPreferableTarget(Target) {}
    // The blob the next forward() runs on: floats in the shape of the net's input. Held, not copied.
    void setInput(const cv::Mat& blob);
    // The net's answer to that blob, in the shape of the net's output: the net's own memory, good until this net's
    // next forward(). Throws where there is no net or the blob is not what the net takes. `threads` as Runner::run's
    // (NetModel.h).
    cv::Mat forward(int threads = 0);

private:
    struct Loaded;
    std::shared_ptr<Loaded> loaded_;
    friend Net readNetFromONNX(const char* bytes, size_t size);
};

// The net in the bytes of an .onnx file. Throws with the engine's reason where it does not take the file.
Net readNetFromONNX(const char* bytes, size_t size);

// A picture of 8-bit pixels in three colours as the blob of one picture: 1 x 3 x rows x columns floats, plane by
// plane in the picture's order of colours, each (pixel - mean) * scale in float, as OpenCV's dnn made it from 4.11
// on. The picture is taken at its own size and its colours in their order: `size`, `swapRB` and `crop` are dnn's
// parameters and must be left as they are here.
cv::Mat blobFromImage(const cv::Mat& image, double scale = 1.0, const cv::Size& size = cv::Size(),
                      const cv::Scalar& mean = cv::Scalar(), bool swapRB = false, bool crop = false);

}  // namespace as_dnn
}  // namespace net
}  // namespace SCMiner
