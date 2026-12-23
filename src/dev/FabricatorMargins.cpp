// --fabricator-margins <list>: the kiosk reader's weighing of names a letter
// apart, measured on pictures whose tooltip is known. Each line of the list:
// <picture> <x> <y> <scale> <truth>, the truth the tooltip's text with '|'
// between its lines. Per picture, tab-separated for the tools: the reading and
// the margin of each name a letter away; every piece both readings read, with
// the stretch of the truth it covers and ln P of both; for a piece read wrong,
// the margin of each letter it got wrong against that letter put right - what
// the neighbour rule sees where the truth is a name a letter away.
// SCMINER_FABRICATOR_EDITS=1: also the margin of each piece's truth against
// every change of one character by one that names have, every such character
// put in and every character left out (the least per kind and pair).
// SCMINER_FABRICATOR_GAIN / _GAMMA: the pictures in another light
// (fabricatorInLight); an item's line ends with the gain its list's bar asked
// for, and the pieces are weighed in that light, as read.
#ifdef BEDROCK_DEV_TOOLS

#include "DevCommands.h"

#include "CraftingData.h"
#include "DevTools.h"
#include "DevSwitch.h"
#include "FabricatorKiosk.h"
#include "TextLineReader.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace {

bool alnum(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// As the kiosk reader compares names: lower case, 0 o, 1 i l, 5 s, 8 b
char foldOf(char c) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    switch (c) {
        case '0': return 'o';
        case '1': case 'i': return 'l';
        case '5': return 's';
        case '8': return 'b';
        default: return c;
    }
}

// The UTF-8 characters of a text
std::vector<std::string> charsOf(const std::string& text) {
    std::vector<std::string> out;
    for (size_t i = 0; i < text.size();) {
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        const size_t n = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : (lead >> 3) == 0x1E ? 4 : 1;
        out.push_back(text.substr(i, n));
        i += n;
    }
    return out;
}

// Every character blueprint names are written with
const std::vector<std::string>& nameCharacters() {
    static const std::vector<std::string> all = [] {
        std::set<std::string> seen;
        for (int b = 0; b < SCMiner::CRAFT_BLUEPRINT_COUNT; b++) {
            for (const std::string& c : charsOf(SCMiner::CRAFT_BLUEPRINTS[b].name)) seen.insert(c);
        }
        return std::vector<std::string>(seen.begin(), seen.end());
    }();
    return all;
}

double lnP(SCMiner::TextLineReader& reader, const cv::Mat& probabilities, const std::string& text) {
    std::vector<int> classes;
    if (!reader.classesOf(text, classes)) return std::nan("");
    return SCMiner::TextLineReader::logLikelihood(probabilities, classes);
}

// The stretch of a truth line, whole words, whose letters a piece's letters
// match best - free to begin and end anywhere in the line
std::string truthOfPiece(const std::string& text, const std::string& line) {
    std::string r, t;
    std::vector<size_t> tAt;
    for (char c : text) {
        if (alnum(c)) r += foldOf(c);
    }
    for (size_t i = 0; i < line.size(); i++) {
        if (!alnum(line[i])) continue;
        t += foldOf(line[i]);
        tAt.push_back(i);
    }
    if (r.empty() || t.empty()) return "";
    const size_t n = r.size(), m = t.size();
    std::vector<std::vector<int>> cost(n + 1, std::vector<int>(m + 1, 0)), from(n + 1, std::vector<int>(m + 1, 0));
    for (size_t j = 0; j <= m; j++) from[0][j] = static_cast<int>(j);
    for (size_t i = 1; i <= n; i++) {
        cost[i][0] = static_cast<int>(i);
        for (size_t j = 1; j <= m; j++) {
            int best = cost[i - 1][j - 1] + (r[i - 1] != t[j - 1] ? 1 : 0), start = from[i - 1][j - 1];
            if (cost[i - 1][j] + 1 < best) best = cost[i - 1][j] + 1, start = from[i - 1][j];
            if (cost[i][j - 1] + 1 < best) best = cost[i][j - 1] + 1, start = from[i][j - 1];
            cost[i][j] = best;
            from[i][j] = start;
        }
    }
    size_t end = 1;
    for (size_t j = 1; j <= m; j++) {
        if (cost[n][j] < cost[n][end]) end = j;
    }
    const size_t start = static_cast<size_t>(from[n][end]);
    if (end <= start) return "";
    size_t a = tAt[start], b = tAt[end - 1] + 1;
    while (a > 0 && line[a - 1] != ' ') a--;
    while (b < line.size() && line[b] != ' ') b++;
    return line.substr(a, b - a);
}

// The letters a piece got wrong against its truth, each as the piece's text
// with that one put right: the alignment of the two in folded letters
struct Wrong {
    std::string kind, was, should;   // "swap" '4' '8', "extra" 'l' '', "lost" '' 'i'
    std::string righted;
};
std::vector<Wrong> wrongLetters(const std::string& text, const std::string& truth) {
    std::string r, t;
    std::vector<size_t> rAt, tAt;
    for (size_t i = 0; i < text.size(); i++) {
        if (!alnum(text[i])) continue;
        r += foldOf(text[i]);
        rAt.push_back(i);
    }
    for (size_t i = 0; i < truth.size(); i++) {
        if (!alnum(truth[i])) continue;
        t += foldOf(truth[i]);
        tAt.push_back(i);
    }
    const size_t n = r.size(), m = t.size();
    std::vector<std::vector<int>> cost(n + 1, std::vector<int>(m + 1, 0));
    for (size_t i = 0; i <= n; i++) cost[i][0] = static_cast<int>(i);
    for (size_t j = 0; j <= m; j++) cost[0][j] = static_cast<int>(j);
    for (size_t i = 1; i <= n; i++) {
        for (size_t j = 1; j <= m; j++) {
            cost[i][j] = (std::min)({cost[i - 1][j - 1] + (r[i - 1] != t[j - 1] ? 1 : 0), cost[i - 1][j] + 1,
                                     cost[i][j - 1] + 1});
        }
    }
    std::vector<Wrong> out;
    size_t i = n, j = m;
    while (i > 0 || j > 0) {
        if (i > 0 && j > 0 && cost[i][j] == cost[i - 1][j - 1] + (r[i - 1] != t[j - 1] ? 1 : 0)) {
            if (r[i - 1] != t[j - 1]) {
                const size_t at = rAt[i - 1];
                out.push_back({"swap", text.substr(at, 1), truth.substr(tAt[j - 1], 1),
                               text.substr(0, at) + truth[tAt[j - 1]] + text.substr(at + 1)});
            }
            i--, j--;
        } else if (i > 0 && cost[i][j] == cost[i - 1][j] + 1) {
            const size_t at = rAt[i - 1];
            out.push_back({"extra", text.substr(at, 1), "", text.substr(0, at) + text.substr(at + 1)});
            i--;
        } else {
            // put in after the piece's letter before, or before its first
            const size_t at = i > 0 ? rAt[i - 1] + 1 : (n > 0 ? rAt[0] : text.size());
            out.push_back({"lost", "", truth.substr(tAt[j - 1], 1), text.substr(0, at) + truth[tAt[j - 1]] + text.substr(at)});
            j--;
        }
    }
    return out;
}

const char* certaintyName(SCMiner::KioskCertainty c) {
    return c == SCMiner::KioskCertainty::Sure ? "sure" : c == SCMiner::KioskCertainty::Likely ? "likely" : "none";
}

}  // namespace

int runFabricatorMargins(const std::string& listFile) {
    SCMiner::TextLineReader* lines = panelLines();
    if (!lines) return 1;
    std::ifstream list(listFile);
    if (!list) {
        std::cerr << "no list " << listFile << std::endl;
        return 1;
    }
    const bool edits = DEV_ENV("SCMINER_FABRICATOR_EDITS") != nullptr;
    std::cout.setf(std::ios::fixed);
    std::cout.precision(3);
    std::string row;
    int item = 0;
    while (std::getline(list, row)) {
        if (!row.empty() && row.back() == '\r') row.pop_back();
        std::istringstream in(row);
        std::string file;
        int x = 0, y = 0;
        double scale = 1.0;
        if (!(in >> file >> x >> y >> scale)) continue;
        std::string truth;
        std::getline(in, truth);
        while (!truth.empty() && truth.front() == ' ') truth.erase(0, 1);
        std::vector<std::string> truthLines;
        for (size_t start = 0;;) {
            const size_t bar = truth.find('|', start);
            truthLines.push_back(truth.substr(start, bar == std::string::npos ? std::string::npos : bar - start));
            if (bar == std::string::npos) break;
            start = bar + 1;
        }
        item++;
        cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) {
            std::cout << "item\t" << item << "\t" << file << "\tno picture" << std::endl;
            continue;
        }
        cv::Point pointer(x, y);
        if (scale > 0.1 && scale < 4.0 && std::abs(scale - 1.0) > 1e-6) {
            cv::Mat sized;
            cv::resize(frame, sized, cv::Size(), scale, scale, scale < 1.0 ? cv::INTER_AREA : cv::INTER_CUBIC);
            cv::Mat screen((std::max)(frame.rows, sized.rows), (std::max)(frame.cols, sized.cols), CV_8UC3,
                           cv::Scalar::all(0));
            sized.copyTo(screen(cv::Rect(0, 0, sized.cols, sized.rows)));
            frame = screen;
            pointer = cv::Point(static_cast<int>(std::lround(x * scale)), static_cast<int>(std::lround(y * scale)));
        }
        fabricatorInLight(frame);
        const SCMiner::KioskReading reading = SCMiner::readFabricatorKiosk(frame, pointer, *lines);
        // the pieces were read in the light the list's bar says the kiosk is in
        const cv::Mat seen = SCMiner::kioskInLight(frame, reading.list);
        const SCMiner::KioskTooltip& tip = reading.tooltip;
        std::cout << "item\t" << item << "\t" << std::filesystem::path(file).filename().string() << "\t" << scale << "\t"
                  << (tip.blueprint >= 0 ? tip.name : std::string("-")) << "\t" << certaintyName(tip.certainty) << "\t"
                  << tip.why << "\t" << std::lround(reading.ms) << "\t" << truth << "\t" << reading.list.gain << std::endl;
        for (const SCMiner::KioskNeighbour& n : tip.neighbours) {
            std::cout << "near\t" << item << "\t" << SCMiner::CRAFT_BLUEPRINTS[n.blueprint].name << "\t" << n.first << "\t"
                      << n.second << std::endl;
        }
        for (int r = 0; r < 2; r++) {
            const std::vector<SCMiner::KioskPiece>& pieces = r == 0 ? tip.firstPieces : tip.secondPieces;
            for (size_t k = 0; k < pieces.size(); k++) {
                const SCMiner::KioskPiece& piece = pieces[k];
                const std::string line = piece.line < static_cast<int>(truthLines.size()) ? truthLines[piece.line] : "";
                const std::string pieceTruth = r == 0 ? line : truthOfPiece(piece.text, line);
                const cv::Mat probabilities = lines->probabilities(seen(piece.where));
                const double asRead = lnP(*lines, probabilities, piece.text);
                const double asTruth = pieceTruth.empty() ? std::nan("") : lnP(*lines, probabilities, pieceTruth);
                std::cout << "piece\t" << item << "\t" << r << "\t" << k << "\t" << piece.line << "\t" << piece.where.x
                          << "\t" << piece.where.y << "\t" << piece.where.width << "\t" << piece.where.height << "\t"
                          << piece.text << "\t" << pieceTruth << "\t" << asRead << "\t" << asTruth << std::endl;
                if (pieceTruth.empty()) continue;
                for (const Wrong& w : wrongLetters(piece.text, pieceTruth)) {
                    std::cout << "miss\t" << item << "\t" << r << "\t" << k << "\t" << w.kind << "\t" << w.was << "\t"
                              << w.should << "\t" << asRead - lnP(*lines, probabilities, w.righted) << "\t" << w.righted
                              << std::endl;
                }
                if (!edits) continue;
                // the truth against every change of one character
                std::map<std::tuple<std::string, std::string, std::string>, std::pair<double, int>> least;
                auto note = [&](const char* kind, const std::string& was, const std::string& now, const std::string& text) {
                    const double m = asTruth - lnP(*lines, probabilities, text);
                    auto [at, fresh] = least.try_emplace({kind, was, now}, m, 1);
                    if (!fresh) {
                        at->second.first = (std::min)(at->second.first, m);
                        at->second.second++;
                    }
                };
                const std::vector<std::string> chars = charsOf(pieceTruth);
                for (size_t i = 0; i <= chars.size(); i++) {
                    std::string head, tail;
                    for (size_t j = 0; j < chars.size(); j++) (j < i ? head : tail) += chars[j];
                    for (const std::string& c : nameCharacters()) {
                        note("put", "", c, head + c + tail);
                        if (i < chars.size() && c != chars[i]) note("swap", chars[i], c, head + c + tail.substr(chars[i].size()));
                    }
                    if (i < chars.size()) note("drop", chars[i], "", head + tail.substr(chars[i].size()));
                }
                for (const auto& [key, value] : least) {
                    std::cout << "e\t" << item << "\t" << r << "\t" << k << "\t" << std::get<0>(key) << "\t"
                              << std::get<1>(key) << "\t" << std::get<2>(key) << "\t" << value.first << "\t"
                              << value.second << std::endl;
                }
            }
        }
    }
    std::cout << "all done\t" << item << std::endl;
    return 0;
}

#endif  // BEDROCK_DEV_TOOLS
