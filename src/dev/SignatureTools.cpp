// The signature scan's dev tools: the analyzer on given values, the locator,
// OCR and template reader on saved frames, the digit and pin harvests and the
// templates' pruning, the lock followed over a run of frames and what the
// scan's stages cost. Not here: the rock panel's tools (Panel*.cpp) and the
// parsing of the options (main.cpp).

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

// Prints the exact matches for given values, in the same shape SCMDB's
// signature identifier reports them - for cross-checking the table.
int runAnalyze(const std::vector<std::string>& values) {
    SCMiner::SignatureAnalyzer analyzer;
    // What the app knows while it runs, so the same question can be asked
    // here: SCMINER_SYSTEM=PYRO and SCMINER_PLACE="Pyro II (Monox)" narrow
    // the candidates the way standing at Monox does.
    if (const char* sys = DEV_ENV("SCMINER_SYSTEM")) analyzer.setSystemFilter(sys);
    // ...and SCMINER_GROUND=space|surface says what is under the ship
    if (const char* ground = DEV_ENV("SCMINER_GROUND")) {
        using Ground = SCMiner::SignatureAnalyzer::Ground;
        analyzer.setGround(std::string(ground) == "space" ? Ground::Space
                           : std::string(ground) == "surface" ? Ground::Surface : Ground::Unknown);
    }
    if (const char* place = DEV_ENV("SCMINER_PLACE")) {
        analyzer.setPlaceFilter(place);
        std::cout << "at " << place
                  << (analyzer.placeFilter().empty() ? " - the tables know no such place" : "")
                  << std::endl;
    }

    for (const auto& text : values) {
        int value = 0;
        try {
            value = std::stoi(text);
        } catch (const std::exception&) {
            std::cout << text << " -> not a number" << std::endl;
            continue;
        }

        auto results = analyzer.analyzeSignature(value);
        std::vector<SCMiner::AnalysisResult> exact;
        for (const auto& r : results) {
            if (r.difference < 1.0) exact.push_back(r);
        }
        // What the window puts on top: the first row, a near miss included
        // when nothing exact is at the place (see the sort in analyzeSignature)
        if (!results.empty()) {
            const auto& top = results.front();
            std::cout << "   top row: " << top.name
                      << (top.clusterSize > 1 ? " x" + std::to_string(top.clusterSize) : "")
                      << "  " << static_cast<int>(top.probability + 0.5) << " %"
                      << (top.inSelectedSystem ? "  [here]" : "  [not here]")
                      << (top.difference >= 1.0 ? "  (near miss, " + std::to_string(static_cast<int>(top.difference)) + " off)" : "")
                      << std::endl;
        }
        if (!analyzer.scopeName().empty()) {
            if (analyzer.outOfPlace()) {
                std::cout << "   nothing " << analyzer.scopeName()
                          << " is known for explains this - what follows is from elsewhere" << std::endl;
            }
            for (const auto& r : exact) {
                std::cout << "   " << (r.inSelectedSystem ? "[here] " : "[not here] ") << r.name << std::endl;
            }
        }

        std::cout << value << " -> ";
        if (exact.empty()) {
            const auto constellations = analyzer.decomposeAll(value, 6);
            if (constellations.empty()) {
                std::cout << "NO MATCHES";
            } else {
                std::cout << constellations.size()
                          << (constellations.size() == 1 ? " CONSTELLATION: " : " CONSTELLATIONS: ");
                for (size_t i = 0; i < constellations.size(); i++) {
                    if (i) std::cout << ", ";
                    for (size_t t = 0; t < constellations[i].terms.size(); t++) {
                        if (t) std::cout << " + ";
                        std::cout << constellations[i].terms[t].count << "x " << constellations[i].terms[t].name;
                    }
                }
            }
        } else {
            std::cout << exact.size() << (exact.size() == 1 ? " MATCH: " : " MATCHES: ");
            for (size_t i = 0; i < exact.size(); i++) {
                if (i) std::cout << ", ";
                // A combination already carries its own counts in the name
                if (exact[i].clusterSize > 0 && !exact[i].combination) std::cout << exact[i].clusterSize << "x ";
                std::cout << exact[i].name;
            }
        }
        std::cout << std::endl;
    }

    return 0;
}

// --locatecrop <x> <y> <w> <h> <frames...>: the locator over the whole search
// area against the locator over what captureSignatureCandidates hands it while
// a marker is locked - the aim box (x y w h, in the frame) and the marker, each
// with 150 px about it. Every label the whole-area look finds is taken as the
// lock in turn and has to come back from its crop; the cost of both is set
// side by side. Frames: the app's own recording (debug/recording/scan_N.mkv).
int runLocateCrop(const cv::Rect& aim, const std::vector<std::string>& files) {
    SCMiner::ScreenCapture capture;
    constexpr int MARGIN = 150;      // NEAR_SWEEP_MARGIN
    constexpr int CANDIDATES = 12;   // SCAN_CANDIDATES
    auto ms = [](std::chrono::steady_clock::time_point t) {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    };
    int frames = 0, labels = 0, again = 0, crops = 0;
    double wholeMs = 0, cropMs = 0, cropArea = 0;
    for (const std::string& file : files) {
        const cv::Mat frame = cv::imread(file, cv::IMREAD_COLOR);
        if (frame.empty()) continue;
        const cv::Rect all(0, 0, frame.cols, frame.rows);
        auto t0 = std::chrono::steady_clock::now();
        const auto whole = capture.locateSignatureLabels(frame, CANDIDATES);
        wholeMs += ms(t0);
        frames++;
        const cv::Rect aimArea =
            cv::Rect(aim.x - MARGIN, aim.y - MARGIN, aim.width + 2 * MARGIN, aim.height + 2 * MARGIN) & all;
        for (const cv::Rect& label : whole) {
            const cv::Rect lockArea(label.x - MARGIN, label.y - MARGIN, label.width + 2 * MARGIN,
                                    label.height + 2 * MARGIN);
            const cv::Rect box = (aimArea | lockArea) & all;
            t0 = std::chrono::steady_clock::now();
            const auto local = capture.locateSignatureLabels(frame(box), CANDIDATES);
            cropMs += ms(t0);
            cropArea += (double)box.area() / all.area();
            crops++;
            bool back = false;
            for (cv::Rect r : local) {
                r.x += box.x;
                r.y += box.y;
                if (std::abs(r.x - label.x) <= 3 && std::abs(r.y - label.y) <= 3 &&
                    std::abs(r.width - label.width) <= 4 && std::abs(r.height - label.height) <= 4) {
                    back = true;
                }
            }
            labels++;
            if (back) {
                again++;
            } else {
                std::cout << "  not found again: " << file << "  label " << label.x << "," << label.y << " "
                          << label.width << "x" << label.height << "  crop " << box.x << "," << box.y << " "
                          << box.width << "x" << box.height << std::endl;
            }
        }
    }
    if (frames == 0) return 1;
    std::cout << frames << " frames, " << labels << " labels: " << again << " found again in their crop" << std::endl;
    std::cout << std::fixed << std::setprecision(1) << "  whole area " << wholeMs / frames << " ms a look, crop "
              << (crops ? cropMs / crops : 0.0) << " ms (" << (crops ? 100.0 * cropArea / crops : 0.0)
              << " % of the area on average)" << std::endl;
    return again == labels ? 0 : 2;
}

// Draws the located labels onto a screenshot so the detector can be checked
// against a real full-screen capture (--locate shot.png).
int runLocateOnFiles(const std::vector<std::string>& files) {
    // The locator verifies its candidates with the pin templates, so they have
    // to be loaded here too - the app does it at startup
    SCMiner::GlyphReader reader;
    reader.loadTemplates("./glyphs");
    SCMiner::ScreenCapture capture;
    int failures = 0;

    for (const auto& file : files) {
        cv::Mat image = cv::imread(file, cv::IMREAD_COLOR);
        if (image.empty()) {
            std::cout << file << " -> could not load image" << std::endl;
            failures++;
            continue;
        }

        auto labels = capture.locateSignatureLabels(image, 12);
        std::cout << file << " -> " << labels.size() << " label(s)";

        cv::Mat marked = image.clone();
        for (size_t i = 0; i < labels.size(); i++) {
            std::cout << (i == 0 ? ": " : ", ") << labels[i].x << "," << labels[i].y
                      << " " << labels[i].width << "x" << labels[i].height;
            cv::rectangle(marked, labels[i],
                          i == 0 ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 200, 255), 2);
        }
        std::cout << std::endl;

        if (labels.empty()) {
            failures++;
        } else {
            const std::string out = std::filesystem::path(file).stem().string() + "_located.png";
            cv::imwrite(out, marked);
            std::cout << "    marked image: " << out << std::endl;
        }
    }

    return failures == 0 ? 0 : 1;
}

// Runs the OCR pipeline on saved capture images (e.g. debug/region_0.png)
// and prints what the tool would read - for tuning against real screenshots.
int runOcrOnFiles(const std::vector<std::string>& files) {
    SCMiner::OCRConfig ocrConfig;
    ocrConfig.tessdataPath = "./tessdata";
    ocrConfig.pageSegMode = 8;
    ocrConfig.minConfidence = 20.0;

    SCMiner::OCREngine ocr;
    const bool ocrReady = ocr.initialize(ocrConfig);
    if (!ocrReady) std::cerr << "Tesseract not available (no tessdata) - OCR paths stay off." << std::endl;

    SCMiner::ScreenCapture capture;
    SCMiner::SignatureAnalyzer analyzer;
    SCMiner::GlyphReader reader;
    reader.loadTemplates("./glyphs");
    // The very policy the app uses, so measurements reflect real behaviour
    auto policy = SCMiner::makeReadingPolicy(analyzer);
    auto isSignature = [&analyzer](int v) { return analyzer.isSingleSignature(v); };
    auto isSum = [&analyzer](int v) { return analyzer.isKnownSignature(v); };
    const std::vector<int> known = analyzer.knownSignatures();
    int failures = 0;

    for (const auto& file : files) {
        cv::Mat image = cv::imread(file, cv::IMREAD_COLOR);
        if (image.empty()) {
            std::cout << file << " -> could not load image" << std::endl;
            failures++;
            continue;
        }

        // Same order as the app: template reader first, Tesseract as fallback
        std::optional<int> value;
        double confidence = 0.0;
        bool viaGlyphs = false;
        SCMiner::GlyphReader::Reading glyphReading;
        if (auto glyphValue = reader.read(image, &glyphReading, isSignature, &known, isSum)) {
            // A reading that needed a hesitant glyph resolved has to be
            // cleaner than one read outright: in sun glare the digits bloat
            // into lumps that fit several templates, and letting those be
            // repaired turns a blur into a confident wrong number.
            if (SCMiner::GlyphReader::goodEnough(glyphReading) &&
                analyzer.isKnownSignature(*glyphValue)) {
                value = *glyphValue;
                confidence = glyphReading.weakest;
                viaGlyphs = true;
            }
        }
        // Same rule as the app: no digit row with a pin, no OCR
        if (!value && glyphReading.markerLikely &&
            glyphReading.pinScore >= SCMiner::GlyphReader::OCR_MIN_PIN) {
            static const bool useOcr = DEV_ENV("SCMINER_OCR") != nullptr && ocrReady;   // see the pipeline
            auto candidates = useOcr ? capture.preprocessCandidates(image) : std::vector<cv::Mat>();
            value = useOcr ? ocr.recognizeBest(candidates, policy) : std::nullopt;
            confidence = ocr.getLastConfidence();
            // The very floor the app applies - see MIN_OCR_CONFIDENCE
            if (confidence < SCMiner::MIN_OCR_CONFIDENCE) value.reset();
            // ...and the same agreement rule: Tesseract confirms the cutter
            // or it says nothing
            if (value && *value != glyphReading.value) value.reset();
        }

        std::cout << file << " -> ";
        if (value) {
            std::cout << *value;
            std::cout << " (confidence " << (int)confidence << "%" << (viaGlyphs ? ", glyphs" : ", ocr") << ")";
            auto top = analyzer.getMostLikely(*value);
            if (top.probability > 0.0) {
                // A combination already names its own counts
                std::cout << "  => " << top.name;
                if (top.clusterSize > 0) std::cout << " x" << top.clusterSize;
                if (top.difference < 1.0) std::cout << " [EXACT]";
            }
        } else {
            std::cout << "no number recognized";
            failures++;
        }
        std::cout << std::endl;
    }

    return failures == 0 ? 0 : 1;
}

// Reads saved captures with the template reader alone and shows every glyph
// with its best match - for judging the reader without Tesseract in the mix.
int runGlyphOnFiles(const std::vector<std::string>& files) {
    SCMiner::GlyphReader reader;
    std::cout << "Loaded " << reader.loadTemplates("./glyphs") << " glyph templates, "
              << SCMiner::GlyphReader::pinTemplateCount() << " pin templates." << std::endl;
    SCMiner::SignatureAnalyzer analyzer;
    int failures = 0;

    for (const auto& file : files) {
        cv::Mat image = cv::imread(file, cv::IMREAD_COLOR);
        if (image.empty()) {
            std::cout << file << " -> could not load image" << std::endl;
            failures++;
            continue;
        }

        // SCMINER_ROW_HINT=x,y,w,h reads the crop the way the pipeline reads
        // a locator candidate: told where the digit row is
        cv::Rect rowHint;
        if (const char* hintText = DEV_ENV("SCMINER_ROW_HINT")) {
            int hx = 0, hy = 0, hw = 0, hh = 0;
            if (sscanf_s(hintText, "%d,%d,%d,%d", &hx, &hy, &hw, &hh) == 4) rowHint = cv::Rect(hx, hy, hw, hh);
        }
        const cv::Rect* hint = rowHint.area() > 0 ? &rowHint : nullptr;
        SCMiner::GlyphReader::Trace trace;
        trace.wantPicture = true;
        const auto glyphs = SCMiner::GlyphReader::extractGlyphs(image, &trace, true,
                                                                SCMiner::GlyphReader::PIN_MIN_NCC, hint);
        std::cout << file << " -> plate " << trace.plate.width << "x" << trace.plate.height
                  << " luma " << static_cast<int>(trace.plateLuma) << " std " << static_cast<int>(trace.plateStd)
                  << " " << (trace.channel.empty() ? "-" : trace.channel) << " thr " << trace.threshold
                  << " pin " << static_cast<int>(trace.pinScore * 100) << "%"
                  << (trace.separator ? " sep+" : " sep-")
                  << ", " << glyphs.size() << " glyph(s)";
        if (!trace.picture.empty()) {
            // into the data folder's debug\, as --capture's picture
            const std::filesystem::path debug = SCMiner::AppPaths::data() / "debug";
            std::error_code ec;
            std::filesystem::create_directories(debug, ec);
            cv::imwrite((debug / ("glyph_" + std::filesystem::path(file).stem().string() + ".png")).string(),
                        trace.picture);
        }
        for (const auto& g : glyphs) {
            double similarity = 0.0;
            double margin = 0.0;
            const int digit = reader.classify(g, &similarity, &margin);
            std::cout << " [" << (digit < 0 ? '?' : static_cast<char>('0' + digit))
                      << " " << static_cast<int>(similarity * 100) << "%+" << static_cast<int>(margin * 100)
                      << " " << g.box.width << "x" << g.box.height << "]";
        }

        SCMiner::GlyphReader::Reading reading;
        auto value = reader.read(image, &reading, {}, nullptr, {}, hint);
        if (value) {
            std::cout << " => " << *value << " (weakest " << static_cast<int>(reading.weakest) << "%, mean "
                      << static_cast<int>(reading.mean) << "%, margin " << static_cast<int>(reading.minMargin)
                      << ", dc/pc " << static_cast<int>(reading.digitChroma) << "/"
                      << static_cast<int>(reading.pinChroma) << ", gap " << static_cast<int>(reading.commaGap * 100) << ")";
            std::string name;
            int cluster = 0;
            if (analyzer.isExactMatch(*value, name, cluster)) {
                std::cout << " " << name << " x" << cluster << " [EXACT]";
            }
        } else {
            std::cout << " => no reading";
            failures++;
        }
        std::cout << std::endl;
    }

    return failures == 0 ? 0 : 1;
}

// Cuts the digits out of captures whose value is known and stores them as
// templates (--harvest <value> <img...>). Only captures that segment into
// exactly the right number of glyphs are used, so a bad split can never
// poison the template set.

// The thousands comma stands after the first L-3 digits of an L-digit
// value, so a row of L glyphs whose widest gap sits exactly there carries
// the digits in the label's order: a pin fragment in front or a lost last
// digit - the two ways a row of the right count ends up one place off -
// both move that gap by one.
static bool commaGapFits(const std::vector<SCMiner::GlyphReader::Glyph>& glyphs, size_t digits) {
    if (glyphs.size() != digits || digits < 4) return false;
    std::vector<int> gaps;
    for (size_t i = 1; i < glyphs.size(); i++) {
        gaps.push_back(glyphs[i].box.x - glyphs[i - 1].box.br().x);
    }
    const size_t at = digits - 4;   // the gap after digit L-3, 0-based
    int widest = gaps.front();
    size_t where = 0;
    for (size_t i = 1; i < gaps.size(); i++) {
        if (gaps[i] > widest) { widest = gaps[i]; where = i; }
    }
    if (where != at) return false;
    // ...and clearly the widest: the comma adds its own width to that gap
    std::vector<int> others;
    for (size_t i = 0; i < gaps.size(); i++) {
        if (i != at) others.push_back(gaps[i]);
    }
    std::sort(others.begin(), others.end());
    const int typical = others[others.size() / 2];
    return widest >= typical + 2 && widest >= typical * 1.3;
}

int runHarvest(const std::string& digits, const std::vector<std::string>& files,
               const std::string& outDir) {
    // extractGlyphs only returns a row once it has matched the pin, so the
    // templates have to be loaded here as well
    SCMiner::GlyphReader reader;
    reader.loadTemplates("./glyphs");
    int saved = 0;
    int skipped = 0;

    SCMiner::ScreenCapture capture;
    for (const auto& file : files) {
        cv::Mat image = cv::imread(file, cv::IMREAD_COLOR);
        if (image.empty()) {
            skipped++;
            continue;
        }
        // A whole search area rather than a crop: the locator offers its
        // candidates, each is read with its row hint the way the live scan
        // reads it, and the one that reads as the value is the crop that is
        // harvested - so the templates come from exactly the pictures the
        // app will see, and a candidate that is not the marker cannot
        // teach it anything.
        cv::Rect frameHint;
        if (image.cols > 400) {
            // The app's own search area and its order - nearest the aim
            // first - when the snapshot's sidecar says what they were (see
            // sidecarGeometry); the whole picture otherwise
            const SearchArea searched = searchAreaOf(file, image.size());
            const cv::Rect area = searched.area;
            cv::Mat search = image(area);
            auto labels = capture.locateSignatureLabels(search, 12);
            nearestAimFirst(labels, searched.aimInArea);
            cv::Mat crop;
            static const bool traceHarvest = DEV_ENV("SCMINER_HARVEST_TRACE") != nullptr;
            if (traceHarvest) {
                std::cerr << "[harvest] " << file << ": area " << area.x << "," << area.y << " " << area.width
                          << "x" << area.height << ", " << labels.size() << " candidate(s)" << std::endl;
            }
            // A candidate the set cannot read yet but shaped like the label
            // - as many glyphs, the comma gap where the label puts it - is
            // what a new face looks like before it is learnt. The nearest
            // such to the aim is kept for the case that none reads.
            cv::Mat byShape;
            cv::Rect shapeHint;
            for (const auto& label : labels) {
                cv::Rect rowHint;
                if (auto row = capture.rowOf(label)) {
                    rowHint = cv::Rect(row->x - label.x, row->y - label.y, row->width, row->height);
                }
                const cv::Rect* hintHere = rowHint.area() > 0 ? &rowHint : nullptr;
                SCMiner::GlyphReader::Reading probe;
                const auto value = reader.read(search(label), &probe, {}, nullptr, {}, hintHere);
                if (traceHarvest) {
                    std::cerr << "[harvest]   candidate " << label.x << "," << label.y << " " << label.width << "x"
                              << label.height << " read " << (value ? std::to_string(*value) : std::string("-"))
                              << ", " << probe.glyphs.size() << " glyph(s)" << std::endl;
                }
                if (value && std::to_string(*value) == digits) {
                    crop = search(label).clone();
                    frameHint = rowHint;
                    break;
                }
                if (byShape.empty()) {
                    auto shapes = probe.glyphs;
                    if (shapes.size() != digits.size()) {
                        shapes = SCMiner::GlyphReader::extractGlyphs(search(label), nullptr, true,
                                                                     SCMiner::GlyphReader::PIN_MIN_NCC, hintHere);
                        if (traceHarvest) std::cerr << "[harvest]     extract gave " << shapes.size() << std::endl;
                    }
                    if (traceHarvest && shapes.size() == digits.size()) {
                        std::cerr << "[harvest]     shape fits the label: " << (commaGapFits(shapes, digits.size()) ? "yes" : "no") << std::endl;
                    }
                    if (commaGapFits(shapes, digits.size())) {
                        byShape = search(label).clone();
                        shapeHint = rowHint;
                    }
                }
            }
            if (crop.empty() && !byShape.empty()) {
                std::cout << file << " -> no candidate reads " << digits
                          << ", taking the one shaped like it nearest the aim" << std::endl;
                crop = byShape;
                frameHint = shapeHint;
            }
            if (crop.empty()) {
                std::cout << file << " -> skipped (no candidate reads " << digits << ")" << std::endl;
                skipped++;
                continue;
            }
            image = crop;
        }
        const cv::Rect* hint = frameHint.area() > 0 ? &frameHint : nullptr;

        // The row the reader itself settles on, with the value ignored -
        // the label is the one given on the command line. Only when that
        // row does not fit the label is the first pinned row tried. On the
        // panel this harvests most markers that the pinned row alone skips
        // as "5 glyphs for 4 digits".
        const bool panel = outDir.size() >= 4 && outDir.compare(outDir.size() - 4, 4, "_mfd") == 0;
        static const bool trace = DEV_ENV("SCMINER_HARVEST_TRACE") != nullptr;
        if (trace) std::cerr << "[harvest] " << file << " read..." << std::endl;
        SCMiner::GlyphReader::Reading reading;
        reader.read(image, &reading, {}, nullptr, {}, hint);
        auto glyphs = reading.glyphs;
        std::vector<int> seen = reading.digits;
        if (trace) std::cerr << "[harvest]   read gave " << glyphs.size() << " glyphs, " << seen.size() << " digits" << std::endl;
        if (glyphs.size() != digits.size()) {
            glyphs = SCMiner::GlyphReader::extractGlyphs(image, nullptr, true, SCMiner::GlyphReader::PIN_MIN_NCC, hint);
            if (trace) std::cerr << "[harvest]   extract gave " << glyphs.size() << " glyphs" << std::endl;
            seen.clear();
            for (const auto& g : glyphs) {
                if (trace) std::cerr << "[harvest]   classify glyph " << g.box.x << "," << g.box.y << " bitmap " << g.bitmap.cols << "x" << g.bitmap.rows << std::endl;
                seen.push_back(reader.classify(g, nullptr, nullptr, nullptr, panel));
            }
        }
        if (glyphs.size() != digits.size()) {
            std::cout << file << " -> skipped (" << glyphs.size() << " glyphs for "
                      << digits.size() << " digits)" << std::endl;
            skipped++;
            continue;
        }
        // The label names the digits by position, so the shapes have to BE
        // the digits in that order. A row with a pin fragment in front and
        // its last digit lost still has the right count - and every label
        // is then one place off: a pin filed as 3, a 3 as 9, a 9 as 0, a 2
        // as 0, and a set that learnt it so reads 39,000 as 30,000. So the
        // reader, with the set it has, must agree with the label on most
        // positions; the positions it disagrees on are exactly the variants
        // worth learning. With no set loaded yet nothing can be checked and
        // the row is taken as it is - that is the bootstrap, and it wants
        // looking at.
        //
        // One disagreement, not two: with two allowed, the rings of the
        // radar screen beside a 12,900 pass as 1-2-9-0-0 on three agreeing
        // zeros-and-ones and teach the set two shapes that are not digits.
        std::string seenText;
        for (size_t i = 0; i < glyphs.size(); i++) {
            seenText += seen[i] < 0 ? '?' : static_cast<char>('0' + seen[i]);
        }
        if (reader.templateCount(panel) > 0) {
            int agree = 0;
            for (size_t i = 0; i < glyphs.size(); i++) {
                if (seen[i] == digits[i] - '0') agree++;
            }
            // With the comma gap where the label puts it the shapes ARE the
            // digits in order (commaGapFits), and the set may then disagree
            // on up to three of them - that is what a face it has not learnt
            // looks like (12,000 on the night HUD reading as 28,000).
            // Without that gap, one disagreement.
            const bool shaped = commaGapFits(glyphs, digits.size());
            const int need = shaped ? (std::max)(2, static_cast<int>(glyphs.size()) - 3)
                                    : (std::max)(3, static_cast<int>(glyphs.size()) - 1);
            if (agree < need) {
                std::cout << file << " -> skipped (reader saw " << seenText << " for " << digits
                          << ", " << agree << " of " << glyphs.size() << " agree)" << std::endl;
                skipped++;
                continue;
            }
        }
        std::cout << file << " -> " << digits << " (reader saw " << seenText << ")" << std::endl;

        const std::filesystem::path path(file);
        const std::string tag = path.parent_path().filename().string() + "_" + path.stem().string();
        for (size_t i = 0; i < glyphs.size(); i++) {
            if (trace) std::cerr << "[harvest]   save " << i << " bitmap " << glyphs[i].bitmap.cols << "x" << glyphs[i].bitmap.rows << std::endl;
            if (SCMiner::GlyphReader::saveTemplate(glyphs[i], digits[i] - '0', outDir,
                                                   tag + "_" + std::to_string(i))) {
                saved++;
            }
        }
    }

    std::cout << "Harvested " << saved << " glyph(s), skipped " << skipped << " file(s)." << std::endl;
    return 0;
}

// --harvestpin [value] <files> and --harvestpin-mfd, as main.cpp reads them
int runHarvestPin(const std::string& value, const std::vector<std::string>& files, bool mfd) {
    int saved = 0;
    SCMiner::GlyphReader pinReader;   // the value check reads with the sets it has
    pinReader.loadTemplates("./glyphs");
    SCMiner::ScreenCapture pinCapture;
    const std::string pinDir = mfd ? "./glyphs_mfd" : "./glyphs";
    for (const auto& file : files) {
        cv::Mat image = cv::imread(file, cv::IMREAD_COLOR);
        const std::filesystem::path path(file);
        const std::string tag = path.parent_path().filename().string() + "_" + path.stem().string();
        if (image.empty()) {
            std::cout << file << " -> could not load" << std::endl;
            continue;
        }
        bool got = false;
        if (image.cols > 400 && !value.empty()) {
            // A whole search area: every candidate the locator offers,
            // read with its row hint, and the pin cut where the value
            // comes out. A snapshot's own area and aim, as in the
            // digit harvest, when the sidecar has them.
            const SearchArea searched = searchAreaOf(file, image.size());
            cv::Mat search = image(searched.area);
            auto labels = pinCapture.locateSignatureLabels(search, 12);
            nearestAimFirst(labels, searched.aimInArea);
            for (const auto& label : labels) {
                cv::Rect rowHint;
                if (auto row = pinCapture.rowOf(label)) {
                    rowHint = cv::Rect(row->x - label.x, row->y - label.y, row->width, row->height);
                }
                if (pinReader.harvestPin(search(label), pinDir, tag, value,
                                         rowHint.area() > 0 ? &rowHint : nullptr)) {
                    got = true;
                    break;
                }
            }
        } else {
            got = pinReader.harvestPin(image, pinDir, tag, value);
        }
        if (got) {
            saved++;
        } else {
            std::cout << file << " -> no row reading " << (value.empty() ? "as a number" : value)
                      << " with a usable pin strip, nothing harvested" << std::endl;
        }
    }
    std::cout << "Harvested " << saved << " pin template(s)." << std::endl;
    return 0;
}

// --glyphprune: the templates in ./glyphs that resemble another digit more
// than their own deleted (GlyphReader::pruneTemplates)
int runGlyphPrune() {
    SCMiner::GlyphReader reader;
    const int loaded = reader.loadTemplates("./glyphs");
    const int removed = reader.pruneTemplates(true);
    std::cout << "Pruned " << removed << " of " << loaded << " templates." << std::endl;
    return 0;
}

// Replays a sequence of frames as consecutive scans and reports how well the
// lock holds. The live path cannot be judged from single images: the question
// is not whether a frame reads, but whether the search window is still on top
// of the marker one frame later, after the view has turned. This measures
// exactly that - the match score of the last picture of the marker against the
// next frame, and how far it had travelled.
int runFollowOnFiles(const std::vector<std::string>& files) {
    SCMiner::GlyphReader reader;
    reader.loadTemplates("./glyphs");
    SCMiner::ScreenCapture capture;
    SCMiner::SignatureAnalyzer analyzer;
    auto isSignature = [&analyzer](int v) { return analyzer.isKnownSignature(v); };
    const std::vector<int> known = analyzer.knownSignatures();

    cv::Mat patch;                 // the marker as it last read
    cv::Mat previousView;          // the previous frame, for the camera shift
    cv::Rect lock;
    bool haveLock = false;
    int followed = 0, dropped = 0, confirmed = 0, totalShift = 0;
    // SCMINER_READ_LOCK=1 tries a second place to read: the rectangle the
    // follower is holding. The locator has to find a row of glyphs from
    // scratch every frame, and under the ship's light amplification it
    // often does not - while the follower sits on the marker at 0.85 and
    // above, two pixels of movement per frame, for as long as it is on
    // screen. This measures what asking the reader to look THERE as well
    // would be worth, using nothing new: the existing follower, the
    // existing reader and the same goodEnough() bar the app accepts by.
    const bool readLock = DEV_ENV("SCMINER_READ_LOCK") != nullptr;
    int fromLock = 0;

    for (const auto& file : files) {
        cv::Mat image = cv::imread(file, cv::IMREAD_COLOR);
        if (image.empty()) continue;
        const std::string name = std::filesystem::path(file).filename().string();

        // What the camera did, measured from the whole frame the way the live
        // scan does it - printed beside the marker's real movement so the
        // two can be compared. If they agree, the box can be carried by the
        // camera alone and never needs to recognise the marker again.
        double camDx = 0.0, camDy = 0.0, camResponse = 0.0;
        {
            cv::Mat grey;
            cv::cvtColor(image, grey, cv::COLOR_BGR2GRAY);
            grey.convertTo(grey, CV_32F, 1.0 / 255.0);
            if (previousView.size() == grey.size()) {
                const cv::Point2d d = cv::phaseCorrelate(previousView, grey, cv::noArray(), &camResponse);
                camDx = d.x;
                camDy = d.y;
            }
            previousView = grey;
        }

        double score = -1.0;
        int shift = -1;
        if (haveLock && !patch.empty() &&
            image.cols >= patch.cols && image.rows >= patch.rows) {
            cv::Mat corr;
            cv::Point at;
            cv::matchTemplate(image, patch, corr, cv::TM_CCOEFF_NORMED);
            cv::minMaxLoc(corr, nullptr, &score, nullptr, &at);
            if (score >= 0.65) {
                shift = static_cast<int>(std::lround(cv::norm(cv::Point(at) - lock.tl())));
                lock = cv::Rect(at.x, at.y, patch.cols, patch.rows);
                followed++;
                totalShift += shift;
            } else {
                dropped++;
            }
        }

        // A reading is what refreshes the picture the follower matches
        // against - and it has to be a reading the live scan would ACCEPT.
        // Taking every value that merely resolves against the signature table
        // lets junk read off terrain reset the template every few frames, and
        // the follow rate then says nothing about the app.
        int value = -1;
        for (const auto& label : capture.locateSignatureLabels(image, 3)) {
            SCMiner::GlyphReader::Reading reading;
            auto v = reader.read(image(label), &reading, isSignature, &known);
            if (!v || !analyzer.isKnownSignature(*v)) continue;
            if (!SCMiner::GlyphReader::goodEnough(reading)) continue;
            value = *v;
            // Track the plate, not the crop: the margin of terrain around it
            // is the part that changes when the view turns
            cv::Rect plate = reading.plate & cv::Rect(0, 0, label.width, label.height);
            if (plate.width >= 12 && plate.height >= 6) {
                lock = cv::Rect(label.x + plate.x, label.y + plate.y, plate.width, plate.height);
                patch = image(lock).clone();
            } else {
                lock = label;
                patch = image(label).clone();
            }
            haveLock = true;
            confirmed++;
            break;
        }

        // ...and, when the locator came up empty, the place the follower
        // is holding. Padded the way the locator pads its own probes: the
        // lock is the PLATE, and the map pin stands two digit-heights to
        // the left of it, outside that rectangle.
        bool lockRead = false;
        if (readLock && value < 0 && haveLock && score >= 0.65) {
            // SCMINER_LOCK_PAD=0 reads the held rectangle exactly as it is.
            // That is the interesting case: the follower is holding the very
            // crop a reading came out of, so there is nothing to pad - the
            // pin and the margin the reader needs are already inside it, and
            // padding only adds terrain and the compass ribbon below.
            static const double padScale = DEV_ENV("SCMINER_LOCK_PAD")
                ? std::atof(DEV_ENV("SCMINER_LOCK_PAD")) : 1.0;
            cv::Rect probe = lock;
            if (padScale > 0.0) {
                const int padX = (std::max)(8, (int)std::lround(lock.height * 0.5 * padScale));
                const int padY = (std::max)(2, (int)std::lround(lock.height / 12.0 * padScale));
                probe = cv::Rect(lock.x - 2 * padX, lock.y - padY,
                                 lock.width + 3 * padX, lock.height + 2 * padY);
            }
            probe &= cv::Rect(0, 0, image.cols, image.rows);
            if (probe.width > 10 && probe.height > 6) {
                SCMiner::GlyphReader::Reading reading;
                auto v = reader.read(image(probe), &reading, isSignature, &known);
                if (v && analyzer.isKnownSignature(*v) &&
                    SCMiner::GlyphReader::goodEnough(reading)) {
                    value = *v;
                    lockRead = true;
                    fromLock++;
                } else if (DEV_ENV("SCMINER_LOCK_WHY")) {
                    // Why a rectangle the follower is sitting on did not
                    // produce a reading - the interesting half of this
                    // experiment, and unanswerable from the summary alone
                    std::cout << "    [lock] " << probe.x << "," << probe.y << " "
                              << probe.width << "x" << probe.height << " -> ";
                    if (!v) std::cout << "no value";
                    else if (!analyzer.isKnownSignature(*v)) std::cout << *v << " unknown";
                    else std::cout << *v << " not good enough";
                    std::cout << "  pin " << (int)(reading.pinScore * 100)
                              << " weakest " << (int)(reading.weakest * 100)
                              << " mean " << (int)(reading.mean * 100)
                              << " glyphs " << reading.glyphCount
                              << (reading.grid ? " grid" : "")
                              << (reading.separator ? " sep" : " NOsep") << std::endl;
                }
            }
        }

        std::cout << name;
        if (camResponse > 0.0) {
            std::cout << "  camera " << std::fixed << std::setprecision(1) << camDx << ","
                      << camDy << " (r " << std::setprecision(2) << camResponse << ")";
        }
        if (score >= 0.0) {
            std::cout << "  follow " << std::fixed << std::setprecision(2) << score;
            if (shift >= 0) std::cout << " (moved " << shift << " px)";
            else std::cout << " LOST";
        } else if (!haveLock) {
            std::cout << "  no lock yet";
        }
        if (value >= 0) std::cout << "  read " << value << (lockRead ? " (from the lock)" : "");
        if (haveLock) {
            std::cout << "  @ " << lock.x << "," << lock.y
                      << " " << lock.width << "x" << lock.height;
        }
        std::cout << std::endl;
    }

    if (readLock) {
        std::cout << "\n" << fromLock
                  << " reading(s) came from the lock, which the locator had not offered"
                  << std::endl;
    }
    std::cout << "\nfollowed " << followed << ", dropped " << dropped
              << ", readings " << confirmed;
    if (followed > 0) {
        std::cout << ", average travel " << (totalShift / followed) << " px per frame";
    }
    std::cout << std::endl;
    return 0;
}

// --scanstages <frames...>: what the signature scan's stages cost, on a run of
// search-area frames off the app's own recording (debug/recording/scan_N.mkv):
// the camera-motion bands, the lock's template match over the whole area and
// over a window about the lock, and the locator over the whole area
int runScanStages(const std::vector<std::string>& files) {
    SCMiner::ScreenCapture capture;
    cv::Mat previous;
    cv::Mat patch;
    double tGrey = 0, tBands = 0, tFollowAll = 0, tFollowNear = 0, tLocate = 0;
    int n = 0;
    auto ms = [](std::chrono::steady_clock::time_point t) {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    };
    for (const std::string& file : files) {
        const cv::Mat view = cv::imread(file, cv::IMREAD_COLOR);
        if (view.empty()) continue;
        auto t0 = std::chrono::steady_clock::now();
        cv::Mat grey;
        cv::cvtColor(view, grey, cv::COLOR_BGR2GRAY);
        grey.convertTo(grey, CV_32F, 1.0 / 255.0);
        tGrey += ms(t0);
        if (!previous.empty() && previous.size() == grey.size()) {
            t0 = std::chrono::steady_clock::now();
            const int bandHeight = grey.rows / 6;
            for (int b = 0; b < 6; b++) {
                const cv::Rect strip(0, b * bandHeight, grey.cols, bandHeight);
                double response = 0.0;
                cv::phaseCorrelate(previous(strip), grey(strip), cv::noArray(), &response);
            }
            tBands += ms(t0);
            if (patch.empty()) patch = view(cv::Rect(view.cols / 2 - 60, view.rows / 2 - 20, 120, 40)).clone();
            cv::Mat corr;
            t0 = std::chrono::steady_clock::now();
            cv::matchTemplate(view, patch, corr, cv::TM_CCOEFF_NORMED);
            tFollowAll += ms(t0);
            t0 = std::chrono::steady_clock::now();
            const cv::Rect window = cv::Rect(view.cols / 2 - 210, view.rows / 2 - 170, 420, 340) & cv::Rect(0, 0, view.cols, view.rows);
            cv::matchTemplate(view(window), patch, corr, cv::TM_CCOEFF_NORMED);
            tFollowNear += ms(t0);
            t0 = std::chrono::steady_clock::now();
            capture.locateSignatureLabels(view, 8);
            tLocate += ms(t0);
            n++;
        }
        previous = grey;
    }
    if (n == 0) return 1;
    std::cout << "over " << n << " frames of " << (previous.cols) << "x" << previous.rows << ":" << std::endl;
    std::cout << "  grey + float      " << std::fixed << std::setprecision(1) << tGrey / (n + 1) << " ms" << std::endl;
    std::cout << "  6 bands motion    " << tBands / n << " ms" << std::endl;
    std::cout << "  follow, whole     " << tFollowAll / n << " ms" << std::endl;
    std::cout << "  follow, 420x340   " << tFollowNear / n << " ms" << std::endl;
    std::cout << "  locate, whole     " << tLocate / n << " ms" << std::endl;
    const SCMiner::GlyphReader::Profile& p = SCMiner::GlyphReader::profile();
    std::cout << "    of which tophats " << p.locTophatMs / n << " ms, rows " << p.locRowsMs / n << " ms, probes "
              << p.locProbeMs / n << " ms" << std::endl;
    return 0;
}

#endif  // BEDROCK_DEV_TOOLS
