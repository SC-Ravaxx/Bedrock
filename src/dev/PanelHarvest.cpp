// The rock panel readers' harvests and training: glyphs, faces, shapes and the
// MOLE turret's numerals cut from frames whose figures are known, the digit
// classifiers fitted and tried, and the check of the labels they learn from.
// Probes of single glyphs and shapes are in PanelShapeTools.cpp.

#include <iostream>
#include "DevSwitch.h"
#include <iomanip>
#include <sstream>
#include <algorithm>
#include <chrono>
#include <thread>
#include <fstream>
#include <string>
#include <vector>
#include <filesystem>
#include <map>
#include <array>
#include <functional>
#include <cstring>
#include <Windows.h>
#include <opencv2/opencv.hpp>
#include "Application.h"
#include "GameState.h"
#include "GamePlaces.h"
#include "ScanPanel.h"
#include "PanelShapes.h"
#include "TextLineReader.h"
#include "LoadoutReader.h"
#include "RockContents.h"
#include "MiningHardware.h"
#include "DevTools.h"
#include "DevShots.h"
#include "SelfTest.h"
#include "OCREngine.h"
#include "MiningLocations.h"
#include "AppPaths.h"
#include "Updater.h"
#include "resource.h"
#include "RefineryData.h"
#include "RefiningData.h"
#include "CraftingData.h"
#include "BlueprintLibrary.h"
#include "GameTexts.h"
#include "NoteBook.h"
#include "DataBackup.h"
#include "GameFiles.h"
#include "DevCommands.h"

#ifdef BEDROCK_DEV_TOOLS

// Harvests panel digits into a template set.
//
//   Bedrock.exe --panelglyphs <dir> <shot.png> <mass> <res> <inst> [more...]
//
// The figures are given because the picture cannot say what it shows: the
// whole point is that the reader gets them wrong. What it writes is one PNG
// per glyph named <digit>_<tag>.png, and those become the shapes the panel
// reader matches against - the HUD's own font, including its slashed zero,
// which is what general OCR keeps reading as an 8.
int runPanelGlyphs(const std::vector<std::string>& args) {
    if (args.size() < 5) {
        std::cout << "usage: --panelglyphs <dir> <shot.png> <mass> <res> <inst> [shot mass res inst ...]"
                  << std::endl;
        return 1;
    }
    const std::string dir = args[0];
    std::filesystem::create_directories(dir);

    int written = 0, rowsDone = 0;
    for (size_t at = 1; at + 3 < args.size(); at += 4) {
        const std::string file = args[at];
        const std::string truth[3] = {args[at + 1], args[at + 2], args[at + 3]};
        cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) {
            std::cout << file << ": cannot read" << std::endl;
            continue;
        }
        // readScanPanel, not findScanPanel. The first is the pair of rules
        // that a rock's figures can actually be read out of; the second is
        // merely the best-matched pair, which can sit around the composition
        // list and fill the harvest with the letters of "(ORE)" and a line of
        // percentages.
        SCMiner::GlyphReader glyphs;
        glyphs.loadTemplates("./glyphs");
        SCMiner::OCREngine ocr;
        SCMiner::OCRConfig cfg;
        const bool ready = ocr.initialize(cfg);
        const SCMiner::ScanPanel panel = ready ? SCMiner::readScanPanel(frame, ocr, &glyphs, panelLines(), panelLinesFive())
                                               : SCMiner::findScanPanel(frame);
        if (!panel.found || panel.figuresRead < 3) {
            std::cout << file << ": no panel read (" << panel.note << ")" << std::endl;
            continue;
        }

        // the rows the reader itself finds, in the order the panel writes
        // them: the ore's name, then mass, resistance, instability
        const std::vector<cv::Rect> rows = SCMiner::panelValueRows(frame, panel);
        if (rows.size() < 4) {
            std::cout << file << ": " << rows.size() << " rows between the rules, need 4"
                      << std::endl;
            continue;
        }
        const std::string tag = std::filesystem::path(file).stem().string();
        for (int which = 0; which < 3; which++) {
            const std::vector<SCMiner::PanelGlyph> cut =
                SCMiner::cutPanelGlyphs(frame, rows[which + 1]);

            std::string digits;
            for (char c : truth[which]) {
                if (c >= '0' && c <= '9') digits += c;
            }
            std::cout << tag << " row " << which << ": " << cut.size() << " glyphs, "
                      << digits.size() << " digits given";
            if (cut.size() != digits.size()) {
                // Written anyway, unlabelled, because a count that does not
                // match is exactly what has to be looked at: too many means
                // the glyphs are breaking apart, too few means they are
                // running together, and the pictures say which.
                std::cout << "  - unlabelled" << std::endl;
                for (size_t i = 0; i < cut.size(); i++) {
                    cv::Mat out;
                    cut[i].shape.convertTo(out, CV_8U, 255.0);
                    cv::imwrite(dir + "/x_" + tag + "_r" + std::to_string(which) + "_" +
                                    std::to_string(i) + ".png", out);
                }
                continue;
            }
            std::cout << std::endl;
            rowsDone++;
            for (size_t i = 0; i < cut.size(); i++) {
                cv::Mat out;
                cut[i].shape.convertTo(out, CV_8U, 255.0);
                const std::string name = dir + "/" + digits[i] + "_" + tag + "_r" +
                                         std::to_string(which) + "_" + std::to_string(i) + ".png";
                if (cv::imwrite(name, out)) written++;
            }
        }
    }
    std::cout << "\n" << written << " glyphs from " << rowsDone << " rows into " << dir << std::endl;
    return written > 0 ? 0 : 1;
}

// --panelharvest <frames> <labels.csv> <out>: glyph samples of the panel's
// own face out of frames whose figures are known, and a class atlas of them.
// Only rows whose glyph count matches the known figure exactly are used, so a
// sample is never labelled by guesswork.
int runPanelHarvest(const std::string& framesDir, const std::string& labelsCsv,
                    const std::string& outDir) {
    std::ifstream in(labelsCsv);
    if (!in.is_open()) return 1;
    std::string line;
    std::getline(in, line);   // header
    struct Label { std::string file, mass, res, inst; int head, body; bool ok; };
    std::vector<Label> labels;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) f.push_back(cell);
        if (f.size() < 10) continue;
        labels.push_back({f[0], f[2], f[3], f[5], std::atoi(f[8].c_str()), std::atoi(f[9].c_str()),
                          f[7] == "1"});
    }

    std::map<char, std::vector<cv::Mat>> samples;
    int rowsTried = 0, rowsMatched = 0, frames = 0;
    for (const Label& l : labels) {
        if (!l.ok) continue;
        const cv::Mat frame = cv::imread(framesDir + "/" + l.file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        SCMiner::ScanPanel panel;
        for (const SCMiner::ScanPanel& c : SCMiner::scanPanelCandidates(frame, 20)) {
            if (c.found && std::abs(c.headRule - l.head) <= 2 && std::abs(c.bodyRule - l.body) <= 2) {
                panel = c;
                break;
            }
        }
        if (!panel.found) continue;
        frames++;
        const std::vector<cv::Rect> rows = SCMiner::panelValueRows(frame, panel);
        if (rows.size() < 4) continue;
        const SCMiner::PanelInk ink = SCMiner::panelInk(frame, panel.box);
        const std::string expected[3] = {l.mass, l.res + "%", l.inst};
        for (int k = 0; k < 3; k++) {
            rowsTried++;
            const std::vector<SCMiner::FaceGlyph> glyphs = SCMiner::faceGlyphs(ink, rows[k + 1]);
            const std::string& want = expected[k];
            if (glyphs.size() != want.size()) continue;
            bool fits = true;
            for (size_t i = 0; i < want.size(); i++) {
                if ((want[i] == '.') != glyphs[i].stop) fits = false;
            }
            if (!fits) continue;
            rowsMatched++;
            for (size_t i = 0; i < want.size(); i++) {
                if (!glyphs[i].stop) samples[want[i]].push_back(glyphs[i].shape.clone());
            }
        }
    }
    std::cout << frames << " frames, " << rowsMatched << " of " << rowsTried
              << " rows matched their figure" << std::endl;

    // A mean per class, and how the samples fare against the means
    std::map<char, cv::Mat> means;
    for (auto& entry : samples) {
        cv::Mat sum = cv::Mat::zeros(SCMiner::FACE_H, SCMiner::FACE_W, CV_32F);
        for (const cv::Mat& m : entry.second) sum += m;
        sum /= cv::norm(sum);
        means[entry.first] = sum;
    }
    int right = 0, total = 0;
    std::map<std::string, int> confusions;
    for (auto& entry : samples) {
        for (const cv::Mat& m : entry.second) {
            char best = '?';
            double bestScore = -2;
            for (auto& mean : means) {
                const double score = m.dot(mean.second);
                if (score > bestScore) { bestScore = score; best = mean.first; }
            }
            total++;
            if (best == entry.first) right++;
            else confusions[std::string(1, entry.first) + "->" + best]++;
        }
    }
    for (auto& entry : samples) std::cout << "'" << entry.first << "' " << entry.second.size() << "  ";
    std::cout << std::endl << "against the class means: " << right << " of " << total << std::endl;
    for (auto& c : confusions) std::cout << "  " << c.first << " x" << c.second << std::endl;

    // Atlas: each class mean eight times its size
    std::vector<cv::Mat> tiles;
    for (auto& mean : means) {
        cv::Mat shown;
        cv::normalize(mean.second, shown, 0, 255, cv::NORM_MINMAX);
        shown.convertTo(shown, CV_8U);
        cv::resize(shown, shown, cv::Size(), 8, 8, cv::INTER_NEAREST);
        cv::copyMakeBorder(shown, shown, 4, 4, 4, 4, cv::BORDER_CONSTANT, cv::Scalar(80));
        tiles.push_back(shown);
    }
    if (!tiles.empty()) {
        cv::Mat atlas;
        cv::hconcat(tiles, atlas);
        cv::imwrite(outDir + "/face_atlas.png", atlas);
    }

    // The means as a header, in the order of the classes
    std::ofstream h(outDir + "/PanelFace.h", std::ios::trunc);
    h << "// Generated by --panelharvest from a recording whose figures were read by eye.\n";
    h << "#pragma once\n\nnamespace SCMiner {\n\n";
    h << "struct PanelFaceTemplate {\n    char glyph;\n    float shape[" << SCMiner::FACE_H * SCMiner::FACE_W << "];\n};\n\n";
    h << "inline const PanelFaceTemplate PANEL_FACE[] = {\n";
    for (auto& mean : means) {
        h << "    {'" << mean.first << "', {";
        for (int i = 0; i < SCMiner::FACE_H * SCMiner::FACE_W; i++) {
            char num[24];
            std::snprintf(num, sizeof(num), "%.4ff", mean.second.at<float>(i / SCMiner::FACE_W, i % SCMiner::FACE_W));
            h << (i ? "," : "") << num;
        }
        h << "}},\n";
    }
    h << "};\n\ninline constexpr int PANEL_FACE_COUNT = " << means.size() << ";\n\n}  // namespace SCMiner\n";
    std::cout << "wrote " << outDir << "/PanelFace.h and face_atlas.png" << std::endl;
    return 0;
}

// --faceharvest <frames> <labels.csv> <out>: the face reader's own glyphs,
// labelled from known figures. A word is matched to a figure by how many
// glyphs it has and where its full stop is - never by what the reader made of
// it, so frames the reader gets wrong teach it too. Shapes are clustered into
// a few per glyph and written as the table the reader uses.
int runFaceHarvest2(const std::string& framesDir, const std::string& labelsCsv, const std::string& outDir) {
    std::ifstream in(labelsCsv);
    if (!in.is_open()) return 1;
    std::string line;
    std::getline(in, line);
    struct Label { std::string file, mass, res, inst; };
    std::vector<Label> labels;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) f.push_back(cell);
        if (f.size() >= 6) labels.push_back({f[0], f[2], f[3] + "%", f[5]});
    }

    // does a word fit a figure: same glyph count, stops where the figure has them
    auto fits = [](const SCMiner::FaceTokenInfo& t, const std::string& want) {
        if (t.text.size() != want.size()) return false;
        for (size_t i = 0; i < want.size(); i++) {
            if ((want[i] == '.') != (t.text[i] == '.')) return false;
        }
        return true;
    };

    std::map<char, std::vector<cv::Mat>> samples;
    std::map<char, std::vector<std::string>> sampleFrame;
    int frames = 0, matched = 0;
    for (const Label& l : labels) {
        const cv::Mat frame = cv::imread(framesDir + "/" + l.file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        frames++;
        bool done = false;
        for (const cv::Rect& region : SCMiner::figureRegions(frame)) {
            const std::vector<SCMiner::FaceLineInfo> lines = SCMiner::faceLinesDetailed(frame, region);
            // (line, token) of each figure
            auto find = [&](size_t from, size_t to, const std::string& want, size_t& li, size_t& ti) {
                for (size_t a = from; a < lines.size() && a <= to; a++) {
                    const auto& toks = lines[a].tokens;
                    for (size_t b = 1; b < toks.size(); b++) {
                        if (toks[b - 1].text.size() >= 3 && fits(toks[b], want)) {
                            li = a;
                            ti = b;
                            return true;
                        }
                    }
                }
                return false;
            };
            for (size_t i = 0; i < lines.size() && !done; i++) {
                size_t mi = 0, mt = 0, ri = 0, rt = 0, ii = 0, it = 0;
                if (!find(i, i, l.mass, mi, mt)) continue;
                if (!find(mi + 1, mi + 3, l.res, ri, rt)) continue;
                if (!find(ri + 1, ri + 3, l.inst, ii, it)) continue;
                const auto& m = lines[mi].tokens[mt];
                const auto& r = lines[ri].tokens[rt];
                const auto& n = lines[ii].tokens[it];
                const int glyph = (std::max)(4, m.box.height * 3 / 4);
                const int spread = (std::max)({m.box.x, r.box.x, n.box.x}) - (std::min)({m.box.x, r.box.x, n.box.x});
                if (spread > glyph * 2) continue;
                for (const auto* pair : {&m, &r, &n}) {
                    const std::string& want = pair == &m ? l.mass : pair == &r ? l.res : l.inst;
                    for (size_t g = 0; g < want.size(); g++) {
                        if (want[g] == '.' || pair->shapes[g].empty()) continue;
                        samples[want[g]].push_back(pair->shapes[g].clone());
                        sampleFrame[want[g]].push_back(l.file);
                    }
                }
                matched++;
                done = true;
            }
            if (done) break;
        }
    }
    std::cout << frames << " frames, figures matched in " << matched << std::endl;

    // Hold out every fifth frame to see how the table does on shapes it was
    // not made from
    auto heldOut = [](const std::string& file) {
        return (std::atoi(file.substr(3, 4).c_str()) % 5) == 0;
    };
    std::map<char, std::vector<cv::Mat>> centres;
    for (auto& entry : samples) {
        std::vector<cv::Mat> train;
        for (size_t i = 0; i < entry.second.size(); i++) {
            if (!heldOut(sampleFrame[entry.first][i])) train.push_back(entry.second[i]);
        }
        if (train.empty()) continue;
        const int k = (std::max)(1, (std::min)(8, (int)train.size() / 12));
        cv::Mat data((int)train.size(), SCMiner::FACE_W * SCMiner::FACE_H, CV_32F);
        for (size_t i = 0; i < train.size(); i++) train[i].reshape(1, 1).copyTo(data.row((int)i));
        cv::Mat labelsK, c;
        cv::kmeans(data, k, labelsK, cv::TermCriteria(cv::TermCriteria::EPS + cv::TermCriteria::COUNT, 50, 1e-4),
                   5, cv::KMEANS_PP_CENTERS, c);
        for (int j = 0; j < c.rows; j++) {
            cv::Mat centre = c.row(j).reshape(1, SCMiner::FACE_H).clone();
            centre -= cv::mean(centre)[0];
            const double len = cv::norm(centre);
            if (len > 1e-6) centres[entry.first].push_back(centre / len);
        }
    }

    // How the held-out shapes fare, at a few confidence levels
    struct Result { char truth; double score, margin; char read; };
    std::vector<Result> results;
    for (auto& entry : samples) {
        for (size_t i = 0; i < entry.second.size(); i++) {
            if (!heldOut(sampleFrame[entry.first][i])) continue;
            std::map<char, double> bestOf;
            for (auto& cls : centres) {
                for (const cv::Mat& c : cls.second) {
                    const double sc = entry.second[i].dot(c);
                    auto f = bestOf.find(cls.first);
                    if (f == bestOf.end() || sc > f->second) bestOf[cls.first] = sc;
                }
            }
            char best = '?';
            double b1 = -2, b2 = -2;
            for (auto& e : bestOf) {
                if (e.second > b1) { b2 = b1; b1 = e.second; best = e.first; }
                else if (e.second > b2) b2 = e.second;
            }
            results.push_back({entry.first, b1, b1 - b2, best});
        }
    }
    for (double minScore : {0.60, 0.65, 0.70, 0.75}) {
        for (double minMargin : {0.00, 0.02, 0.04, 0.06, 0.10}) {
            int accepted = 0, right = 0;
            for (const Result& r : results) {
                if (r.score >= minScore && r.margin >= minMargin) {
                    accepted++;
                    if (r.read == r.truth) right++;
                }
            }
            std::cout << "score>=" << minScore << " margin>=" << minMargin << ": accepted " << accepted
                      << " of " << results.size() << ", wrong " << (accepted - right) << std::endl;
        }
    }
    for (auto& entry : samples) std::cout << "'" << entry.first << "' " << entry.second.size() << "  ";
    std::cout << std::endl;

    std::ofstream h(outDir + "/PanelFace.h", std::ios::trunc);
    h << "// Generated by --faceharvest from a recording whose figures were read by eye:\n";
    h << "// several shapes per glyph, clustered from the face reader's own cuts.\n";
    h << "#pragma once\n\nnamespace SCMiner {\n\n";
    h << "struct PanelFaceTemplate {\n    char glyph;\n    float shape[" << SCMiner::FACE_H * SCMiner::FACE_W << "];\n};\n\n";
    h << "inline const PanelFaceTemplate PANEL_FACE[] = {\n";
    int count = 0;
    for (auto& cls : centres) {
        for (const cv::Mat& c : cls.second) {
            h << "    {'" << cls.first << "', {";
            for (int i = 0; i < SCMiner::FACE_H * SCMiner::FACE_W; i++) {
                char num[24];
                std::snprintf(num, sizeof(num), "%.4ff", c.at<float>(i / SCMiner::FACE_W, i % SCMiner::FACE_W));
                h << (i ? "," : "") << num;
            }
            h << "}},\n";
            count++;
        }
    }
    h << "};\n\ninline constexpr int PANEL_FACE_COUNT = " << count << ";\n\n}  // namespace SCMiner\n";
    std::cout << "wrote " << count << " shapes to " << outDir << "/PanelFace.h" << std::endl;
    return 0;
}

// --shapeharvest <frames> <labels.csv> <out>: the panel as it looks, averaged
// over every frame the face reader got right - the labels, the numerals in
// grey rather than ink, and where everything sits relative to the labels.
int runShapeHarvest(const std::string& framesDir, const std::string& labelsCsv, const std::string& outDir) {
    std::ifstream in(labelsCsv);
    if (!in.is_open()) return 1;
    std::string line;
    std::getline(in, line);
    struct Label { std::string file, want[3]; };
    std::vector<Label> labels;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) f.push_back(cell);
        if (f.size() >= 6) labels.push_back({f[0], {f[2], f[3] + "%", f[5]}});
    }
    struct Row {
        cv::Rect label, value;
        std::vector<cv::Rect> glyphs;
        std::string text;
    };
    struct Sample {
        std::string file;
        Row rows[3];
    };
    std::vector<Sample> samples;
    for (const Label& l : labels) {
        const cv::Mat frame = cv::imread(framesDir + "/" + l.file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        for (const cv::Rect& region : SCMiner::figureRegions(frame)) {
            SCMiner::ScanPanel probe;
            if (!SCMiner::readFiguresIn(frame, region, probe)) continue;
            if (std::fabs(probe.stats.mass - std::stof(l.want[0])) > 0.5f) continue;
            if (std::fabs(probe.stats.resistance - std::stof(l.want[1])) > 0.5f) continue;
            if (std::fabs(probe.stats.instability - std::stof(l.want[2])) > 0.006f) continue;
            Sample sample;
            sample.file = l.file;
            bool ok[3] = {false, false, false};
            for (const auto& fl : SCMiner::faceLinesDetailed(frame, region)) {
                for (size_t k = 1; k < fl.tokens.size(); k++) {
                    for (int r = 0; r < 3; r++) {
                        if (ok[r] || fl.tokens[k].text != l.want[r]) continue;
                        for (size_t j = k; j-- > 0;) {
                            if (fl.tokens[j].text.size() < 3) continue;
                            sample.rows[r] = {fl.tokens[j].box, fl.tokens[k].box, fl.tokens[k].boxes, fl.tokens[k].text};
                            ok[r] = true;
                            break;
                        }
                    }
                }
            }
            if (ok[0] && ok[1] && ok[2] && sample.rows[0].value.y < sample.rows[1].value.y &&
                sample.rows[1].value.y < sample.rows[2].value.y) {
                samples.push_back(sample);
            }
            break;
        }
    }
    std::cout << samples.size() << " frames read right" << std::endl;
    if (samples.empty()) return 1;

    auto median = [](std::vector<int> v) {
        if (v.empty()) return 0;
        std::sort(v.begin(), v.end());
        return v[v.size() / 2];
    };
    std::vector<int> digitH, advance, labelH[3], labelW[3], valueDx[3], baseDy[3], labelTopDy[3];
    for (const Sample& sm : samples) {
        for (int r = 0; r < 3; r++) {
            const Row& row = sm.rows[r];
            for (size_t g = 0; g < row.text.size(); g++) {
                const bool digit = row.text[g] >= '0' && row.text[g] <= '9';
                if (digit) digitH.push_back(row.glyphs[g].height);
                if (g > 0 && digit && row.text[g - 1] >= '0' && row.text[g - 1] <= '9') {
                    advance.push_back((row.glyphs[g].x + row.glyphs[g].width / 2) -
                                      (row.glyphs[g - 1].x + row.glyphs[g - 1].width / 2));
                }
            }
            labelH[r].push_back(row.label.height);
            labelW[r].push_back(row.label.width);
            valueDx[r].push_back(row.value.x - sm.rows[0].label.x);
            baseDy[r].push_back((row.value.y + row.value.height) - (sm.rows[0].label.y + sm.rows[0].label.height));
            labelTopDy[r].push_back(row.label.y - sm.rows[0].label.y);
        }
    }
    std::vector<int> digitW, stopGap, stopW, stopH, stopBase, pctDx, pctW, pctH, firstDx, pctBase;
    for (const Sample& sm : samples) {
        for (int r = 0; r < 3; r++) {
            const Row& row = sm.rows[r];
            const int base = row.value.y + row.value.height;
            for (size_t g = 0; g < row.text.size(); g++) {
                const char c = row.text[g];
                const cv::Rect& b = row.glyphs[g];
                auto centre = [&](size_t k) { return row.glyphs[k].x + row.glyphs[k].width / 2; };
                if (c >= '0' && c <= '9') digitW.push_back(b.width);
                if (g == 0) firstDx.push_back(centre(0) - row.value.x);
                if (c == '.' && g > 0 && g + 1 < row.text.size()) {
                    stopGap.push_back(centre(g + 1) - centre(g - 1));
                    stopW.push_back(b.width);
                    stopH.push_back(b.height);
                    stopBase.push_back(b.y + b.height - base);
                }
                if (c == '%' && g > 0) {
                    pctDx.push_back(centre(g) - centre(g - 1));
                    pctW.push_back(b.width);
                    pctH.push_back(b.height);
                    pctBase.push_back(b.y + b.height - base);
                }
            }
        }
    }
    const int Hd = median(digitH);
    std::ofstream geo(outDir + "/geometry.txt", std::ios::trunc);
    auto put = [&](const std::string& name, int v) {
        std::cout << name << " " << v << std::endl;
        geo << name << " " << v << std::endl;
    };
    put("samples", (int)samples.size());
    put("digit_height", Hd);
    put("digit_advance", median(advance));
    put("digit_w", median(digitW));
    put("first_centre_dx", median(firstDx));
    put("stop_gap", median(stopGap));
    put("stop_w", median(stopW));
    put("stop_h", median(stopH));
    put("stop_base", median(stopBase));
    put("pct_dx", median(pctDx));
    put("pct_w", median(pctW));
    put("pct_h", median(pctH));
    put("pct_base", median(pctBase));
    for (int r = 0; r < 3; r++) {
        const std::string n = std::to_string(r);
        put("label_w_" + n, median(labelW[r]));
        put("label_h_" + n, median(labelH[r]));
        put("label_top_dy_" + n, median(labelTopDy[r]));
        put("value_dx_" + n, median(valueDx[r]));
        put("value_base_dy_" + n, median(baseDy[r]));
    }

    // Glyphs: grey, from the darkest channel, centred on the glyph and sat on
    // its row's line
    auto darkest = [](const cv::Mat& bgr) {
        std::vector<cv::Mat> planes;
        cv::split(bgr, planes);
        return cv::Mat(cv::min(cv::min(planes[0], planes[1]), planes[2]));
    };
    std::map<char, cv::Mat> sums;
    std::map<char, int> counts;
    std::map<int, cv::Mat> labelSums;
    std::map<int, int> labelCounts;
    cv::Mat panelSum;
    int panelCount = 0;
    const int lw[3] = {median(labelW[0]), median(labelW[1]), median(labelW[2])};
    const int lh[3] = {median(labelH[0]), median(labelH[1]), median(labelH[2])};
    const int panelW = median(valueDx[2]) + Hd * 8, panelH = median(baseDy[2]) + Hd * 5;
    for (const Sample& sm : samples) {
        const cv::Mat frame = cv::imread(framesDir + "/" + sm.file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        cv::Mat grey;
        darkest(frame).convertTo(grey, CV_32F);
        const cv::Rect bounds(0, 0, grey.cols, grey.rows);
        for (int r = 0; r < 3; r++) {
            const Row& row = sm.rows[r];
            const int base = row.value.y + row.value.height;
            for (size_t g = 0; g < row.text.size(); g++) {
                const char c = row.text[g];
                const cv::Rect& b = row.glyphs[g];
                if (c != '.' && std::abs(b.height - Hd) > 1) continue;
                const int w = c == '%' ? Hd + Hd / 2 + 4 : c == '.' ? Hd / 2 + 4 : Hd + 4;
                const int cx = b.x + b.width / 2;
                const cv::Rect patch(cx - w / 2, base - Hd - 2, w, Hd + 4);
                if ((patch & bounds) != patch) continue;
                if (sums[c].empty()) sums[c] = cv::Mat::zeros(patch.size(), CV_32F);
                sums[c] += grey(patch);
                counts[c]++;
            }
            if (std::abs(row.label.width - lw[r]) <= 1 && std::abs(row.label.height - lh[r]) <= 1) {
                const cv::Rect patch(row.label.x - 3, row.label.y - 3, lw[r] + 6, lh[r] + 6);
                if ((patch & bounds) == patch) {
                    if (labelSums[r].empty()) labelSums[r] = cv::Mat::zeros(patch.size(), CV_32F);
                    labelSums[r] += grey(patch);
                    labelCounts[r]++;
                }
            }
        }
        const cv::Rect whole(sm.rows[0].label.x - 10, sm.rows[0].label.y - Hd * 3, panelW, panelH);
        if ((whole & bounds) == whole) {
            if (panelSum.empty()) panelSum = cv::Mat::zeros(whole.size(), CV_32F);
            panelSum += grey(whole);
            panelCount++;
        }
    }
    auto write = [&](const std::string& name, const cv::Mat& sum, int count) {
        cv::Mat mean = sum / (std::max)(1, count), shown;
        cv::normalize(mean, shown, 0, 255, cv::NORM_MINMAX);
        shown.convertTo(shown, CV_8U);
        cv::imwrite(outDir + "/" + name + ".png", shown);
        cv::Mat big;
        cv::resize(shown, big, cv::Size(), 8, 8, cv::INTER_NEAREST);
        cv::imwrite(outDir + "/" + name + "_x8.png", big);
        cv::FileStorage fs(outDir + "/" + name + ".yml", cv::FileStorage::WRITE);
        fs << "mean" << mean << "count" << count;
    };
    for (auto& e : sums) {
        const std::string name = e.first == '%' ? "pct" : e.first == '.' ? "stop" : std::string("d") + e.first;
        write(name, e.second, counts[e.first]);
        std::cout << "'" << e.first << "' " << counts[e.first] << "  ";
    }
    std::cout << std::endl;
    for (auto& e : labelSums) {
        write("label" + std::to_string(e.first), e.second, labelCounts[e.first]);
        std::cout << "label " << e.first << ": " << labelCounts[e.first] << std::endl;
    }
    if (panelCount) write("panel", panelSum, panelCount);
    std::cout << "panel " << panelCount << std::endl;
    return 0;
}

// --digittrain <frames> <labels.csv> <out dir>: numerals cut where the shape
// reader placed them, named from the figures read by eye, and a linear
// classifier fitted to them - checked by fitting to one recording and
// reading the other, both ways round, before the one fitted to both is
// written out as PanelDigits.h.
int runDigitTrain(const std::string& framesDir, const std::string& labelsCsv, const std::string& outDir) {
    std::ifstream in(labelsCsv);
    if (!in.is_open()) return 1;
    std::string line;
    std::getline(in, line);
    struct Sample {
        cv::Mat features;    // 1 x D, CV_32F, normalised, with a bias
        int digit;
        int part;            // 0 first recording, 1 second
        bool centre;         // the unmoved cut
        std::string file;
    };
    std::vector<Sample> samples;
    const int W = SCMiner::PANEL_SHAPES[1].width, H = SCMiner::PANEL_SHAPES[1].height, D = W * H + 1;
    auto featuresOf = [&](const cv::Mat& patch) {
        cv::Mat f;
        patch.convertTo(f, CV_32F);
        f = f.reshape(1, 1).clone();
        f -= cv::mean(f)[0];
        const double n = cv::norm(f);
        if (n > 1e-6) f /= n;
        cv::Mat out(1, D, CV_32F);
        f.copyTo(out.colRange(0, D - 1));
        out.at<float>(0, D - 1) = 1.0f;
        return out;
    };
    int frames = 0, rowsUsed = 0, rowsSkipped = 0;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) f.push_back(cell);
        if (f.size() < 6) continue;
        const std::string want[3] = {f[2], f[3] + "%", f[5]};
        const cv::Mat frame = cv::imread(framesDir + "/" + f[0], cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        std::string texts[3];
        std::vector<std::vector<cv::Mat>> patches[3];
        if (!SCMiner::shapeSamplesOf(frame, texts, patches, 1)) continue;
        frames++;
        for (int r = 0; r < 3; r++) {
            const std::string& t = texts[r];
            bool same = t.size() == want[r].size() && t.find('?') == std::string::npos;
            for (size_t i = 0; same && i < t.size(); i++) {
                const bool a = t[i] == '.' || t[i] == '%', b = want[r][i] == '.' || want[r][i] == '%';
                if (a != b || (a && t[i] != want[r][i])) same = false;
            }
            if (!same) {
                rowsSkipped++;
                continue;
            }
            rowsUsed++;
            size_t g = 0;
            for (size_t i = 0; i < t.size(); i++) {
                if (t[i] == '.') continue;
                if (g >= patches[r].size()) break;
                const std::vector<cv::Mat>& around = patches[r][g++];
                if (want[r][i] < '0' || want[r][i] > '9') continue;
                for (size_t k = 0; k < around.size(); k++) {
                    samples.push_back({featuresOf(around[k]), want[r][i] - '0', f[0][1] == '1' ? 0 : 1,
                                       k == around.size() / 2, f[0]});
                }
            }
        }
    }
    std::cout << frames << " frames, rows used " << rowsUsed << ", skipped " << rowsSkipped << ", cuts "
              << samples.size() << std::endl;
    {
        std::ofstream dump(outDir + "/digits.bin", std::ios::binary | std::ios::trunc);
        const int count = (int)samples.size();
        dump.write((const char*)&count, sizeof(count));
        dump.write((const char*)&D, sizeof(D));
        for (const Sample& sm : samples) {
            dump.write((const char*)sm.features.ptr<float>(0), sizeof(float) * D);
            const int meta[3] = {sm.digit, sm.part, sm.centre ? 1 : 0};
            dump.write((const char*)meta, sizeof(meta));
            const int frameNo = std::atoi(sm.file.substr(3, 4).c_str());
            dump.write((const char*)&frameNo, sizeof(frameNo));
        }
    }

    auto fit = [&](int part, double lambda) {
        int n = 0;
        for (const Sample& sm : samples) n += (part < 0 || sm.part == part) ? 1 : 0;
        cv::Mat X(n, D, CV_32F), Y = cv::Mat::zeros(n, 10, CV_32F);
        int i = 0;
        for (const Sample& sm : samples) {
            if (part >= 0 && sm.part != part) continue;
            sm.features.copyTo(X.row(i));
            Y.at<float>(i, sm.digit) = 1.0f;
            i++;
        }
        cv::Mat A = X.t() * X, B = X.t() * Y, Wt;
        A += cv::Mat::eye(D, D, CV_32F) * lambda;
        cv::solve(A, B, Wt, cv::DECOMP_CHOLESKY);
        return cv::Mat(Wt.t());     // 10 x D
    };
    auto test = [&](const cv::Mat& model, int part, const std::string& name) {
        std::map<int, int> wrongAt, acceptedAt;
        const double leads[] = {0.0, 0.1, 0.2, 0.3, 0.4};
        int total = 0;
        std::map<std::string, int> confusions;
        for (const Sample& sm : samples) {
            if (sm.part != part || !sm.centre) continue;
            total++;
            const cv::Mat scores = model * sm.features.t();
            int best = 0, second = -1;
            for (int c = 1; c < 10; c++) {
                if (scores.at<float>(c) > scores.at<float>(best)) {
                    second = best;
                    best = c;
                } else if (second < 0 || scores.at<float>(c) > scores.at<float>(second)) {
                    second = c;
                }
            }
            const double lead = scores.at<float>(best) - scores.at<float>(second);
            for (int k = 0; k < 5; k++) {
                if (lead < leads[k]) continue;
                acceptedAt[k]++;
                if (best != sm.digit) wrongAt[k]++;
            }
            if (best != sm.digit) confusions[std::to_string(sm.digit) + "->" + std::to_string(best)]++;
        }
        std::cout << name << ": " << total << " numerals";
        for (int k = 0; k < 5; k++) {
            std::cout << "  lead>=" << leads[k] << " took " << acceptedAt[k] << " wrong " << wrongAt[k];
        }
        std::cout << std::endl << "   ";
        for (const auto& c : confusions) std::cout << " " << c.first << " x" << c.second;
        std::cout << std::endl;
    };
    // the shapes themselves, as they read now, for comparison
    {
        std::vector<cv::Mat> templ;
        for (int k = 1; k <= 10; k++) {
            cv::Mat t = cv::Mat(SCMiner::PANEL_SHAPES[k].height, SCMiner::PANEL_SHAPES[k].width, CV_32F,
                                const_cast<float*>(SCMiner::PANEL_SHAPES[k].grey)).clone();
            templ.push_back(featuresOf(t));
        }
        cv::Mat model(10, D, CV_32F);
        for (int k = 0; k < 10; k++) {
            templ[k].copyTo(model.row(k));
            model.at<float>(k, D - 1) = 0.0f;
        }
        test(model, 0, "shapes on the first");
        test(model, 1, "shapes on the second");
    }
    for (double lambda : {0.3, 3.0, 30.0}) {
        test(fit(0, lambda), 1, "fit first, read second, lambda " + std::to_string(lambda));
        test(fit(1, lambda), 0, "fit second, read first, lambda " + std::to_string(lambda));
    }
    const cv::Mat all = fit(-1, 3.0);
    std::ofstream h(outDir + "/PanelDigits.h", std::ios::trunc);
    h << "// Generated by --digittrain: a linear classifier for the panel's numerals,\n";
    h << "// fitted to grey cuts of them (normalised, then a bias) named from figures\n";
    h << "// read by eye. One row of weights per numeral, 0 to 9.\n";
    h << "#pragma once\n\nnamespace SCMiner {\n\n";
    h << "inline constexpr int PANEL_DIGIT_FEATURES = " << D << ";\n\n";
    h << "inline const float PANEL_DIGIT_WEIGHTS[10][" << D << "] = {\n";
    for (int c = 0; c < 10; c++) {
        h << "    {";
        for (int d = 0; d < D; d++) {
            char num[24];
            std::snprintf(num, sizeof(num), "%.5ff", all.at<float>(c, d));
            h << (d ? "," : "") << num;
        }
        h << "},\n";
    }
    h << "};\n\n}  // namespace SCMiner\n";
    std::cout << "wrote " << outDir << "/PanelDigits.h" << std::endl;
    return 0;
}

// --truthcheck <frames> <labels.csv>: every rock's figures read once more,
// from glyphs averaged over all of its frames - a check on labels read by
// eye (such as 40.83 typed for 40.03).
int runTruthCheck(const std::string& framesDir, const std::string& labelsCsv) {
    std::ifstream in(labelsCsv);
    if (!in.is_open()) return 1;
    std::string line;
    std::getline(in, line);
    struct Rock {
        std::string want[3];
        std::vector<cv::Mat> sums[3];
        int counts[3] = {0, 0, 0};
    };
    std::map<std::string, Rock> rocks;
    std::vector<std::string> order;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) f.push_back(cell);
        if (f.size() < 6) continue;
        if (!rocks.count(f[1])) order.push_back(f[1]);
        Rock& rock = rocks[f[1]];
        rock.want[0] = f[2];
        rock.want[1] = f[3] + "%";
        rock.want[2] = f[5];
        const cv::Mat frame = cv::imread(framesDir + "/" + f[0], cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        std::string texts[3];
        std::vector<std::vector<cv::Mat>> patches[3];
        if (!SCMiner::shapeSamplesOf(frame, texts, patches, 0)) continue;
        for (int r = 0; r < 3; r++) {
            size_t glyphs = 0;
            for (char c : rock.want[r]) glyphs += c == '.' ? 0 : 1;
            if (patches[r].size() != glyphs) continue;
            if (rock.sums[r].empty()) rock.sums[r].assign(glyphs, cv::Mat());
            for (size_t g = 0; g < glyphs; g++) {
                cv::Mat p;
                patches[r][g][0].convertTo(p, CV_32F);
                p -= cv::mean(p)[0];
                p /= (std::max)(1e-6, cv::norm(p));
                if (rock.sums[r][g].empty()) rock.sums[r][g] = cv::Mat::zeros(p.size(), CV_32F);
                if (rock.sums[r][g].size() == p.size()) rock.sums[r][g] += p;
            }
            rock.counts[r]++;
        }
    }
    std::vector<cv::Mat> refs;
    for (int k = 1; k <= 10; k++) {
        cv::Mat t = cv::Mat(SCMiner::PANEL_SHAPES[k].height, SCMiner::PANEL_SHAPES[k].width, CV_32F,
                            const_cast<float*>(SCMiner::PANEL_SHAPES[k].grey)).clone();
        t -= cv::mean(t)[0];
        t /= (std::max)(1e-6, cv::norm(t));
        refs.push_back(t);
    }
    for (const std::string& id : order) {
        Rock& rock = rocks[id];
        std::cout << id << std::endl;
        for (int r = 0; r < 3; r++) {
            std::cout << "   " << "mri"[r] << " truth " << rock.want[r] << " from " << rock.counts[r] << " frames:";
            size_t g = 0;
            for (char c : rock.want[r]) {
                if (c == '.') {
                    std::cout << " .";
                    continue;
                }
                if (g >= rock.sums[r].size() || rock.sums[r][g].empty()) {
                    std::cout << " -";
                    g++;
                    continue;
                }
                cv::Mat m = rock.sums[r][g++];
                m -= cv::mean(m)[0];
                m /= (std::max)(1e-6, cv::norm(m));
                int best = -1, second = -1;
                std::vector<double> sc(10);
                for (int k = 0; k < 10; k++) {
                    sc[k] = m.size() == refs[k].size() ? m.dot(refs[k]) : -1;
                    if (best < 0 || sc[k] > sc[best]) {
                        second = best;
                        best = k;
                    } else if (second < 0 || sc[k] > sc[second]) {
                        second = k;
                    }
                }
                if (c == '%') {
                    std::cout << " %";
                    continue;
                }
                std::cout << " " << best << (best == c - '0' ? "" : "!") << "(" << std::fixed << std::setprecision(3)
                          << sc[best] << " vs " << second << " " << sc[second] << ")";
            }
            std::cout << std::endl;
        }
    }
    return 0;
}

// --digiteval <digits.bin>: classifiers for the numerals, each fitted to one
// recording and tried on the other.
int runDigitEval(const std::string& bin, const std::string& outHeader) {
    std::ifstream in(bin, std::ios::binary);
    if (!in.is_open()) return 1;
    int count = 0, D = 0;
    in.read((char*)&count, sizeof(count));
    in.read((char*)&D, sizeof(D));
    struct Sample {
        cv::Mat f;          // 1 x (D-1), normalised
        int digit, part, frame;
        bool centre;
    };
    std::vector<Sample> all(count);
    for (Sample& sm : all) {
        cv::Mat row(1, D, CV_32F);
        in.read((char*)row.ptr<float>(0), sizeof(float) * D);
        int meta[3];
        in.read((char*)meta, sizeof(meta));
        in.read((char*)&sm.frame, sizeof(sm.frame));
        sm.f = row.colRange(0, D - 1).clone();
        sm.digit = meta[0];
        sm.part = meta[1];
        sm.centre = meta[2] != 0;
    }
    std::cout << all.size() << " cuts" << std::endl;

    // a classifier: exemplars with their numeral
    struct Model {
        cv::Mat exemplars;     // N x (D-1)
        std::vector<int> digits;
    };
    auto classify = [](const Model& m, const cv::Mat& f, double& lead) {
        const cv::Mat scores = m.exemplars * f.t();
        double best[10];
        for (double& b : best) b = -2;
        for (int i = 0; i < scores.rows; i++) {
            const double sc = scores.at<float>(i);
            if (sc > best[m.digits[i]]) best[m.digits[i]] = sc;
        }
        int top = 0, second = 1;
        if (best[1] > best[0]) std::swap(top, second);
        for (int c = 2; c < 10; c++) {
            if (best[c] > best[top]) {
                second = top;
                top = c;
            } else if (best[c] > best[second]) {
                second = c;
            }
        }
        lead = best[top] - best[second];
        return top;
    };
    auto evaluate = [&](const Model& m, int part, const std::string& name) {
        const double leads[] = {0.0, 0.005, 0.01, 0.02, 0.03, 0.05};
        int took[6] = {0}, wrong[6] = {0}, total = 0;
        std::map<std::string, int> conf;
        for (const Sample& sm : all) {
            if (sm.part != part || !sm.centre) continue;
            total++;
            double lead = 0;
            const int c = classify(m, sm.f, lead);
            for (int k = 0; k < 6; k++) {
                if (lead < leads[k]) continue;
                took[k]++;
                if (c != sm.digit) wrong[k]++;
            }
            if (c != sm.digit) conf[std::to_string(sm.digit) + ">" + std::to_string(c)]++;
        }
        std::cout << name << " (" << m.exemplars.rows << " exemplars) on " << total << ":";
        for (int k = 0; k < 6; k++) std::cout << "  " << leads[k] << ":" << took[k] << "/" << wrong[k];
        std::cout << std::endl << "      ";
        for (const auto& c : conf) std::cout << " " << c.first << "x" << c.second;
        std::cout << std::endl;
    };
    auto means = [&](int part, int perClass, bool jittered) {
        Model m;
        for (int d = 0; d < 10; d++) {
            std::vector<cv::Mat> rows;
            for (const Sample& sm : all) {
                if ((part >= 0 && sm.part != part) || sm.digit != d) continue;
                if (!jittered && !sm.centre) continue;
                rows.push_back(sm.f);
            }
            if (rows.empty()) continue;
            cv::Mat data;
            cv::vconcat(rows, data);
            const int k = (std::min)(perClass, data.rows);
            cv::Mat centres;
            if (k == 1) {
                cv::reduce(data, centres, 0, cv::REDUCE_AVG);
            } else {
                cv::Mat labels;
                cv::kmeans(data, k, labels, cv::TermCriteria(cv::TermCriteria::EPS + cv::TermCriteria::COUNT, 40, 1e-4),
                           3, cv::KMEANS_PP_CENTERS, centres);
            }
            for (int i = 0; i < centres.rows; i++) {
                cv::Mat c = centres.row(i).clone();
                c -= cv::mean(c)[0];
                c /= (std::max)(1e-6, cv::norm(c));
                m.exemplars.push_back(c);
                m.digits.push_back(d);
            }
        }
        return m;
    };
    if (outHeader.size() > 4 && outHeader.substr(outHeader.size() - 4) == ".bin") {
        // <name>.bin: two files, <name>.first.bin and <name>.second.bin, each
        // clustered from one recording only
        for (int part = 0; part < 2; part++) {
            cv::setRNGSeed(16092026);
            const Model m = means(part, 32, DEV_ENV("SCMINER_CENTRED") == nullptr);
            const std::string path = outHeader.substr(0, outHeader.size() - 4) + (part == 0 ? ".first.bin" : ".second.bin");
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            const int count = m.exemplars.rows;
            out.write((const char*)&count, sizeof(count));
            for (int i = 0; i < count; i++) {
                const int digit = m.digits[i];
                out.write((const char*)&digit, sizeof(digit));
                out.write((const char*)m.exemplars.ptr<float>(i), sizeof(float) * (D - 1));
            }
            std::cout << "wrote " << count << " shapes to " << path << std::endl;
        }
        return 0;
    }
    if (!outHeader.empty()) {
        cv::setRNGSeed(16092026);
        const Model m = means(-1, 32, true);
        std::ofstream h(outHeader, std::ios::trunc);
        h << "// Generated by --digiteval: the panel's numerals as grey shapes, 32 of each," << std::endl;
        h << "// clustered from cuts (to a fraction of a pixel, and half a pixel either" << std::endl;
        h << "// way) of two recordings, named from figures read by eye and checked" << std::endl;
        h << "// against the glyphs averaged over every frame of a rock. Normalised; the" << std::endl;
        h << "// nearest one names the numeral." << std::endl;
        h << "#pragma once" << std::endl << std::endl << "namespace SCMiner {" << std::endl << std::endl;
        h << "struct PanelDigitShape {" << std::endl << "    int digit;" << std::endl << "    float grey["
          << (D - 1) << "];" << std::endl << "};" << std::endl << std::endl;
        h << "inline const PanelDigitShape PANEL_DIGITS[] = {" << std::endl;
        for (int i = 0; i < m.exemplars.rows; i++) {
            h << "    {" << m.digits[i] << ", {";
            for (int d = 0; d < D - 1; d++) {
                char num[24];
                std::snprintf(num, sizeof(num), "%.4ff", m.exemplars.at<float>(i, d));
                h << (d ? "," : "") << num;
            }
            h << "}}," << std::endl;
        }
        h << "};" << std::endl << std::endl << "inline constexpr int PANEL_DIGIT_COUNT = " << m.exemplars.rows << ";"
          << std::endl << std::endl << "}  // namespace SCMiner" << std::endl;
        std::cout << "wrote " << m.exemplars.rows << " shapes to " << outHeader << std::endl;
        return 0;
    }
    for (int k : {1, 4, 12, 32}) {
        for (bool jit : {false, true}) {
            const std::string tag = "k" + std::to_string(k) + (jit ? " jittered" : " centred");
            evaluate(means(0, k, jit), 1, "fit first, read second, " + tag);
            evaluate(means(1, k, jit), 0, "fit second, read first, " + tag);
        }
    }
    return 0;
}

// --turretharvest <truth.csv> <out dir>: the MOLE turret's numerals and where
// they stand, off frames whose figures the face reader read (file,mass,res,inst).
// The turret writes its figures in a font of its own, wider and rounder than
// the Prospector's. The face reader finds each glyph's box; the boxes against
// the label column the shape reader found give the places, and the glyphs cut
// out and averaged give the shapes - each in the ink its row is written in:
// the mass white, the resistance green, the instability red or white.
int runTurretHarvest(const std::string& truthCsv, const std::string& outDir, char wantGlyph = 'T', int wantInk = 4) {
    std::ifstream in(truthCsv);
    if (!in.is_open()) return 1;
    std::string line;
    std::getline(in, line);
    struct Truth {
        std::string file, text[3];
    };
    std::vector<Truth> truths;
    while (std::getline(in, line)) {
        std::vector<std::string> f;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) f.push_back(cell);
        if (f.size() >= 4) truths.push_back({f[0], {f[1], f[2] + "%", f[3]}});
    }
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    SCMiner::throttlePanelSearch(false);

    struct Glyph {
        char c;
        int row;             // 0 mass, 1 resistance, 2 instability, 3 COMP., 4 SCU, 5 the volume
        cv::Rect box;        // pixels
    };
    struct Sample {
        std::string file;
        cv::Point labels;
        double scale;
        std::vector<Glyph> glyphs;
    };
    std::vector<Sample> samples;
    int tried = 0, noLabels = 0;
    for (const Truth& t : truths) {
        const cv::Mat frame = cv::imread(t.file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        tried++;
        SCMiner::ScanPanel shape;
        bool turret = false;
        for (int look = 0; look < 4 && !turret; look++) {
            shape = SCMiner::ScanPanel();
            SCMiner::readPanelByShape(frame, shape);
            turret = shape.labels.x >= 0 && shape.ink == wantInk && shape.labelGlyph == wantGlyph;
        }
        if (!turret) {
            noLabels++;
            continue;
        }
        const double s = shape.labelScale;
        const cv::Rect region = cv::Rect((int)std::lround(shape.labels.x - 60 * s), (int)std::lround(shape.labels.y - 80 * s),
                                         (int)std::lround(330 * s), (int)std::lround(260 * s)) &
                                cv::Rect(0, 0, frame.cols, frame.rows);
        Sample sample{t.file, shape.labels, s, {}};
        bool found[5] = {false, false, false, false, false};
        for (const auto& fl : SCMiner::faceLinesDetailed(frame, region)) {
            for (const auto& tok : fl.tokens) {
                int row = -1;
                for (int r = 0; r < 3; r++) {
                    if (!found[r] && tok.text == t.text[r]) row = r;
                }
                if (row < 0 && !found[3] && (tok.text == "COMP." || tok.text == "COMP" || tok.text == "COMPOSITION")) row = 3;
                if (row < 0 && !found[4] && tok.text == "SCU") row = 4;
                if (row < 0) continue;
                if (row <= 2 && tok.boxes.size() != tok.text.size()) continue;
                if (row <= 2) {
                    for (size_t g = 0; g < tok.text.size(); g++) sample.glyphs.push_back({tok.text[g], row, tok.boxes[g]});
                } else {
                    sample.glyphs.push_back({row == 3 ? 'C' : 'U', row, tok.box});
                }
                found[row] = true;
            }
        }
        static const bool tokens = std::getenv("SCMINER_HARVEST_TOKENS") != nullptr;
        if (tokens && samples.size() < 3) {
            for (const auto& fl : SCMiner::faceLinesDetailed(frame, region)) {
                std::cout << "  line:";
                for (const auto& tok : fl.tokens) {
                    std::cout << " '" << tok.text << "'@" << tok.box.x << "," << tok.box.y << " " << tok.box.width << "x"
                              << tok.box.height;
                }
                std::cout << std::endl;
            }
        }
        // ...and the volume: on the first line under the instability with a
        // figure of two places - COMP.'s, which the face reader reads as
        // "???4?." - the figure's glyphs, one box each; "SCU" may run on in
        // the same word ("30.925??"), and is left off
        int instBottom = -1;
        for (const Glyph& g : sample.glyphs) {
            if (g.row == 2) instBottom = (std::max)(instBottom, g.box.y + g.box.height);
        }
        bool volumeFound = false;
        for (const auto& fl : SCMiner::faceLinesDetailed(frame, region)) {
            if (instBottom < 0 || volumeFound) break;
            for (const auto& tok : fl.tokens) {
                if (tok.box.y <= instBottom || tok.boxes.size() != tok.text.size()) continue;
                const std::string& t = tok.text;
                size_t whole = 0;
                while (whole < t.size() && t[whole] >= '0' && t[whole] <= '9') whole++;
                if (whole < 1 || whole > 3 || whole + 3 > t.size() || t[whole] != '.' || t[whole + 1] < '0' ||
                    t[whole + 1] > '9' || t[whole + 2] < '0' || t[whole + 2] > '9') {
                    continue;
                }
                for (size_t g = 0; g < whole + 3; g++) sample.glyphs.push_back({t[g], 5, tok.boxes[g]});
                volumeFound = true;
                break;
            }
        }
        if (found[0] && found[1] && found[2]) samples.push_back(sample);
    }
    std::cout << tried << " frames, " << noLabels << " without turret labels, " << samples.size()
              << " with all three figures found" << std::endl;
    if (samples.empty()) return 1;

    // the places, in label units from the labels' left edge and the MASS label's top
    auto median = [](std::vector<double> v) {
        if (v.empty()) return 0.0;
        std::sort(v.begin(), v.end());
        return v[v.size() / 2];
    };
    std::vector<double> digitH, digitW, advance, stopGap, pctDx, pctW, pctH, stopBase, firstCentre;
    std::vector<double> valueDx[3], bottom[3], compCx, compCy, compW, compH, scuCx, scuCy, scuW, scuH;
    std::vector<double> volLast, volBottom;
    for (const Sample& sm : samples) {
        const double s = sm.scale;
        auto ux = [&](double px) { return (px - sm.labels.x) / s; };
        auto uy = [&](double py) { return (py - sm.labels.y) / s; };
        for (int r = 0; r < 3; r++) {
            std::vector<const Glyph*> row;
            for (const Glyph& g : sm.glyphs) {
                if (g.row == r) row.push_back(&g);
            }
            if (row.empty()) continue;
            std::vector<double> bottoms;
            for (const Glyph* g : row) {
                if (g->c >= '0' && g->c <= '9') {
                    digitH.push_back(g->box.height / s);
                    digitW.push_back(g->box.width / s);
                    bottoms.push_back(uy(g->box.y + g->box.height));
                }
            }
            const double base = median(bottoms);
            bottom[r].push_back(base);
            valueDx[r].push_back(ux(row[0]->box.x));
            firstCentre.push_back(ux(row[0]->box.x + row[0]->box.width / 2.0) - ux(row[0]->box.x));
            auto centre = [&](size_t k) { return ux(row[k]->box.x + row[k]->box.width / 2.0); };
            for (size_t k = 1; k < row.size(); k++) {
                const char c = row[k]->c, p = row[k - 1]->c;
                if (c >= '0' && c <= '9' && p >= '0' && p <= '9') advance.push_back(centre(k) - centre(k - 1));
                if (c == '%') {
                    pctDx.push_back(centre(k) - centre(k - 1));
                    pctW.push_back(row[k]->box.width / s);
                    pctH.push_back(row[k]->box.height / s);
                }
                if (p == '.' && k >= 2) {
                    stopGap.push_back(centre(k) - centre(k - 2));
                    stopBase.push_back(uy(row[k - 1]->box.y + row[k - 1]->box.height) - base);
                }
            }
        }
        {
            const Glyph* last = nullptr;
            std::vector<double> bottoms;
            for (const Glyph& g : sm.glyphs) {
                if (g.row != 5 || g.c < '0' || g.c > '9') continue;
                last = &g;
                bottoms.push_back(uy(g.box.y + g.box.height));
            }
            if (last) {
                volLast.push_back(ux(last->box.x + last->box.width / 2.0));
                volBottom.push_back(median(bottoms));
            }
        }
        for (const Glyph& g : sm.glyphs) {
            if (g.row == 3) {
                compCx.push_back(ux(g.box.x + g.box.width / 2.0));
                compCy.push_back(uy(g.box.y + g.box.height / 2.0));
                compW.push_back(g.box.width / s);
                compH.push_back(g.box.height / s);
            }
            if (g.row == 4) {
                scuCx.push_back(ux(g.box.x + g.box.width / 2.0));
                scuCy.push_back(uy(g.box.y + g.box.height / 2.0));
                scuW.push_back(g.box.width / s);
                scuH.push_back(g.box.height / s);
            }
        }
    }
    std::ofstream geo(outDir + "/geometry.txt", std::ios::trunc);
    auto put = [&](const std::string& name, double v, size_t n) {
        std::cout << name << " " << v << "  (" << n << ")" << std::endl;
        geo << name << " " << v << "  (" << n << ")" << std::endl;
    };
    put("digit_height", median(digitH), digitH.size());
    put("digit_width", median(digitW), digitW.size());
    put("digit_advance", median(advance), advance.size());
    put("first_centre", median(firstCentre), firstCentre.size());
    put("stop_gap", median(stopGap), stopGap.size());
    put("stop_base", median(stopBase), stopBase.size());
    put("pct_dx", median(pctDx), pctDx.size());
    put("pct_width", median(pctW), pctW.size());
    put("pct_height", median(pctH), pctH.size());
    for (int r = 0; r < 3; r++) {
        put("value_dx_" + std::to_string(r), median(valueDx[r]), valueDx[r].size());
        put("bottom_" + std::to_string(r), median(bottom[r]), bottom[r].size());
    }
    put("comp_cx", median(compCx), compCx.size());
    put("comp_cy", median(compCy), compCy.size());
    put("comp_w", median(compW), compW.size());
    put("comp_h", median(compH), compH.size());
    put("scu_cx", median(scuCx), scuCx.size());
    put("scu_cy", median(scuCy), scuCy.size());
    put("scu_w", median(scuW), scuW.size());
    put("scu_h", median(scuH), scuH.size());
    put("volume_last_centre", median(volLast), volLast.size());
    put("volume_bottom", median(volBottom), volBottom.size());

    // the shapes: a cell about each glyph, cut at the label size, in its row's ink
    const double Hd = median(digitH), Wd = median(digitW);
    constexpr int ABOVE = 2, BELOW = 2;
    const int cellH = (int)std::lround(Hd) + ABOVE + BELOW;
    const int cellW = (int)std::lround(Wd) + 2;
    const int pctCellW = (int)std::lround(median(pctW)) + 2;
    auto inkOf = [](const cv::Mat& bgr, int which) {
        std::vector<cv::Mat> planes;
        cv::split(bgr, planes);
        cv::Mat out;
        if (which == 0) out = cv::min(cv::min(planes[0], planes[1]), planes[2]);
        else if (which == 1) out = cv::max(cv::max(planes[0], planes[1]), planes[2]);
        else if (which == 2) out = planes[1];
        else cv::subtract(planes[2], planes[0], out);
        cv::Mat f;
        out.convertTo(f, CV_32F);
        return f;
    };
    auto cut = [](const cv::Mat& grey, const cv::Point2d& at, double scale, int w, int h) {
        const cv::Matx23d map(scale, 0, at.x + 0.5 * scale - 0.5, 0, scale, at.y + 0.5 * scale - 0.5);
        cv::Mat out;
        cv::warpAffine(grey, out, map, cv::Size(w, h), cv::INTER_LINEAR | cv::WARP_INVERSE_MAP, cv::BORDER_REPLICATE);
        return out;
    };
    std::map<char, cv::Mat> sums;
    std::map<char, int> counts;
    for (const Sample& sm : samples) {
        const cv::Mat frame = cv::imread(sm.file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        const double s = sm.scale;
        const cv::Mat inks[4] = {inkOf(frame, 0), inkOf(frame, 2), inkOf(frame, 1), inkOf(frame, 4)};
        for (int r = 0; r < 3; r++) {
            std::vector<double> bottoms;
            for (const Glyph& g : sm.glyphs) {
                if (g.row == r && g.c >= '0' && g.c <= '9') bottoms.push_back(g.box.y + g.box.height);
            }
            const double base = median(bottoms);
            for (const Glyph& g : sm.glyphs) {
                if (g.row != r || g.c == '.') continue;
                const int w = g.c == '%' ? pctCellW : cellW;
                const double cx = g.box.x + g.box.width / 2.0;
                const cv::Point2d at(cx - w * s / 2.0, base - (Hd + ABOVE) * s);
                cv::Mat patch = cut(inks[r], at, s, w, cellH);
                cv::Scalar mean, dev;
                cv::meanStdDev(patch, mean, dev);
                if (dev[0] < 1e-3) continue;
                patch = (patch - mean[0]) / dev[0];
                if (sums[g.c].empty()) sums[g.c] = cv::Mat::zeros(patch.size(), CV_32F);
                sums[g.c] += patch;
                counts[g.c]++;
            }
        }
        // COMP. in the labels' orange, SCU in white: cut as a cell about the word
        for (const Glyph& g : sm.glyphs) {
            if (g.row < 3) continue;
            const int w = (int)std::lround(g.box.width / s) + 4, h = (int)std::lround(g.box.height / s) + 4;
            const cv::Point2d at(g.box.x + g.box.width / 2.0 - w * s / 2.0, g.box.y + g.box.height / 2.0 - h * s / 2.0);
            if (g.row == 3 && !compCx.empty() && std::abs(g.box.width / s - median(compW)) > 3) continue;
            if (g.row == 4 && !scuCx.empty() && std::abs(g.box.width / s - median(scuW)) > 3) continue;
            const int wantW = (int)std::lround(g.row == 3 ? median(compW) : median(scuW)) + 4;
            const int wantH = (int)std::lround(g.row == 3 ? median(compH) : median(scuH)) + 4;
            const cv::Point2d at2(g.box.x + g.box.width / 2.0 - wantW * s / 2.0, g.box.y + g.box.height / 2.0 - wantH * s / 2.0);
            cv::Mat patch = cut(g.row == 3 ? inks[3] : inks[0], at2, s, wantW, wantH);
            (void)at;
            (void)w;
            (void)h;
            cv::Scalar mean, dev;
            cv::meanStdDev(patch, mean, dev);
            if (dev[0] < 1e-3) continue;
            patch = (patch - mean[0]) / dev[0];
            char key = g.row == 3 ? 'C' : 'U';
            if (sums[key].empty()) sums[key] = cv::Mat::zeros(patch.size(), CV_32F);
            if (sums[key].size() != patch.size()) continue;
            sums[key] += patch;
            counts[key]++;
        }
    }
    std::ofstream inc(outDir + "/turret_shapes.inc", std::ios::trunc);
    inc << "// the MOLE turret's font, harvested by --turretharvest off " << samples.size() << " frames" << std::endl;
    for (auto& kv : sums) {
        cv::Mat m = kv.second / counts[kv.first];
        double lo, hi;
        cv::minMaxLoc(m, &lo, &hi);
        m = (m - lo) * (230.0 / (std::max)(1e-6, hi - lo)) + 12.0;
        const std::string name = kv.first == '%' ? "PCT" : kv.first == 'C' ? "COMP" : kv.first == 'U' ? "SCU"
                                                                                                   : std::string(1, kv.first);
        inc << "inline const float SHAPE_TURRET_" << name << "[] = {";
        for (int i = 0; i < m.rows * m.cols; i++) {
            char num[16];
            std::snprintf(num, sizeof(num), "%.1ff", m.at<float>(i / m.cols, i % m.cols));
            inc << (i ? "," : "") << num;
        }
        inc << "};  // " << m.cols << " x " << m.rows << ", " << counts[kv.first] << " glyphs" << std::endl;
        cv::Mat view;
        m.convertTo(view, CV_8U);
        cv::resize(view, view, cv::Size(), 8, 8, cv::INTER_NEAREST);
        cv::imwrite(outDir + "/glyph_" + name + ".png", view);
        std::cout << "shape " << name << " " << m.cols << "x" << m.rows << " from " << counts[kv.first] << std::endl;
    }
    return 0;
}

#endif  // BEDROCK_DEV_TOOLS
