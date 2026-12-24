// The 5.0 reader's bench hooks: the harvest of glyphs by the truth, the
// drawing of what was cut, the cells for learning, a line's words, and a
// look as JSON. The app's reading does not depend on any of it.

#include "PanelFive.h"

#include "DevSwitch.h"
#include "MiningHardware.h"
#include "MiningLocations.h"
#include "RockContents.h"
#include "ScanPanel.h"
#include "TextLineReader.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "PanelFiveDetail.h"

namespace SCMiner {

namespace five_detail {

Harvest* harvest() {
    static Harvest* h = []() -> Harvest* {
        const char* to = DEV_ENV("SCMINER_FIVE_HARVEST");
        if (!to) return nullptr;
        Harvest* made = new Harvest;
        made->out.open(to, std::ios::app);
        if (const char* t = DEV_ENV("SCMINER_FIVE_TRUTH")) {
            std::ifstream in(t);
            std::string row;
            std::getline(in, row);
            while (std::getline(in, row)) {
                if (!row.empty() && row.back() == '\r') row.pop_back();
                std::vector<std::string> f;
                std::stringstream ss(row);
                std::string cell;
                while (std::getline(ss, cell, ',')) f.push_back(cell);
                if (!f.empty()) made->truth[f[0]] = f;
            }
        }
        return made;
    }();
    return h;
}

}  // namespace five_detail

namespace {

// ...and a picture of the panel with what was cut, four times its size, for
// looking at (SCMINER_FIVE_DRAW=<folder>)
struct Drawing {
    cv::Mat picture;     // the panel's part of the frame
    cv::Point origin;
    std::vector<std::pair<cv::Rect, cv::Scalar>> boxes;
};
Drawing g_drawing;
std::string g_file;      // the frame being read, for the bench

// A text as a JSON string
std::string jsonText(const std::string& t) {
    std::string q = "\"";
    for (char c : t) {
        if (c == '"' || c == '\\') q += '\\';
        q += c;
    }
    return q + "\"";
}

Drawing* drawing() {
    static const bool on = DEV_ENV("SCMINER_FIVE_DRAW") != nullptr;
    return on && !g_drawing.picture.empty() ? &g_drawing : nullptr;
}

}  // namespace

namespace five_detail {

void startDrawing(const cv::Mat& bgr, const cv::Rect& part) {
    g_drawing.picture.release();
    g_drawing.boxes.clear();
    if (!DEV_ENV("SCMINER_FIVE_DRAW")) return;
    const cv::Rect safe = part & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (safe.area() <= 0) return;
    g_drawing.picture = bgr(safe).clone();
    g_drawing.origin = safe.tl();
}
void drawBox(const cv::Rect& r, const cv::Scalar& colour) {
    if (Drawing* d = drawing()) d->boxes.push_back({r - d->origin, colour});
}
void endDrawing() {
    const char* dir = DEV_ENV("SCMINER_FIVE_DRAW");
    if (!dir || g_drawing.picture.empty()) return;
    cv::Mat big;
    cv::resize(g_drawing.picture, big, cv::Size(), 4, 4, cv::INTER_NEAREST);
    for (const auto& [r, colour] : g_drawing.boxes) {
        cv::rectangle(big, cv::Rect(r.x * 4, r.y * 4, r.width * 4, r.height * 4), colour, 1);
    }
    cv::imwrite(std::string(dir) + "/" + (g_file.empty() ? std::string("frame") : g_file) + ".png", big);
    g_drawing.picture.release();
}

std::string truthOf(int column) {
    Harvest* h = harvest();
    if (!h) return "";
    const auto it = h->truth.find(h->file);
    if (it == h->truth.end() || (int)it->second.size() <= column) return "";
    return it->second[(size_t)column];
}

// The bench's harvest by the truth: a figure's glyphs placed from its right
// end one by one, each where its own shape matches best a pixel or two
// either way. The reading is not asked, so a glyph the shapes misread is cut
// where it stands. One line per glyph: file,field,index,glyph,score,right,
// top, then its cell, CELL_W wide ending where the glyph ends and GLYPH_H
// tall from where it matched.
void harvestForced(const char* field, const Line& line, int right, const std::string& truth, int firstSlack) {
    Harvest* h = harvest();
    if (!h || truth.empty() || line.ink.empty() || line.top < 0) return;
    const int baseTop = line.top - GLYPH_ABOVE;
    std::vector<std::pair<cv::Rect, double>> placed(truth.size());
    int x = right;
    for (size_t i = truth.size(); i-- > 0;) {
        const bool first = i + 1 == truth.size();
        const int slackLeft = first ? firstSlack : 2, slackRight = first ? firstSlack : 1;
        double best = -2;
        cv::Rect bestBox;
        for (const Known& k : knownGlyphs()) {
            if (k.c != truth[i]) continue;
            const cv::Rect window(x - k.cell.cols - slackLeft, baseTop - 1, k.cell.cols + slackLeft + slackRight,
                                  GLYPH_H + 2);
            if ((window & cv::Rect(0, 0, line.ink.cols, line.ink.rows)) != window) continue;
            cv::Mat result;
            cv::matchTemplate(line.ink(window), k.cell, result, cv::TM_CCOEFF_NORMED);
            double score = 0;
            cv::Point at;
            cv::minMaxLoc(result, nullptr, &score, nullptr, &at);
            if (score > best) {
                best = score;
                bestBox = cv::Rect(window.x + at.x, window.y + at.y, k.cell.cols, GLYPH_H);
            }
        }
        if (best < -1) return;   // no shape for it, or off the line
        placed[i] = {bestBox, best};
        x = bestBox.x;
    }
    for (size_t i = 0; i < truth.size(); i++) {
        const cv::Rect& b = placed[i].first;
        const cv::Rect cell(b.x + b.width - CELL_W, b.y, CELL_W, GLYPH_H);
        if ((cell & cv::Rect(0, 0, line.ink.cols, line.ink.rows)) != cell) continue;
        h->out << h->file << "," << field << "," << i << "," << truth[i] << "," << placed[i].second << ","
               << b.x + b.width << "," << b.y - line.top;
        for (int k = 0; k < CELL_W * GLYPH_H; k++) h->out << "," << line.ink(cell).at<float>(k / CELL_W, k % CELL_W);
        h->out << "\n";
    }
    h->out << std::flush;
}

// A figure as read, drawn: green where sure
void drawRead(const Line& line, const Reading& read) {
    for (const cv::Rect& b : read.boxes) drawBox(line.inFrame(b), read.sure ? cv::Scalar(0, 255, 0) : cv::Scalar(0, 0, 255));
}

// For the bench: every glyph cell of a figure as the matcher saw it, for
// learning the glyphs from (SCMINER_FIVE_CELLS=<csv>, appended). One line a
// place: file, figure, place from the left, tone mapped, the figure's text,
// the glyphs allowed there, the words before the figure, the matcher's best
// three glyphs with their scores, then the cell (cellAt) row by row.
void writeCells(const char* field, const Reading& read, int words) {
    const char* to = DEV_ENV("SCMINER_FIVE_CELLS");
    if (!to) return;
    static std::ofstream out(to, std::ios::app);
    for (size_t i = 0; i < read.places.size() && i < read.cells.size(); i++) {
        const FivePlace& p = read.places[i];
        std::vector<size_t> order(p.glyphs.size());
        for (size_t k = 0; k < order.size(); k++) order[k] = k;
        std::sort(order.begin(), order.end(), [&p](size_t a, size_t b) { return p.scores[a] > p.scores[b]; });
        out << g_file << "," << field << "," << i << "," << (panelToneMapped() ? 1 : 0) << "," << read.text << ","
            << p.glyphs << "," << words;
        for (size_t k = 0; k < 3; k++) {
            if (k < order.size()) out << "," << p.glyphs[order[k]] << "," << p.scores[order[k]];
            else out << ",,";
        }
        const cv::Mat& cell = read.cells[i];
        char value[24];
        for (int k = 0; k < cell.rows * cell.cols; k++) {
            std::snprintf(value, sizeof(value), ",%.1f", cell.at<float>(k / cell.cols, k % cell.cols));
            out << value;
        }
        out << "\n";
    }
    out << std::flush;
}

// For the bench: a line's lettering top and bottom and its words, in units
// from the labels' left edge (SCMINER_FIVE_WORDS)
std::string wordsOf(const char* name, const Line& line, double labelsX, double s) {
    if (!DEV_ENV("SCMINER_FIVE_WORDS")) return "";
    char text[64];
    std::snprintf(text, sizeof(text), "; %s %d-%d", name, line.top, line.bottom);
    std::string out = text;
    for (size_t w = 0; w < line.words.size(); w++) {
        std::snprintf(text, sizeof(text), " %.1f-%.1f", (line.origin.x + line.left(w) * line.s - labelsX) / s,
                      (line.origin.x + line.right(w) * line.s - labelsX) / s);
        out += text;
    }
    return out;
}

}  // namespace five_detail

void fiveHarvestFile(const std::string& file) {
    g_file = file;
    if (Harvest* h = harvest()) h->file = file;
}

std::string fiveLookJson(const FiveLook& look) {
    return fiveLookJson(look, fiveReadsOf(look, false));
}

std::string fiveLookJson(const FiveLook& look, const FiveReads& reads) {
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(4);
    // (`row`: the figure's reads as the tally takes them; null for the modifiers, no rows of the tally, which are
    // written as the look has them - as is the rest of the line)
    auto figure = [&](const char* name, const FiveFigure& f, const FiveRowReads* row) {
        const FiveLineRead line = row ? row->line : FiveLineRead{f.lineText, f.lineMean};
        const FiveLineRead label = row ? row->label : FiveLineRead{f.labelText, f.labelMean};
        out << ",\"" << name << "\":{\"seen\":" << (row ? row->seen : f.seen) << ",\"sure\":" << f.sure << ",\"whole\":"
            << (row ? row->whole : f.whole) << ",\"text\":" << jsonText(row ? row->text : f.text) << ",\"p\":[";
        for (size_t i = 0; i < f.places.size(); i++) {
            const FivePlace& p = f.places[i];
            out << (i ? "," : "") << "{\"g\":" << jsonText(p.glyphs) << ",\"c\":" << p.counters << ",\"s\":[";
            for (size_t k = 0; k < p.scores.size(); k++) out << (k ? "," : "") << p.scores[k];
            out << "],\"a\":[";
            for (size_t k = 0; k < p.apart.size(); k++) out << (k ? "," : "") << p.apart[k];
            out << "]}";
        }
        out << "]";
        // (l1 / b1, and t1 / f21 below: the figure a read counts for by its row's pixels, FiveLineRead::byPixels)
        if (line.certainty >= 0)
            out << ",\"lt\":" << jsonText(line.text) << ",\"lm\":" << line.certainty << ",\"ll\":" << f.lineLeast;
        if (!line.byPixels.empty()) out << ",\"l1\":" << jsonText(line.byPixels);
        if (label.certainty >= 0)
            out << ",\"bt\":" << jsonText(label.text) << ",\"bm\":" << label.certainty << ",\"bl\":" << f.labelLeast;
        if (!label.byPixels.empty()) out << ",\"b1\":" << jsonText(label.byPixels);
        out << "}";
    };
    out << "{\"seen\":" << reads.seen << ",\"tm\":" << look.toneMapped << ",\"scale\":" << look.scale
        << ",\"rw\":" << look.resWords << ",\"iw\":" << look.instWords;
    if (look.byColourOnly) out << ",\"bc\":1";
    if (look.byModel) out << ",\"bym\":1";
    figure("mass", look.mass, &reads.rows[FiveReads::MASS]);
    figure("res", look.res, &reads.rows[FiveReads::RES]);
    figure("inst", look.inst, &reads.rows[FiveReads::INST]);
    figure("volume", look.volume, &reads.rows[FiveReads::VOLUME]);
    figure("resDelta", look.resDelta, nullptr);
    figure("instDelta", look.instDelta, nullptr);
    // the ore's name, where the tally asked for it (FiveTally::asksOre)
    if (reads.ore.certainty >= 0)
        out << ",\"ore\":{\"t\":" << jsonText(reads.ore.text) << ",\"m\":" << reads.ore.certainty << "}";
    // the figures' rows on the tighter cut, where read (byTwoReadings)
    {
        std::ostringstream twice;
        twice.setf(std::ios::fixed);
        twice.precision(4);
        bool any = false;
        static const char* names[3] = {"mass", "res", "inst"};
        for (size_t k = 0; k < 3; k++) {
            const FiveLineRead& t = reads.rows[k].twice;
            if (t.certainty < 0) continue;
            twice << (any ? "," : "") << "\"" << names[k] << "\":{\"t\":" << jsonText(t.text) << ",\"m\":" << t.certainty;
            if (!t.byPixels.empty()) twice << ",\"t1\":" << jsonText(t.byPixels);
            twice << "}";
            any = true;
        }
        if (any) out << ",\"twice\":{" << twice.str() << "}";
    }
    // the third readings, where read (byTwoReadings reads the second cut)
    if (look.third.size() == 6 &&
        std::any_of(look.third.begin(), look.third.end(), [](const FiveLook::Tight& t) { return t.mean >= 0; })) {
        static const char* names[3] = {"mass", "res", "inst"};
        static const char* cuts[2] = {"x2", "f2"};
        out << ",\"third\":{";
        bool anyFigure = false;
        for (int k = 0; k < 3; k++) {
            bool anyCut = false;
            for (int v = 0; v < 2; v++) {
                // (the cut from 180 units is the tally's read; the one from 160 the look's alone)
                const FiveLook::Tight& cut = look.third[(size_t)(k * 2 + v)];
                const FiveLineRead t = v == 1 ? reads.rows[k].third : FiveLineRead{cut.text, cut.mean};
                if (t.certainty < 0) continue;
                if (!anyCut) out << (anyFigure ? "," : "") << "\"" << names[k] << "\":{";
                out << (anyCut ? "," : "") << "\"" << cuts[v] << "\":" << jsonText(t.text) << ",\"" << cuts[v]
                    << "m\":" << t.certainty;
                if (!t.byPixels.empty()) out << ",\"" << cuts[v] << "1\":" << jsonText(t.byPixels);
                anyCut = anyFigure = true;
            }
            if (anyCut) out << "}";
        }
        out << "}";
    }
    // the composition's lines as read by line, where they were
    if (std::any_of(look.list.begin(), look.list.end(), [](const FiveFigure& f) { return f.labelMean >= 0; })) {
        out << ",\"list\":[";
        for (size_t i = 0; i < look.list.size(); i++) {
            const FiveFigure& f = look.list[i];
            out << (i ? "," : "") << "{";
            if (f.labelMean >= 0)
                out << "\"bt\":" << jsonText(f.labelText) << ",\"bm\":" << f.labelMean << ",\"bl\":" << f.labelLeast;
            out << "}";
        }
        out << "]";
    }
    out << "}";
    return out.str();
}

std::string fiveCutsJson(const FiveLook& look, TextLineReader& lines, bool unread) {
    static const bool rows = DEV_ENV("SCMINER_FIVE_LABEL_ROWS") != nullptr;
    static const bool twice = DEV_ENV("SCMINER_FIVE_LABEL_TWICE") != nullptr;
    static const bool third = DEV_ENV("SCMINER_FIVE_LABEL_THIRD") != nullptr;
    static const char* names[FiveReads::ROWS] = {"mass", "res", "inst", "volume"};
    const FiveFigure* figures[FiveReads::ROWS] = {&look.mass, &look.res, &look.inst, &look.volume};
    std::ostringstream out;
    out.setf(std::ios::fixed);
    out.precision(4);
    out << "{";
    if (unread)
        out << "\"unread\":{\"bym\":" << look.byModel << ",\"cb\":" << look.colourBelowBar << ",\"ea\":"
            << look.edgeAgreed << ",\"bc\":" << look.byColourOnly << "},";
    out << "\"rows\":{";
    bool anyRow = false;
    for (int k = 0; k < FiveReads::ROWS; k++) {
        // the row's cuts: its own (the glyph reader's box), by label, tighter, stretched from 160 and from 180 units
        std::vector<std::pair<const char*, const cv::Mat*>> cuts;
        if (rows) {
            cuts.emplace_back("l", &figures[k]->row);
            cuts.emplace_back("b", &figures[k]->labelRow);
        }
        if (k < FiveReads::VOLUME && twice && (size_t)k < look.tight.size())
            cuts.emplace_back("tw", &look.tight[(size_t)k].row);
        if (k < FiveReads::VOLUME && third && look.third.size() == 6) {
            cuts.emplace_back("x2", &look.third[(size_t)k * 2].row);
            cuts.emplace_back("f2", &look.third[(size_t)k * 2 + 1].row);
        }
        const bool thin = k == FiveReads::MASS || k == FiveReads::INST;
        std::map<std::string, FiveThinAnswer> asked;   // (a row's cuts mostly read one text: its pixels asked once)
        std::ostringstream row;
        row.setf(std::ios::fixed);
        bool anyCut = false;
        for (const auto& [cut, picture] : cuts) {
            if (picture->empty()) continue;
            const TextLineReader::Line read = lines.read(*picture);
            row << (anyCut ? "," : "") << "\"" << cut << "\":{\"t\":" << jsonText(read.text) << ",\"m\":"
                << std::setprecision(4) << (float)read.mean << ",\"ms\":" << std::setprecision(1) << read.ms;
            if (thin) {
                auto known = asked.find(read.text);
                if (known == asked.end()) known = asked.emplace(read.text, fiveThinAnswer(look, k, read.text)).first;
                if (!known->second.figure.empty()) row << ",\"p1\":" << jsonText(known->second.figure);
                else row << ",\"pw\":\"" << known->second.why << "\"";
            }
            row << "}";
            anyCut = true;
        }
        if (!anyCut) continue;
        out << (anyRow ? "," : "") << "\"" << names[k] << "\":{" << row.str() << "}";
        anyRow = true;
    }
    out << "}}";
    return out.str();
}

std::string fiveTallyJson(const FiveTally& tally, const FiveReads& heard) {
    const FiveTally::Look look = FiveTally::readsOf(heard);
    const FiveTally::State state = tally.state();
    std::ostringstream out;
    out << "{\"heard\":[";
    for (int k = 0; k < FiveReads::ROWS; k++) {
        out << (k ? ",[" : "[");
        for (size_t i = 0; i < look.values[k].size(); i++) out << (i ? "," : "") << look.values[k][i];
        out << "]";
    }
    out << "],\"mods\":[";
    for (int m = 0; m < 2; m++) {
        out << (m ? ",[" : "[");
        for (size_t i = 0; i < look.modifiers[m].size(); i++)
            out << (i ? ",[" : "[") << look.modifiers[m][i].first << "," << look.modifiers[m][i].second << "]";
        out << "]";
    }
    out << "],\"settled\":[";
    for (int k = 0; k < FiveReads::ROWS; k++) out << (k ? "," : "") << state.settled[k];
    out << "],\"counts\":[";
    for (int k = 0; k < FiveReads::ROWS; k++) {
        out << (k ? ",[" : "[");
        for (size_t i = 0; i < state.counts[k].size(); i++) {
            const FiveTally::State::Value& v = state.counts[k][i];
            out << (i ? ",[" : "[") << v.value << "," << v.reads << "," << v.looks << "]";
        }
        out << "]";
    }
    out << "],\"idle\":" << state.idle << ",\"rs\":" << state.restarts;
    char kg[24];
    std::snprintf(kg, sizeof(kg), "%.3f", state.kgPerScu);
    out << ",\"kg\":" << kg << ",\"ore\":" << jsonText(state.ore) << "}";
    return out.str();
}

}  // namespace SCMiner
