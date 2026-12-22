// Leaves the program together with dnn (see NetAgainstDnn.h).
#include "NetAgainstDnn.h"

#include "EmbeddedData.h"
#include "GlyphReader.h"
#include "PanelFiveModel.h"
#include "ScanPanel.h"
#include "ScreenCapture.h"
#include "SignatureAnalyzer.h"

#include "../net/NetAsDnn.h"
#include "../panel/PanelFiveDetail.h"

#include <opencv2/dnn.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <system_error>
#include <utility>

namespace SCMiner {
namespace against_dnn {

namespace {

// --- a picture as a reader lays it before its net: the readers' own steps once more. Whether they are the readers'
// --- is checked on every row and band: the reader's own answer has to be dnn's or the engine's, bit for bit

// The line reader's row (TextLineReader.cpp, lineBlob): three colours, 48 pixels high keeping its shape, at most
// 320 wide, padded out with mid-grey
constexpr int LINE_H = 48, LINE_W = 320;
constexpr double LINE_SCALE = 1.0 / 127.5, LINE_MEAN = 127.5;

cv::Mat rowLaidOut(const cv::Mat& input) {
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
        cv::Mat padded;
        cv::copyMakeBorder(sized, padded, 0, 0, 0, LINE_W - width, cv::BORDER_CONSTANT, cv::Scalar::all(LINE_MEAN));
        sized = padded;
    }
    return sized;
}

// The panel finder's picture (FiveModel.cpp, fiveModelFind): the band area-scaled to 378 x 306 at the top left of a
// black 384 x 320 picture; its answer four maps of 48 x 40 cells
constexpr int IN_W = 384, IN_H = 320, BAND_W = 378, BAND_H = 306, GRID_W = IN_W / 8, GRID_H = IN_H / 8;
constexpr int CELLS = GRID_W * GRID_H, MAPS = 4;
// The least band the finder is given, each way (the same place)
constexpr int BAND_SIDE_LEAST = 64;

cv::Mat bandLaidOut(const cv::Mat& bgr, const cv::Rect& band) {
    cv::Mat input = cv::Mat::zeros(IN_H, IN_W, CV_8UC3);
    cv::Mat scaled = input(cv::Rect(0, 0, BAND_W, BAND_H));
    cv::resize(bgr(band), scaled, scaled.size(), 0, 0, cv::INTER_AREA);
    return input;
}

// ...and what the finder makes of the four maps (fiveModelFind): the best cell's certainty, place and size
FiveModelFind findOf(const cv::Mat& maps, const cv::Rect& band, int frameRows) {
    FiveModelFind find;
    const float* d = maps.ptr<float>();
    const int best = static_cast<int>(std::max_element(d, d + CELLS) - d);
    const int gx = best % GRID_W, gy = best / GRID_W;
    find.confidence = 1.0f / (1.0f + std::exp(-d[best]));
    const double px = (gx + 0.5 + d[CELLS + best]) * 8.0, py = (gy + 0.5 + d[2 * CELLS + best]) * 8.0;
    find.labels = cv::Point2d(band.x + px * band.width / BAND_W, band.y + py * band.height / BAND_H);
    find.scale = std::exp(static_cast<double>(d[3 * CELLS + best])) * frameRows / 1440.0;
    return find;
}

bool sameFind(const FiveModelFind& a, const FiveModelFind& b) {
    return a.confidence == b.confidence && a.labels == b.labels && a.scale == b.scale;
}

// --- two answers ---

bool floatsInOnePiece(const cv::Mat& m) {
    return !m.empty() && m.type() == CV_32FC1 && m.isContinuous();
}

bool sameBits(const cv::Mat& a, const cv::Mat& b) {
    return floatsInOnePiece(a) && floatsInOnePiece(b) && a.total() == b.total() &&
           std::memcmp(a.ptr<float>(), b.ptr<float>(), a.total() * sizeof(float)) == 0;
}

double largestDifference(const cv::Mat& a, const cv::Mat& b) {
    if (!floatsInOnePiece(a) || !floatsInOnePiece(b) || a.total() != b.total()) {
        return std::numeric_limits<double>::infinity();
    }
    const float* x = a.ptr<float>();
    const float* y = b.ptr<float>();
    double most = 0;
    for (size_t i = 0; i < a.total(); i++) {
        const double d = std::fabs(static_cast<double>(x[i]) - static_cast<double>(y[i]));
        most = d > most || d != d ? d : most;
    }
    return most;
}

// A line net's answer, 1 x steps x classes, as steps x classes on the same memory (empty where it is no such answer)
cv::Mat stepsByClasses(const cv::Mat& answer) {
    if (!floatsInOnePiece(answer) || answer.dims != 3 || answer.size[0] != 1) return cv::Mat();
    return cv::Mat(answer.size[1], answer.size[2], CV_32F, const_cast<float*>(answer.ptr<float>()));
}

int likeliest(const cv::Mat& stepsOfClasses, int step) {
    const float* p = stepsOfClasses.ptr<float>(step);
    return static_cast<int>(std::max_element(p, p + stepsOfClasses.cols) - p);
}

// --- a model twice ---

// The FNV-1a hash the readers give of their model's bytes (TextLineReader::modelHash, fiveModelHash)
std::uint64_t hashOf(const unsigned char* bytes, size_t size) {
    std::uint64_t hash = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < size; i++) {
        hash ^= bytes[i];
        hash *= 0x100000001b3ull;
    }
    return hash;
}

// One of the program's models read by dnn, set up as the readers set it up, and by the engine
struct TwoNets {
    cv::dnn::Net dnn;
    net::as_dnn::Net engine;
    std::uint64_t hash = 0;   // of the bytes both were read from

    bool read(const char* resource, std::string& why) {
        const unsigned char* bytes = nullptr;
        size_t size = 0;
        if (!embeddedResource(resource, &bytes, &size) || !bytes || size == 0) {
            why = std::string("the program does not carry ") + resource;
            return false;
        }
        hash = hashOf(bytes, size);
        try {
            dnn = cv::dnn::readNetFromONNX(reinterpret_cast<const char*>(bytes), size);
            if (dnn.empty()) {
                why = std::string("dnn read no net from ") + resource;
                return false;
            }
            dnn.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
            dnn.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
            engine = net::as_dnn::readNetFromONNX(reinterpret_cast<const char*>(bytes), size);
        } catch (const cv::Exception& e) {
            why = std::string(resource) + ": " + e.what();
            return false;
        }
        return true;
    }
};

}  // namespace

// --- a line model ---

struct LineNets::Impl {
    TextLineReader reader;
    TwoNets nets;
    bool ready = false;
    std::string why;
};

LineNets::LineNets(TextLineReader::Model model) : impl_(std::make_unique<Impl>()) {
    const char* resource = model == TextLineReader::Model::Five ? "TEXTLINE_MODEL_FIVE" : "TEXTLINE_MODEL";
    if (!impl_->reader.loadEmbedded(model)) {
        impl_->why = std::string("the line reader did not load ") + resource;
    } else if (impl_->nets.read(resource, impl_->why)) {
        // a developer switch can make the reader run a model from a file: nothing to compare the carried one with
        impl_->ready = impl_->reader.modelHash() == impl_->nets.hash;
        if (!impl_->ready) impl_->why = std::string("the line reader runs other bytes than ") + resource;
    }
}

LineNets::~LineNets() = default;

bool LineNets::ready() const {
    return impl_->ready;
}

const std::string& LineNets::why() const {
    return impl_->why;
}

TextLineReader& LineNets::reader() {
    return impl_->reader;
}

RowCompared LineNets::compare(const cv::Mat& row) {
    RowCompared compared;
    if (!impl_->ready || row.empty()) return compared;
    const cv::Mat laid = rowLaidOut(row);
    const cv::Scalar mean = cv::Scalar::all(LINE_MEAN);
    const cv::Mat forDnn = cv::dnn::blobFromImage(laid, LINE_SCALE, cv::Size(), mean, false, false);
    const cv::Mat forEngine = net::as_dnn::blobFromImage(laid, LINE_SCALE, cv::Size(), mean, false, false);
    compared.sameFloats = sameBits(forDnn, forEngine);
    impl_->nets.dnn.setInput(forDnn);
    const cv::Mat byDnn = stepsByClasses(impl_->nets.dnn.forward()).clone();
    impl_->nets.engine.setInput(forEngine);
    const cv::Mat byEngine = stepsByClasses(impl_->nets.engine.forward()).clone();
    if (byDnn.empty() || byEngine.empty() || byDnn.size() != byEngine.size()) return compared;
    const cv::Mat own = impl_->reader.probabilities(row);
    compared.readersOwn = sameBits(own, byDnn) || sameBits(own, byEngine);
    compared.dnnText = impl_->reader.decode(byDnn).text;
    compared.engineText = impl_->reader.decode(byEngine).text;
    compared.steps = byDnn.rows;
    for (int s = 0; s < byDnn.rows; s++) compared.stepsDiffering += likeliest(byDnn, s) != likeliest(byEngine, s);
    compared.largest = largestDifference(byDnn, byEngine);
    return compared;
}

// --- the panel finder's model ---

struct FinderNets::Impl {
    TwoNets nets;
    bool ready = false;
    std::string why;
};

FinderNets::FinderNets() : impl_(std::make_unique<Impl>()) {
    if (!fiveModelReady()) {
        impl_->why = "the panel finder did not load its model";
    } else if (impl_->nets.read("PANEL_FINDER_MODEL", impl_->why)) {
        impl_->ready = fiveModelHash() == impl_->nets.hash;
        if (!impl_->ready) impl_->why = "the panel finder runs other bytes than PANEL_FINDER_MODEL";
    }
}

FinderNets::~FinderNets() = default;

bool FinderNets::ready() const {
    return impl_->ready;
}

const std::string& FinderNets::why() const {
    return impl_->why;
}

BandCompared FinderNets::compare(const cv::Mat& frame) {
    BandCompared compared;
    if (!impl_->ready || frame.empty()) return compared;
    const cv::Mat bgr = five_detail::bgrOf(frame);
    if (bgr.type() != CV_8UC3) return compared;
    const cv::Rect band = five_detail::bandOf(bgr.size());
    if (band.width < BAND_SIDE_LEAST || band.height < BAND_SIDE_LEAST) return compared;
    compared.has = true;
    const cv::Mat laid = bandLaidOut(bgr, band);
    const cv::Mat forDnn = cv::dnn::blobFromImage(laid), forEngine = net::as_dnn::blobFromImage(laid);
    compared.sameFloats = sameBits(forDnn, forEngine);
    impl_->nets.dnn.setInput(forDnn);
    const cv::Mat byDnn = impl_->nets.dnn.forward().clone();
    impl_->nets.engine.setInput(forEngine);
    const cv::Mat byEngine = impl_->nets.engine.forward().clone();
    const size_t numbers = static_cast<size_t>(MAPS) * CELLS;
    if (!floatsInOnePiece(byDnn) || !floatsInOnePiece(byEngine) || byDnn.total() != numbers ||
        byEngine.total() != numbers) {
        return compared;
    }
    const FiveModelFind dnnFind = findOf(byDnn, band, bgr.rows), engineFind = findOf(byEngine, band, bgr.rows);
    compared.dnnCell = static_cast<int>(std::max_element(byDnn.ptr<float>(), byDnn.ptr<float>() + CELLS) -
                                        byDnn.ptr<float>());
    compared.engineCell = static_cast<int>(std::max_element(byEngine.ptr<float>(), byEngine.ptr<float>() + CELLS) -
                                           byEngine.ptr<float>());
    compared.largest = largestDifference(byDnn, byEngine);
    FiveModelFind own;
    compared.readersOwn = fiveModelFind(frame, own) && (sameFind(own, dnnFind) || sameFind(own, engineFind));
    return compared;
}

// --- the rows of a look ---

std::vector<CutRow> rowsOf(const FiveLook& look) {
    std::vector<CutRow> rows;
    const auto add = [&rows](const cv::Mat& picture, const std::string& what) {
        if (!picture.empty()) rows.push_back({picture, what});
    };
    const std::pair<const FiveFigure*, const char*> figures[] = {
        {&look.mass, "mass"},
        {&look.res, "resistance"},
        {&look.inst, "instability"},
        {&look.volume, "volume"},
        {&look.resDelta, "resistance's modifier"},
        {&look.instDelta, "instability's modifier"},
        {&look.ore, "ore"},
    };
    for (const auto& [figure, name] : figures) {
        add(figure->row, name);
        add(figure->labelRow, std::string(name) + " by label");
    }
    for (size_t k = 0; k < look.tight.size(); k++) add(look.tight[k].row, "tighter cut " + std::to_string(k + 1));
    for (size_t k = 0; k < look.third.size(); k++) add(look.third[k].row, "stretched cut " + std::to_string(k + 1));
    for (size_t k = 0; k < look.list.size(); k++) {
        add(look.list[k].row, "list line " + std::to_string(k + 1) + ", its figure");
        add(look.list[k].labelRow, "list line " + std::to_string(k + 1));
    }
    return rows;
}

// --- the rows of the scan's labels ---

namespace {

// As many labels as the scan looks at, the nearest of them read with a second chance (SCAN_CANDIDATES and
// SECOND_CHANCE_CANDIDATES of src/app/AppInternal.h)
constexpr int LABELS_MOST = 12, SECOND_CHANCES = 3;
// The least row the line reader is given (TextLineReader::judge)
constexpr int ROW_W_LEAST = 8, ROW_H_LEAST = 6;

}  // namespace

struct MarkerRows::Impl {
    ScreenCapture capture;
    GlyphReader glyphs;
    SignatureAnalyzer table;
    std::vector<int> known;

    // The row of one label: `label` in `source`, `rowHint` the locator's row inside it (none: null)
    void add(std::vector<CutRow>& rows, const cv::Mat& source, const cv::Rect& label, const cv::Rect* rowHint,
             bool secondChance) {
        GlyphReader::Reading reading;
        glyphs.read(
            source(label), &reading, [this](int v) { return table.isSingleSignature(v); }, &known,
            [this](int v) { return table.isKnownSignature(v); }, rowHint, secondChance);
        if (reading.digitBox.area() <= 0) return;
        const cv::Rect where = TextLineReader::lineAround(reading.digitBox + label.tl(), source.size());
        if (where.width < ROW_W_LEAST || where.height < ROW_H_LEAST) return;
        rows.push_back({source(where), "label row at " + std::to_string(where.x) + "," + std::to_string(where.y)});
    }
};

MarkerRows::MarkerRows() : impl_(std::make_unique<Impl>()) {
    impl_->glyphs.loadTemplates("./glyphs");
    impl_->known = impl_->table.knownSignatures();
}

MarkerRows::~MarkerRows() = default;

std::vector<CutRow> MarkerRows::of(const cv::Mat& picture) {
    std::vector<CutRow> rows;
    if (picture.empty()) return rows;
    std::vector<cv::Rect> labels = impl_->capture.locateSignatureLabels(picture, LABELS_MOST);
    // nearest the middle first, as the scan reads them from its aim point
    const cv::Point middle(picture.cols / 2, picture.rows / 2);
    std::stable_sort(labels.begin(), labels.end(), [&middle](const cv::Rect& a, const cv::Rect& b) {
        const cv::Point ca(a.x + a.width / 2, a.y + a.height / 2), cb(b.x + b.width / 2, b.y + b.height / 2);
        return cv::norm(ca - middle) < cv::norm(cb - middle);
    });
    int secondChances = SECOND_CHANCES;
    for (const cv::Rect& label : labels) {
        cv::Rect hint;
        if (const auto row = impl_->capture.rowOf(label)) {
            hint = cv::Rect(row->x - label.x, row->y - label.y, row->width, row->height);
        }
        impl_->add(rows, picture, label, hint.area() > 0 ? &hint : nullptr, secondChances-- > 0);
    }
    return rows;
}

std::vector<CutRow> MarkerRows::ofLabel(const cv::Mat& label) {
    std::vector<CutRow> rows;
    if (!label.empty()) impl_->add(rows, label, cv::Rect(0, 0, label.cols, label.rows), nullptr, true);
    return rows;
}

}  // namespace against_dnn
}  // namespace SCMiner

// --- the developer option ---

namespace {

using namespace SCMiner::against_dnn;

// The three bytes some editors put before a text file's first line
constexpr const char* UTF8_MARK = "\xEF\xBB\xBF";

// The pictures of a run: those a list file names, one a line, or every .png and .jpg under a folder, by name
std::vector<std::string> picturesOf(const std::string& listOrFolder, std::string& why) {
    std::vector<std::string> files;
    std::error_code ec;
    if (std::filesystem::is_directory(listOrFolder, ec)) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(listOrFolder, ec)) {
            if (!entry.is_regular_file()) continue;
            std::string ext = entry.path().extension().string();
            for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (ext == ".jpg" || ext == ".png") files.push_back(entry.path().string());
        }
        std::sort(files.begin(), files.end());
        if (files.empty()) why = "no .png or .jpg under " + listOrFolder;
        return files;
    }
    std::ifstream list(listOrFolder);
    if (!list.is_open()) {
        why = "cannot read " + listOrFolder;
        return files;
    }
    for (std::string line; std::getline(list, line);) {
        if (files.empty() && line.rfind(UTF8_MARK, 0) == 0) line.erase(0, std::strlen(UTF8_MARK));
        while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.pop_back();
        if (!line.empty()) files.push_back(line);
    }
    if (files.empty()) why = listOrFolder + " names no picture";
    return files;
}

std::string shortNumber(double value) {
    std::ostringstream text;
    text.precision(3);
    text << value;
    return text.str();
}

// What a run, or one picture of it, has seen
struct Seen {
    int rows = 0, texts = 0, steps = 0;   // rows compared; ...whose text differs; ...with a step whose class differs
    int bands = 0, cells = 0;             // bands compared; ...whose best cell differs
    int otherFloats = 0;                  // rows and bands laid out here with other floats than dnn's
    int notOwn = 0;                       // ...and whose reader's own answer is neither net's
    double probability = 0, map = 0;      // the largest differences

    void add(const Seen& more) {
        rows += more.rows;
        texts += more.texts;
        steps += more.steps;
        bands += more.bands;
        cells += more.cells;
        otherFloats += more.otherFloats;
        notOwn += more.notOwn;
        probability = (std::max)(probability, more.probability);
        map = (std::max)(map, more.map);
    }
    bool same() const { return texts == 0 && steps == 0 && cells == 0; }
    // "3 rows, 1 band; largest difference 2.1e-05 of a probability, 8.3e-06 of the finder's maps"
    std::string counted() const {
        return std::to_string(rows) + (rows == 1 ? " row, " : " rows, ") + std::to_string(bands) +
               (bands == 1 ? " band" : " bands") + "; largest difference " + shortNumber(probability) +
               " of a probability, " + shortNumber(map) + " of the finder's maps";
    }
    // ", 2 not on dnn's floats, 1 not the readers' own" - nothing where every row and band is shown to be a reader's
    std::string unproven() const {
        return (otherFloats ? ", " + std::to_string(otherFloats) + " not on dnn's floats" : std::string()) +
               (notOwn ? ", " + std::to_string(notOwn) + " not the readers' own" : std::string());
    }
};

// Rows of one kind through a line model; a line for each row that differs goes to `differing`
void compareRows(LineNets& nets, const std::vector<CutRow>& rows, const char* kind, Seen& seen,
                 std::vector<std::string>& differing) {
    for (const CutRow& row : rows) {
        const RowCompared compared = nets.compare(row.picture);
        seen.rows++;
        seen.otherFloats += !compared.sameFloats;
        seen.notOwn += !compared.readersOwn;
        seen.probability = (std::max)(seen.probability, compared.largest);
        if (compared.same()) continue;
        seen.texts += compared.dnnText != compared.engineText || compared.steps == 0;
        seen.steps += compared.stepsDiffering > 0 || compared.steps == 0;
        differing.push_back(std::string("  ") + kind + ", " + row.what + ": text '" + compared.dnnText + "' | '" +
                            compared.engineText + "', " + std::to_string(compared.stepsDiffering) + " of " +
                            std::to_string(compared.steps) + " steps, largest difference " +
                            shortNumber(compared.largest));
    }
}

// The band of a frame through the finder's model; a line goes to `differing` where the cell differs
void compareBand(FinderNets& nets, const cv::Mat& frame, Seen& seen, std::vector<std::string>& differing) {
    const BandCompared compared = nets.compare(frame);
    if (!compared.has) return;
    seen.bands++;
    seen.otherFloats += !compared.sameFloats;
    seen.notOwn += !compared.readersOwn;
    seen.map = (std::max)(seen.map, compared.largest);
    if (compared.same()) return;
    seen.cells++;
    differing.push_back("  the finder's band: cell " + std::to_string(compared.dnnCell) + " | " +
                        std::to_string(compared.engineCell) + ", largest difference " + shortNumber(compared.largest));
}

}  // namespace

int runNetCompare(const std::string& listOrFolder, int shard, int shards) {
    std::string why;
    const std::vector<std::string> files = picturesOf(listOrFolder, why);
    if (files.empty()) {
        std::cout << why << std::endl;
        return 2;
    }
    LineNets shipped(SCMiner::TextLineReader::Model::Shipped), five(SCMiner::TextLineReader::Model::Five);
    FinderNets finder;
    if (!shipped.ready() || !five.ready() || !finder.ready()) {
        std::cout << "nothing to compare: " << shipped.why() << five.why() << finder.why() << std::endl;
        return 2;
    }
    MarkerRows labels;
    Seen all;
    int pictures = 0, same = 0, unread = 0;
    for (size_t i = 0; i < files.size(); i++) {
        if (shards > 1 && static_cast<int>(i % static_cast<size_t>(shards)) != shard) continue;
        pictures++;
        const cv::Mat frame = cv::imread(files[i], cv::IMREAD_COLOR);
        if (frame.empty()) {
            unread++;
            std::cout << files[i] << ": not read as a picture" << std::endl;
            continue;
        }
        Seen seen;
        std::vector<std::string> differing;
        compareBand(finder, frame, seen, differing);
        SCMiner::ScanPanel panel;
        SCMiner::FiveLook look;
        SCMiner::readPanelFive(frame, panel, &five.reader(), &look);
        compareRows(five, rowsOf(look), "panel", seen, differing);
        compareRows(shipped, labels.of(frame), "scan", seen, differing);
        same += seen.same();
        std::cout << files[i] << ": " << (seen.same() ? "same" : "DIFFERS") << " (" << seen.counted()
                  << seen.unproven() << ")" << std::endl;
        for (const std::string& line : differing) std::cout << line << std::endl;
        all.add(seen);
    }
    std::cout << pictures << " pictures: " << same << " same, " << (pictures - same - unread) << " differ, " << unread
              << " not read; " << all.texts << " texts differ, " << all.steps << " rows with a step that differs, "
              << all.cells << " cells differ; " << all.counted() << all.unproven() << std::endl;
    return pictures == same ? 0 : 1;
}
