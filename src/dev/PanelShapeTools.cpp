// The rock panel readers' glyph and shape tools: the stroke map, the face
// reader's candidates and misses, the averaged panel's label search and shape
// book, glyph averages and comparisons, and probes of single frames. Harvests
// and training are in PanelHarvest.cpp.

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

// Every picture in a folder through the live panel reader, one CSV line each.
//
// --textmap <in> <out> <x> <y> <w> <h>: a strip of four, for tuning the panel
// reader - the crop, the old brightness structure, the stroke map, and the
// stroke map cut at a level.
int runTextMap(const std::string& in, const std::string& out, int x, int y, int w, int h) {
    const cv::Mat frame = cv::imread(in, cv::IMREAD_COLOR);
    if (frame.empty()) return 1;
    const cv::Rect roi = cv::Rect(x, y, w, h) & cv::Rect(0, 0, frame.cols, frame.rows);
    const cv::Mat crop = frame(roi).clone();

    std::vector<cv::Mat> planes;
    cv::split(crop, planes);
    const cv::Mat high = cv::max(planes[0], cv::max(planes[1], planes[2]));
    cv::Mat tophat, old;
    cv::morphologyEx(high, tophat, cv::MORPH_TOPHAT,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, 20)));
    cv::threshold(tophat, old, 0, 255, cv::THRESH_BINARY | cv::THRESH_OTSU);

    const cv::Mat stroke = SCMiner::hudStrokeMap(crop, 4);
    cv::Mat boosted = stroke * 3, cut;
    cv::threshold(stroke, cut, 40, 255, cv::THRESH_BINARY);

    std::vector<cv::Mat> tiles = {crop};
    for (const cv::Mat& g : {old, boosted, cut}) {
        cv::Mat c;
        cv::cvtColor(g, c, cv::COLOR_GRAY2BGR);
        tiles.push_back(c);
    }
    cv::Mat strip;
    cv::hconcat(tiles, strip);
    return cv::imwrite(out, strip) ? 0 : 1;
}

// --facedebug <in> <out.png>: every candidate panel of one frame, with the
// rows the face reader found in it, the glyphs it cut and what it read, drawn
// over the brightness structure three times its size.
int runFaceDebug(const std::string& in, const std::string& out) {
    const cv::Mat frame = cv::imread(in, cv::IMREAD_COLOR);
    if (frame.empty()) return 1;
    std::vector<cv::Mat> strips;
    int index = 0;
    for (const cv::Rect& region : SCMiner::figureRegions(frame)) {
        SCMiner::ScanPanel probe;
        const bool read = SCMiner::readFiguresIn(frame, region, probe);
        {
            const SCMiner::PanelInk ink = SCMiner::panelInk(frame, region);
            cv::imwrite(out + "." + std::to_string(index) + ".ink.png", ink.ink);
        }
        cv::Mat shown = frame(region).clone();
        for (const auto& line : SCMiner::faceLinesIn(frame, region)) {
            cv::Rect r(line.first.x - region.x, line.first.y - region.y, line.first.width, line.first.height);
            cv::rectangle(shown, r, cv::Scalar(255, 128, 0), 1);
            std::cout << "   #" << index << " line y " << line.first.y << " h " << line.first.height << ": " << line.second << std::endl;
            cv::putText(shown, line.second, cv::Point(2, r.y + r.height - 2), cv::FONT_HERSHEY_PLAIN, 0.9,
                        cv::Scalar(0, 0, 255), 1);
        }
        cv::putText(shown, "#" + std::to_string(index) + (read ? " READ" : " -"), cv::Point(2, 14),
                    cv::FONT_HERSHEY_PLAIN, 1.1, read ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 128, 255), 1);
        std::cout << "#" << index << " " << region << " " << (read ? probe.note : "-") << std::endl;
        strips.push_back(shown);
        if (++index >= 16) break;
    }
    if (strips.empty()) return 1;
    int width = 0, height = 0;
    for (const cv::Mat& m : strips) {
        width += m.cols;
        height = (std::max)(height, m.rows);
    }
    cv::Mat sheet(height, width, CV_8UC3, cv::Scalar(40, 40, 40));
    int x = 0;
    for (const cv::Mat& m : strips) {
        m.copyTo(sheet(cv::Rect(x, 0, m.cols, m.rows)));
        x += m.cols;
    }
    return cv::imwrite(out, sheet) ? 0 : 1;
}

// --facewhy <frames> <labels.csv> <out.csv> [shard shards]: for every labelled
// frame, whether the figures turn up anywhere in what the face reader cut -
// as a word of their own, inside a longer word, or as a word of the right
// shape it was not sure of - so that misses can be told apart.
int runFaceWhy(const std::string& framesDir, const std::string& labelsCsv, const std::string& outCsv,
               int shard, int shards) {
    std::ifstream in(labelsCsv);
    if (!in.is_open()) return 1;
    std::string line;
    std::getline(in, line);
    std::ofstream out(outCsv, std::ios::trunc);
    out << "file,regions,accepted,m_exact,r_exact,i_exact,m_sub,r_sub,i_sub,m_fit,r_fit,i_fit" << std::endl;
    int row = 0;
    while (std::getline(in, line)) {
        if (shards > 1 && (row++ % shards) != shard) continue;
        std::vector<std::string> f;
        std::stringstream ss(line);
        std::string cell;
        while (std::getline(ss, cell, ',')) f.push_back(cell);
        if (f.size() < 6) continue;
        const std::string want[3] = {f[2], f[3] + "%", f[5]};
        const cv::Mat frame = cv::imread(framesDir + "/" + f[0], cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        bool exact[3] = {false, false, false}, sub[3] = {false, false, false}, fit[3] = {false, false, false};
        bool accepted = false;
        const std::vector<cv::Rect> regions = SCMiner::figureRegions(frame);
        for (const cv::Rect& region : regions) {
            SCMiner::ScanPanel probe;
            if (SCMiner::readFiguresIn(frame, region, probe)) accepted = true;
            for (const auto& l : SCMiner::faceLinesDetailed(frame, region)) {
                std::string joined;
                for (const auto& t : l.tokens) {
                    joined += t.text;
                    for (int k = 0; k < 3; k++) {
                        if (t.text == want[k]) exact[k] = true;
                        if (t.text.size() == want[k].size()) {
                            bool same = true;
                            for (size_t c = 0; c < want[k].size(); c++) {
                                const bool a = want[k][c] == '.', b = t.text[c] == '.';
                                const bool ok = a == b && (t.text[c] == '?' || t.text[c] == want[k][c]);
                                if (!ok) same = false;
                            }
                            if (same) fit[k] = true;
                        }
                    }
                }
                for (int k = 0; k < 3; k++) {
                    if (joined.find(want[k]) != std::string::npos) sub[k] = true;
                }
            }
        }
        out << f[0] << "," << regions.size() << "," << accepted;
        for (bool b : exact) out << "," << b;
        for (bool b : sub) out << "," << b;
        for (bool b : fit) out << "," << b;
        out << std::endl;
    }
    return 0;
}

// --labelsearch <panel.yml> <frames...>: where the label column of the
// averaged panel matches best in each frame, and how long the search takes.
int runLabelSearch(const std::string& yml, const std::vector<std::string>& files) {
    cv::FileStorage fs(yml, cv::FileStorage::READ);
    cv::Mat mean;
    fs["mean"] >> mean;
    if (mean.empty()) return 1;
    const cv::Rect column(7, 30, 48, (std::min)(70, mean.rows - 30));
    const cv::Mat templ = mean(column).clone();
    for (const std::string& file : files) {
        const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        const auto t0 = std::chrono::steady_clock::now();
        std::vector<cv::Mat> planes;
        cv::split(frame, planes);
        cv::Mat grey;
        cv::Mat(cv::min(cv::min(planes[0], planes[1]), planes[2])).convertTo(grey, CV_32F);
        for (double scale : {1.0, 0.5}) {
            const auto t1 = std::chrono::steady_clock::now();
            cv::Mat g = grey, t = templ;
            if (scale != 1.0) {
                cv::resize(grey, g, cv::Size(), scale, scale, cv::INTER_AREA);
                cv::resize(templ, t, cv::Size(), scale, scale, cv::INTER_AREA);
            }
            cv::Mat result;
            cv::matchTemplate(g, t, result, cv::TM_CCOEFF_NORMED);
            const auto t2 = std::chrono::steady_clock::now();
            std::cout << file.substr(file.size() - 11) << " scale " << scale << " "
                      << std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count() << " ms:";
            for (int k = 0; k < 4; k++) {
                double best;
                cv::Point at;
                cv::minMaxLoc(result, nullptr, &best, nullptr, &at);
                std::cout << "  (" << (int)(at.x / scale) << "," << (int)(at.y / scale) << ") " << std::fixed
                          << std::setprecision(3) << best;
                cv::rectangle(result, cv::Rect(at.x - t.cols, at.y - t.rows, t.cols * 2, t.rows * 2), cv::Scalar(-1), -1);
            }
            std::cout << std::endl;
        }
    }
    return 0;
}

// --shapebook <shapes dir> <PanelShapes.h>: the averaged panel cut into what
// the shape reader compares against - the label column and one grey glyph
// per numeral and the per cent sign - written as a header.
int runShapeBook(const std::string& dir, const std::string& outHeader) {
    auto loadMean = [&](const std::string& name) {
        cv::FileStorage fs(dir + "/" + name + ".yml", cv::FileStorage::READ);
        cv::Mat m;
        if (fs.isOpened()) fs["mean"] >> m;
        return m;
    };
    std::ofstream h(outHeader, std::ios::trunc);
    h << "// Generated by --shapebook from the panel averaged over every frame of a\n";
    h << "// recording at 1440 lines the face reader read right. Grey, from the darkest\n";
    h << "// of the three channels, at that recording's size.\n";
    h << "#pragma once\n\nnamespace SCMiner {\n\n";
    h << "struct PanelShape {\n    char glyph;       // 'L' for the label column\n    int width, height;\n    const float* grey;\n};\n\n";
    auto dump = [&](const std::string& name, const cv::Mat& m) {
        h << "inline const float " << name << "[] = {";
        for (int y = 0; y < m.rows; y++) {
            for (int x = 0; x < m.cols; x++) {
                char num[24];
                std::snprintf(num, sizeof(num), "%.1ff", m.at<float>(y, x));
                h << ((y | x) ? "," : "") << num;
            }
        }
        h << "};\n";
    };
    const cv::Mat panel = loadMean("panel");
    if (panel.empty()) return 1;
    const cv::Mat labels = panel(cv::Rect(7, 30, 48, (std::min)(70, panel.rows - 30))).clone();
    dump("SHAPE_LABELS", labels);
    struct Cut { char glyph; std::string file; int width; };
    const std::vector<Cut> cuts = {{'0', "d0", 9}, {'1', "d1", 9}, {'2', "d2", 9}, {'3', "d3", 9}, {'4', "d4", 9},
                                   {'5', "d5", 9}, {'6', "d6", 9}, {'7', "d7", 9}, {'8', "d8", 9}, {'9', "d9", 9},
                                   {'%', "pct", 15}};
    std::vector<std::string> entries;
    entries.push_back("    {'L', " + std::to_string(labels.cols) + ", " + std::to_string(labels.rows) + ", SHAPE_LABELS},");
    for (const Cut& c : cuts) {
        const cv::Mat m = loadMean(c.file);
        if (m.empty()) return 1;
        const int centre = m.cols / 2;
        const cv::Mat cut = m(cv::Rect(centre - c.width / 2, 0, c.width, m.rows)).clone();
        const std::string name = "SHAPE_" + (c.glyph == '%' ? std::string("PCT") : std::string("D") + c.glyph);
        dump(name, cut);
        entries.push_back(std::string("    {'") + c.glyph + "', " + std::to_string(cut.cols) + ", " +
                          std::to_string(cut.rows) + ", " + name + "},");
    }
    // The label column of a panel that writes its labels out, when it was cut
    const cv::Mat longLabels = loadMean("long_labels");
    if (!longLabels.empty()) {
        dump("SHAPE_LONG_LABELS", longLabels);
        entries.push_back("    {'M', " + std::to_string(longLabels.cols) + ", " + std::to_string(longLabels.rows) +
                          ", SHAPE_LONG_LABELS},");
    }
    // Two fixed words further down, whose distance from the labels pins the
    // panel's size far better than the labels alone: COMP. and SCU. The
    // averaged area starts 10 left of the labels' edge and 40 above the MASS
    // label's top.
    const cv::Mat comp = loadMean("comp");
    if (!comp.empty()) {
        const cv::Mat compWord = comp(cv::Rect(7, 155, 56, 21)).clone();     // labels + (-3, 115)
        const cv::Mat scuWord = comp(cv::Rect(198, 154, 35, 17)).clone();    // labels + (188, 114)
        dump("SHAPE_COMP", compWord);
        dump("SHAPE_SCU", scuWord);
        entries.push_back("    {'C', " + std::to_string(compWord.cols) + ", " + std::to_string(compWord.rows) +
                          ", SHAPE_COMP},");
        entries.push_back("    {'U', " + std::to_string(scuWord.cols) + ", " + std::to_string(scuWord.rows) +
                          ", SHAPE_SCU},");
    }
    h << "\ninline const PanelShape PANEL_SHAPES[] = {\n";
    for (const std::string& e : entries) h << e << "\n";
    h << "};\n\ninline constexpr int PANEL_SHAPE_COUNT = " << entries.size() << ";\n\n}  // namespace SCMiner\n";
    std::cout << "wrote " << entries.size() << " shapes" << std::endl;
    return 0;
}

// --glyphpair <frames...>: how alike every two glyphs the shape reader placed
// in one frame are - the same numeral twice in one frame should be more alike
// than two different ones.
int runGlyphPair(const std::vector<std::string>& files) {
    for (const std::string& file : files) {
        const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        std::string texts[3];
        std::vector<std::vector<cv::Mat>> patches[3];
        if (!SCMiner::shapeSamplesOf(frame, texts, patches, 0)) continue;
        std::vector<cv::Mat> cuts;
        std::vector<std::string> names;
        for (int r = 0; r < 3; r++) {
            size_t g = 0;
            for (size_t i = 0; i < texts[r].size(); i++) {
                if (texts[r][i] == '.') continue;
                if (g >= patches[r].size()) break;
                cv::Mat f;
                patches[r][g++][0].convertTo(f, CV_32F);
                f = f.reshape(1, 1).clone();
                f -= cv::mean(f)[0];
                f /= (std::max)(1e-6, cv::norm(f));
                cuts.push_back(f);
                names.push_back(std::string(1, "mri"[r]) + std::to_string(i) + texts[r][i]);
            }
        }
        std::cout << file.substr(file.size() - 11) << "  " << texts[0] << " " << texts[1] << " " << texts[2] << std::endl;
        std::cout << "      ";
        for (const std::string& n : names) std::cout << std::setw(5) << n;
        std::cout << std::endl;
        for (size_t a = 0; a < cuts.size(); a++) {
            std::cout << std::setw(6) << names[a];
            for (size_t b = 0; b < cuts.size(); b++) {
                std::cout << std::setw(5) << (int)std::lround(cuts[a].dot(cuts[b]) * 100);
            }
            std::cout << std::endl;
        }
    }
    return 0;
}

// --glyphmean <frames dir> <out.yml> <row> <glyph> <length> <file...>: the
// average grey cut of one glyph of one figure over many frames - the glyph
// counted without full stops, the figure only when it has `length` glyphs.
int runGlyphMean(const std::string& dir, const std::string& out, int row, int glyph, int length,
                 const std::vector<std::string>& files) {
    cv::Mat sum;
    int n = 0;
    for (const std::string& file : files) {
        const cv::Mat frame = cv::imread(dir + "/" + file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        std::string texts[3];
        std::vector<std::vector<cv::Mat>> patches[3];
        if (!SCMiner::shapeSamplesOf(frame, texts, patches, 0)) continue;
        if ((int)patches[row].size() != length || glyph >= length) continue;
        cv::Mat f;
        patches[row][glyph][0].convertTo(f, CV_32F);
        f -= cv::mean(f)[0];
        f /= (std::max)(1e-6, cv::norm(f));
        if (sum.empty()) sum = cv::Mat::zeros(f.size(), CV_32F);
        sum += f;
        n++;
    }
    if (n == 0) return 1;
    sum -= cv::mean(sum)[0];
    sum /= (std::max)(1e-6, cv::norm(sum));
    cv::FileStorage fs(out, cv::FileStorage::WRITE);
    fs << "mean" << sum << "count" << n;
    std::cout << n << " cuts into " << out << std::endl;
    return 0;
}

// --glyphcompare <a.yml> <b.yml> ...: how alike every two averaged cuts are
int runGlyphCompare(const std::vector<std::string>& files) {
    std::vector<cv::Mat> means;
    for (const std::string& f : files) {
        cv::FileStorage fs(f, cv::FileStorage::READ);
        cv::Mat m;
        fs["mean"] >> m;
        means.push_back(m);
    }
    for (size_t a = 0; a < means.size(); a++) {
        std::cout << std::setw(40) << files[a].substr(files[a].find_last_of("/\\") + 1);
        for (size_t b = 0; b < means.size(); b++) {
            std::cout << std::setw(6) << std::fixed << std::setprecision(3) << means[a].dot(means[b]);
        }
        std::cout << std::endl;
    }
    return 0;
}

// --compmean <frames dir> <out prefix> <files...>: the panel below the
// figures - the volume's line - averaged over frames, aligned on the labels
int runCompMean(const std::string& dir, const std::string& out, const std::vector<std::string>& files) {
    cv::Mat sum;
    int n = 0;
    for (const std::string& file : files) {
        const cv::Mat frame = cv::imread(dir + "/" + file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        cv::Point labels;
        double scale = 0, score = 0;
        if (!SCMiner::findPanelLabels(frame, labels, scale, score) || std::abs(scale - 1.0) > 0.02) continue;
        const cv::Rect area(labels.x - 10, labels.y - 40, 270, 190);
        if ((area & cv::Rect(0, 0, frame.cols, frame.rows)) != area) continue;
        std::vector<cv::Mat> planes;
        cv::split(frame(area), planes);
        cv::Mat grey;
        cv::Mat(cv::min(cv::min(planes[0], planes[1]), planes[2])).convertTo(grey, CV_32F);
        if (sum.empty()) sum = cv::Mat::zeros(grey.size(), CV_32F);
        sum += grey;
        n++;
    }
    if (n == 0) return 1;
    cv::Mat mean = sum / n, shown, big;
    cv::normalize(mean, shown, 0, 255, cv::NORM_MINMAX);
    shown.convertTo(shown, CV_8U);
    cv::resize(shown, big, cv::Size(), 6, 6, cv::INTER_NEAREST);
    cv::imwrite(out + "_x6.png", big);
    cv::FileStorage fs(out + ".yml", cv::FileStorage::WRITE);
    fs << "mean" << mean << "count" << n;
    std::cout << n << " frames; area starts 10 left of the labels and 40 above the MASS label" << std::endl;
    return 0;
}

// --shapeprobe <pictures...>: the shape reader on single pictures, each
// looked at fresh, with what it found and read
int runShapeProbe(const std::vector<std::string>& files) {
    for (const std::string& file : files) {
        const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) {
            std::cout << file << ": cannot read" << std::endl;
            continue;
        }
        cv::Point labels;
        double scale = 0, score = 0;
        SCMiner::findPanelLabels(frame, labels, scale, score);
        SCMiner::ScanPanel panel;
        const bool sure = SCMiner::readPanelByShape(frame, panel);
        const SCMiner::RockStats& r = panel.stats;
        std::cout << file << " (" << frame.cols << "x" << frame.rows << "): labels " << score << " at " << labels
                  << " x" << scale << std::endl;
        std::cout << "   found " << panel.found << " sure " << sure << " mass " << r.mass << " res " << r.resistance
                  << (r.resistanceAdjusted ? " colour" : " white") << " inst " << r.instability << " scu " << r.scu
                  << std::endl;
        std::cout << "   " << panel.note << std::endl;
    }
    return 0;
}

// --cutlong <frame> <x> <y> <font size> <out.yml>: the label column of a
// panel that writes its labels out - MASS:, RESISTANCE:, INSTABILITY: - cut
// from one picture and brought to the size the other shapes were cut at.
// x and y are the labels' left edge and the MASS label's top in the picture,
// to a fraction of a pixel; the font size is the picture's against 1440 lines.
int runCutLong(const std::string& file, double x, double y, double size, const std::string& out) {
    const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
    if (frame.empty()) return 1;
    std::vector<cv::Mat> planes;
    cv::split(frame, planes);
    cv::Mat darkest;
    cv::Mat(cv::min(cv::min(planes[0], planes[1]), planes[2])).convertTo(darkest, CV_32F);
    // at size 1: from 3 before the labels' edge and 3 above the MASS label's
    // top, 118 wide (the colon of INSTABILITY: ends at 115) and 73 tall
    constexpr int W = 118, H = 73;
    const double left = x - 3 * size, top = y - 3 * size;
    const cv::Matx23d map(size, 0, left + 0.5 * size - 0.5, 0, size, top + 0.5 * size - 0.5);
    cv::Mat cut;
    cv::warpAffine(darkest, cut, map, cv::Size(W, H), cv::INTER_LINEAR | cv::WARP_INVERSE_MAP, cv::BORDER_REPLICATE);
    cv::FileStorage fs(out, cv::FileStorage::WRITE);
    fs << "mean" << cut << "count" << 1;
    cv::Mat shown, big;
    cv::normalize(cut, shown, 0, 255, cv::NORM_MINMAX);
    shown.convertTo(shown, CV_8U);
    cv::resize(shown, big, cv::Size(), 6, 6, cv::INTER_NEAREST);
    cv::imwrite(out + "_x6.png", big);
    std::cout << "cut " << W << "x" << H << " into " << out << std::endl;
    return 0;
}

#endif  // BEDROCK_DEV_TOOLS
