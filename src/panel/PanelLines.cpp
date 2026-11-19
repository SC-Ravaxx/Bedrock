// The 4.10 panel's rows read by line with the TextLineReader: the figure
// lines found, each row's label and figure (readPanelByLines, readPanelRows),
// the volume and the ore's name by line. Not the glyph readers.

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

std::vector<FigureLines> figureLineCandidates(const cv::Mat& frame, const cv::Rect& region, int most) {
    std::vector<FigureLines> out;
    const std::vector<FaceLineInfo> lines = faceLinesDetailed(frame, region);
    if (lines.size() < 3) return out;
    // A line that could be a label and a figure: a word of three glyphs or
    // more, and a shorter word after it on the same line. Which is
    // readFiguresIn's own pairing with the one test left out that the MOLE's
    // turret fails - what the second word READS as.
    struct Pair {
        cv::Rect label, value;
    };
    auto pairsOf = [](const FaceLineInfo& line) {
        std::vector<Pair> out;
        for (size_t k = 1; k < line.tokens.size(); k++) {
            const cv::Rect& v = line.tokens[k].box;
            const size_t glyphs = line.tokens[k].boxes.size();
            if (glyphs < 1 || glyphs > 7) continue;
            const int H = (std::max)(6, v.height);
            for (size_t j = k; j-- > 0;) {
                const cv::Rect& l = line.tokens[j].box;
                if (line.tokens[j].boxes.size() < 3) continue;
                if (l.x + l.width <= v.x && v.x - (l.x + l.width) <= H * 12) out.push_back({l, v});
                break;
            }
        }
        return out;
    };
    std::vector<std::vector<Pair>> pairs;
    pairs.reserve(lines.size());
    for (const FaceLineInfo& line : lines) pairs.push_back(pairsOf(line));

    const cv::Rect screen(0, 0, frame.cols, frame.rows);
    for (size_t i = 0; i + 2 < lines.size(); i++) {
      for (const Pair& pm : pairs[i]) {
        for (size_t j = i + 1; j < lines.size() && j <= i + 3; j++) {
          for (const Pair& pr : pairs[j]) {
            for (size_t q = j + 1; q < lines.size() && q <= j + 3; q++) {
              for (const Pair& pi : pairs[q]) {
        // ...standing under one another, their figures' left edges together,
        // an even pitch apart: readFiguresIn's tests exactly
        const int H = (std::max)({6, pm.value.height, pi.value.height});
        const int glyph = (std::max)(4, H * 3 / 4);
        const int values = (std::max)({pm.value.x, pr.value.x, pi.value.x}) -
                           (std::min)({pm.value.x, pr.value.x, pi.value.x});
        if (values > glyph * 2) continue;
        const int b0 = pm.value.y + pm.value.height;
        const int b1 = pr.value.y + pr.value.height;
        const int b2 = pi.value.y + pi.value.height;
        const int p0 = b1 - b0, p1 = b2 - b1;
        if (p0 < H || p1 < H || p0 > H * 3 || p1 > H * 3) continue;
        if (std::abs(p0 - p1) * 10 > (std::max)(p0, p1) * 3) continue;
        // the labels' left edge: the middle of the three, as noise stretches
        // a label to the left and never to the right
        int left = (std::max)({(std::min)(pm.label.x, pr.label.x),
                               (std::min)((std::max)(pm.label.x, pr.label.x), pi.label.x)});
        left = (std::max)(left, pm.value.x - H * 16);
        const int right = (std::max)({pm.value.x + pm.value.width, pr.value.x + pr.value.width,
                                      pi.value.x + pi.value.width});
        if (right - left < H * 3) continue;
        // the line the second reader is given: the label and its figure, with
        // a little sky over and under so no stroke is cut off
        const int pad = (std::max)(2, H / 3);
        auto row = [&](const cv::Rect& v, const cv::Rect& l) {
            const int top = (std::min)(v.y, l.y) - pad;
            const int tall = (std::max)(v.y + v.height, l.y + l.height) + pad - top;
            return cv::Rect(left - pad, top, right + pad - (left - pad), tall) & screen;
        };
        FigureLines found;
        found.values = {pm.value, pr.value, pi.value};
        found.rows[1] = row(pm.value, pm.label);
        found.rows[2] = row(pr.value, pr.label);
        found.rows[3] = row(pi.value, pi.label);
        // the ore's name is the line above, when one stands close enough over
        // the mass
        found.rows[0] = cv::Rect(left - pad, found.rows[1].y - p0, found.rows[1].width, found.rows[1].height) & screen;
        if (i >= 1) {
            const cv::Rect& up = lines[i - 1].rect;
            if (found.rows[1].y - up.y <= p0 * 2 && found.rows[1].y > up.y) {
                found.rows[0] = cv::Rect(left - pad, up.y, (std::max)(right, up.x + up.width) + pad - (left - pad),
                                         up.height) & screen;
            }
        }
        found.off = std::abs(p0 - p1) / (double)H + values / (double)glyph;
        out.push_back(found);
              }
            }
          }
        }
      }
    }
    std::sort(out.begin(), out.end(), [](const FigureLines& x, const FigureLines& y) { return x.off < y.off; });
    // one block per place: several pairings of the same three lines are one panel
    std::vector<FigureLines> kept;
    for (const FigureLines& f : out) {
        bool seen = false;
        for (const FigureLines& had : kept) {
            if ((had.rows[1] & f.rows[1]).area() > 0 && (had.rows[3] & f.rows[3]).area() > 0) seen = true;
        }
        if (seen) continue;
        kept.push_back(f);
        if ((int)kept.size() >= most) break;
    }
    return kept;
}

std::vector<cv::Rect> panelFigureLines(const ScanPanel& panel, const cv::Size& frame) {
    std::vector<cv::Rect> rows;
    const bool trusted = panel.labels.x >= 0 && panel.labelScale > 0;
    const cv::Point at = trusted ? panel.labels : panel.tryLabels;
    const double s = trusted ? panel.labelScale : panel.tryScale;
    if (at.x < 0 || s <= 0) return rows;
    const PanelLayout& layout = layoutOf(trusted ? panel.labelGlyph : panel.tryGlyph);
    const PanelFont& font = layout.font ? *layout.font : PROSPECTOR_FONT;
    const double tall = font.digitH * s;
    const int pad = (std::max)(2, (int)std::lround(tall * 0.55));
    const cv::Rect screen(0, 0, frame.width, frame.height);
    for (int r = -1; r <= 2; r++) {
        // The ore's name is a word, and a long one runs past where the
        // figures end; the rows below it are sheared a little further left
        // with every row on the MOLE's turret.
        const double room = r < 0 ? 150.0 : 72.0;
        const double shear = layout.valueShear * (r < 0 ? 0 : r);
        const int left = at.x - (int)std::lround(SHAPE_LABEL_INSET * s);
        const int right = at.x + (int)std::lround((layout.valueDx + shear + room) * s);
        const int bottom = at.y + (int)std::lround((layout.firstBottom + layout.rowPitch * r) * s);
        rows.push_back(cv::Rect(left, bottom - (int)std::lround(tall) - pad, right - left,
                                (int)std::lround(tall) + 2 * pad) &
                       screen);
    }
    return rows;
}

namespace {

// A panel line as the second reader gives it back - "MASS: 173",
// "RESISTANCE:  56% ", "INSTABILITY:5.81" - split into the label it names
// itself with and the figure beside it.
//
// The label is the gate. The geometry that placed the row is only as sure as
// the label column's match, and a reader handed a figure alone has nothing to
// check itself against: a box half a row out reads "MASS7", which would pass
// as a mass of 7. So the line has to carry the word AND the colon the game
// writes after it.
bool labelledFigure(const std::string& text, const std::string& label, std::string& figure) {
    std::string tight;
    for (char c : text) {
        if (c != ' ') tight += (char)std::toupper((unsigned char)c);
    }
    // The same panel writes MASS: RES: INST: on one HUD and MASS:
    // RESISTANCE: INSTABILITY: on another, so the colon is asked to be near
    // the start of the line rather than just past the short label -
    // INSTABILITY: puts it at eleven.
    const size_t colon = tight.find_first_of(":;");
    if (colon == std::string::npos || colon == 0 || colon > 14) return false;
    if (tight.compare(0, label.size(), label) != 0) return false;
    figure = tight.substr(colon + 1);
    return !figure.empty();
}

// ...and the mass with the thousands separator the HUD sets on a big rock
float lineWhole(const std::string& figure) {
    std::string bare;
    for (char c : figure) {
        if (c != ',') bare += c;
    }
    return faceWhole(bare);
}

// How sure a line has to read to be taken. The word, the colon and the
// figure's format are the gate; this only keeps out a line the net itself
// was guessing at. The turret's own rows read at 0.86 to 0.96.
constexpr double LINE_SURE = 0.60;
constexpr double LINE_ORE_SURE = 0.70;   // a name has no format to be gated by
// How clear the shapes must have been about a numeral for the second reader
// to have to agree with it. See readPanelRows.
constexpr float SHAPES_CLEAR = 0.10f;

// The numerals of a figure as the shapes named them, left to right, each with
// its lead over the next likeliest numeral. Every glyph but the per cent sign
// left a likeness behind; the full stop and the '?' of a row that ran into
// something unreadable are not glyphs.
std::vector<std::pair<char, float>> shapeNumerals(const PanelFigure& figure) {
    std::vector<std::pair<char, float>> out;
    size_t k = 0;
    for (char c : figure.text) {
        if (c == '.' || c == '?' || c == '%') continue;
        if (k >= figure.likeness.size()) break;
        const std::array<float, 10>& l = figure.likeness[k++];
        int top = 0;
        for (int d = 1; d < 10; d++) {
            if (l[d] > l[top]) top = d;
        }
        float second = -1e9f;
        for (int d = 0; d < 10; d++) {
            if (d != top && l[d] > second) second = l[d];
        }
        out.push_back({(char)('0' + top), l[top] - second});
    }
    return out;
}

// How many numerals a white figure holds, counted off its ink rather than
// read: from its first lit column to its last, in the font's advances. A
// numeral is six units wide and nine apart, a 1 two units, so n numerals
// span from 2 + 9 (n - 1) to 6.3 + 9 (n - 1) units and the count rounds
// clear of the next. In the darkest channel, where the coloured fringes the
// MOLE's pilot seat draws its figures with (blue left, red right, 17
// November 2026) drop out with the orange labels. 0 where the box does not
// say it clearly: too little between the figure and its ground, the figure
// not starting at the box's left edge, or anything lit after it.
int numeralsInBox(const cv::Mat& bgr, const cv::Rect& box, double advance, cv::Rect* ink = nullptr) {
    const cv::Rect safe = box & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (advance < 3 || safe.width < advance * 4 || safe.height < 4) return 0;
    const cv::Mat grey = channelGrey(bgr(safe), 0);
    std::vector<float> column(safe.width, 0.0f);
    for (int y = 0; y < grey.rows; y++) {
        const float* p = grey.ptr<float>(y);
        for (int x = 0; x < grey.cols; x++) column[x] = (std::max)(column[x], p[x]);
    }
    std::vector<float> sorted = column;
    std::sort(sorted.begin(), sorted.end());
    const float ground = sorted[sorted.size() / 10];
    const float peak = sorted[sorted.size() * 97 / 100];
    if (peak - ground < 50.0f) return 0;
    const float bar = ground + 0.45f * (peak - ground);
    int first = -1, last = -1;
    for (int x = 0; x < (int)column.size(); x++) {
        if (column[x] < bar) continue;
        if (first < 0) {
            if (x > advance * 1.5) return 0;
            first = last = x;
            continue;
        }
        if (x - last > advance) return 0;
        last = x;
    }
    if (first < 0 || (int)column.size() - 1 - last < advance) return 0;
    if (ink) {
        // ...and the rows its ink stands in
        int top = -1, bottom = -1;
        for (int y = 0; y < grey.rows; y++) {
            const float* p = grey.ptr<float>(y);
            for (int x = first; x <= last; x++) {
                if (p[x] < bar) continue;
                if (top < 0) top = y;
                bottom = y;
                break;
            }
        }
        *ink = cv::Rect(safe.x + first, safe.y + (std::max)(0, top), last - first + 1, (std::max)(1, bottom - top + 1));
    }
    return (int)std::lround((last - first + 1 - 0.48 * advance) / advance) + 1;
}

}  // namespace

std::string oreByLine(const cv::Mat& frame, const cv::Rect& row, TextLineReader& lines) {
    // The last name is kept while the row looks the same. Reading it costs as
    // much as a figure, and an ore's name does not change while the rock does
    // not - the Tesseract path keeps it the same way.
    static cv::Mat lastRow;
    static std::string lastOre;
    static int reused = 0;
    if (!lines.ready()) return "";
    const cv::Mat bgr = asBgr(frame);
    const cv::Rect safe = row & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (safe.width < 24 || safe.height < 8) return "";
    cv::Mat small;
    cv::cvtColor(bgr(safe), small, cv::COLOR_BGR2GRAY);
    cv::resize(small, small, cv::Size(128, 12), 0, 0, cv::INTER_AREA);
    small.convertTo(small, CV_32F);
    // A row that read as no name is kept for three looks, not eight: a name
    // lost to a glint should come back soon, but one that never reads - a
    // short form no mineral begins with - should not cost a line every look.
    if (!lastRow.empty() && reused < (lastOre.empty() ? 3 : 8) &&
        cv::norm(small, lastRow, cv::NORM_L1) / (double)small.total() < 6.0) {
        reused++;
        return lastOre;
    }
    const TextLineReader::Line name = lines.read(bgr(safe));
    lastOre = name.mean >= LINE_ORE_SURE ? snapOreName(name.text) : std::string();
    if (DEV_ENV("SCMINER_PANELLINES_TRACE")) {
        std::cerr << "  [lines] ore row " << safe << " read '" << name.text << "' mean " << name.mean << " -> '"
                  << lastOre << "'" << std::endl;
    }
    lastRow = small;
    reused = 0;
    return lastOre;
}

namespace {

// readPanelRows, with the numerals the mass's box shows (numeralsInBox) - 0
// where that is not known - and the mass's row cut where its ink ends, to
// read it once more where the whole row read another count
bool readRowsHeld(const cv::Mat& frame, TextLineReader& lines, const std::array<cv::Rect, 4>& rows,
                  const std::array<cv::Rect, 3>& values, ScanPanel& panel, int massNumerals,
                  const cv::Rect& massTight);

// How sure the second reader must be of the volume's line to be taken with
// nothing beside it; with the shapes reading the same volume it is LINE_SURE
constexpr double LINE_VOLUME_ALONE = 0.90;

// The volume, "33.38 SCU" at the right of the COMPOSITION row, read by line
// as well, for a look the second reader read: in the MOLE's pilot seat on
// his 5,120 x 1,440 HDR screen most looks go that way, and of 88 looks on 17
// November 2026 (13:46:52 to 13:49:23) 7 carried the SCU. The word SCU is
// the gate, as MASS: is for the mass, and the figure has to be two places
// and nothing more; it is held against the mass, and against the shapes
// read at the same place: taken where they read the same volume, or where
// they read none that fits and the line is sure of itself.
void volumeByLine(const cv::Mat& frame, TextLineReader& lines, const PanelLayout& layout, const cv::Point& labels,
                  double s, ScanPanel& panel) {
    const PanelFont& font = layout.font ? *layout.font : PROSPECTOR_FONT;
    const double tall = font.digitH * s;
    const int pad = (std::max)(2, (int)std::lround(tall * 0.55));
    const int bottom = labels.y + (int)std::lround(layout.scuBottom * s);
    // from left of a volume of three whole numerals to past the U of SCU
    const int left = labels.x + (int)std::lround((layout.scuLastCentre - 50) * s);
    const int right = labels.x + (int)std::lround((layout.scuLastCentre + 38) * s);
    const cv::Rect row = cv::Rect(left, bottom - (int)std::lround(tall) - pad, right - left,
                                  (int)std::lround(tall) + 2 * pad);
    if (row.x <= 0 || row.y <= 0 || row.x + row.width >= frame.cols || row.y + row.height >= frame.rows) return;
    const cv::Mat bgr = asBgr(frame);
    const TextLineReader::Line line = lines.read(bgr(row));
    std::string tight;
    for (char c : line.text) {
        if (c != ' ') tight += (char)std::toupper((unsigned char)c);
    }
    char note[160];
    float read = -1;
    if (line.mean >= LINE_SURE && tight.size() > 3 && tight.compare(tight.size() - 3, 3, "SCU") == 0) {
        read = faceTwoPlaces(tight.substr(0, tight.size() - 3), true);
    }
    const float volume = volumeOfMass(read, panel.stats.mass, false, false);
    if (volume <= 0) {
        std::snprintf(note, sizeof(note), "; lines: no volume in '%.24s' (%.2f)", line.text.c_str(), line.mean);
        panel.note += note;
        return;
    }
    // The shapes at the same place, in the darkest channel about it: where
    // the layout says, then a little further left, as the shape reader tries
    // it (see readPanelByShapeInk)
    const cv::Rect about = cv::Rect(labels.x + (int)std::lround((layout.scuLastCentre - 75) * s),
                                    bottom - (int)std::lround(30 * s), (int)std::lround(140 * s),
                                    (int)std::lround(45 * s)) &
                           cv::Rect(0, 0, frame.cols, frame.rows);
    float theirs = -1;
    if (about.width > 0 && about.height > 0) {
        const cv::Mat darkest = channelGrey(bgr(about), 0);
        for (const double shift : {0.0, 2.5, 5.0}) {
            ShapeRow found;
            const float v = volumeOfMass(volumeEndingAt(darkest, nullptr, labels - about.tl(), s, layout, font,
                                                        layout.scuLastCentre - shift, found),
                                         panel.stats.mass, false, false);
            if (v > 0) {
                theirs = v;
                break;
            }
        }
    }
    const bool agreed = theirs > 0 && std::fabs(theirs - volume) < 0.005f;
    static const double alone =
        DEV_ENV("SCMINER_VOLUME_ALONE") ? std::atof(DEV_ENV("SCMINER_VOLUME_ALONE")) : LINE_VOLUME_ALONE;
    if (!agreed && (theirs > 0 || line.mean < alone)) {
        std::snprintf(note, sizeof(note), "; lines: %.2f SCU (%.2f) where the shapes read %.2f", volume, line.mean,
                      theirs);
        panel.note += note;
        return;
    }
    panel.stats.scu = volume;
    std::snprintf(note, sizeof(note), "; lines: %.2f SCU (%.2f)%s", volume, line.mean, agreed ? ", the shapes too" : "");
    panel.note += note;
}

}  // namespace

bool readPanelByLines(const cv::Mat& frame, TextLineReader& lines, ScanPanel& panel) {
    const std::vector<cv::Rect> found = panelFigureLines(panel, frame.size());
    if (found.size() != 4) return false;
    const std::array<cv::Rect, 4> rows{found[0], found[1], found[2], found[3]};
    // The figure half of each row, for the colour test: from where the layout
    // says the figure starts to the end of the row, the row's full height.
    //
    // Not the numerals' own height on their baseline, though that sounds
    // tighter: it turns a white 0 % on the Golem into "printed in colour" -
    // that HUD grows and shrinks with the view, the layout's baseline sits a
    // few pixels off, and a box as tall as the numerals then catches the red
    // instability under them. The full row brings the ground in instead, and
    // the mass is the control for that (see readPanelRows): on all 24 bench
    // panels for the line reader it gave the colour the other readers gave.
    // What it cannot tell is a green resistance over a sunlit red rock bright
    // enough to colour the mass's box too; none is on file.
    const bool trusted = panel.labels.x >= 0 && panel.labelScale > 0;
    const PanelLayout& layout = layoutOf(trusted ? panel.labelGlyph : panel.tryGlyph);
    const double s = trusted ? panel.labelScale : panel.tryScale;
    const int at = (trusted ? panel.labels.x : panel.tryLabels.x) + (int)std::lround(layout.valueDx * s);
    std::array<cv::Rect, 3> values{};
    for (int r = 0; r < 3; r++) {
        const int left = at + (int)std::lround(layout.valueShear * r * s);
        values[r] = cv::Rect(left, rows[r + 1].y, (std::max)(1, rows[r + 1].x + rows[r + 1].width - left),
                             rows[r + 1].height) &
                    cv::Rect(0, 0, frame.cols, frame.rows);
    }
    // The mass's numerals counted off its ink: the second reader reads the
    // pilot seat's figures with their coloured fringes, and now and then a
    // fringe as a numeral of its own - 11,294 as 111,294 and 112,943, 8,966
    // as 89,667 (17 November 2026, 3 of 52 line looks). From two units left
    // of where the layout starts the figure, so a first numeral a pixel
    // early is not cut. In that seat only: over the turret's, the Golem's
    // and the Prospector's recordings the count was off where the line was
    // right, on 18 of 6,700 bench frames (the turret's 1,042 kg counted as
    // five numerals).
    const PanelFont& font = layout.font ? *layout.font : PROSPECTOR_FONT;
    const int massLeft = at - (int)std::lround(2 * s);
    const cv::Rect massBox =
        cv::Rect(massLeft, rows[1].y, (std::max)(1, rows[1].x + rows[1].width - massLeft), rows[1].height) &
        cv::Rect(0, 0, frame.cols, frame.rows);
    cv::Rect massInk;
    const int massNumerals =
        &layout == &COCKPIT_4103_PANEL ? numeralsInBox(asBgr(frame), massBox, font.advance * s, &massInk) : 0;
    // ...and the row about where that ink stands, cut a numeral past its
    // end, for reading it once more where the whole row read another count
    // (his snapshot 13:49:20: 111,294 off the whole row)
    cv::Rect massTight;
    if (massNumerals > 0 && massInk.area() > 0) {
        const int right = (std::min)(rows[1].x + rows[1].width,
                                     massInk.x + massInk.width + (int)std::lround(font.advance * s));
        const int pad = (std::max)(2, (int)std::lround(font.digitH * s * 0.55));
        massTight = cv::Rect(rows[1].x, massInk.y - pad, right - rows[1].x, massInk.height + 2 * pad);
    }
    if (DEV_ENV("SCMINER_PANELLINES_TRACE")) {
        std::cerr << "  [lines] mass box " << massBox << " numerals " << massNumerals << " ink " << massInk
                  << " row again " << massTight << std::endl;
    }
    if (!readRowsHeld(frame, lines, rows, values, panel, massNumerals, massTight)) return false;
    // ...and its volume, in the pilot seat of 4.10.3 (see volumeByLine)
    if (&layout == &COCKPIT_4103_PANEL) {
        volumeByLine(frame, lines, layout, trusted ? panel.labels : panel.tryLabels, s, panel);
    }
    return true;
}

bool readPanelRows(const cv::Mat& frame, TextLineReader& lines, const std::array<cv::Rect, 4>& rows,
                   const std::array<cv::Rect, 3>& values, ScanPanel& panel) {
    return readRowsHeld(frame, lines, rows, values, panel, 0, cv::Rect());
}

namespace {

bool readRowsHeld(const cv::Mat& frame, TextLineReader& lines, const std::array<cv::Rect, 4>& rows,
                  const std::array<cv::Rect, 3>& values, ScanPanel& panel, int massNumerals,
                  const cv::Rect& massTight) {
    if (!lines.ready()) return false;
    for (size_t i = 1; i < rows.size(); i++) {
        if (rows[i].width < 24 || rows[i].height < 8) return false;
    }
    // A panel running off the side of the screen has its figures cut, and a
    // cut mass is still a whole number: a turret panel slides sideways with
    // the turret, and 16,754 cut after its third numeral reads as a clean
    // 167 - with the resistance and the instability, which stand a little
    // further left and are shorter, whole beside it. So a panel whose mass
    // row reaches the edge of the picture is not read by line; the looks
    // after it, as the panel comes back, will read it whole.
    if (rows[1].x <= 0 || rows[1].x + rows[1].width >= frame.cols) {
        panel.note += "; lines: the mass runs off the screen";
        return false;
    }
    StageClock clockAll("line reader");
    const cv::Mat bgr = asBgr(frame);
    double ms = 0;
    // The mass first and alone: a look at a column that is not a panel then
    // costs one line, not four.
    std::string lastText;
    auto figureOf = [&](int row, const char* label, std::string& figure) {
        const TextLineReader::Line line = lines.read(bgr(rows[row]));
        ms += line.ms;
        lastText = line.text;
        if (line.mean < LINE_SURE) return false;
        return labelledFigure(line.text, label, figure);
    };
    std::string figures[3];
    char note[200];
    if (!figureOf(1, "MASS", figures[0])) {
        std::snprintf(note, sizeof(note), "; lines: no mass in '%.40s', %.0f ms", lastText.c_str(), ms);
        panel.note += note;
        return false;
    }
    float mass = lineWhole(figures[0]);
    // ...as many numerals as its box shows (numeralsInBox), where it shows
    // that clearly; a mass with a thousands separator is not counted. Read
    // with another count, the row is read once more cut where the ink ends.
    auto numerals = [](const std::string& text) {
        int n = 0;
        for (char c : text) n += c >= '0' && c <= '9' ? 1 : 0;
        return n;
    };
    if (massNumerals > 0 && mass > 0 && figures[0].find(',') == std::string::npos &&
        numerals(figures[0]) != massNumerals) {
        const std::string whole = figures[0];
        bool again = false;
        if (massTight.width >= 24 && massTight.height >= 8) {
            const TextLineReader::Line line = lines.read(bgr(massTight & cv::Rect(0, 0, bgr.cols, bgr.rows)));
            ms += line.ms;
            if (DEV_ENV("SCMINER_PANELLINES_TRACE")) {
                std::cerr << "  [lines] mass again " << massTight << " read '" << line.text << "' mean " << line.mean
                          << std::endl;
            }
            std::string figure;
            again = line.mean >= LINE_SURE && labelledFigure(line.text, "MASS", figure) &&
                    figure.find(',') == std::string::npos && numerals(figure) == massNumerals && lineWhole(figure) > 0;
            if (again) {
                figures[0] = figure;
                mass = lineWhole(figure);
            }
        }
        std::snprintf(note, sizeof(note), "; lines: mass '%.12s' has %d numerals where its box holds %d%s",
                      whole.c_str(), numerals(whole), massNumerals, again ? ", read again" : "");
        panel.note += note;
        if (!again) return false;
    }
    float resistance = -1, instability = -1;
    if (mass > 0) {
        if (figureOf(2, "RES", figures[1])) resistance = facePercent(figures[1]);
        if (resistance >= 0 && figureOf(3, "INST", figures[2])) instability = faceTwoPlaces(figures[2], true);
    }
    if (mass <= 0 || resistance < 0 || resistance > 100 || instability <= 0) {
        std::snprintf(note, sizeof(note), "; lines: %.0f/%.0f/%.2f in '%.40s', %.0f ms", mass, resistance, instability,
                      lastText.c_str(), ms);
        panel.note += note;
        return false;
    }
    // Where the shapes looked at this same place and were clear about a
    // numeral of the MASS, the second reader has to have that numeral there
    // too. It is a general reader, and this HUD's zero is slashed: on the
    // Golem it read 9,570 as 9,578 where the shapes, cut from this very font,
    // had the 0 clear of the next likeliest by 0.12. The bar is 0.10 because
    // the shapes are not always right either - they read 39,245 as 30,245
    // with the 0 clear by 0.059, where the second reader had it right. On the
    // 24 bench panels for the line reader, 3 of them wrong, this turns away
    // one wrong reading and no right one.
    //
    // The mass only. It is the one figure every HUD prints in white, which
    // is what the shapes read well; the resistance and the instability are
    // green or red, and there the shapes are sure of the wrong numeral as
    // often as not - held to them as well, the Golem lost eight right
    // readings for two wrong ones (14.89 thrown out because the shapes were
    // sure by 0.35 of a 1 where the 8 stood).
    //
    // Where the shapes did not look at this place - the lines found by shape
    // on the screen - there is nothing to hold the reading to, and this lets
    // it through.
    for (int r = 0; r < 1; r++) {
        std::string mine;
        for (char c : figures[r]) {
            if (c >= '0' && c <= '9') mine += c;
        }
        const std::vector<std::pair<char, float>> theirs = shapeNumerals(panel.figures[r]);
        for (size_t k = 0; k < theirs.size() && k < mine.size(); k++) {
            if (theirs[k].second < SHAPES_CLEAR || theirs[k].first == mine[k]) continue;
            std::snprintf(note, sizeof(note), "; lines: %s '%.12s' has %c where the shapes are sure of %c (%.3f)",
                          r == 0 ? "mass" : r == 1 ? "resistance" : "instability", figures[r].c_str(), mine[k],
                          theirs[k].first, theirs[k].second);
            panel.note += note;
            return false;
        }
    }
    const std::string ore = oreByLine(frame, rows[0], lines);
    // The column is proven: the three labels, their colons and their three
    // formats stood where it said they would. A column only SEEN before is
    // now the panel's own, so the glance has a place to come back to.
    if (panel.labels.x < 0) {
        panel.labels = panel.tryLabels;
        panel.labelScale = panel.tryScale;
        panel.labelGlyph = panel.tryGlyph;
    }
    panel.stats.mass = mass;
    panel.stats.resistance = resistance;
    panel.stats.instability = instability;
    // Green or red rather than white: the laser has already had its say on
    // this resistance, and the view must not read it as the rock's own.
    if (values[1].width > 2 && values[1].height > 2) {
        // Over the figure itself, and nothing else. The three figures are one
        // size, so a value box taller than the mass's has caught something
        // that is not the figure, such as sunlit red rock that makes a white
        // figure read as printed in colour. Cut to the mass's height from the
        // BOTTOM, which is the line the numerals stand on.
        cv::Rect ink = values[1];
        const int tall = (std::max)(4, (std::min)(ink.height, values[0].height));
        ink.y = ink.y + ink.height - tall;
        ink.height = tall;
        // ...and the mass is the control: where the ground is bright enough
        // to colour anything, it colours the mass too.
        panel.stats.resistanceAdjusted = printedInColour(bgr, ink) && !printedInColour(bgr, values[0]);
        if (DEV_ENV("SCMINER_PANELLINES_TRACE")) {
            std::cerr << "  [lines] colour: mass " << values[0] << " " << printedInColour(bgr, values[0]) << "  res "
                      << values[1] << " -> " << ink << " " << printedInColour(bgr, ink) << std::endl;
        }
    }
    panel.stats.ore = ore;
    // The figures are the second reader's now, and what the shapes made of
    // the same place comes out of the panel. The app hands a panel whose mass
    // carries the shapes' likeness to the PanelSteadier - which would sum the
    // very reading that just failed, start again on every look, and after
    // sixteen of them take the rock off the screen. A line reading goes the
    // way a face reading goes.
    for (PanelFigure& figure : panel.figures) figure = PanelFigure();
    panel.found = true;
    panel.figuresRead = 3 + (ore.empty() ? 0 : 1);
    panel.confidence = 1.0;
    panel.box = rows[1] | rows[3];
    panel.oreRow = rows[0];
    std::snprintf(note, sizeof(note), "; lines: %.0f kg %.0f%% %.2f%s%s, %.0f ms", mass, resistance, instability,
                  ore.empty() ? "" : " ", ore.c_str(), ms);
    panel.note += note;
    return true;
}

}  // namespace

}  // namespace SCMiner
