// GlyphReader's templates: the digits and pins loaded (built in or from a
// folder) and pooled by family, a glyph classified against them (scoreDigits,
// pair models, classify), and the tools' pruning and saving. No reading.

#include "GlyphReader.h"
#include "DevSwitch.h"
#include "MiningData.h"
#include "EmbeddedData.h"
#include <map>
#include <set>
#include <chrono>
#include <algorithm>
#include <array>
#include <functional>
#include <cctype>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iostream>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifdef _WIN32
#include <windows.h>
#endif

#include "GlyphReaderDetail.h"

namespace SCMiner {

namespace {

// The digit strokes' chroma as a share of the pin's, at most - see collectRows.
// Loosening it to 0.85 (for a marker whose white digits take the panel's
// amber glow, strokes at 0.73 of the pin) lets the HUD text over a 42,000
// through at 0.6-0.8, where it outranks the marker's own rows - and that
// marker fails on its pin regardless. The readout this rule is for sits at
// 1.0-1.1.
// Two table values one hesitant glyph apart - 60,000 and 80,000 on a night
// HUD, where a 6 and an 8 are seven pixels wide - cannot be told apart by
// the picture. When the runner-up of any glyph of the CHOSEN row is within
// this much of the best and spells another table value, nothing is shown:
// held out, twelve of 97 Prospector frames read the other value, every one
// a 6/8, 9/8 or 0/8. Judged on the chosen row only - rejecting the value
// inside the row search lets a worse row through (16,060 for 16,000).
// 0 switches it off.
static const double AMBIGUITY_LEAD = DEV_ENV("SCMINER_AMBIGUITY")
    ? std::atof(DEV_ENV("SCMINER_AMBIGUITY")) : 0.0;

// The templates travel inside the exe as well: one RCDATA blob
// (resources/glyphs.bin, packed by resources/pack_glyphs.py) so that a
// hand-out needs no folder of digit pictures beside it - a folder that told
// everyone at a glance what the program does. A glyphs folder beside the exe
// still wins when it is there: that is how templates get harvested and tried.
struct EmbeddedFile {
    std::string name;
    const unsigned char* data = nullptr;
    size_t size = 0;
};

std::vector<EmbeddedFile> embeddedBlob(const char* name);
std::vector<EmbeddedFile> embeddedGlyphs() { return embeddedBlob("GLYPHS"); }
std::vector<EmbeddedFile> embeddedMfdGlyphs() { return embeddedBlob("GLYPHS_MFD"); }

std::vector<EmbeddedFile> embeddedBlob(const char* name) {
    // The packed set the program carries (resources/glyphs.bin, "SGLY"): a
    // resource on Windows, assembled in on Linux - see EmbeddedData.cpp
    std::vector<EmbeddedFile> found;
    const unsigned char* p = nullptr;
    size_t total = 0;
    if (!embeddedResource(name, &p, &total)) return found;
    if (!p || total < 8 || std::memcmp(p, "SGLY", 4) != 0) return found;
    size_t pos = 4;
    auto u16 = [&]() { const uint16_t v = static_cast<uint16_t>(p[pos] | (p[pos + 1] << 8)); pos += 2; return v; };
    auto u32 = [&]() {
        const uint32_t v = static_cast<uint32_t>(p[pos]) | (static_cast<uint32_t>(p[pos + 1]) << 8) |
                           (static_cast<uint32_t>(p[pos + 2]) << 16) | (static_cast<uint32_t>(p[pos + 3]) << 24);
        pos += 4;
        return v;
    };
    const uint32_t count = u32();
    for (uint32_t i = 0; i < count && pos + 6 <= total; i++) {
        const uint16_t nameLen = u16();
        if (pos + nameLen + 4 > total) break;
        std::string name(reinterpret_cast<const char*>(p + pos), nameLen);
        pos += nameLen;
        const uint32_t size = u32();
        if (pos + size > total) break;
        found.push_back({name, p + pos, size});
        pos += size;
    }
    return found;
}

}  // namespace

bool GlyphReader::addTemplate(const std::string& name, const cv::Mat& gray, const std::string& file) {
    if (name.rfind("pin_", 0) == 0) {
        cv::Scalar mean, stddev;
        cv::meanStdDev(gray, mean, stddev);
        if (stddev[0] < MIN_PIN_STDDEV) {
            std::cerr << "[glyphs] pin template " << name << " has no contrast (std "
                      << stddev[0] << ") - skipped" << std::endl;
            return false;
        }
        const std::string token = loadingMfd_ ? "" : familyToken(name);
        if (!token.empty()) {
            g_rawFamilyPins[token].push_back(normalisePin(gray));
            return true;
        }
        auto& pins = loadingMfd_ ? mfdPinTemplates_ : pinTemplates_;
        auto& cache = loadingMfd_ ? g_mfdPinCentred : g_pinCentred;
        pins.push_back(normalisePin(gray));
        cache.add(centre(pins.back()));
        return true;
    }

    if (name.size() < 3 || !std::isdigit(static_cast<unsigned char>(name[0])) || name[1] != '_') return false;

    cv::Mat image = gray;
    if (image.cols != GLYPH_W || image.rows != GLYPH_H) {
        cv::resize(image, image, cv::Size(GLYPH_W, GLYPH_H), 0, 0, cv::INTER_AREA);
    }

    // "_a052" encodes the original aspect ratio 0.52
    double aspect = 0.6;
    const size_t pos = name.rfind("_a");
    if (pos != std::string::npos) {
        aspect = std::atoi(name.c_str() + pos + 2) / 100.0;
    }

    Template t;
    t.file = file;
    t.digit = name[0] - '0';
    image.convertTo(t.bitmap, CV_32F, 1.0 / 255.0);
    cv::GaussianBlur(t.bitmap, t.bitmap, cv::Size(3, 3), 0.8);   // same blur as the probe
    t.aspect = aspect;
    prepareTemplate(t);
    const std::string token = loadingMfd_ ? "" : familyToken(name);
    if (!token.empty()) rawFamilies_[token].push_back(std::move(t));
    else templates_.push_back(std::move(t));
    return true;
}

std::string GlyphReader::sceneFamilyOf(const std::string& token) {
    static const std::map<std::string, std::string> SCENE = {
        {"MB", "B"}, {"GB", "B"}, {"PB", "B"},
        {"MO", "O"}, {"GO", "O"}, {"PG", "O"},
        {"PN", "N"},
        {"ML", "W"}, {"PW", "W"}, {"PL", "W"}, {"GL", "W"}};
    const auto it = SCENE.find(token);
    return it == SCENE.end() ? "" : it->second;
}

void GlyphReader::buildFamilyPools() {
    familyPools_.clear();
    familyPairModels_.clear();
    familyLayouts_.clear();
    g_familyPins.clear();
    g_familyPinCentred.clear();
    for (const auto& [token, raw] : rawFamilies_) {
        const std::string scene = sceneFamilyOf(token);
        if (scene.empty()) continue;   // a token nobody has named: not scored anywhere
        auto& pool = familyPools_[scene];
        if (pool.empty()) pool = templates_;   // the legacy set first
        pool.insert(pool.end(), raw.begin(), raw.end());
    }
    for (const auto& [token, raw] : g_rawFamilyPins) {
        const std::string scene = sceneFamilyOf(token);
        if (scene.empty()) continue;
        auto& pins = g_familyPins[scene];
        if (pins.empty()) pins = pinTemplates_;
        pins.insert(pins.end(), raw.begin(), raw.end());
    }
    // A family with digits but no pins of its own still gets the legacy pins
    for (const auto& [scene, pool] : familyPools_) {
        if (g_familyPins[scene].empty()) g_familyPins[scene] = pinTemplates_;
        auto& cache = g_familyPinCentred[scene];
        cache.clear();
        for (const auto& pin : g_familyPins[scene]) cache.add(centre(pin));
        buildPairModels(pool, familyPairModels_[scene]);
        familyLayouts_[scene] = layOut(pool);
    }
}

const std::vector<GlyphReader::Template>* GlyphReader::familyPool(const std::string& family) const {
    const auto it = familyPools_.find(family);
    return it == familyPools_.end() ? nullptr : &it->second;
}

int GlyphReader::loadTemplates(const std::string& dir) {
    templates_.clear();
    g_pinCentred.clear();
    pinTemplates_.clear();
    g_mfdPinCentred.clear();
    mfdPinTemplates_.clear();
    rawFamilies_.clear();
    g_rawFamilyPins.clear();
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        const std::string name = entry.path().filename().string();
        if (entry.path().extension() != ".png") continue;
        cv::Mat image = cv::imread(entry.path().string(), cv::IMREAD_GRAYSCALE);
        if (image.empty()) continue;
        addTemplate(name, image, entry.path().string());
    }
    if (templates_.empty() && pinTemplates_.empty()) {
        for (const auto& f : embeddedGlyphs()) {
            cv::Mat raw(1, static_cast<int>(f.size), CV_8U, const_cast<unsigned char*>(f.data));
            cv::Mat image = cv::imdecode(raw, cv::IMREAD_GRAYSCALE);
            if (!image.empty()) addTemplate(f.name, image, "<embedded>/" + f.name);
        }
        embeddedTemplates_ = !templates_.empty();
    } else {
        embeddedTemplates_ = false;
    }
    loadMfdTemplates(dir + "_mfd");
    buildPairModels(templates_, pairModels_);
    layout_ = layOut(templates_);
    buildFamilyPools();
    return static_cast<int>(templates_.size());
}

int GlyphReader::loadMfdTemplates(const std::string& dir) {
    // addTemplate fills templates_, so the canopy set steps aside while the
    // panel set is read in, and comes back afterwards. Pins are skipped:
    // the pin is the same on both and belongs to the canopy set.
    std::vector<Template> canopy = std::move(templates_);
    templates_.clear();
    loadingMfd_ = true;   // pins land in the panel set for the duration
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        const std::string name = entry.path().filename().string();
        if (entry.path().extension() != ".png") continue;
        cv::Mat image = cv::imread(entry.path().string(), cv::IMREAD_GRAYSCALE);
        if (image.empty()) continue;
        addTemplate(name, image, entry.path().string());
    }
    if (templates_.empty() && mfdPinTemplates_.empty()) {
        for (const auto& f : embeddedMfdGlyphs()) {
            cv::Mat raw(1, static_cast<int>(f.size), CV_8U, const_cast<unsigned char*>(f.data));
            cv::Mat image = cv::imdecode(raw, cv::IMREAD_GRAYSCALE);
            if (!image.empty()) addTemplate(f.name, image, "<embedded-mfd>/" + f.name);
        }
    }
    loadingMfd_ = false;
    mfdTemplates_ = std::move(templates_);
    templates_ = std::move(canopy);
    buildPairModels(mfdTemplates_, mfdPairModels_);
    mfdLayout_ = layOut(mfdTemplates_);
    return static_cast<int>(mfdTemplates_.size());
}

double GlyphReader::ambiguityLead() { return AMBIGUITY_LEAD; }

bool GlyphReader::ambiguousValue(const Reading& reading, const std::function<bool(int)>& known, double lead) {
    if (lead <= 0.0 || !known || reading.value < 0 || reading.repaired) return false;
    if (reading.digits.size() != reading.runnerUp.size() || reading.digits.size() != reading.leads.size()) return false;
    for (size_t k = 0; k < reading.digits.size(); k++) {
        if (reading.runnerUp[k] < 0 || reading.leads[k] > lead) continue;
        if (k == 0 && reading.runnerUp[k] == 0) continue;   // no value starts with a zero
        int v = 0;
        for (size_t j = 0; j < reading.digits.size(); j++) {
            v = v * 10 + (j == k ? reading.runnerUp[k] : reading.digits[j]);
        }
        if (v != reading.value && known(v)) return true;
    }
    return false;
}

void GlyphReader::prepareTemplate(Template& t) {
    cv::Mat bitmap = t.bitmap;
    if (bitmap.type() != CV_32F) bitmap.convertTo(bitmap, CV_32F);
    const int n = bitmap.rows * bitmap.cols;
    t.centred.assign(n, 0.0f);
    double mean = 0.0;
    for (int y = 0; y < bitmap.rows; y++) {
        const float* row = bitmap.ptr<float>(y);
        for (int x = 0; x < bitmap.cols; x++) mean += row[x];
    }
    mean /= (std::max)(1, n);
    double squares = 0.0;
    int i = 0;
    for (int y = 0; y < bitmap.rows; y++) {
        const float* row = bitmap.ptr<float>(y);
        for (int x = 0; x < bitmap.cols; x++, i++) {
            const double c = row[x] - mean;
            t.centred[i] = static_cast<float>(c);
            squares += c * c;
        }
    }
    t.norm = std::sqrt(squares);
}

GlyphReader::PoolLayout GlyphReader::layOut(const std::vector<Template>& pool) {
    PoolLayout layout;
    for (const Template& t : pool) {
        layout.pictures.add(t.centred);
        const auto at = std::find(layout.aspects.begin(), layout.aspects.end(), t.aspect);
        layout.aspectOf.push_back(static_cast<int>(at - layout.aspects.begin()));
        if (at == layout.aspects.end()) layout.aspects.push_back(t.aspect);
    }
    return layout;
}

void GlyphReader::scoreDigits(const Glyph& glyph, double scores[10]) const {
    // A slight blur makes the comparison tolerant to one-pixel shifts and to
    // the stroke width, which varies with the glow; normalised correlation
    // then ignores the contrast differences between renderings
    cv::Mat probe;
    cv::GaussianBlur(glyph.bitmap, probe, cv::Size(3, 3), 0.8);
    if (probe.type() != CV_32F) probe.convertTo(probe, CV_32F);

    // The correlation cv::matchTemplate(TM_CCOEFF_NORMED) computes for two
    // pictures of the same size, done by hand: the probe centred once, every
    // template centred at load, one dot product each - eight of them at a
    // time (GlyphLanes.h). Same numbers - but a matchTemplate call carries
    // allocation and setup that outweigh 240 multiplications a hundredfold,
    // and this runs 310 times per glyph (with matchTemplate, 500 ms of a
    // 700 ms frame went into classifying).
    const int n = probe.rows * probe.cols;
    std::vector<float> centred(static_cast<size_t>(n));
    double mean = 0.0;
    for (int y = 0; y < probe.rows; y++) {
        const float* row = probe.ptr<float>(y);
        for (int x = 0; x < probe.cols; x++) mean += row[x];
    }
    mean /= (std::max)(1, n);
    double squares = 0.0;
    {
        int i = 0;
        for (int y = 0; y < probe.rows; y++) {
            const float* row = probe.ptr<float>(y);
            for (int x = 0; x < probe.cols; x++, i++) {
                const double c = row[x] - mean;
                centred[i] = static_cast<float>(c);
                squares += c * c;
            }
        }
    }
    const double probeNorm = std::sqrt(squares);

    std::fill(scores, scores + 10, -1.0);
    const std::vector<Template>& pool = pool_ ? *pool_ : templates_;
    const PoolLayout& layout = ofPool(layout_, mfdLayout_, familyLayouts_);
    CV_Assert(pool.empty() || layout.pictures.length() == n);
    std::vector<double> dots(pool.size());
    layout.pictures.dots(centred.data(), dots.data());
    // The proportions are what tell a 1 from everything else
    std::vector<double> aspectGaps;
    aspectGaps.reserve(layout.aspects.size());
    for (double aspect : layout.aspects) {
        aspectGaps.push_back(std::abs(std::log((glyph.aspect + 0.05) / (aspect + 0.05))));
    }
    for (size_t k = 0; k < pool.size(); k++) {
        const Template& t = pool[k];
        const double ncc = probeNorm > 1e-9 && t.norm > 1e-9 ? dots[k] / (probeNorm * t.norm) : 0.0;
        const double score = 0.5 * (ncc + 1.0) - (std::min)(0.3, aspectGaps[layout.aspectOf[k]] * 0.5);
        scores[t.digit] = (std::max)(scores[t.digit], score);
    }

    // Two digits within PAIR_TIE of each other: the correlation has run out
    // of resolution. At 12 px an 8 with a faint bar and a 0 with glow
    // across its middle score alike, because every pixel the two shapes
    // share outvotes the few that differ. The pair's discriminant weighs
    // only those few, and when it is sure the winner leads by at least
    // PAIR_LEAD of its confidence, so the lead bar downstream sees a
    // decision rather than a coin toss. Without it, 16,840 reads 16,040
    // at 93 to 91 and 68,000 reads 68,080 at 95 to 90.
    const std::vector<PairModel>& models = ofPool(pairModels_, mfdPairModels_, familyPairModels_);
    if (!models.empty()) {
        int first = -1, second = -1;
        for (int d = 0; d < 10; d++) {
            if (first < 0 || scores[d] > scores[first]) { second = first; first = d; }
            else if (second < 0 || scores[d] > scores[second]) second = d;
        }
        if (first >= 0 && second >= 0 && scores[second] > -1.0 &&
            scores[first] - scores[second] < PAIR_TIE) {
            const int a = (std::min)(first, second), b = (std::max)(first, second);
            const PairModel& model = models[a * 10 + b];
            if (model.valid) {
                const double c = projectPair(model, probe);
                if (std::abs(c) >= PAIR_MIN_CONFIDENCE) {
                    const int winner = c > 0.0 ? b : a;
                    const int loser = winner == a ? b : a;
                    const double top = scores[first];
                    const double lead = (std::max)(scores[first] - scores[second],
                                                   PAIR_LEAD * (std::min)(std::abs(c), 1.0));
                    static const bool tracePairs = DEV_ENV("SCMINER_GLYPH_TRACE") != nullptr;
                    if (tracePairs) {
                        std::cerr << "  [pair] " << first << ":" << static_cast<int>(scores[first] * 100)
                                  << " vs " << second << ":" << static_cast<int>(scores[second] * 100)
                                  << " model " << (c > 0.0 ? "+" : "") << static_cast<int>(c * 100)
                                  << " -> " << winner << (winner != first ? " (overruled)" : "") << std::endl;
                    }
                    scores[winner] = top;
                    scores[loser] = top - lead;
                }
            }
        }
    }
}

int GlyphReader::templateCount(bool panel) const {
    return static_cast<int>((panel ? mfdTemplates_ : templates_).size());
}

double GlyphReader::projectPair(const PairModel& model, const cv::Mat& probe) {
    const int n = probe.rows * probe.cols;
    if (static_cast<int>(model.weight.size()) != n || model.halfGap <= 0.0f) return 0.0;
    double p = 0.0;
    int i = 0;
    for (int y = 0; y < probe.rows; y++) {
        const float* row = probe.ptr<float>(y);
        for (int x = 0; x < probe.cols; x++, i++) p += model.weight[i] * (row[x] - model.middle[i]);
    }
    return p / model.halfGap;
}

void GlyphReader::buildPairModels(const std::vector<Template>& pool, std::vector<PairModel>& models) {
    models.clear();
    if (pool.empty()) return;
    const int n = pool.front().bitmap.rows * pool.front().bitmap.cols;
    std::vector<int> count(10, 0);
    std::vector<std::vector<double>> sum(10, std::vector<double>(n, 0.0));
    std::vector<std::vector<double>> squares(10, std::vector<double>(n, 0.0));
    for (const auto& t : pool) {
        if (t.bitmap.type() != CV_32F || t.bitmap.rows * t.bitmap.cols != n) continue;
        count[t.digit]++;
        int i = 0;
        for (int y = 0; y < t.bitmap.rows; y++) {
            const float* row = t.bitmap.ptr<float>(y);
            for (int x = 0; x < t.bitmap.cols; x++, i++) {
                sum[t.digit][i] += row[x];
                squares[t.digit][i] += static_cast<double>(row[x]) * row[x];
            }
        }
    }
    models.assign(100, PairModel());
    for (int a = 0; a < 10; a++) {
        for (int b = a + 1; b < 10; b++) {
            if (count[a] < PAIR_MIN_TEMPLATES || count[b] < PAIR_MIN_TEMPLATES) continue;
            PairModel m;
            m.weight.resize(n);
            m.middle.resize(n);
            double gap = 0.0;
            for (int i = 0; i < n; i++) {
                const double meanA = sum[a][i] / count[a], meanB = sum[b][i] / count[b];
                const double varA = squares[a][i] / count[a] - meanA * meanA;
                const double varB = squares[b][i] / count[b] - meanB * meanB;
                const double w = (meanB - meanA) / (varA + varB + PAIR_VARIANCE_FLOOR);
                m.weight[i] = static_cast<float>(w);
                m.middle[i] = static_cast<float>(0.5 * (meanA + meanB));
                gap += w * (meanB - meanA);
            }
            m.halfGap = static_cast<float>(0.5 * gap);
            if (m.halfGap <= 1e-6f) continue;
            // A model that cannot sort its own teachers is no model: the two
            // digits are then not told apart this way and the correlation
            // keeps the last word
            int right = 0, total = 0;
            for (const auto& t : pool) {
                if (t.digit != a && t.digit != b) continue;
                if (t.bitmap.type() != CV_32F || t.bitmap.rows * t.bitmap.cols != n) continue;
                total++;
                if ((projectPair(m, t.bitmap) > 0.0) == (t.digit == b)) right++;
            }
            m.valid = total > 0 && right >= 0.9 * total;
            models[a * 10 + b] = std::move(m);
        }
    }
}

int GlyphReader::classify(const Glyph& glyph, double* similarity, double* margin,
                          int* runnerUpOut, bool panel) const {
    struct PoolGuard {
        const std::vector<Template>*& slot;
        const std::vector<Template>* before;
        ~PoolGuard() { slot = before; }
    } poolGuard{pool_, pool_};
    if (panel && !mfdTemplates_.empty()) pool_ = &mfdTemplates_;
    double best[10];
    scoreDigits(glyph, best);

    int bestDigit = -1;
    int secondDigit = -1;
    double bestScore = -1.0;
    double runnerUp = -1.0;
    for (int d = 0; d < 10; d++) {
        if (best[d] > bestScore) {
            runnerUp = bestScore;
            secondDigit = bestDigit;
            bestScore = best[d];
            bestDigit = d;
        } else if (best[d] > runnerUp) {
            runnerUp = best[d];
            secondDigit = d;
        }
    }
    if (runnerUpOut) *runnerUpOut = secondDigit;
    if (similarity) *similarity = (std::max)(0.0, bestScore);
    if (margin) {
        *margin = (bestDigit < 0 || runnerUp < 0.0) ? 0.0 : (std::max)(0.0, bestScore - runnerUp);
    }
    return bestDigit;
}

int GlyphReader::pruneTemplates(bool deleteFiles) {
    std::vector<int> perDigit(10, 0);
    for (const auto& t : templates_) perDigit[t.digit]++;

    std::vector<bool> suspect(templates_.size(), false);
    for (size_t i = 0; i < templates_.size(); i++) {
        // A digit with hardly any examples cannot be judged this way
        if (perDigit[templates_[i].digit] < 3) continue;
        double bestScore = -1.0;
        int bestDigit = -1;
        for (size_t j = 0; j < templates_.size(); j++) {
            if (i == j) continue;
            cv::Mat corr;
            cv::matchTemplate(templates_[i].bitmap, templates_[j].bitmap, corr, cv::TM_CCOEFF_NORMED);
            const double ncc = corr.at<float>(0, 0);
            const double aspectGap = std::abs(std::log((templates_[i].aspect + 0.05) / (templates_[j].aspect + 0.05)));
            const double score = 0.5 * (ncc + 1.0) - (std::min)(0.3, aspectGap * 0.5);
            if (score > bestScore) {
                bestScore = score;
                bestDigit = templates_[j].digit;
            }
        }
        if (bestDigit != templates_[i].digit) {
            suspect[i] = true;
            std::cout << "  suspect " << std::filesystem::path(templates_[i].file).filename().string()
                      << " looks like " << bestDigit << std::endl;
        }
    }

    std::vector<Template> kept;
    int removed = 0;
    for (size_t i = 0; i < templates_.size(); i++) {
        if (!suspect[i]) {
            kept.push_back(templates_[i]);
            continue;
        }
        removed++;
        if (deleteFiles) {
            std::error_code ec;
            std::filesystem::remove(templates_[i].file, ec);
        }
    }
    templates_ = std::move(kept);
    layout_ = layOut(templates_);
    return removed;
}

bool GlyphReader::saveTemplate(const Glyph& glyph, int digit,
                               const std::string& dir, const std::string& tag) {
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    cv::Mat image;
    glyph.bitmap.convertTo(image, CV_8U, 255.0);
    const std::string name = std::to_string(digit) + "_" + tag + "_a" +
                             std::to_string(static_cast<int>(std::lround(glyph.aspect * 100))) + ".png";
    return cv::imwrite((std::filesystem::path(dir) / name).string(), image);
}

}  // namespace SCMiner
