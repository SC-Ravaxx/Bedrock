// The 5.0 list chosen as the likeliest set of shares that adds up, summed over
// a rock's looks (include/FiveListSum.h). A port of the `chosen` way of
// five-bright-cloud's tools/five_list_probe.py: the same cuts, the same
// probabilities, the same search - with the three safeguards of 6 December
// 2026 around it (FiveListSum::forRock, add, the bar).
#include "FiveListSum.h"

#include "DevSwitch.h"
#include "MiningHardware.h"
#include "PanelFive.h"
#include "RockContents.h"
#include "ScanPanel.h"
#include "TextLineReader.h"

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <map>
#include <string>
#include <vector>

#include "PanelFiveDetail.h"

namespace SCMiner {

namespace {

constexpr int SUMS = 10001;                  // a sum of shares in hundredths, 0 to 100.00
constexpr double NEG = -1e18;                // a sum no set reaches
constexpr int QUALITY_BASE = 10001;          // leanings: quality values from here on

// Every share there is as the lettering can stand: "6.24%" and, for a reader
// that lets the point fall, "624%" (the probe's POINTED and BARE), as one
// tree of their characters - the strings share their beginnings, so the
// reader's forward pass over a beginning is done once for all of them
struct ShareTree {
    // the characters, in the order of `classes` below: 0-9, '.', '%'
    struct Node {
        int depth = 0;
        int ch = -1;                 // index into the twelve characters
        int pointed = 0, bare = 0;   // the share it ends, by its hundredths (0: none)
    };
    std::vector<Node> nodes;         // in the order a walk from the root meets them, the root first
    ShareTree() {
        struct Building {
            std::map<int, int> children;
            int pointed = 0, bare = 0;
        };
        std::vector<Building> b(1);
        auto insert = [&](const std::string& text, int h, bool point) {
            int at = 0;
            for (char c : text) {
                const int k = c == '.' ? 10 : c == '%' ? 11 : c - '0';
                auto it = b[at].children.find(k);
                if (it == b[at].children.end()) {
                    b.push_back(Building());
                    it = b[at].children.emplace(k, (int)b.size() - 1).first;
                }
                at = it->second;
            }
            (point ? b[at].pointed : b[at].bare) = h;
        };
        char text[16];
        for (int h = 1; h <= 10000; h++) {
            std::snprintf(text, sizeof(text), "%d.%02d%%", h / 100, h % 100);
            insert(text, h, true);
            if (h >= 100) {
                std::snprintf(text, sizeof(text), "%d%02d%%", h / 100, h % 100);
                insert(text, h, false);
            }
        }
        // the walk: a node, then all below it
        std::vector<std::pair<int, int>> todo{{0, -1}};   // (building index, character)
        std::vector<int> depthOf(b.size(), 0);
        while (!todo.empty()) {
            const auto [at, ch] = todo.back();
            todo.pop_back();
            Node n;
            n.depth = depthOf[at];
            n.ch = ch;
            n.pointed = b[at].pointed;
            n.bare = b[at].bare;
            nodes.push_back(n);
            for (auto it = b[at].children.rbegin(); it != b[at].children.rend(); ++it) {
                depthOf[it->second] = depthOf[at] + 1;
                todo.emplace_back(it->second, it->first);
            }
        }
    }
};

const ShareTree& shareTree() {
    static const ShareTree tree;
    return tree;
}

double lnOf(float p) { return std::log((std::max)(static_cast<double>(p), 1e-30)); }

// The likeliest class at every step, repeats merged, blanks dropped: what
// TextLineReader::read gives, off probabilities already had
std::string oreNameOf(const std::string& text) {
    std::string letters;
    for (char c : text) {
        const char up = (char)std::toupper((unsigned char)c);
        if (up >= 'A' && up <= 'Z') letters += up;
    }
    if (letters.find("NERT") != std::string::npos || letters.find("MATER") != std::string::npos) return "Inert";
    return snapOreName(text);
}

// The values an ore's lines come at, of each of its rows (ORE_BANDS: Beryl has two), each once; none for an ore
// not known
std::vector<int> valuesOf(const std::string& ore) {
    std::vector<int> out;
    for (const OreBands& b : ORE_BANDS) {
        if (ore != b.ore) continue;
        for (const uint16_t q : b.bands) {
            if (std::find(out.begin(), out.end(), (int)q) == out.end()) out.push_back(q);
        }
    }
    return out;
}

int valueIndex(int v) {
    const std::vector<int>& all = fiveListQualityValues();
    const auto it = std::lower_bound(all.begin(), all.end(), v);
    return it != all.end() && *it == v ? (int)(it - all.begin()) : -1;
}

// A word cut out of a line's whole cut; a grey pixel's column where the
// picture's edge cut it away (as the probe gives the reader an empty word)
cv::Mat wordOf(const cv::Mat& row, int from, int to) {
    from = std::clamp(from, 0, row.cols);
    to = std::clamp(to, 0, row.cols);
    if (to <= from || row.rows <= 0) return cv::Mat(48, 1, CV_8UC3, cv::Scalar::all(127));
    return row(cv::Range::all(), cv::Range(from, to));
}

// --- the search (the probe's choose_shares), over the candidates a line keeps

struct Cand {
    int h;
    double ll;
};

std::vector<int> liveOf(const std::vector<double>& a) {
    std::vector<int> live;
    for (int s = 0; s < SUMS; s++) {
        if (a[s] > NEG / 2) live.push_back(s);
    }
    return live;
}

// after[s]: the likeliest way to stand at s hundredths once one more line has
// its share - over every candidate; entries that cannot come to `floor` with
// the best of what follows (`rest`) are dropped
std::vector<double> oneMore(const std::vector<double>& before, const std::vector<Cand>& cands, int barred = 0,
                            double floor = NEG, double rest = 0.0) {
    std::vector<double> after(SUMS, NEG);
    const std::vector<int> live = liveOf(before);
    for (const Cand& c : cands) {
        if (c.h == barred) continue;
        for (const int s0 : live) {
            const int s = s0 + c.h;
            if (s >= SUMS) break;
            const double v = before[s0] + c.ll;
            if (v > after[s]) after[s] = v;
        }
    }
    if (floor > NEG / 2) {
        for (double& v : after) {
            if (v > NEG / 2 && v + rest < floor) v = NEG;
        }
    }
    return after;
}

// before[s]: the likeliest way on from s hundredths, this line's share and
// what follows it; entries that cannot come to `floor` with the best of what
// comes before (`ahead`) are dropped
std::vector<double> oneLess(const std::vector<double>& after, const std::vector<Cand>& cands, double floor = NEG,
                            double ahead = 0.0) {
    std::vector<double> before(SUMS, NEG);
    const std::vector<int> live = liveOf(after);
    for (const Cand& c : cands) {
        for (const int s1 : live) {
            const int s = s1 - c.h;
            if (s < 0) continue;
            const double v = after[s1] + c.ll;
            if (v > before[s]) before[s] = v;
        }
    }
    if (floor > NEG / 2) {
        for (double& v : before) {
            if (v > NEG / 2 && v + ahead < floor) v = NEG;
        }
    }
    return before;
}

// The share that brought a line to `at` hundredths: the smallest of the best
int lastShare(const std::vector<double>& before, const std::vector<Cand>& cands, int at, int barred = 0) {
    double best = -std::numeric_limits<double>::infinity();
    int bh = 0;
    for (const Cand& c : cands) {
        if (c.h > at) break;
        if (c.h == barred) continue;
        const double v = before[at - c.h] + c.ll;
        if (v > best) {
            best = v;
            bh = c.h;
        }
    }
    return bh;
}

struct Shares {
    bool any = false;
    std::vector<int> shares;
    double total = 0, other = NEG;   // the chosen set's and the best other's
    bool hasOther = false;
};

// `floor`: the least total a set that matters can have (NEG: none) - every
// set under it is left out of the search; `most`: each line's best share
Shares searchShares(const std::vector<std::vector<Cand>>& cands, const std::vector<double>& nothing,
                    const std::vector<double>& most, double floor) {
    Shares out;
    const int R = (int)cands.size();
    std::vector<double> rest(R + 1, 0.0);   // the nothing of the lines from n on
    for (int r = R - 1; r >= 0; r--) rest[r] = rest[r + 1] + nothing[r];
    // the most the lines from r on can add, however many of them hold a share
    std::vector<double> beyond(R + 1, NEG);
    for (int r = 0; r <= R; r++) {
        double run = 0;
        for (int n = r; n <= R; n++) {
            beyond[r] = (std::max)(beyond[r], run + rest[n]);
            if (n < R) run += most[n];
        }
    }
    std::vector<double> ahead(R + 1, 0.0);   // the best of the lines before r
    for (int r = 1; r <= R; r++) ahead[r] = ahead[r - 1] + most[r - 1];
    std::vector<std::vector<double>> reached(1, std::vector<double>(SUMS, NEG));
    reached[0][0] = 0.0;
    for (int r = 0; r < R; r++) reached.push_back(oneMore(reached.back(), cands[r], 0, floor, beyond[r + 1]));
    std::map<int, std::pair<double, int>> totals;
    for (int n = 1; n <= R; n++) {
        int at = 10000 - n;
        for (int s = 10000 - n; s <= 10000; s++) {
            if (reached[n][s] > reached[n][at]) at = s;
        }
        if (reached[n][at] > NEG / 2) totals[n] = {reached[n][at] + rest[n], at};
    }
    if (totals.empty()) return out;
    int lines = totals.begin()->first;
    for (const auto& [n, t] : totals) {
        if (t.first > totals[lines].first) lines = n;
    }
    out.any = true;
    out.total = totals[lines].first;
    int at = totals[lines].second;
    out.shares.assign(lines, 0);
    for (int r = lines - 1; r >= 0; r--) {
        out.shares[r] = lastShare(reached[r], cands[r], at);
        at -= out.shares[r];
    }
    auto other = [&](double t) {
        if (!out.hasOther || t > out.other) out.other = t;
        out.hasOther = true;
    };
    for (const auto& [n, t] : totals) {
        if (n != lines) other(t.first);
    }
    std::vector<std::vector<double>> onward(lines + 1);
    onward[lines].assign(SUMS, NEG);
    for (int s = 10000 - lines; s <= 10000; s++) onward[lines][s] = 0.0;
    for (int r = lines - 1; r >= 1; r--) onward[r] = oneLess(onward[r + 1], cands[r], floor, ahead[r] + rest[lines]);
    for (int r = 0; r < lines; r++) {
        const std::vector<double> way = oneMore(reached[r], cands[r], out.shares[r]);
        double best = NEG * 4;
        for (int s = 0; s < SUMS; s++) {
            const double v = way[s] + onward[r + 1][s];
            if (v > best) best = v;
        }
        if (best > NEG / 2) other(best + rest[lines]);
    }
    return out;
}

double alikeDefault() {
    static const double v = [] {
        const char* set = DEV_ENV("SCMINER_FIVE_LIST_ALIKE");
        return set ? std::atof(set) : 2.0;
    }();
    return v;
}

}  // namespace

const std::vector<int>& fiveListQualityValues() {
    static const std::vector<int> values = [] {
        std::vector<int> v;
        for (const OreBands& b : ORE_BANDS) {
            for (const uint16_t q : b.bands) v.push_back(q);
        }
        std::sort(v.begin(), v.end());
        v.erase(std::unique(v.begin(), v.end()), v.end());
        return v;
    }();
    return values;
}

bool fiveListSumOn() {
    static const bool on = [] {
        const char* set = DEV_ENV("SCMINER_FIVE_LIST_SUM");
        return !(set && *set == '0');
    }();
    return on;
}

double fiveListAlike() { return alikeDefault(); }

std::string sumKeyOfChoice(const FiveListChoice& c) {
    std::string key;
    char part[96];
    for (size_t k = 0; k < c.shares.size(); k++) {
        std::snprintf(part, sizeof(part), "%s:%.2f:%d;", c.ores[k] == "Inert" ? "-" : c.ores[k].c_str(),
                      c.shares[k] / 100.0, c.qualities[k]);
        key += part;
    }
    return key;
}

std::vector<double> fiveShareLikelihoods(const cv::Mat& p, const TextLineReader& lines) {
    std::vector<double> out;
    if (p.empty() || p.type() != CV_32F || p.dims != 2) return out;
    int cls[12];
    const char* chars = "0123456789.%";
    for (int k = 0; k < 12; k++) {
        std::vector<int> c;
        if (!lines.classesOf(std::string(1, chars[k]), c) || c.size() != 1 || c[0] <= 0 || c[0] >= p.cols) return out;
        cls[k] = c[0];
    }
    const int T = p.rows;
    // each step's probabilities over its largest (floored as the probe floors
    // them): the best way through stays near 1 and nothing likely underflows
    std::vector<double> y((size_t)T * 13);   // [t * 13 + 0] blank, [t * 13 + 1 + k] the k-th character
    double scale = 0;
    for (int t = 0; t < T; t++) {
        const float* row = p.ptr<float>(t);
        double m = 1e-30;
        for (int k = 0; k < p.cols; k++) m = (std::max)(m, (double)row[k]);
        scale += std::log(m);
        y[(size_t)t * 13] = (std::max)((double)row[0], 1e-30) / m;
        for (int k = 0; k < 12; k++) y[(size_t)t * 13 + 1 + k] = (std::max)((double)row[cls[k]], 1e-30) / m;
    }
    const ShareTree& tree = shareTree();
    out.assign(10001, NEG);
    // per depth: the letter's and the blank-after's forward values, and the letter
    std::vector<std::vector<double>> L(9, std::vector<double>(T, 0.0)), B(9, std::vector<double>(T, 0.0));
    std::vector<int> last(9, -1);
    std::vector<bool> dead(9, false);
    const double floor = scale - 1500.0;   // a share the steps cannot hold at all
    for (const ShareTree::Node& n : tree.nodes) {
        const int d = n.depth;
        if (d == 0) {
            B[0][0] = y[0];
            for (int t = 1; t < T; t++) B[0][t] = B[0][t - 1] * y[(size_t)t * 13];
            std::fill(L[0].begin(), L[0].end(), 0.0);
            last[0] = -1;
            dead[0] = false;
            continue;
        }
        if (dead[d - 1]) {
            dead[d] = true;
            if (n.pointed) out[n.pointed] = (std::max)(out[n.pointed], floor);
            if (n.bare) out[n.bare] = (std::max)(out[n.bare], floor);
            continue;
        }
        const int c = n.ch;
        const std::vector<double>& PL = L[d - 1];
        const std::vector<double>& PB = B[d - 1];
        std::vector<double>& NL = L[d];
        std::vector<double>& NB = B[d];
        const bool repeat = c == last[d - 1];
        NL[0] = d == 1 ? y[1 + c] : 0.0;
        NB[0] = 0.0;
        double most = NL[0];
        for (int t = 1; t < T; t++) {
            NL[t] = (NL[t - 1] + PB[t - 1] + (repeat ? 0.0 : PL[t - 1])) * y[(size_t)t * 13 + 1 + c];
            NB[t] = (NB[t - 1] + NL[t - 1]) * y[(size_t)t * 13];
            most = (std::max)(most, (std::max)(NL[t], NB[t]));
        }
        last[d] = c;
        dead[d] = most <= 0.0;
        if (n.pointed || n.bare) {
            const double P = NL[T - 1] + NB[T - 1];
            const double ll = P > 0 ? std::log(P) + scale : floor;
            if (n.pointed) out[n.pointed] = (std::max)(out[n.pointed], ll);
            if (n.bare) out[n.bare] = (std::max)(out[n.bare], ll);
        }
    }
    return out;
}

FiveListLook fiveListLookOf(const std::vector<FiveFigure>& list, const std::vector<FiveListWords>& words,
                            TextLineReader& lines) {
    FiveListLook look;
    if (!lines.ready()) return look;
    const std::vector<int>& values = fiveListQualityValues();
    std::vector<std::vector<int>> valueClasses(values.size());
    for (size_t i = 0; i < values.size(); i++) lines.classesOf(std::to_string(values[i]), valueClasses[i]);
    // SCMINER_FIVE_LIST_SUM_PROFILE: where a look's time goes (the reader's passes, the shares' tree, the qualities)
    static const bool profile = DEV_ENV("SCMINER_FIVE_LIST_SUM_PROFILE") != nullptr;
    double netMs = 0, treeMs = 0, qualityMs = 0;
    int passes = 0;
    auto now = [] { return std::chrono::steady_clock::now(); };
    auto since = [](std::chrono::steady_clock::time_point t) {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    };
    // the lines the look cut, from the top until the first it could not (the app stops there)
    size_t count = 0;
    while (count < list.size() && count < 7 && count < words.size() && !list[count].labelRow.empty()) count++;
    if (count == 0) return look;
    // each line's share, from the top, as many lines side by side as the list
    // is read on nets (FIVE_LIST_NETS): a line whose share's cut holds no
    // lettering at all - no lettering likelier than any share by
    // FIVE_LIST_EMPTY - is no line of the list on this look, nor is any under
    // it (the panel lists from the top): that line counts as no lettering, the
    // lines under it are not counted, and its name and quality are not read
    // either (the probe reads them all; a list cannot use them)
    const size_t nets = FIVE_LIST_NETS;
    std::vector<size_t> lettered;
    bool ended = false;
    for (size_t from = 0; from < count && !ended; from += nets) {
        const size_t to = (std::min)(count, from + nets);
        auto t0 = now();
        std::vector<cv::Mat> cuts;
        for (size_t r = from; r < to; r++) cuts.push_back(wordOf(list[r].labelRow, words[r][0], words[r][1]));
        const std::vector<cv::Mat> shares = lines.probabilities(cuts, nets);
        netMs += since(t0);
        passes++;
        for (size_t r = from; r < to; r++) {
            const cv::Mat& shareP = shares[r - from];
            look.rows.emplace_back();
            FiveListLook::Row& out = look.rows.back();
            t0 = now();
            out.share = fiveShareLikelihoods(shareP, lines);
            treeMs += since(t0);
            if (out.share.empty()) return FiveListLook();
            out.nothing = 0;
            for (int t = 0; t < shareP.rows; t++) out.nothing += lnOf(shareP.at<float>(t, 0));
            double best = NEG;
            for (int h = 1; h <= 10000; h++) best = (std::max)(best, out.share[h]);
            if (profile) std::printf("listsum_row,%d,%.2f\n", (int)r, out.nothing - best);
            if (out.nothing - best >= FIVE_LIST_EMPTY) {
                ended = true;
                break;
            }
            lettered.push_back(r);
        }
    }
    // ...and the names and qualities of the lines with lettering in one more
    if (!lettered.empty()) {
        auto t0 = now();
        std::vector<cv::Mat> words2;
        for (const size_t r : lettered) {
            words2.push_back(wordOf(list[r].labelRow, words[r][2], words[r][3]));
            words2.push_back(wordOf(list[r].labelRow, words[r][4], words[r][5]));
        }
        const std::vector<cv::Mat> p2 = lines.probabilities(words2, nets);
        netMs += since(t0);
        passes++;
        t0 = now();
        for (size_t k = 0; k < lettered.size(); k++) {
            FiveListLook::Row& out = look.rows[lettered[k]];
            out.name = oreNameOf(lines.decode(p2[2 * k]).text);
            out.quality.assign(values.size(), NEG);
            for (size_t i = 0; i < values.size(); i++) {
                out.quality[i] = TextLineReader::logLikelihood(p2[2 * k + 1], valueClasses[i]);
                if (!std::isfinite(out.quality[i])) out.quality[i] = NEG;
            }
        }
        qualityMs += since(t0);
    }
    if (profile) {
        std::printf("listsum_profile,passes %d,net %.1f,tree %.1f,quality %.1f\n", passes, netMs, treeMs, qualityMs);
    }
    return look;
}

std::vector<std::vector<std::pair<int, float>>> fiveListLeanings(const FiveListLook& look) {
    std::vector<std::vector<std::pair<int, float>>> out;
    for (const FiveListLook::Row& row : look.rows) {
        std::vector<std::pair<int, float>> lean;
        double m = row.nothing;
        for (int h = 1; h <= 10000; h++) m = (std::max)(m, row.share[h]);
        if (row.nothing - m > -FIVE_LIST_ALIKE_RANGE) lean.emplace_back(0, (float)(row.nothing - m));
        for (int h = 1; h <= 10000; h++) {
            if (row.share[h] - m > -FIVE_LIST_ALIKE_RANGE) lean.emplace_back(h, (float)(row.share[h] - m));
        }
        double q = NEG;
        for (const double v : row.quality) q = (std::max)(q, v);
        for (size_t i = 0; i < row.quality.size(); i++) {
            if (row.quality[i] - q > -FIVE_LIST_ALIKE_RANGE)
                lean.emplace_back(QUALITY_BASE + (int)i, (float)(row.quality[i] - q));
        }
        out.push_back(std::move(lean));
    }
    return out;
}

double fiveListLookDistance(const std::vector<std::vector<std::pair<int, float>>>& a,
                            const std::vector<std::vector<std::pair<int, float>>>& b) {
    if (a.size() != b.size()) return std::numeric_limits<double>::infinity();
    const double low = -FIVE_LIST_ALIKE_RANGE;
    double most = 0;
    for (size_t r = 0; r < a.size(); r++) {
        size_t i = 0, j = 0;
        while (i < a[r].size() || j < b[r].size()) {
            double va = low, vb = low;
            if (j >= b[r].size() || (i < a[r].size() && a[r][i].first < b[r][j].first)) {
                va = a[r][i++].second;
            } else if (i >= a[r].size() || b[r][j].first < a[r][i].first) {
                vb = b[r][j++].second;
            } else {
                va = a[r][i++].second;
                vb = b[r][j++].second;
            }
            most = (std::max)(most, std::abs((std::max)(va, low) - (std::max)(vb, low)));
        }
    }
    return most;
}

void FiveListSum::forRock(float viewMass, int steadierRestarts) {
    if (sameMassRead(mass, viewMass) && restarts == steadierRestarts) return;
    *this = FiveListSum();
    mass = viewMass;
    restarts = steadierRestarts;
}

double FiveListSum::nearest(const FiveListLook& look) const {
    if (leanings.empty()) return -1;
    const auto lean = fiveListLeanings(look);
    double best = std::numeric_limits<double>::infinity();
    for (size_t k = 0; k < leanings.size(); k++) {
        std::vector<std::string> names;
        for (const auto& row : look.rows) names.push_back(row.name);
        if (names != lookNames[k]) continue;
        best = (std::min)(best, fiveListLookDistance(lean, leanings[k]));
    }
    return best;
}

bool FiveListSum::add(const FiveListLook& look) {
    given++;
    if (look.rows.empty()) return false;
    const double alike = fiveListAlike();
    const auto lean = fiveListLeanings(look);
    std::vector<std::string> lookNamesNow;
    for (const auto& row : look.rows) lookNamesNow.push_back(row.name);
    if (alike >= 0) {
        for (size_t k = 0; k < leanings.size(); k++) {
            if (lookNames[k] == lookNamesNow && fiveListLookDistance(lean, leanings[k]) <= alike) return false;
        }
    }
    leanings.push_back(lean);
    lookNames.push_back(lookNamesNow);
    counted++;
    const size_t R = look.rows.size();
    if (share.size() < R) {
        share.resize(R, std::vector<double>(SUMS, 0.0));
        nothing.resize(R, 0.0);
        having.resize(R, 0);
        names.resize(R);
        quality.resize(R, std::vector<double>(fiveListQualityValues().size(), 0.0));
    }
    for (size_t r = 0; r < R; r++) {
        const FiveListLook::Row& row = look.rows[r];
        for (int h = 1; h < SUMS; h++) share[r][h] += row.share[h];
        nothing[r] += row.nothing;
        having[r]++;
        if (!row.name.empty()) names[r][row.name]++;
        for (size_t i = 0; i < row.quality.size() && i < quality[r].size(); i++) quality[r][i] += row.quality[i];
    }
    return true;
}

FiveListChoice FiveListSum::choose(double bar, bool exact) const {
    FiveListChoice out;
    out.looks = counted;
    const int R = (int)share.size();
    if (R == 0 || counted == 0) {
        out.note = "no lines cut";
        return out;
    }
    // Every share of every line counts, none is left out - but a share far
    // under its line's best cannot be in the likeliest set or the best other
    // one: a set with it has at most `upper` less how far under it stands,
    // and where that is under the best other set found, the search over the
    // candidates kept was the search over all
    std::vector<double> most(R, NEG);
    for (int r = 0; r < R; r++) {
        for (int h = 1; h < SUMS; h++) most[r] = (std::max)(most[r], share[r][h]);
    }
    double upper = NEG * 4;
    for (int n = 1; n <= R; n++) {
        double u = 0;
        for (int r = 0; r < R; r++) u += r < n ? most[r] : nothing[r];
        upper = (std::max)(upper, u);
    }
    const double INF = std::numeric_limits<double>::infinity();
    double keep = bar + 2.0;
    Shares found;
    bool atLeast = false;   // the shares' lead is at least the one given, not exactly it
    for (int round = 0; round < 12; round++) {
        const bool everything = !(keep < INF);
        const double floor = everything ? NEG : upper - keep;
        std::vector<std::vector<Cand>> cands(R);
        bool all = true;
        for (int r = 0; r < R; r++) {
            for (int h = 1; h < SUMS; h++) {
                if (everything || share[r][h] >= most[r] - keep) cands[r].push_back({h, share[r][h]});
                else all = false;
            }
        }
        found = searchShares(cands, nothing, most, all ? NEG : floor);
        if (all) break;
        // the best set is the best of all only where it stands above the floor
        if (!found.any || found.total < floor) {
            keep = found.any ? upper - found.total + bar + 2.0 : INF;
            continue;
        }
        // ...and the best other where it does too
        if (found.hasOther && found.other >= floor) break;
        // else every other set stands under the floor: at least the bar under
        // the best where the floor is that far down - all the app asks
        if (!exact && found.total - floor >= bar + 1.0) {
            found.other = (std::max)(found.hasOther ? found.other : NEG, floor);
            found.hasOther = true;
            atLeast = true;
            break;
        }
        keep = exact ? (found.hasOther ? upper - found.other + 1.0 : INF) : upper - found.total + bar + 2.0;
    }
    if (!found.any) {
        out.note = "no shares that add up";
        return out;
    }
    out.any = true;
    out.shares = found.shares;
    out.sharesLead = found.hasOther ? found.total - found.other : std::numeric_limits<double>::infinity();
    out.leadAtLeast = atLeast;
    out.lead = out.sharesLead;
    bool unnamed = false, standIn = true;
    const std::vector<int>& values = fiveListQualityValues();
    for (size_t r = 0; r < out.shares.size(); r++) {
        // the name most looks read; none where two names stand level
        std::string ore;
        int first = 0, second = 0;
        for (const auto& [name, n] : names[r]) {
            if (n > first) {
                second = first;
                first = n;
                ore = name;
            } else if (n > second) {
                second = n;
            }
        }
        if (first == second) ore.clear();
        if (ore == "Inert") {
            out.ores.push_back("Inert");
            out.qualities.push_back(0);
            continue;
        }
        standIn = false;
        std::vector<int> them = valuesOf(ore);
        const bool known = !them.empty();
        if (!known) {
            unnamed = true;
            them = values;
        }
        std::vector<double> ll(them.size(), NEG);
        for (size_t i = 0; i < them.size(); i++) {
            const int at = valueIndex(them[i]);
            if (at >= 0 && (size_t)at < quality[r].size()) ll[i] = quality[r][at];
        }
        size_t best = 0;
        for (size_t i = 1; i < ll.size(); i++) {
            if (ll[i] > ll[best]) best = i;
        }
        double next = -std::numeric_limits<double>::infinity();
        for (size_t i = 0; i < ll.size(); i++) {
            if (i != best) next = (std::max)(next, ll[i]);
        }
        out.ores.push_back(known ? ore : std::string("?"));
        out.qualities.push_back(them[best]);
        const double lead = ll.size() < 2 ? std::numeric_limits<double>::infinity() : ll[best] - next;
        out.lead = (std::min)(out.lead, lead);
    }
    out.given = out.lead >= bar && !unnamed && !standIn;
    out.note = unnamed ? "a line's name did not read" : standIn ? "the scan's stand-in" : out.given ? "" : "under the bar";
    return out;
}

void fiveListRowsAt(const cv::Mat& bgr, int L, int T, double s, std::vector<FiveFigure>& rows,
                    std::vector<FiveListWords>& words) {
    rows.clear();
    words.clear();
    const Layout& lay = layoutOf(cv::Point(L, T), bgr.size());
    auto X = [&](double u) { return (int)std::lround(L + u * s); };
    auto Y = [&](double u) { return (int)std::lround(T + u * s); };
    for (int row = 0; row < 7; row++) {
        const double top = lay.listTop + row * lay.listPitch;
        FiveFigure line;
        const cv::Rect box = cv::Rect(cv::Point(X(lay.listLeft - 8), Y(top - 5)),
                                      cv::Point(X(lay.listLeft + lay.listEnd + 12), Y(top + CAP + 5))) &
                             cv::Rect(0, 0, bgr.cols, bgr.rows);
        FiveListWords w{0, 0, 0, 0, 0, 0};
        if (box.width >= 8 && box.height >= 6) {
            line.labelRow = bgr(box).clone();
            w = fiveListWordsAt(lay, L, s, box);
        }
        rows.push_back(line);
        words.push_back(w);
    }
}

}  // namespace SCMiner
