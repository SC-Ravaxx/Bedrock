// The scan panel's look: readScanPanel tries the readers in turn - by shape,
// in the face, by line, with Tesseract - over the 4.10 panel and hands
// generation 5 to PanelFive; the generation and tone-map switches and the
// bench's stage clock. The readers themselves are in the files beside it.

#include "ScanPanel.h"
#include "DevSwitch.h"
#include "PanelFive.h"
#include "MiningData.h"
#include "TextLineReader.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <fstream>
#include <functional>
#include <map>

#include "ScanPanelDetail.h"

namespace SCMiner {

// For the bench: what each stage of a look costs, added up until asked for
// (SCMINER_PANELSTAGES=1)

namespace panel_detail {

std::map<std::string, std::pair<double, int>> g_stages;
const bool g_stagesOn = DEV_ENV("SCMINER_PANELSTAGES") != nullptr;

}  // namespace panel_detail

void reportPanelStages(std::ostream& out, int looks) {
    for (const auto& kv : g_stages) {
        out << "    " << std::left << std::setw(28) << kv.first << std::right << std::fixed << std::setprecision(1)
            << std::setw(8) << kv.second.first / (std::max)(1, looks) << " ms a look  (" << kv.second.second << " calls, "
            << std::setprecision(2) << kv.second.first / (std::max)(1, kv.second.second) << " ms each)" << std::endl;
    }
    g_stages.clear();
}

namespace panel_detail {

cv::Mat asBgr(const cv::Mat& frame) {
    StageClock clock("asBgr");
    if (frame.channels() == 4) {
        cv::Mat bgr;
        cv::cvtColor(frame, bgr, cv::COLOR_BGRA2BGR);
        return bgr;
    }
    return frame;
}

// What the panel is drawn in, whatever colour that is: a thin bright line on a
// darker ground. A top-hat keeps small bright structures and throws away the
// background level, so no absolute brightness is assumed. The signature
// locator works the same way, since colour alone is not reliable in the field.
cv::Mat brightStructure(const cv::Mat& bgr) {
    std::vector<cv::Mat> planes;
    cv::split(bgr, planes);
    const cv::Mat high = cv::max(planes[0], cv::max(planes[1], planes[2]));

    // taller than a rule, shorter than the panel: a rule survives, a lit
    // rock face does not
    const cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, 15));
    cv::Mat tophat;
    cv::morphologyEx(high, tophat, cv::MORPH_TOPHAT, kernel);

    cv::Mat cut;
    cv::threshold(tophat, cut, 0, 255, cv::THRESH_BINARY | cv::THRESH_OTSU);
    return cut;
}

}  // namespace panel_detail

namespace {

int g_panelGeneration = [] {
    const char* set = DEV_ENV("BEDROCK_PANEL_GENERATION");
    return set ? std::atoi(set) : 0;
}();

}  // namespace

void setPanelGeneration(int generation) {
    g_panelGeneration = generation;
}

int panelGeneration() {
    return g_panelGeneration;
}

namespace {

bool g_panelHyun = [] {
    const char* set = DEV_ENV("BEDROCK_PANEL_HYUN");
    return set && std::atoi(set) != 0;
}();

}  // namespace

void setPanelHyun(bool hyun) {
    g_panelHyun = hyun;
}

bool panelHyun() {
    return g_panelHyun;
}

namespace panel_detail {

bool g_panelToneMapped = [] {
    const char* set = DEV_ENV("BEDROCK_PANEL_HDR");
    return set && std::atoi(set) != 0;
}();

}  // namespace panel_detail

void setPanelToneMapped(bool toneMapped) {
    g_panelToneMapped = toneMapped;
}

bool panelToneMapped() {
    return g_panelToneMapped;
}

namespace {

// Looks since the face reader last read a panel - see the stand-in rule in
// readScanPanel
int g_sinceFaceRead = 1000;

}  // namespace

ScanPanel readScanPanel(const cv::Mat& frame, OCREngine& ocr, GlyphReader* glyphs, TextLineReader* lines,
                        TextLineReader* fiveLines) {
    // SCMINER_FACE for the bench only: 0 the old reader, 1 the face alone,
    // 2 the face and the old reader behind it, 3 the shapes alone, 4 - the
    // default - the shapes, and the face behind them only while the shapes
    // have not found the labels for a long while
    static const int mode = [] {
        const char* set = DEV_ENV("SCMINER_FACE");
        return set ? std::atoi(set) : 4;
    }();
    // SCMINER_NO_PANELLINES for the bench: the second reader kept off the
    // panel altogether
    static const bool noLines = DEV_ENV("SCMINER_NO_PANELLINES") != nullptr;
    // ...and SCMINER_NO_FACEREAD, which puts the face reader's own reading
    // aside so that what structure and the second reader manage between them
    // can be measured on its own
    static const bool noFace = DEV_ENV("SCMINER_NO_FACEREAD") != nullptr;
    // The ore's name for a panel the second reader read: it names it itself
    // most of the time (0.92 on the turret's lettering), and where it did not
    // and Tesseract is there, Tesseract is asked. Without this a panel the
    // line reader won over the face reader can lose its ore name.
    auto nameTheOre = [&](ScanPanel& panel, TextLineReader* reader) {
        if (!panel.stats.ore.empty() || panel.oreRow.width <= 0) return;
        std::map<std::string, int> votes;
        for (const cv::Mat& shot : forOcr(asBgr(frame), panel.oreRow)) {
            const std::string ore = snapOreName(ocr.recognizeLine(shot, "ABCDEFGHIJKLMNOPQRSTUVWXYZ() -"));
            if (!ore.empty()) votes[ore]++;
        }
        int most = 0;
        for (const auto& v : votes) {
            if (v.second > most) {
                most = v.second;
                panel.stats.ore = v.first;
            }
        }
        if (panel.stats.ore.empty() && reader && !noLines) panel.stats.ore = oreByLine(frame, panel.oreRow, *reader);
        panel.figuresRead = 3 + (panel.stats.ore.empty() ? 0 : 1);
    };
    // A 5.0 game: its panel has a reader of its own, and only that one
    // looks. The readers below misread 5.0's panel (1130 kg and 1 % off one
    // that says 61 %), and the 5.0 reader is not let near a 4.10 panel.
    // Its lines are read with the 5.0 model where the caller has it.
    if (g_panelGeneration >= 5) {
        TextLineReader* const fiveReader = fiveLines ? fiveLines : lines;
        ScanPanel five;
        if (readPanelFive(frame, five, fiveReader)) {
            const int figures = five.figuresRead;
            if (five.found) nameTheOre(five, fiveReader);
            five.figuresRead = figures + (five.stats.ore.empty() ? 0 : 1);
        }
        return five;
    }
    // where the face reader is to look, when the shapes found the labels
    cv::Rect faceNear;
    // ...and the shapes' own look, for when the face reader finds nothing
    ScanPanel shapeLook;
    if (mode >= 3) {
        ScanPanel shape;
        const bool sure = readPanelByShape(frame, shape);
        // The face reader stands in for a HUD whose labels the shapes do not
        // know - a patch that renames them, say - and not for a look that
        // merely missed: twenty looks without the labels, and even then only
        // every fourth look, as it costs a sixth of a second a time
        static int withoutLabels = 0;
        static int faceTurn = 0;
        withoutLabels = shape.labels.x >= 0 ? 0 : withoutLabels + 1;
        // Orange labels found and their figures not read - the MOLE's turret,
        // whose figures the shapes do not know yet - go to the face reader on
        // every look, never through the throttle below: with the labels found
        // the throttle holds it back, and throttled it reads that panel as
        // seldom as once in sixteen seconds
        const bool orangeUnread = shape.labels.x >= 0 && shape.ink == 4;
        // ...and only about those labels: reading every region of the whole
        // screen puts eight seconds between looks on the MOLE and reads figures
        // off other lines
        if (orangeUnread && shape.labelScale > 0) {
            const double s = shape.labelScale;
            faceNear = cv::Rect((int)std::lround(shape.labels.x - 60 * s), (int)std::lround(shape.labels.y - 80 * s),
                                (int)std::lround(330 * s), (int)std::lround(260 * s));
        }
        // The labels found and the figures beside them not read: the second
        // reader is given the rows.
        //
        // This is the MOLE's TURRET. The shapes know two fonts at the sizes
        // they were harvested at, and the turret's are neither faint nor small,
        // yet the shapes find that panel's labels and read none of its figures:
        // the mass ending at the floor, the resistance reading a 9 where a 5
        // stood. The second reader is sure of all three rows there, and of the
        // ore's name besides, which nothing else reads without Tesseract. It
        // comes after the shapes: it costs 50 to 60 ms a line, and the shapes
        // are quicker and surer of the numerals they do know.
        // SCMINER_NO_PANELLINES for the bench turns it off.
        if (!noLines && !shape.found && (shape.labels.x >= 0 || shape.tryLabels.x >= 0) && lines &&
            lines->ready() && readPanelByLines(frame, *lines, shape)) {
            nameTheOre(shape, lines);
            return shape;
        }
        // ...and the shapes' own look, kept AFTER that try so that what the
        // line reader made of the rows is in the note either way
        shapeLook = shape;
        // How often the face reader stands in when the shapes find nothing
        // at all. In the MOLE's PILOT SEAT it is the only reader there is: the
        // shapes miss the short orange column over the rock. Looking over the
        // HUD's band alone, a look that stands in costs 180 to 220 ms, so it
        // comes in after four looks without labels and then every fourth look;
        // once it has read a panel it reads on every look until eight looks
        // have passed with nothing, so a rock in view is followed rather than
        // glimpsed.
        const bool faceHot = g_sinceFaceRead < 8;
        if (g_sinceFaceRead < 1000) g_sinceFaceRead++;
        if (mode == 4 && !shape.found && !orangeUnread && !faceHot &&
            (withoutLabels < 4 || ++faceTurn % 4 != 0)) {
            return shape;
        }
        StageClock faceClock("face reader (whole)");
        if (shape.found) {
            StageClock oreClock("ore name OCR");
            if (shape.oreRow.width > 0) {
                // Tesseract cost 60 to 90 ms a look, half of a look with a
                // panel on it, to read the same name again and again. The
                // line is kept small and grey from the last reading; while it
                // looks the same - the HUD sways, a pixel or two - the name
                // stands, and every eighth look reads it afresh regardless.
                static cv::Mat lastLine;
                static std::string lastOre;
                static int reused = 0;
                const cv::Rect lineRect = shape.oreRow & cv::Rect(0, 0, frame.cols, frame.rows);
                cv::Mat line;
                if (lineRect.width > 8 && lineRect.height > 4) {
                    cv::Mat grey;
                    cv::cvtColor(asBgr(frame)(lineRect), grey, cv::COLOR_BGR2GRAY);
                    cv::resize(grey, line, cv::Size(128, 12), 0, 0, cv::INTER_AREA);
                    line.convertTo(line, CV_32F);
                }
                bool same = false;
                if (!line.empty() && !lastLine.empty() && !lastOre.empty() && reused < 8) {
                    const double diff = cv::norm(line, lastLine, cv::NORM_L1) / (double)line.total();
                    same = diff < 6.0;
                }
                if (same) {
                    shape.stats.ore = lastOre;
                    reused++;
                } else {
                    std::map<std::string, int> votes;
                    for (const cv::Mat& shot : forOcr(asBgr(frame), shape.oreRow)) {
                        const std::string ore = snapOreName(ocr.recognizeLine(shot, "ABCDEFGHIJKLMNOPQRSTUVWXYZ() -"));
                        if (!ore.empty()) votes[ore]++;
                    }
                    int most = 0;
                    for (const auto& v : votes) {
                        if (v.second > most) {
                            most = v.second;
                            shape.stats.ore = v.first;
                        }
                    }
                    lastLine = line;
                    lastOre = shape.stats.ore;
                    reused = 0;
                }
            }
            // Tesseract's data is not in the download, so on a fresh install
            // Tesseract names no ore. The second reader IS in the exe and reads
            // that line at 0.92 on the turret's lettering, so where Tesseract said
            // nothing it is asked.
            if (shape.stats.ore.empty() && !noLines && lines && lines->ready()) {
                StageClock oreLineClock("ore name by line");
                shape.stats.ore = oreByLine(frame, shape.oreRow, *lines);
            }
            shape.figuresRead = sure ? 3 + (shape.stats.ore.empty() ? 0 : 1) : 0;
            shape.confidence = 1.0;
            return shape;
        }
        if (mode == 3) return shape;
    }
    if (mode >= 1) {
        // A reading the face reader made, finished: the ore's name is the one
        // thing the face cannot read - it is letters, and Tesseract reads
        // letters well enough
        auto finished = [&](ScanPanel& face) {
            // The face reader reports an ore row only where it found a line
            // of text close enough above the mass, and where its own left
            // edge sits right of the ink it measured it reports a row ten
            // pixels wide, which is no row (as on the turret's panel). Then the
            // row is where the panel's own pitch says it is: one row above the
            // mass, as wide as the box, so the panel still gets an ore name.
            if ((face.oreRow.width < 24 || face.oreRow.height < 8) && face.box.width > 8 && face.box.height > 12) {
                const int pitch = (std::max)(6, face.box.height * 2 / 5);
                face.oreRow = cv::Rect(face.box.x - 2, face.box.y - pitch, face.box.width, pitch) &
                              cv::Rect(0, 0, frame.cols, frame.rows);
            }
            if (face.oreRow.width > 0) {
                std::map<std::string, int> votes;
                for (const cv::Mat& shot : forOcr(asBgr(frame), face.oreRow)) {
                    // Snapped to a mineral the game has, as the shape reader's
                    // own path does. What Tesseract reads off a turret's lettering
                    // is not always a word ("BRUERGN - S U RN" for a rock's name);
                    // a name that is near nothing the game has is no name.
                    const std::string ore = snapOreName(ocr.recognizeLine(shot, "ABCDEFGHIJKLMNOPQRSTUVWXYZ() -"));
                    if (!ore.empty()) votes[ore]++;
                }
                int most = 0;
                for (const auto& v : votes) {
                    if (v.second > most) {
                        most = v.second;
                        face.stats.ore = v.first;
                    }
                }
            }
            // ...and the second reader behind Tesseract here too, as on
            // every other path: without it a turret panel the face reader
            // read came back with no ore name at all.
            if (face.stats.ore.empty() && !noLines && lines && lines->ready()) {
                face.stats.ore = oreByLine(frame, face.oreRow, *lines);
            }
            face.figuresRead = 3 + (face.stats.ore.empty() ? 0 : 1);
            face.confidence = 1.0;
            face.note = "face" + face.note + ", " + std::to_string(face.figuresRead) + " of 4 figures";
            if (face.found) g_sinceFaceRead = 0;   // a rock in view is followed, see above
        };
        // Labels the shapes found tell the face reader where the panel is, so
        // it reads that part of the screen straight away. The rules it would
        // otherwise look about are mostly not found in the MOLE's turrets: with
        // them alone the Helix turret's panel reads in 9 looks of 104, with the
        // labels found in every one. SCMINER_FACENEAR for the bench: 0 the rules
        // only, 1 - the default - the labels' part only, 2 the labels' part,
        // then the rules. On the turret 1 reads as often as 0 and 2 within a
        // tenth, at 200 to 270 ms a look against 310 to 380 for 0 and 2.
        static const int nearMode = [] {
            const char* set = DEV_ENV("SCMINER_FACENEAR");
            return set ? std::atoi(set) : 1;
        }();
        const cv::Rect nearPart = faceNear & cv::Rect(0, 0, frame.cols, frame.rows);
        if (nearMode >= 1 && nearPart.width > 40 && nearPart.height > 40) {
            ScanPanel face;
            if (!noFace && readFiguresIn(frame, nearPart, face)) {
                finished(face);
                return face;
            }
        }
        if (nearMode != 1 || nearPart.area() == 0) {
            // in the app's own mode over the band the HUD stands in, which is
            // a quarter of the screen
            const cv::Rect regionBand = mode == 4 ? hudBand(frame.size()) : cv::Rect(0, 0, frame.cols, frame.rows);
            for (cv::Rect region : figureRegions(frame(regionBand))) {
                region += regionBand.tl();
                if (faceNear.area() > 0 && (region & faceNear).area() == 0) continue;
                ScanPanel face;
                if (noFace || !readFiguresIn(frame, region, face)) continue;
                finished(face);
                return face;
            }
        }
        if (mode == 1) {
            ScanPanel none;
            none.note = "face: no figures in any region";
            return none;
        }
        // No figures the face reader could read: in the app's own mode the old
        // reader is not asked after it. It has nothing to add but its cost and
        // its misreadings - in the MOLE's turret it reads 139 / 0 % / 0.01 as
        // 139 / 8 % / 8.01, at up to two and a half seconds a look.
        // Nothing the face reader could READ - which in the MOLE's turret is
        // almost every look. The same regions are looked at once more for the
        // SHAPE of a panel, and the second reader is asked what those lines
        // say. It is the last thing tried and the dearest: at most
        // LINE_PROBES lines of one look are spent finding out, and each costs
        // 50 to 60 ms.
        if (!noLines && lines && lines->ready()) {
            StageClock clock("line reader (by shape)");
            // SCMINER_PANELLINES_TRACE for the bench: what shape each region
            // offered and what the reader made of it
            static const bool trace = DEV_ENV("SCMINER_PANELLINES_TRACE") != nullptr;
            constexpr int LINE_PROBES = 3;
            const cv::Rect band = mode == 4 ? hudBand(frame.size()) : cv::Rect(0, 0, frame.cols, frame.rows);
            // Every region's shapes first, and the best few of ALL of them
            // read - not the first region's. A region is a pair of rules and
            // there are dozens of them; the one the panel is whole in is not
            // the first, and in the turret the regions before it hold the SCAN
            // RESULTS heading, which reads as a line as well as any.
            std::vector<FigureLines> shapes;
            for (cv::Rect region : figureRegions(frame(band))) {
                region += band.tl();
                if (faceNear.area() > 0 && (region & faceNear).area() == 0) continue;
                for (const FigureLines& f : figureLineCandidates(frame, region, LINE_PROBES)) {
                    bool seen = false;
                    for (const FigureLines& had : shapes) {
                        if ((had.rows[1] & f.rows[1]).area() > 0 && (had.rows[3] & f.rows[3]).area() > 0) seen = true;
                    }
                    if (!seen) shapes.push_back(f);
                }
            }
            std::sort(shapes.begin(), shapes.end(),
                      [](const FigureLines& x, const FigureLines& y) { return x.off < y.off; });
            if (trace) std::cerr << "  [lines] " << shapes.size() << " shape(s) over the band" << std::endl;
            for (int k = 0; k < (int)shapes.size() && k < LINE_PROBES; k++) {
                ScanPanel found;
                const bool got = readPanelRows(frame, *lines, shapes[k].rows, shapes[k].values, found);
                if (trace) {
                    std::cerr << "  [lines] " << shapes[k].rows[1] << " off " << shapes[k].off
                              << (got ? " READ" : " -") << found.note << std::endl;
                }
                if (!got) continue;
                nameTheOre(found, lines);
                found.note = shapeLook.note + "; by shape" + found.note;
                g_sinceFaceRead = 0;   // a rock in view is followed, as after a face reading
                return found;
            }
        }
        if (mode == 4) return shapeLook;
    }
    ScanPanel best;
    int bestTold = 0;
    for (ScanPanel& panel : scanPanelCandidates(frame)) {
        if (!panel.found) return panel;
        readOnePanel(frame, panel, ocr, glyphs);

        // One number is not a panel. The composition list pairs up as neatly
        // as the figures do and a line of it reads as a mass - 322, off "49.24
        // % SAVRILIUM (ORE) 322". What only the figures have is all four of
        // them at once: the ore, a mass worth calling a rock, a resistance and
        // an instability.
        int told = 0;
        if (!panel.stats.ore.empty()) told++;
        if (panel.stats.mass >= 100) told++;
        if (panel.stats.resistance >= 0) told++;
        if (panel.stats.instability >= 0) told++;
        // The mass is not required of a single look. It is the longest figure
        // and so the one the vote most often cannot settle, and the caller
        // reads the panel again every second and a half - a mass that failed
        // here comes in on the next look and the median picks it up.
        panel.figuresRead = told;
        if (told >= 3) {
            panel.note += ", " + std::to_string(told) + " of 4 figures";
            return panel;
        }
        if (told > bestTold) {
            bestTold = told;
            best = panel;
        }
    }
    return best;
}

}  // namespace SCMiner
