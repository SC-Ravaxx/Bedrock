#include "NetAsDnn.h"

#include "NetModel.h"

#include <string>
#include <utility>
#include <vector>

namespace SCMiner {
namespace net {
namespace as_dnn {

namespace {

// "1x3x48x320" of a shape, for a reason
std::string shapeText(const int* sizes, int dims) {
    std::string text;
    for (int d = 0; d < dims; d++) text += (d ? "x" : "") + std::to_string(sizes[d]);
    return text;
}

// Whether a blob is what a model takes: floats, in one piece, in the shape of the model's input
bool isInputOf(const cv::Mat& blob, const std::vector<int>& shape) {
    if (blob.type() != CV_32FC1 || !blob.isContinuous() || blob.dims != static_cast<int>(shape.size())) return false;
    for (int d = 0; d < blob.dims; d++) {
        if (blob.size[d] != shape[static_cast<size_t>(d)]) return false;
    }
    return true;
}

// A blob's number: a pixel less its mean, times the scale, the product in float - as OpenCV's dnn made it from
// 4.11 on (up to 4.10 in double), so every build gives a net the floats the Windows build's dnn 4.12 gave it.
float scaled(float apart, double scale) {
    return apart * static_cast<float>(scale);
}

}  // namespace

struct Net::Loaded {
    std::shared_ptr<const Model> model;
    Runner runner;
    cv::Mat input;

    explicit Loaded(std::shared_ptr<const Model> loaded) : model(std::move(loaded)), runner(model) {}
};

Net::Net() = default;

bool Net::empty() const {
    return !loaded_;
}

void Net::setInput(const cv::Mat& blob) {
    if (!loaded_) CV_Error(cv::Error::StsNullPtr, "an input for a net that was not read from a file");
    loaded_->input = blob;
}

cv::Mat Net::forward(int threads) {
    if (!loaded_) CV_Error(cv::Error::StsNullPtr, "a pass through a net that was not read from a file");
    const std::vector<int>& in = inputShape(*loaded_->model);
    const cv::Mat& blob = loaded_->input;
    if (!isInputOf(blob, in)) {
        CV_Error(cv::Error::StsBadSize,
                 "the net takes " + shapeText(in.data(), static_cast<int>(in.size())) + " floats in one piece, not " +
                     (blob.empty() ? std::string("nothing") : shapeText(blob.size.p, blob.dims) + " of type " +
                                                                  std::to_string(blob.type())));
    }
    const float* answer = loaded_->runner.run(blob.ptr<float>(), threads);
    const std::vector<int>& out = outputShape(*loaded_->model);
    return cv::Mat(static_cast<int>(out.size()), out.data(), CV_32F, const_cast<float*>(answer));
}

Net readNetFromONNX(const char* bytes, size_t size) {
    std::string reason;
    std::shared_ptr<const Model> model = loadOnnx(bytes, size, reason);
    if (!model) CV_Error(cv::Error::StsParseError, "not a net the engine runs: " + reason);
    Net net;
    net.loaded_ = std::make_shared<Net::Loaded>(std::move(model));
    return net;
}

cv::Mat blobFromImage(const cv::Mat& image, double scale, const cv::Size& size, const cv::Scalar& mean, bool swapRB,
                      bool crop) {
    constexpr int PLANES = 3;
    if (image.type() != CV_8UC3 || image.dims != 2 || image.empty()) {
        CV_Error(cv::Error::StsUnsupportedFormat, "a blob is made of a picture of 8-bit pixels in three colours");
    }
    if (size != cv::Size() || swapRB || crop) {
        CV_Error(cv::Error::StsNotImplemented, "a blob is made of the picture as it is: no size, no swap, no crop");
    }
    const int sizes[4] = {1, PLANES, image.rows, image.cols};
    cv::Mat blob(4, sizes, CV_32F);
    const size_t plane = static_cast<size_t>(image.rows) * static_cast<size_t>(image.cols);
    float* out = blob.ptr<float>();
    float meanOf[PLANES];
    for (int c = 0; c < PLANES; c++) meanOf[c] = static_cast<float>(mean[c]);
    for (int y = 0; y < image.rows; y++) {
        const unsigned char* row = image.ptr<unsigned char>(y);
        float* to = out + static_cast<size_t>(y) * static_cast<size_t>(image.cols);
        for (int x = 0; x < image.cols; x++) {
            for (int c = 0; c < PLANES; c++) {
                const float apart = static_cast<float>(row[x * PLANES + c]) - meanOf[c];
                to[static_cast<size_t>(c) * plane + static_cast<size_t>(x)] = scaled(apart, scale);
            }
        }
    }
    return blob;
}

}  // namespace as_dnn
}  // namespace net
}  // namespace SCMiner
