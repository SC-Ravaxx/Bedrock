#include "TextLineReader.h"
#include "DevSwitch.h"
#include "EmbeddedData.h"

#include <mutex>
#include <opencv2/core/utility.hpp>
#include <opencv2/dnn.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

// This file's net runs on Bedrock's own engine: inside SCMiner, cv::dnn is the engine under dnn's names
// (net/NetAsDnn.h); every other name of cv:: is OpenCV's as before.
#include "net/NetAsDnn.h"
namespace SCMiner {
namespace cv {
using namespace ::cv;
namespace dnn = ::SCMiner::net::as_dnn;
}  // namespace cv
}  // namespace SCMiner

namespace SCMiner {

namespace {

// The recogniser's input: PaddleOCR's recognition shape. The model file has
// it fixed (tools/fix_onnx_shape.py); a line narrower than this is padded
// out, a wider one squeezed, as PaddleOCR itself does.
constexpr int LINE_H = 48;
constexpr int LINE_W = 320;

// Room around the glyph reader's row, in row heights. On 230 labelled
// frames 0.3 / 0.6 / 0.3 read 197; the locator's own row box, which often
// takes the pin in, read 173, and 0.2 on the left with 1.0 on the right 191.
constexpr double ROOM_LEFT = 0.3;
constexpr double ROOM_RIGHT = 0.6;
constexpr double ROOM_ABOVE_BELOW = 0.3;

// The room on the left that takes a marker's pin in whole: on the 5.0
// plates of the self-test the pin stands 0.4 to 2.15 row heights left of
// the digits and the plate ends 2.5 to 2.9 row heights out. A line of text
// has its last word there - the colon of the PTU's queue "wait: 100.000"
// stands half a row height left of its digits.
constexpr double ROOM_LEFT_PIN = 2.2;

cv::Rect roomAround(const cv::Rect& digitBox, const cv::Size& crop, double leftRoom) {
    const double h = digitBox.height;
    const int left = static_cast<int>(std::lround(h * leftRoom));
    const int right = static_cast<int>(std::lround(h * ROOM_RIGHT));
    const int vertical = static_cast<int>(std::lround(h * ROOM_ABOVE_BELOW));
    const cv::Rect around(digitBox.x - left, digitBox.y - vertical, digitBox.width + left + right,
                          digitBox.height + 2 * vertical);
    return around & cv::Rect(0, 0, crop.width, crop.height);
}

// A cutter row this many figures longer than the number read means the
// recogniser lost a digit: 4,000 read where the row held 44,000 (three of
// the recogniser's six wrong values on the labelled frames). A difference of
// one is normal - the pin's tip or a comma blob counted in.
constexpr int MAX_ROW_SURPLUS = 1;

// When the glyph reader counts as having hesitated over its value: its least
// sure digit led the runner-up by less than this (Reading::minMargin, 0..100).
// Among its accepted readings that is one in twenty-five - lead 0 or 1 - and
// it is where its wrong values were; the neural reader's wrong overrules all
// came against a lead of 2 to 7.
constexpr double HESITANT_LEAD_DEFAULT = 1.5;

// How sure the recogniser has to be of a line to overrule a glyph reader
// that did not hesitate. Measured, see judge().
constexpr double OVERRULE_MEAN = 0.93;
// ...and a bar the workshop can move, to weigh "it overrules only a glyph
// reader that hesitated" against "it always overrules" on the same frames
// (SCMINER_TEXTLINE_LEAD=100 makes every disagreement an overrule)
inline double hesitantLead() {
    static const double bar = DEV_ENV("SCMINER_TEXTLINE_LEAD")
                                  ? std::atof(DEV_ENV("SCMINER_TEXTLINE_LEAD")) : HESITANT_LEAD_DEFAULT;
    return bar;
}

// The resource each model is carried as (resources/bedrock.rc,
// EmbeddedData.cpp)
const char* resourceOf(TextLineReader::Model model) {
    return model == TextLineReader::Model::Five ? "TEXTLINE_MODEL_FIVE" : "TEXTLINE_MODEL";
}

// The least mean certainty a line may come with: none. On the labelled
// frames its wrong values came at 71-92 % and right ones from 63 % up, so a
// floor costs more readings than it saves; a value only this reader saw has
// to come back in later scans before it is shown, and that is the guard.
constexpr double MIN_MEAN = 0.0;

// A line as the net takes it: brought to 48 pixels high keeping its shape, at
// most 320 wide (a wider one squeezed), padded out with mid-grey, normalised
cv::Mat lineBlob(const cv::Mat& input) {
    cv::Mat bgr;
    if (input.channels() == 4) {
        cv::cvtColor(input, bgr, cv::COLOR_BGRA2BGR);
    } else if (input.channels() == 1) {
        cv::cvtColor(input, bgr, cv::COLOR_GRAY2BGR);
    } else {
        bgr = input;
    }
    const int width = std::clamp(static_cast<int>(std::lround(bgr.cols * static_cast<double>(LINE_H) / bgr.rows)),
                                 1, LINE_W);
    cv::Mat sized;
    cv::resize(bgr, sized, cv::Size(width, LINE_H), 0, 0, cv::INTER_CUBIC);
    if (width < LINE_W) {
        // Mid-grey: zero once normalised, which is what PaddleOCR pads with
        cv::Mat padded;
        cv::copyMakeBorder(sized, padded, 0, 0, 0, LINE_W - width, cv::BORDER_CONSTANT, cv::Scalar::all(127.5));
        sized = padded;
    }
    // (x/255 - 0.5) / 0.5, the normalisation the model was trained with;
    // the channels stay in OpenCV's BGR order, which is PaddleOCR's too
    return cv::dnn::blobFromImage(sized, 1.0 / 127.5, cv::Size(), cv::Scalar::all(127.5), false, false);
}

// ln(e^a + e^b), -infinity taken in
double logSum(double a, double b) {
    if (a < b) std::swap(a, b);
    if (b == -std::numeric_limits<double>::infinity()) return a;
    return a + std::log1p(std::exp(b - a));
}

// Reading ahead (TextLineReader::expectRows): a picture by its bytes - its
// size, its type and every byte of every row, so a picture equal to another
// is the very same one, never a similar one
std::uint64_t pictureHash(const cv::Mat& m) {
    std::uint64_t hash = 0xcbf29ce484222325ull;
    auto mix = [&](const unsigned char* p, size_t n) {
        for (size_t i = 0; i < n; i++) {
            hash ^= p[i];
            hash *= 0x100000001b3ull;
        }
    };
    const int head[3] = {m.rows, m.cols, m.type()};
    mix(reinterpret_cast<const unsigned char*>(head), sizeof(head));
    for (int r = 0; r < m.rows; r++) mix(m.ptr<unsigned char>(r), m.cols * m.elemSize());
    return hash;
}

bool samePicture(const cv::Mat& a, const cv::Mat& b) {
    if (a.rows != b.rows || a.cols != b.cols || a.type() != b.type()) return false;
    const size_t bytes = a.cols * a.elemSize();
    for (int r = 0; r < a.rows; r++) {
        if (std::memcmp(a.ptr<unsigned char>(r), b.ptr<unsigned char>(r), bytes) != 0) return false;
    }
    return true;
}

// ...what it keeps: the groups a look handed over, the readings kept with
// their pictures, and the nets beside the reader's own
struct ReadAhead {
    static constexpr size_t KEPT = 64;    // readings kept, the newest
    static constexpr size_t NETS = 3;     // copies of the model beside the reader's own
    struct Group {
        std::vector<cv::Mat> rows;        // as handed over, by place (an empty one is never read ahead)
        std::vector<std::uint64_t> hashes;
        std::vector<char> asked;          // asked for in this hand-over (read, or taken from what was kept)
    };
    struct Kept {
        std::uint64_t hash = 0;
        cv::Mat picture;                  // a copy: the bytes the reading was made of
        TextLineReader::Line line;
    };
    struct Net {
        cv::dnn::Net net;
        std::mutex running;
        bool ready = false;
        bool failed = false;
    };
    std::mutex lock;                      // groups, kept, counts
    std::atomic<bool> on{false};          // once a look handed rows over
    std::vector<Group> groups;
    bool begun = false;                   // a row of this hand-over asked for
    // the places asked for in the last hand-over of as many groups that asked
    // for any (a hand-over that asked for none leaves it)
    std::map<size_t, std::vector<std::vector<char>>> last;
    std::deque<Kept> kept;
    TextLineReader::AheadCounts counts;
    std::mutex netsLock;                  // nets (each net has its own lock)
    std::vector<std::unique_ptr<Net>> nets;

    // a reading kept of this very picture
    const Kept* find(std::uint64_t hash, const cv::Mat& picture) const {
        for (auto it = kept.rbegin(); it != kept.rend(); ++it) {
            if (it->hash == hash && samePicture(it->picture, picture)) return &*it;
        }
        return nullptr;
    }
    void keep(std::uint64_t hash, const cv::Mat& picture, const TextLineReader::Line& line) {
        if (find(hash, picture)) return;
        kept.push_back(Kept{hash, picture.clone(), line});
        while (kept.size() > KEPT) kept.pop_front();
    }
    // the hand-over's places asked for, remembered for the next of as many groups
    void remember() {
        bool any = false;
        std::vector<std::vector<char>> asked;
        for (const Group& g : groups) {
            asked.push_back(g.asked);
            for (char c : g.asked) any = any || c;
        }
        if (any) last[groups.size()] = std::move(asked);
    }
};

// One reading on a net, as read() makes it: the same picture, the same net's
// answer, the same decoding (decode, which read() does in place)
TextLineReader::Line readOnNet(const TextLineReader& owner, cv::dnn::Net& net, const cv::Mat& input) {
    const auto start = std::chrono::steady_clock::now();
    const cv::Mat blob = lineBlob(input);
    net.setInput(blob);
    const cv::Mat out = net.forward();   // 1 x steps x classes, the net's own memory
    TextLineReader::Line line = owner.decode(cv::Mat(out.size[1], out.size[2], CV_32F, const_cast<float*>(out.ptr<float>())));
    line.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return line;
}

}  // namespace

struct TextLineReader::Impl {
    cv::dnn::Net net;
    std::vector<std::string> keys;   // index 1.. of the model's output; 0 is CTC's blank
    std::unordered_map<std::string, int> classOf;   // a key's class: its index in keys, plus one
    bool ready = false;
    // The net runs one line at a time: the loadout off the HUD is read on a
    // thread of its own (Application::readLoadoutOnHud), the panels and the
    // signatures on the window's, a composition list in a job of its own
    // (Application::readContentsOnHud) - each reader with its own lock: the
    // 5.0 panel's lines and its list's share the 5.0 reader's
    std::mutex running;
    // The model it runs: which, and its bytes - the exe's own where it came
    // from there, else the copy read from a file
    Model model = Model::Shipped;
    const unsigned char* modelData = nullptr;
    size_t modelSize = 0;
    std::string modelFile;
    // the rows a look reads together, read side by side (expectRows)
    ReadAhead ahead;

    // A net to read on beside others: the reader's own where it is free, else a copy of the model (loaded the
    // first time it is needed); none where every one is busy. `lock` is held on it until the caller frees it
    cv::dnn::Net* takeNet(std::mutex*& lock);
    // The net's output (steps x classes) for each picture, side by side on up to `nets` nets, each worker on a
    // net of its own; what no net was free for runs on the reader's own net after them, one after another
    std::vector<cv::Mat> sideBySide(const std::vector<cv::Mat>& pictures, size_t nets);
};

TextLineReader::TextLineReader() : impl_(std::make_unique<Impl>()) {}
TextLineReader::~TextLineReader() = default;

bool TextLineReader::ready() const { return impl_->ready; }
TextLineReader::Model TextLineReader::model() const { return impl_->model; }
size_t TextLineReader::modelBytes() const { return impl_->modelSize; }

std::uint64_t TextLineReader::modelHash() const {
    if (!impl_->modelData) return 0;
    std::uint64_t hash = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < impl_->modelSize; i++) {
        hash ^= impl_->modelData[i];
        hash *= 0x100000001b3ull;
    }
    return hash;
}

bool TextLineReader::load(const void* model, size_t modelBytes, const std::string& keys) {
    impl_->ready = false;
    impl_->model = Model::Shipped;
    impl_->modelData = nullptr;
    impl_->modelSize = 0;
    impl_->modelFile.clear();
    if (!model || modelBytes == 0 || keys.empty()) return false;
    try {
        impl_->net = cv::dnn::readNetFromONNX(static_cast<const char*>(model), modelBytes);
        if (impl_->net.empty()) return false;
        impl_->net.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        impl_->net.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
    } catch (const cv::Exception& e) {
        std::cerr << "[textline] the model could not be built: " << e.what() << std::endl;
        return false;
    }
    impl_->keys.clear();
    size_t start = 0;
    while (start < keys.size()) {
        size_t end = keys.find('\n', start);
        if (end == std::string::npos) end = keys.size();
        std::string key = keys.substr(start, end - start);
        if (!key.empty() && key.back() == '\r') key.pop_back();
        impl_->keys.push_back(key);
        start = end + 1;
    }
    // PaddleOCR's alphabet ends in a space the file does not spell out
    impl_->keys.push_back(" ");
    impl_->classOf.clear();
    for (size_t k = 0; k < impl_->keys.size(); k++) impl_->classOf.emplace(impl_->keys[k], static_cast<int>(k) + 1);
    impl_->ready = true;
    // The first pass through a net allocates everything it will need; paid
    // here rather than on the first marker the player looks at
    try {
        read(cv::Mat(LINE_H, 120, CV_8UC3, cv::Scalar::all(40)));
    } catch (const cv::Exception& e) {
        std::cerr << "[textline] the model does not run: " << e.what() << std::endl;
        impl_->ready = false;
    }
    return impl_->ready;
}

bool TextLineReader::loadEmbedded(Model which) {
    // The pair the program carries (TEXTLINE_MODEL or TEXTLINE_MODEL_FIVE,
    // and TEXTLINE_KEYS): a resource on Windows, assembled in on Linux - see
    // EmbeddedData.cpp
    const unsigned char* model = nullptr;
    const unsigned char* keys = nullptr;
    size_t modelBytes = 0, keyBytes = 0;
    if (!embeddedResource(resourceOf(which), &model, &modelBytes) ||
        !embeddedResource("TEXTLINE_KEYS", &keys, &keyBytes)) {
        return false;
    }
    const std::string alphabet(reinterpret_cast<const char*>(keys), keyBytes);
    // Dev only: the model from a file, for measuring another one in its
    // place (the alphabet stays the program's own)
    if (const char* file = DEV_ENV(which == Model::Five ? "SCMINER_TEXTLINE_MODEL_FIVE" : "SCMINER_TEXTLINE_MODEL")) {
        std::ifstream in(file, std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (bytes.empty()) {
            std::cerr << "[textline] no model in " << file << std::endl;
            return false;
        }
        std::cerr << "[textline] model from " << file << " (" << bytes.size() << " bytes)" << std::endl;
        if (!load(bytes.data(), bytes.size(), alphabet)) return false;
        impl_->modelFile = std::move(bytes);
        model = reinterpret_cast<const unsigned char*>(impl_->modelFile.data());
        modelBytes = impl_->modelFile.size();
    } else if (!load(model, modelBytes, alphabet)) {
        return false;
    }
    impl_->model = which;
    impl_->modelData = model;
    impl_->modelSize = modelBytes;
    return true;
}

TextLineReader::Line TextLineReader::read(const cv::Mat& input) {
    Line line;
    if (!impl_->ready || input.empty()) return line;
    // the very same picture read before, or read ahead with its group (expectRows)
    if (impl_->ahead.on && readAhead(input, line)) return line;
    const auto start = std::chrono::steady_clock::now();
    const cv::Mat blob = lineBlob(input);
    // (held until the output is read: it is the net's own memory)
    std::lock_guard<std::mutex> one(impl_->running);
    impl_->net.setInput(blob);
    const cv::Mat out = impl_->net.forward();   // 1 x steps x classes, already a softmax

    // CTC, greedy: the likeliest class at every step, repeats merged, blanks dropped
    const int steps = out.size[1], classes = out.size[2];
    const float* p = out.ptr<float>();
    int previous = -1;
    double sum = 0.0;
    int kept = 0;
    line.least = 1.0;
    for (int t = 0; t < steps; t++) {
        const float* row = p + static_cast<size_t>(t) * classes;
        const int best = static_cast<int>(std::max_element(row, row + classes) - row);
        if (best != 0 && best != previous && best - 1 < static_cast<int>(impl_->keys.size())) {
            line.text += impl_->keys[best - 1];
            sum += row[best];
            line.least = (std::min)(line.least, static_cast<double>(row[best]));
            kept++;
        }
        previous = best;
    }
    line.mean = kept > 0 ? sum / kept : 0.0;
    if (kept == 0) line.least = 0.0;
    line.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    if (impl_->ahead.on) keepReading(input, line);
    return line;
}

void TextLineReader::expectRows(const std::vector<std::vector<cv::Mat>>& groups) {
    static const bool never = DEV_ENV("SCMINER_NO_READ_AHEAD") != nullptr;
    if (never || !impl_->ready) return;
    // every row at its place, an empty one too: the next hand-over's places
    // are this one's (a group of one is read alone, as before)
    std::vector<ReadAhead::Group> handed;
    for (const std::vector<cv::Mat>& rows : groups) {
        ReadAhead::Group group;
        for (const cv::Mat& row : rows) {
            group.rows.push_back(row);
            group.hashes.push_back(row.empty() ? 0 : pictureHash(row));
            group.asked.push_back(0);
        }
        handed.push_back(std::move(group));
    }
    ReadAhead& a = impl_->ahead;
    std::lock_guard<std::mutex> hold(a.lock);
    a.remember();
    a.on = true;
    a.groups = std::move(handed);
    a.begun = false;
}

TextLineReader::AheadCounts TextLineReader::aheadCounts() const {
    std::lock_guard<std::mutex> hold(impl_->ahead.lock);
    return impl_->ahead.counts;
}

void TextLineReader::keepReading(const cv::Mat& input, const Line& line) {
    const std::uint64_t hash = pictureHash(input);
    ReadAhead& a = impl_->ahead;
    std::lock_guard<std::mutex> hold(a.lock);
    a.keep(hash, input, line);
    a.counts.alone++;
}

bool TextLineReader::readAhead(const cv::Mat& input, Line& out) {
    ReadAhead& a = impl_->ahead;
    const std::uint64_t hash = pictureHash(input);
    // the rows to read side by side, not read yet
    std::vector<cv::Mat> rows;
    std::vector<std::uint64_t> hashes;
    bool kept = false;
    {
        std::lock_guard<std::mutex> hold(a.lock);
        if (const ReadAhead::Kept* k = a.find(hash, input)) {
            out = k->line;
            a.counts.kept++;
            kept = true;
        }
        // its place in the hand-over (the first with these very bytes)
        size_t gi = 0, ri = 0;
        bool handed = false;
        for (size_t g = 0; g < a.groups.size() && !handed; g++) {
            const ReadAhead::Group& group = a.groups[g];
            for (size_t r = 0; r < group.rows.size() && !handed; r++) {
                if (!group.rows[r].empty() && group.hashes[r] == hash && samePicture(group.rows[r], input)) {
                    gi = g;
                    ri = r;
                    handed = true;
                }
            }
        }
        if (!handed) return kept;
        ReadAhead::Group& group = a.groups[gi];
        bool groupAsked = false;   // another row of its group asked for before
        for (size_t r = 0; r < group.asked.size(); r++) groupAsked = groupAsked || (r != ri && group.asked[r]);
        group.asked[ri] = 1;
        auto unread = [&](size_t g, size_t r) {
            const ReadAhead::Group& x = a.groups[g];
            return !x.rows[r].empty() && !a.find(x.hashes[r], x.rows[r]);
        };
        auto take = [&](size_t g, size_t r) {
            const ReadAhead::Group& x = a.groups[g];
            for (size_t k = 0; k < rows.size(); k++) {
                if (hashes[k] == x.hashes[r] && samePicture(rows[k], x.rows[r])) return;   // the same bytes twice
            }
            rows.push_back(x.rows[r]);
            hashes.push_back(x.hashes[r]);
        };
        const auto last = a.last.find(a.groups.size());
        const bool remembered = last != a.last.end();
        if (!a.begun) {
            // the first row asked for: with the rows the last such hand-over asked for
            a.begun = true;
            if (remembered) {
                if (!kept) take(gi, ri);
                for (size_t g = 0; g < a.groups.size() && g < last->second.size(); g++) {
                    for (size_t r = 0; r < a.groups[g].rows.size() && r < last->second[g].size(); r++) {
                        if (last->second[g][r] && !(g == gi && r == ri) && unread(g, r)) take(g, r);
                    }
                }
            }
        }
        if (rows.size() < 2) {
            rows.clear();
            hashes.clear();
            // a group's second row asked for: the rest of it; nothing remembered
            // yet (the first hand-over): the whole group at its first
            if (!kept && (groupAsked || !remembered)) {
                for (size_t r = 0; r < group.rows.size(); r++) {
                    if (unread(gi, r)) take(gi, r);
                }
            }
        }
    }
    if (rows.size() < 2) return kept;   // read alone, as before (or taken from what was kept)
    // ...side by side, each on a net of its own: the reader's own where it is
    // free, else a copy of the model, loaded the first time it is needed (an
    // OpenCV loop met inside another runs on the thread it is met on: one
    // thread each)
    std::vector<Line> read(rows.size());
    std::vector<char> done(rows.size(), 0);
    auto takeNet = [&](std::mutex*& lock) { return impl_->takeNet(lock); };
    // a net to each worker, each taking the next row not taken yet (more rows
    // than nets: the nets read on)
    std::atomic<size_t> next{0};
    const int workers = (int)(std::min)(rows.size(), ReadAhead::NETS + 1);
    cv::parallel_for_(cv::Range(0, workers), [&](const cv::Range& range) {
        for (int w = range.start; w < range.end; w++) {
            std::mutex* lock = nullptr;
            cv::dnn::Net* net = takeNet(lock);
            if (!net) continue;   // the others read on; a row none read is read alone when asked for
            for (size_t k = next++; k < rows.size(); k = next++) {
                try {
                    read[k] = readOnNet(*this, *net, rows[k]);
                    done[k] = 1;
                } catch (const cv::Exception& e) {
                    std::cerr << "[textline] a reading ahead failed: " << e.what() << std::endl;
                }
            }
            lock->unlock();
        }
    }, (double)workers);
    bool found = kept;
    std::lock_guard<std::mutex> hold(a.lock);
    for (size_t k = 0; k < rows.size(); k++) {
        if (!done[k]) continue;
        a.keep(hashes[k], rows[k], read[k]);
        a.counts.sideBySide++;
        if (!found && hashes[k] == hash && samePicture(rows[k], input)) {
            out = read[k];
            found = true;
        }
    }
    return found;
}

cv::dnn::Net* TextLineReader::Impl::takeNet(std::mutex*& lock) {
    if (running.try_lock()) {
        lock = &running;
        return &net;
    }
    ReadAhead::Net* copy = nullptr;
    {
        std::lock_guard<std::mutex> hold(ahead.netsLock);
        for (std::unique_ptr<ReadAhead::Net>& n : ahead.nets) {
            if (!n->failed && n->running.try_lock()) {
                copy = n.get();
                break;
            }
        }
        if (!copy && ahead.nets.size() < ReadAhead::NETS && modelData) {
            ahead.nets.push_back(std::make_unique<ReadAhead::Net>());
            copy = ahead.nets.back().get();
            copy->running.lock();
        }
    }
    if (!copy) return nullptr;
    if (!copy->ready) {
        try {
            copy->net = cv::dnn::readNetFromONNX(reinterpret_cast<const char*>(modelData), modelSize);
            if (!copy->net.empty()) {
                copy->net.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
                copy->net.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
                copy->ready = true;
            }
        } catch (const cv::Exception& e) {
            std::cerr << "[textline] a copy of the model could not be built: " << e.what() << std::endl;
        }
        if (!copy->ready) {
            copy->failed = true;
            copy->running.unlock();
            return nullptr;
        }
    }
    lock = &copy->running;
    return &copy->net;
}

std::vector<cv::Mat> TextLineReader::Impl::sideBySide(const std::vector<cv::Mat>& pictures, size_t nets) {
    std::vector<cv::Mat> out(pictures.size());
    // a picture through a net: its output, copied out of the net's own memory
    auto pass = [&](cv::dnn::Net& on, const cv::Mat& blob, size_t k) {
        on.setInput(blob);
        const cv::Mat o = on.forward();   // 1 x steps x classes
        out[k] = cv::Mat(o.size[1], o.size[2], CV_32F, const_cast<float*>(o.ptr<float>())).clone();
    };
    // a worker to a net, each taking the next picture not taken yet (an OpenCV
    // loop met inside another runs on the thread it is met on: one thread each)
    std::atomic<size_t> next{0};
    const size_t workers = (std::min)(pictures.size(), nets);
    if (workers > 1) {
        cv::parallel_for_(cv::Range(0, (int)workers), [&](const cv::Range& range) {
            for (int w = range.start; w < range.end; w++) {
                std::mutex* lock = nullptr;
                cv::dnn::Net* on = takeNet(lock);
                if (!on) continue;   // the others read on
                std::lock_guard<std::mutex> held(*lock, std::adopt_lock);
                for (size_t k = next++; k < pictures.size(); k = next++) {
                    if (pictures[k].empty()) continue;
                    try {
                        pass(*on, lineBlob(pictures[k]), k);
                    } catch (const cv::Exception& e) {
                        std::cerr << "[textline] a reading side by side failed: " << e.what() << std::endl;
                    }
                }
            }
        }, (double)workers);
    }
    for (size_t k = next++; k < pictures.size(); k = next++) {
        if (pictures[k].empty()) continue;
        const cv::Mat blob = lineBlob(pictures[k]);
        std::lock_guard<std::mutex> one(running);
        pass(net, blob, k);
    }
    return out;
}

cv::Mat TextLineReader::probabilities(const cv::Mat& input) {
    if (!impl_->ready || input.empty()) return cv::Mat();
    const cv::Mat blob = lineBlob(input);
    std::lock_guard<std::mutex> one(impl_->running);
    impl_->net.setInput(blob);
    const cv::Mat out = impl_->net.forward();   // 1 x steps x classes, the net's own memory
    return cv::Mat(out.size[1], out.size[2], CV_32F, const_cast<float*>(out.ptr<float>())).clone();
}

std::vector<cv::Mat> TextLineReader::probabilities(const std::vector<cv::Mat>& pictures, size_t nets) {
    // One pass a picture: the net's ONNX graph has its batch of one in a
    // reshape, so several pictures cannot go through in one pass - side by
    // side on nets of their own they can
    if (!impl_->ready) return std::vector<cv::Mat>(pictures.size());
    return impl_->sideBySide(pictures, nets);
}

std::vector<TextLineReader::Line> TextLineReader::readSideBySide(const std::vector<cv::Mat>& pictures, size_t nets) {
    const auto start = std::chrono::steady_clock::now();
    const std::vector<cv::Mat> read = probabilities(pictures, nets);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::vector<Line> out;
    for (const cv::Mat& p : read) {
        out.push_back(decode(p));
        out.back().ms = ms / (double)read.size();
    }
    return out;
}

TextLineReader::Line TextLineReader::decode(const cv::Mat& probabilities) const {
    Line line;
    if (!impl_->ready || probabilities.empty() || probabilities.type() != CV_32F) return line;
    const int steps = probabilities.rows, classes = probabilities.cols;
    int previous = -1, kept = 0;
    double sum = 0.0;
    line.least = 1.0;
    for (int t = 0; t < steps; t++) {
        const float* row = probabilities.ptr<float>(t);
        const int best = static_cast<int>(std::max_element(row, row + classes) - row);
        if (best != 0 && best != previous && best - 1 < static_cast<int>(impl_->keys.size())) {
            line.text += impl_->keys[best - 1];
            sum += row[best];
            line.least = (std::min)(line.least, static_cast<double>(row[best]));
            kept++;
        }
        previous = best;
    }
    line.mean = kept > 0 ? sum / kept : 0.0;
    if (kept == 0) line.least = 0.0;
    return line;
}

bool TextLineReader::classesOf(const std::string& text, std::vector<int>& classes) const {
    classes.clear();
    for (size_t i = 0; i < text.size();) {
        // one character of UTF-8: a lead byte says how many bytes it takes
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        const size_t n = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : (lead >> 3) == 0x1E ? 4 : 1;
        const auto at = impl_->classOf.find(text.substr(i, n));
        if (at == impl_->classOf.end()) return false;
        classes.push_back(at->second);
        i += n;
    }
    return true;
}

double TextLineReader::logLikelihood(const cv::Mat& probabilities, const std::vector<int>& classes) {
    const double none = -std::numeric_limits<double>::infinity();
    if (probabilities.empty() || probabilities.type() != CV_32F || probabilities.dims != 2) return none;
    const int steps = probabilities.rows;
    for (const int c : classes) {
        if (c <= 0 || c >= probabilities.cols) return none;
    }
    // The states: a blank before, between and after the letters, so the
    // letters stand at the odd states
    const int states = 2 * static_cast<int>(classes.size()) + 1;
    auto classAt = [&](int s) { return s % 2 == 0 ? 0 : classes[s / 2]; };
    // a probability the net rounded to nothing counts as 1e-30
    auto lnOf = [](float p) { return std::log((std::max)(static_cast<double>(p), 1e-30)); };
    std::vector<double> alpha(states, none), next(states, none);
    const float* row = probabilities.ptr<float>(0);
    alpha[0] = lnOf(row[0]);
    if (states > 1) alpha[1] = lnOf(row[classAt(1)]);
    for (int t = 1; t < steps; t++) {
        row = probabilities.ptr<float>(t);
        for (int s = 0; s < states; s++) {
            double a = alpha[s];
            if (s >= 1) a = logSum(a, alpha[s - 1]);
            // a letter may follow the one before it straight on, unless the
            // two are the same: then a blank has to stand between
            if (s >= 2 && s % 2 == 1 && classAt(s) != classAt(s - 2)) a = logSum(a, alpha[s - 2]);
            next[s] = a == none ? none : a + lnOf(row[classAt(s)]);
        }
        alpha.swap(next);
    }
    return states > 1 ? logSum(alpha[states - 1], alpha[states - 2]) : alpha[0];
}

std::optional<TextLineReader::Number> TextLineReader::signatureIn(const std::string& input) {
    std::string t = input;
    // The alphabet has the full-width comma and full stop as well
    for (const auto& [wide, plain] : {std::pair<const char*, char>{"\xEF\xBC\x8C", ','},
                                      std::pair<const char*, char>{"\xEF\xBC\x8E", '.'}}) {
        for (size_t at; (at = t.find(wide)) != std::string::npos;) t.replace(at, std::strlen(wide), 1, plain);
    }
    // The shapes a recogniser trained on words gives the HUD's digits
    for (char& c : t) {
        if (c == 'o' || c == 'O') c = '0';
        else if (c == 'l' || c == 'I' || c == '|') c = '1';
    }
    auto digit = [&](size_t i) { return i < t.size() && t[i] >= '0' && t[i] <= '9'; };
    for (size_t i = 0; i < t.size(); i++) {
        if (!digit(i) || (i > 0 && digit(i - 1))) continue;
        size_t j = i;
        while (digit(j)) j++;
        const size_t lead = j - i;
        if (lead >= 1 && lead <= 3 && j < t.size() && (t[j] == ',' || t[j] == '.') && digit(j + 1) &&
            digit(j + 2) && digit(j + 3) && !digit(j + 4)) {
            Number n;
            n.value = std::stoi(t.substr(i, lead) + t.substr(j + 1, 3));
            n.digits = static_cast<int>(lead) + 3;
            return n;
        }
    }
    return std::nullopt;
}

cv::Rect TextLineReader::lineAround(const cv::Rect& digitBox, const cv::Size& crop) {
    return roomAround(digitBox, crop, ROOM_LEFT);
}

TextLineReader::Opinion TextLineReader::judge(const cv::Mat& source, const cv::Point& origin,
                                              const GlyphReader::Reading& reading, std::optional<int> accepted,
                                              const std::function<bool(int)>& known) {
    Opinion opinion;
    if (!impl_->ready || source.empty() || reading.digitBox.area() <= 0) return opinion;
    const cv::Rect where = lineAround(reading.digitBox + origin, source.size());
    if (where.width < 8 || where.height < 6) return opinion;
    opinion.line = read(source(where));
    static const double minMean = DEV_ENV("SCMINER_TEXTLINE_MEAN") ? std::atof(DEV_ENV("SCMINER_TEXTLINE_MEAN"))
                                                                    : MIN_MEAN;
    if (opinion.line.mean < minMean) return opinion;
    // A row written as no signature is written is no marker's, whatever the
    // glyphs made of it: on the PTU of 17 November 2026 the server queue's
    // "100.000000 s." was read as 100,000 (the glyph row ending where a
    // button crossed it, three figures in) and a mining tag's "290.0m" as
    // 20,000, where this line reads "100.0000" and "290.0m" (the afternoon's
    // recording). Not caught so: a line cut at the third figure as well -
    // read on to the right, it takes in what lies beside a marker's plate
    // (the cockpit's rivets beside the Golem's radar screen read "6,00022")
    if (writtenAsNoSignature(opinion.line.text)) {
        if (accepted) opinion.verdict = Verdict::Refutes;
        return opinion;
    }
    // The HUD sets a signature's thousands apart with a comma. A full stop
    // there is the recogniser's reading of one (7.200 and 17.080 on the PTU's
    // markers, 4.270 on 4.10's) - or a number that is no signature: the
    // queue's "100.000000 s.", cut by a button after "100.000" and read
    // 100,000 by both readers on 17 November 2026. Only then the row is read
    // again with the pin's room on its left: a marker's plate has its pin
    // there and nothing else, a line of text its last word ("wait: 100.000").
    // SCMINER_TEXTLINE_LEFT_ALL=1: read so on every line, for the bench (only
    // the full stop decides)
    static const bool leftAlways = DEV_ENV("SCMINER_TEXTLINE_LEFT_ALL") != nullptr;
    const bool fullStop = separatorOf(opinion.line.text) == '.';
    if (fullStop || leftAlways) {
        const cv::Rect wide = roomAround(reading.digitBox + origin, source.size(), ROOM_LEFT_PIN);
        if (wide.width >= 8 && wide.height >= 6) opinion.left = read(source(wide));
        if (fullStop && wordBefore(opinion.left.text)) {
            if (accepted) opinion.verdict = Verdict::Refutes;
            return opinion;
        }
    }
    const auto number = signatureIn(opinion.line.text);
    if (!number || !known(number->value)) return opinion;
    if (reading.glyphCount - number->digits > MAX_ROW_SURPLUS) return opinion;
    opinion.value = number->value;
    if (!accepted) {
        // A row the glyph reader read too, and this one reads as the same number
        // with one more figure in front of it, is the pin: the marker's own icon
        // sits left of the digits and a recogniser trained on words makes a 1 or a
        // 2 of it (26,800 for 6,800). None of the 41 lone readings on moving
        // footage has this shape, so the guard costs nothing.
        const std::string mine = std::to_string(number->value);
        const std::string theirs = reading.value > 0 ? std::to_string(reading.value) : std::string();
        if (!theirs.empty() && mine.size() == theirs.size() + 1 &&
            mine.compare(mine.size() - theirs.size(), theirs.size(), theirs) == 0) {
            opinion.value = 0;
            return opinion;
        }
        opinion.verdict = Verdict::Reads;
    } else {
        opinion.verdict = settle(reading, *accepted, number->value, opinion.line.mean);
    }
    return opinion;
}

TextLineReader::Verdict TextLineReader::settle(const GlyphReader::Reading& reading, int accepted, int lineValue,
                                               double lineMean) {
    if (lineValue == accepted) return Verdict::Agrees;
    const bool hesitated = reading.minMargin < hesitantLead();
    const bool digitLost = std::to_string(accepted).size() != std::to_string(lineValue).size();
    // ...or this reader is sure of what it read. On moving footage the glyph
    // reader is wrong with a clear lead often enough - a 6 read as an 8 looks
    // the same on every frame of that marker, so the scan repeating the reading
    // only confirms the mistake. On thirteen disagreements in moving MOLE
    // footage the recogniser's own certainty separates the two: right at
    // 92-98 %, wrong at 87-92 %. With this, all sixteen disagreements on that
    // footage come out right, and the three on still pictures where the glyph
    // reader was right and this one was not are still left alone.
    static const double sureMean = DEV_ENV("SCMINER_TEXTLINE_OVERRULE_MEAN")
                                       ? std::atof(DEV_ENV("SCMINER_TEXTLINE_OVERRULE_MEAN"))
                                       : OVERRULE_MEAN;
    const bool sure = lineMean >= sureMean;
    return hesitated || digitLost || sure ? Verdict::Differs : Verdict::Doubts;
}

const char* TextLineReader::name(Verdict v) {
    switch (v) {
        case Verdict::Agrees: return "agrees";
        case Verdict::Differs: return "differs";
        case Verdict::Doubts: return "doubts";
        case Verdict::Reads: return "reads";
        case Verdict::Refutes: return "refutes";
        default: return "none";
    }
}

}  // namespace SCMiner
