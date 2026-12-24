// The 5.0 panel's third finder beside the ink and the labels' colour: a small
// net (resources/panel_finder.onnx, 356,692 weights) that finds the label
// column in the band beside the reticle by the panel's layout, whatever the
// ground's brightness, its place then refined by the column's own fine
// search (refineColumnAt) and taken only where the line reader reads the
// label words there (labelWordsAt). Trained on the app's own looks of every
// recording but two (145519 and 232327, held out), its targets the columns
// the ink or the colour found sure - no hand labels (panel model round 1,
// 3 December 2026). On the hold-outs and every variant (JPEG, hue-turned):
// at 0.5 with the words, no find off a panel and none at a wrong place; on
// the looks the ink and the colour left unsure inside a rock's window it
// found the column on 280 of 372.

#include "PanelFiveModel.h"

#include "DevSwitch.h"
#include "EmbeddedData.h"
#include "TextLineReader.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "PanelFiveDetail.h"

// This file's net runs on Bedrock's own engine: inside SCMiner, cv::dnn is the engine under dnn's names
// (net/NetAsDnn.h); every other name of cv:: is OpenCV's as before.
#include "../net/NetAsDnn.h"
namespace SCMiner {
namespace cv {
using namespace ::cv;
namespace dnn = ::SCMiner::net::as_dnn;
}  // namespace cv
}  // namespace SCMiner

namespace SCMiner {

namespace {

// The net's picture: the band area-scaled to 378 x 306 - a quarter on a
// 1440-line screen - laid top left into a black 384 x 320 picture, BGR, 0 to
// 255 (the net normalises). Its answer: four maps at an eighth of that, 48 x
// 40 cells - the label point's heat (a logit), its offset in the cell across
// and down, and the log of its size (Column::scale on a 1440-line screen).
constexpr int IN_W = 384, IN_H = 320;
constexpr int BAND_W = 378, BAND_H = 306;
constexpr int GRID_W = IN_W / 8, GRID_H = IN_H / 8;
// The net runs on the look's own thread: a pass on OpenCV's six took 17 ms of
// the processor for 4 of time, there it takes 6 for 6 (24 December 2026).
constexpr int NET_THREADS = 1;

struct Model {
    cv::dnn::Net net;
    std::string file;               // the bytes, where read from a file (the bench)
    const unsigned char* data = nullptr;
    size_t size = 0;
    bool ready = false;
    std::mutex running;             // one find at a time
};

void load(Model& m) {
    const unsigned char* data = nullptr;
    size_t size = 0;
    // Dev only: another model from a file, for benching it in this one's place
    if (const char* file = DEV_ENV("SCMINER_FIVE_MODEL_FILE")) {
        std::ifstream in(file, std::ios::binary);
        m.file.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        if (m.file.empty()) {
            std::cerr << "[five model] no model in " << file << std::endl;
            return;
        }
        std::cerr << "[five model] model from " << file << " (" << m.file.size() << " bytes)" << std::endl;
        data = reinterpret_cast<const unsigned char*>(m.file.data());
        size = m.file.size();
    } else if (!embeddedResource("PANEL_FINDER_MODEL", &data, &size)) {
        return;
    }
    try {
        m.net = cv::dnn::readNetFromONNX(reinterpret_cast<const char*>(data), size);
        if (m.net.empty()) return;
        m.net.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        m.net.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
        // the first pass allocates what every pass needs: paid here
        m.net.setInput(cv::dnn::blobFromImage(cv::Mat::zeros(IN_H, IN_W, CV_8UC3)));
        m.net.forward(NET_THREADS);
    } catch (const cv::Exception& e) {
        std::cerr << "[five model] the model does not run: " << e.what() << std::endl;
        return;
    }
    m.data = data;
    m.size = size;
    m.ready = true;
}

Model& model() {
    static Model m;
    static std::once_flag once;
    std::call_once(once, [] { load(m); });
    return m;
}

// Letters only, upper case
std::string letters(const std::string& text) {
    std::string out;
    for (unsigned char c : text) {
        if (std::isalpha(c)) out += (char)std::toupper(c);
    }
    return out;
}

int editDistance(const std::string& a, const std::string& b) {
    std::vector<int> d(b.size() + 1);
    for (size_t j = 0; j <= b.size(); j++) d[j] = (int)j;
    for (size_t i = 1; i <= a.size(); i++) {
        int previous = d[0];
        d[0] = (int)i;
        for (size_t j = 1; j <= b.size(); j++) {
            const int here = d[j];
            d[j] = (std::min)({d[j] + 1, d[j - 1] + 1, previous + (a[i - 1] != b[j - 1] ? 1 : 0)});
            previous = here;
        }
    }
    return d[b.size()];
}

}  // namespace

bool fiveModelReady() {
    return model().ready;
}

size_t fiveModelBytes() {
    const Model& m = model();
    return m.ready ? m.size : 0;
}

std::uint64_t fiveModelHash() {
    const Model& m = model();
    if (!m.ready) return 0;
    std::uint64_t hash = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < m.size; i++) {
        hash ^= m.data[i];
        hash *= 0x100000001b3ull;
    }
    return hash;
}

bool fiveModelFind(const cv::Mat& frame, FiveModelFind& find) {
    find = FiveModelFind();
    Model& m = model();
    if (!m.ready || frame.empty()) return false;
    const cv::Mat bgr = bgrOf(frame);
    if (bgr.type() != CV_8UC3) return false;
    const cv::Rect band = bandOf(bgr.size());
    if (band.width < 64 || band.height < 64) return false;
    cv::Mat input = cv::Mat::zeros(IN_H, IN_W, CV_8UC3);
    cv::Mat scaled = input(cv::Rect(0, 0, BAND_W, BAND_H));
    cv::resize(bgr(band), scaled, scaled.size(), 0, 0, cv::INTER_AREA);
    cv::Mat out;
    try {
        std::lock_guard<std::mutex> one(m.running);
        m.net.setInput(cv::dnn::blobFromImage(input));
        out = m.net.forward(NET_THREADS).clone();
    } catch (const cv::Exception& e) {
        std::cerr << "[five model] " << e.what() << std::endl;
        return false;
    }
    constexpr int CELLS = GRID_W * GRID_H;
    if (out.type() != CV_32F || !out.isContinuous() || out.total() < (size_t)(4 * CELLS)) return false;
    const float* d = out.ptr<float>();
    const int best = (int)(std::max_element(d, d + CELLS) - d);
    const int gx = best % GRID_W, gy = best / GRID_W;
    find.confidence = 1.0f / (1.0f + std::exp(-d[best]));
    const double px = (gx + 0.5 + d[CELLS + best]) * 8.0, py = (gy + 0.5 + d[2 * CELLS + best]) * 8.0;
    find.labels = cv::Point2d(band.x + px * band.width / BAND_W, band.y + py * band.height / BAND_H);
    find.scale = std::exp((double)d[3 * CELLS + best]) * bgr.rows / 1440.0;
    return true;
}

namespace five_detail {

// findColumn's fine stage about a place: the label column's shape matched in
// the ink twelve pixels of a 1440-line screen each way, at five sizes from
// 0.94 to 1.06 of the one given. Panel model round 1's replica, about the
// model's finds: today's sure column within 6 pixels on 1,452 of 1,452 looks.
Column refineColumnAt(const cv::Mat& ink, const cv::Point2d& at, double scale, double screen) {
    Column best;
    const cv::Mat& shape = firstLabels().shape;
    if (shape.empty() || ink.empty() || scale <= 0) return best;
    const int slack = (std::max)(4, (int)std::lround(12 * screen));
    for (double f : {0.94, 0.97, 1.0, 1.03, 1.06}) {
        const double s = scale * f;
        cv::Mat templ = shape;
        if (std::abs(s - 1.0) >= 0.005) {
            cv::resize(shape, templ,
                       cv::Size((std::max)(3, (int)std::lround(shape.cols * s)), (std::max)(3, (int)std::lround(shape.rows * s))),
                       0, 0, s < 1.0 ? cv::INTER_AREA : cv::INTER_LINEAR);
        }
        const cv::Point corner((int)std::lround(at.x - COLUMN_INSET * s) - slack, (int)std::lround(at.y - COLUMN_INSET * s) - slack);
        const cv::Rect window =
            cv::Rect(corner, cv::Size(templ.cols + 2 * slack, templ.rows + 2 * slack)) & cv::Rect(0, 0, ink.cols, ink.rows);
        if (window.width <= templ.cols || window.height <= templ.rows) continue;
        cv::Mat result;
        cv::matchTemplate(ink(window), templ, result, cv::TM_CCOEFF_NORMED);
        double score = 0;
        cv::Point loc;
        cv::minMaxLoc(result, nullptr, &score, nullptr, &loc);
        if (score > best.score) {
            best.score = score;
            best.scale = s;
            best.labels = window.tl() + loc + cv::Point((int)std::lround(COLUMN_INSET * s), (int)std::lround(COLUMN_INSET * s));
        }
    }
    return best;
}

// Whether the line reader's text is a label's word: its letters within one
// edit of a word of four letters, two of a longer one - the text whole or any
// part of it as long as the word (reader round 11's experiment c)
bool labelWordLike(const std::string& text, const std::string& word) {
    const std::string t = letters(text);
    if (t.empty()) return false;
    const int tolerance = word.size() <= 4 ? 1 : 2;
    int best = editDistance(t, word);
    for (size_t i = 0; i + word.size() <= t.size(); i++) best = (std::min)(best, editDistance(t.substr(i, word.size()), word));
    return best <= tolerance;
}

// How many of MASS, RESISTANCE and INSTABILITY the line reader reads beside
// a column: three strips from 6 units left of the labels to 100 right of
// them, each label's row 7 units above and below. Specific to the column: at
// the panel's sure columns 2 or 3 on 300 of 300 looks; one row up or down,
// two down, or 130 units right on 0 of 60 each; half a row down on 39 of 60.
// Or of the player's language file's three, where it has others (panelLabels)
// and more of them are read: always so many of one set, never of both together.
// (words: these alone - the other labels': turretColumn, besideColumn)
int labelWordsAt(const cv::Mat& bgr, const cv::Point& labels, double s, TextLineReader& lines, std::string* texts,
                 const PanelLabels* words) {
    std::vector<PanelLabels> sets = {words ? *words : gamePanelLabels()};
    if (!words && panelLabels() != PanelLabels{}) sets.push_back(panelLabels());
    std::vector<int> hits(sets.size());
    // the three strips handed to the reader first, so the first read reads
    // all three side by side (TextLineReader::expectRows; speed round 1)
    std::vector<cv::Mat> strips(3);
    for (int r = 0; r < 3; r++) {
        const cv::Point from((int)std::lround(labels.x - 6 * s),
                             (int)std::lround(labels.y + (r * LABEL_ROWS_APART - 7) * s));
        const cv::Point to((int)std::lround(labels.x + 100 * s),
                           (int)std::lround(labels.y + (r * LABEL_ROWS_APART + CAP + 7) * s));
        const cv::Rect strip = cv::Rect(from, to) & cv::Rect(0, 0, bgr.cols, bgr.rows);
        if (strip.width >= 8 && strip.height >= 6) strips[(size_t)r] = bgr(strip).clone();
    }
    lines.expectRows({strips});
    for (int r = 0; r < 3; r++) {
        if (strips[(size_t)r].empty()) continue;
        const TextLineReader::Line read = lines.read(strips[(size_t)r]);
        if (texts) *texts += (r ? "|" : "") + read.text;
        for (size_t k = 0; k < sets.size(); k++) hits[k] += labelWordLike(read.text, sets[k][(size_t)r]) ? 1 : 0;
    }
    return *std::max_element(hits.begin(), hits.end());
}

}  // namespace five_detail

}  // namespace SCMiner
