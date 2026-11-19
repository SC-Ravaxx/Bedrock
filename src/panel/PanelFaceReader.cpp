// The face reader: the panel's ink cut into glyphs and words and matched
// against the HUD's own numerals (PanelFace.h) - readFaceRow, faceLinesOf,
// readFiguresIn - and the figure texts it gives (faceWhole, facePercent,
// faceTwoPlaces, volumeOfMass). Not the shape, line or Tesseract readers.

#include "ScanPanel.h"
#include "DevSwitch.h"
#include "PanelFive.h"
#include "PanelFace.h"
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

cv::Mat hudStrokeMap(const cv::Mat& bgr, int radius) {
    const cv::Mat colour = asBgr(bgr);
    cv::Mat ground;
    cv::medianBlur(colour, ground, 2 * radius + 1);
    cv::Mat diff;
    cv::absdiff(colour, ground, diff);
    std::vector<cv::Mat> planes;
    cv::split(diff, planes);
    return cv::max(planes[0], cv::max(planes[1], planes[2]));
}

namespace panel_detail {

// What stands out from its surroundings in any one colour, 0..255.
//
// Brightness alone - the brightest of the three channels - misses the HUD in
// front of a bright blue nebula: a yellow hairline is no brighter than that
// sky in its brightest channel, and white text barely. In the red channel the
// same line stands at twice the sky's level. So the vertical top-hat is taken
// in each channel and the strongest kept: a stroke counts if it is brighter
// than what is around it in any colour at all.
cv::Mat channelStructure(const cv::Mat& bgr, int tall) {
    std::vector<cv::Mat> planes;
    cv::split(bgr, planes);
    const cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, tall));
    cv::Mat best;
    for (const cv::Mat& plane : planes) {
        cv::Mat hat;
        cv::morphologyEx(plane, hat, cv::MORPH_TOPHAT, kernel);
        best = best.empty() ? hat : cv::max(best, hat);
    }
    return best;
}

}  // namespace panel_detail

PanelInk panelInk(const cv::Mat& frame, const cv::Rect& box) {
    PanelInk out;
    const cv::Mat bgr = asBgr(frame);
    const int margin = (std::max)(8, box.height / 12);
    out.area = cv::Rect(box.x - margin, box.y - margin, box.width + 2 * margin,
                        box.height + 2 * margin) & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (out.area.width < 20 || out.area.height < 20) return out;

    // Taller than a numeral, so a numeral survives the top-hat whole
    const int tall = ((std::max)(15, (int)std::lround(box.height * 0.08))) | 1;
    static const int inkMode = DEV_ENV("SCMINER_INK") ? std::atoi(DEV_ENV("SCMINER_INK")) : 0;
    if (inkMode == 1) {
        std::vector<cv::Mat> planes;
        cv::split(bgr(out.area), planes);
        cv::Mat least = cv::min(cv::min(planes[0], planes[1]), planes[2]);
        const cv::Mat kernel = cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, tall));
        cv::morphologyEx(least, out.structure, cv::MORPH_TOPHAT, kernel);
    } else {
        out.structure = channelStructure(bgr(out.area), tall);
    }
    cv::threshold(out.structure, out.ink, 0, 255, cv::THRESH_BINARY | cv::THRESH_OTSU);
    return out;
}

namespace {

struct InkPiece {
    int x0, y0, x1, y1, area;
};

// The pieces of ink in one row, joined where they stand over one another:
// the per cent sign is three pieces, a colon two
std::vector<InkPiece> inkPieces(const PanelInk& ink, const cv::Rect& local) {
    std::vector<InkPiece> pieces;
    cv::Mat labels, stats, centres;
    const int found = cv::connectedComponentsWithStats(ink.ink(local), labels, stats, centres, 8, CV_32S);
    for (int i = 1; i < found; i++) {
        const int a = stats.at<int>(i, cv::CC_STAT_AREA);
        if (a < 2) continue;
        const int x = stats.at<int>(i, cv::CC_STAT_LEFT);
        const int y = stats.at<int>(i, cv::CC_STAT_TOP);
        pieces.push_back({x, y, x + stats.at<int>(i, cv::CC_STAT_WIDTH),
                          y + stats.at<int>(i, cv::CC_STAT_HEIGHT), a});
    }
    std::sort(pieces.begin(), pieces.end(), [](const InkPiece& a, const InkPiece& b) {
        return a.x0 < b.x0;
    });
    std::vector<InkPiece> merged;
    for (const InkPiece& p : pieces) {
        if (!merged.empty()) {
            InkPiece& last = merged.back();
            const int overlap = (std::min)(last.x1, p.x1) - (std::max)(last.x0, p.x0);
            const int narrower = (std::min)(last.x1 - last.x0, p.x1 - p.x0);
            if (overlap > 0 && overlap * 5 >= narrower * 2) {
                last.x0 = (std::min)(last.x0, p.x0);
                last.y0 = (std::min)(last.y0, p.y0);
                last.x1 = (std::max)(last.x1, p.x1);
                last.y1 = (std::max)(last.y1, p.y1);
                last.area += p.area;
                continue;
            }
        }
        merged.push_back(p);
    }
    return merged;
}

// Pieces of one word into glyphs. The height is the word's own: on some
// ships the labels are set larger than the figures, and measured against
// "MASS:" every numeral of 12805 came out too short to count.
std::vector<FaceGlyph> glyphsOf(const PanelInk& ink, const cv::Rect& local,
                                const std::vector<InkPiece>& word) {
    std::vector<FaceGlyph> out;
    std::vector<int> heights;
    for (const InkPiece& p : word) {
        if (p.area >= 6) heights.push_back(p.y1 - p.y0);
    }
    if (heights.empty()) return out;
    std::sort(heights.begin(), heights.end());
    const int numeral = heights[heights.size() * 7 / 10];
    if (numeral < 5) return out;
    std::vector<int> bottoms;
    for (const InkPiece& p : word) {
        if ((p.y1 - p.y0) * 10 >= numeral * 7) bottoms.push_back(p.y1);
    }
    std::sort(bottoms.begin(), bottoms.end());
    const int baseline = bottoms.empty() ? local.height : bottoms[bottoms.size() / 2];
    const int slack = (std::max)(2, numeral / 5);

    for (const InkPiece& p : word) {
        const int h = p.y1 - p.y0;
        FaceGlyph g;
        g.box = cv::Rect(ink.area.x + local.x + p.x0, ink.area.y + local.y + p.y0, p.x1 - p.x0, h);
        if (h * 10 >= numeral * 7) {
            if (std::abs(p.y1 - baseline) > slack) continue;   // off the line
            if (h * 10 > numeral * 14) continue;               // taller than any glyph
            const cv::Rect cut(p.x0, p.y0, p.x1 - p.x0, h);
            cv::Mat shape;
            cv::resize(ink.structure(local)(cut), shape, cv::Size(FACE_W, FACE_H), 0, 0,
                       cv::INTER_AREA);
            shape.convertTo(shape, CV_32F);
            shape -= cv::mean(shape)[0];
            const double length = cv::norm(shape);
            if (length < 1e-3) continue;
            g.shape = shape / length;
            out.push_back(g);
        } else if (h * 10 <= numeral * 4 && std::abs(p.y1 - baseline) <= slack &&
                   (p.x1 - p.x0) * 2 <= numeral) {
            g.stop = true;       // sits on the line and is tiny: a full stop
            out.push_back(g);
        }
    }
    return out;
}

}  // namespace

std::vector<FaceGlyph> faceGlyphs(const PanelInk& ink, const cv::Rect& row) {
    const cv::Rect r = row & ink.area;
    if (r.width < 4 || r.height < 4 || ink.ink.empty()) return {};
    const cv::Rect local(r.x - ink.area.x, r.y - ink.area.y, r.width, r.height);
    return glyphsOf(ink, local, inkPieces(ink, local));
}

// The words of one row, each cut into glyphs by its own measure
std::vector<std::vector<FaceGlyph>> faceWords(const PanelInk& ink, const cv::Rect& row) {
    std::vector<std::vector<FaceGlyph>> out;
    const cv::Rect r = row & ink.area;
    if (r.width < 4 || r.height < 4 || ink.ink.empty()) return out;
    const cv::Rect local(r.x - ink.area.x, r.y - ink.area.y, r.width, r.height);
    const std::vector<InkPiece> pieces = inkPieces(ink, local);
    std::vector<int> widths;
    for (const InkPiece& p : pieces) {
        if (p.area >= 6) widths.push_back(p.x1 - p.x0);
    }
    if (widths.empty()) return out;
    std::sort(widths.begin(), widths.end());
    const int wide = widths[widths.size() / 2];
    std::vector<InkPiece> word;
    auto flush = [&]() {
        if (word.empty()) return;
        std::vector<FaceGlyph> glyphs = glyphsOf(ink, local, word);
        if (!glyphs.empty()) out.push_back(glyphs);
        word.clear();
    };
    for (const InkPiece& p : pieces) {
        if (!word.empty() && p.x0 - word.back().x1 > wide * 9 / 10) flush();
        word.push_back(p);
    }
    flush();
    return out;
}

// ---------------------------------------------------------------------------
// The figures in the HUD's own face.
//
// Tesseract is made for print and this is not print: numerals thirteen pixels
// tall, a zero with a stroke through it, a glow around every glyph. It reads
// mass, resistance and instability all right in about one frame of nine:
// "0 %" comes back as 8, 9 or 2, "0.00" not at all, 5,359 as 9,359. So every
// glyph is compared with numerals harvested from the HUD itself, and a glyph
// that is not clearly one of them is not guessed at.

namespace {

constexpr double FACE_MIN_SCORE = 0.70;
constexpr double FACE_MIN_MARGIN = 0.04;

char faceClassOf(const cv::Mat& shape, double& score, double& margin) {
    // Each glyph has several shapes in the table - a numeral looks a little
    // different over a dark sky and a bright one - so the margin that says
    // how sure the answer is lies between the best shape of the best glyph
    // and the best shape of any OTHER glyph, not the runner-up shape
    std::map<char, double> bestOf;
    for (int t = 0; t < PANEL_FACE_COUNT; t++) {
        const cv::Mat templ(FACE_H, FACE_W, CV_32F, const_cast<float*>(PANEL_FACE[t].shape));
        const double s = shape.dot(templ);
        auto it = bestOf.find(PANEL_FACE[t].glyph);
        if (it == bestOf.end() || s > it->second) bestOf[PANEL_FACE[t].glyph] = s;
    }
    char glyph = '?';
    double best = -2, second = -2;
    for (const auto& entry : bestOf) {
        if (entry.second > best) {
            second = best;
            best = entry.second;
            glyph = entry.first;
        } else if (entry.second > second) {
            second = entry.second;
        }
    }
    score = best;
    margin = best - second;
    return glyph;
}

std::string withoutLeadingStops(const std::string& text) {
    size_t at = 0;
    while (at < text.size() && text[at] == '.') at++;
    return text.substr(at);
}

}  // namespace

namespace panel_detail {

// "12805" and nothing else
float faceWhole(const std::string& read) {
    const std::string t = withoutLeadingStops(read);
    if (t.empty() || t.size() > 7) return -1;
    for (char c : t) {
        if (c < '0' || c > '9') return -1;
    }
    return (float)std::atof(t.c_str());
}

// "84%" and nothing else
float facePercent(const std::string& read) {
    const std::string t = withoutLeadingStops(read);
    if (t.size() < 2 || t.size() > 4 || t.back() != '%') return -1;
    for (size_t i = 0; i + 1 < t.size(); i++) {
        if (t[i] < '0' || t[i] > '9') return -1;
    }
    return (float)std::atof(t.c_str());
}

// A volume read off the panel held against the rock's mass. Over 1,395
// readings of every seat recorded the rocks weighed 143 to 1,514 kg an SCU,
// so a volume outside 50 to 5,000 kg an SCU is none of this rock's - and a
// thousandth of it may be: under one SCU the panel writes thousandths,
// "364.01m SCU", which a reader that cannot tell the m (the face reader, the
// old one) reads as 364.01 SCU. `thousandths` says the m was seen, and only
// a thousandth is taken then; `orThousandths` lets a reading that did not see
// it be one where only that fits. -1 for neither; the volume as read where
// the mass is not known, unless it is in thousandths.
float volumeOfMass(float volume, float mass, bool thousandths, bool orThousandths) {
    if (volume <= 0) return -1;
    if (thousandths) volume /= 1000.0f;
    if (mass <= 0) return thousandths ? -1 : volume;
    auto fits = [&](float v) {
        const float perScu = mass / v;
        return perScu >= 50.0f && perScu <= 5000.0f;
    };
    if (fits(volume)) return volume;
    if (!thousandths && orThousandths && fits(volume / 1000.0f)) return volume / 1000.0f;
    return -1;
}

// "13.86" - with nothing after it when `exact`, and anything after it when
// not (the volume is followed by the letters of SCU)
float faceTwoPlaces(const std::string& read, bool exact) {
    const std::string t = withoutLeadingStops(read);
    const size_t stop = t.find('.');
    if (stop == std::string::npos || stop == 0 || stop > 6 || t.size() < stop + 3) return -1;
    for (size_t i = 0; i < stop + 3; i++) {
        if (i == stop) continue;
        if (t[i] < '0' || t[i] > '9') return -1;
    }
    if (exact && t.size() != stop + 3) return -1;
    return (float)std::atof(t.substr(0, stop + 3).c_str());
}

}  // namespace panel_detail

std::string readFaceRow(const PanelInk& ink, const cv::Rect& row) {
    std::string out;
    for (const FaceGlyph& g : faceGlyphs(ink, row)) {
        if (g.stop) {
            out += '.';
            continue;
        }
        double score = 0, margin = 0;
        const char c = faceClassOf(g.shape, score, margin);
        out += (score >= FACE_MIN_SCORE && margin >= FACE_MIN_MARGIN) ? c : '?';
    }
    return out;
}

namespace {

// A run of glyphs with no wide gap in it: a label, a figure, a word.
struct FaceToken {
    int x0 = 0, x1 = 0;
    std::string text;
    cv::Rect box;
    std::vector<cv::Mat> shapes;      // one per glyph of text, empty for a stop
    std::vector<cv::Rect> boxes;      // one per glyph of text, in the frame
};

std::vector<FaceToken> faceTokens(const std::vector<std::vector<FaceGlyph>>& words) {
    std::vector<FaceToken> out;
    for (const std::vector<FaceGlyph>& word : words) {
        FaceToken t;
        t.x0 = word.front().box.x;
        t.box = word.front().box;
        for (const FaceGlyph& g : word) {
            char c = '.';
            if (!g.stop) {
                double score = 0, margin = 0;
                const char best = faceClassOf(g.shape, score, margin);
                c = (score >= FACE_MIN_SCORE && margin >= FACE_MIN_MARGIN) ? best : '?';
                if (DEV_ENV("SCMINER_FACE_TRACE")) {
                    std::cout << "      glyph at " << g.box.x << "," << g.box.y << " " << g.box.width << "x" << g.box.height << ": best " << best << " " << score << ", margin " << margin << std::endl;
                }
            }
            t.text += c;
            t.box |= g.box;
        }
        t.x1 = t.box.x + t.box.width;
        out.push_back(t);
    }
    return out;
}

bool isLabel(const FaceToken& t) {
    int unknown = 0;
    for (char c : t.text) {
        if (c == '?') unknown++;
    }
    return unknown >= 2;
}

}  // namespace

// A line of text in a region, and its words read in the face.
struct FaceLine {
    cv::Rect rect;                    // frame coordinates
    std::vector<FaceToken> tokens;
};

// The lines of a region, out of its own ink - built piece by piece rather
// than from where the ink is thick enough across the whole width. A band
// across the width runs two lines together wherever a speck of rock or the
// glow of a glyph bridges the gap between them, and then a numeral of one
// line is read as part of the next: 13.86 came back as 1.86 that way. A piece
// belongs to the line it overlaps, and nothing between two lines joins them.

namespace {

// One glyph cell of a word: its columns and rows in the word's mask
struct Cell {
    int x0, x1;
};

// What a stretch of columns of a word is, in the face - and how sure
char classifyCell(const PanelInk& ink, const cv::Mat& mask, const cv::Rect& wordInArea, int x0, int x1,
                  double& score, double& margin, cv::Rect& box, cv::Mat& shapeOut) {
    int top = mask.rows, bottom = -1;
    for (int y = 0; y < mask.rows; y++) {
        if (cv::countNonZero(mask.row(y).colRange(x0, x1)) > 0) {
            top = (std::min)(top, y);
            bottom = (std::max)(bottom, y);
        }
    }
    score = -2;
    margin = 0;
    if (bottom < top) return '?';
    box = cv::Rect(wordInArea.x + x0, wordInArea.y + top, x1 - x0, bottom - top + 1);
    cv::Mat shape;
    cv::resize(ink.structure(box), shape, cv::Size(FACE_W, FACE_H), 0, 0, cv::INTER_AREA);
    shape.convertTo(shape, CV_32F);
    shape -= cv::mean(shape)[0];
    const double length = cv::norm(shape);
    if (length < 1e-3) return '?';
    shape /= length;
    shapeOut = shape;
    return faceClassOf(shape, score, margin);
}

}  // namespace

std::vector<FaceLine> faceLinesOf(const PanelInk& ink) {
    std::vector<FaceLine> out;
    if (ink.ink.empty()) return out;
    cv::Mat labels, stats, centres;
    const int found = cv::connectedComponentsWithStats(ink.ink, labels, stats, centres, 8, CV_32S);
    const int tallest = (std::max)(12, ink.area.height / 8);

    struct Comp {
        int x0, y0, x1, y1, area, id;
    };
    std::vector<Comp> comps;
    for (int i = 1; i < found; i++) {
        const int a = stats.at<int>(i, cv::CC_STAT_AREA);
        const int w = stats.at<int>(i, cv::CC_STAT_WIDTH);
        const int h = stats.at<int>(i, cv::CC_STAT_HEIGHT);
        if (a < 2 || h > tallest || w > ink.area.width / 2) continue;
        const int x = stats.at<int>(i, cv::CC_STAT_LEFT);
        const int y = stats.at<int>(i, cv::CC_STAT_TOP);
        comps.push_back({x, y, x + w, y + h, a, i});
    }
    // Lines: the tall pieces decide where they are, the small ones join them
    std::sort(comps.begin(), comps.end(), [](const Comp& a, const Comp& b) {
        return (a.y1 - a.y0) > (b.y1 - b.y0);
    });
    struct Span {
        int y0, y1;
        std::vector<Comp> members;
    };
    std::vector<Span> spans;
    for (const Comp& c : comps) {
        const int h = c.y1 - c.y0;
        Span* home = nullptr;
        for (Span& sp : spans) {
            const int overlap = (std::min)(sp.y1, c.y1) - (std::max)(sp.y0, c.y0);
            if (overlap * 2 >= (std::min)(h, sp.y1 - sp.y0)) {
                home = &sp;
                break;
            }
        }
        if (!home) {
            if (h < 5) continue;
            spans.push_back({c.y0, c.y1, {}});
            home = &spans.back();
        }
        home->members.push_back(c);
    }
    std::sort(spans.begin(), spans.end(), [](const Span& a, const Span& b) { return a.y0 < b.y0; });

    for (Span& sp : spans) {
        std::vector<Comp>& members = sp.members;
        std::sort(members.begin(), members.end(), [](const Comp& a, const Comp& b) { return a.x0 < b.x0; });
        std::vector<int> heights;
        for (const Comp& c : members) {
            if (c.area >= 6) heights.push_back(c.y1 - c.y0);
        }
        if (heights.empty()) continue;
        std::sort(heights.begin(), heights.end());
        const int typical = heights[heights.size() * 7 / 10];
        if (typical < 5) continue;

        // Words: a gap of half a glyph's height between two pieces ends one.
        // Not against the pieces' widths: a colon's dots and the specks of a rock
        // are narrow, and a gap that small comes between the 0 and the per cent
        // sign of "0%"
        std::vector<std::vector<Comp>> words;
        int reach = -1000000;
        for (const Comp& c : members) {
            if (words.empty() || c.x0 - reach > (std::max)(3, typical / 2)) words.push_back({});
            words.back().push_back(c);
            reach = (std::max)(reach, c.x1);
        }

        FaceLine line;
        int lineTop = sp.y0, lineBottom = sp.y1;
        for (const std::vector<Comp>& word : words) {
            int x0 = word.front().x0, x1 = 0, y0 = 1000000, y1 = 0;
            for (const Comp& c : word) {
                x0 = (std::min)(x0, c.x0);
                x1 = (std::max)(x1, c.x1);
                y0 = (std::min)(y0, c.y0);
                y1 = (std::max)(y1, c.y1);
            }
            lineTop = (std::min)(lineTop, y0);
            lineBottom = (std::max)(lineBottom, y1);
            const cv::Rect wordBox(x0, y0, x1 - x0, y1 - y0);

            // The word's numeral height and its line, from its own pieces
            std::vector<int> hs;
            for (const Comp& c : word) {
                if (c.area >= 6) hs.push_back(c.y1 - c.y0);
            }
            if (hs.empty()) continue;
            std::sort(hs.begin(), hs.end());
            const int H = hs[hs.size() * 7 / 10];
            std::vector<int> bottoms;
            for (const Comp& c : word) {
                if ((c.y1 - c.y0) * 10 >= H * 7) bottoms.push_back(c.y1);
            }
            std::sort(bottoms.begin(), bottoms.end());
            const int baseline = bottoms.empty() ? y1 : bottoms[bottoms.size() / 2];

            // Full stops first, as pieces of their own. Left in, a stop sits
            // in the column next to the numeral before it and the two are
            // read as one glyph - the 3 of 13.86 came out that way, a glyph
            // taller than any numeral and like none of them. A stop is small
            // and square and sits on the line; the lower ring of a per cent
            // sign is too big to be one.
            std::vector<int> stops;
            std::map<int, cv::Rect> boxesAt;              // x, where in the frame
            cv::Mat mask = cv::Mat::zeros(wordBox.size(), CV_8U);
            for (const Comp& c : word) {
                const int h = c.y1 - c.y0, w = c.x1 - c.x0;
                if (h * 10 <= H * 3 + 10 && w * 10 <= H * 3 + 10 &&
                    std::abs(c.y1 - baseline) <= (std::max)(2, H / 5)) {
                    stops.push_back((c.x0 + c.x1) / 2 - wordBox.x);
                    boxesAt[stops.back()] = cv::Rect(c.x0 + ink.area.x, c.y0 + ink.area.y, w, h);
                    continue;
                }
                if (c.area * 20 < H * H) continue;        // a speck, not a stroke
                mask.setTo(255, labels(wordBox) == c.id);
            }
            std::vector<int> columns(wordBox.width);
            for (int x = 0; x < wordBox.width; x++) columns[x] = cv::countNonZero(mask.col(x));

            const double T = 0.72 * H;
            std::vector<Cell> runs;
            for (int x = 0; x < wordBox.width;) {
                if (columns[x] == 0) {
                    x++;
                    continue;
                }
                int e = x;
                while (e < wordBox.width && columns[e] > 0) e++;
                runs.push_back({x, e});
                x = e;
            }

            FaceToken token;
            token.x0 = wordBox.x + ink.area.x;
            bool first = true;
            std::vector<std::pair<int, char>> glyphs;      // x, what
            std::map<int, cv::Mat> shapesAt;              // x, its shape
            std::function<void(int, int, int)> emit = [&](int a, int b, int depth) {
                double score = 0, margin = 0;
                cv::Rect box;
                cv::Mat shape;
                const char best = classifyCell(ink, mask, wordBox, a, b, score, margin, box, shape);
                if (box.width <= 0) return;
                const bool sure = score >= FACE_MIN_SCORE && margin >= FACE_MIN_MARGIN;
                if (!sure && (b - a) > T * 1.35 && depth < 4) {
                    // Two glyphs that touch: cut where they are thinnest
                    const int from = a + (int)std::lround(T * 0.3);
                    const int to = b - (int)std::lround(T * 0.3);
                    int cut = -1, least = 1 << 30;
                    for (int x = from; x < to; x++) {
                        if (columns[x] < least) {
                            least = columns[x];
                            cut = x;
                        }
                    }
                    if (cut > a && cut < b) {
                        emit(a, cut, depth + 1);
                        emit(cut + (least == 0 ? 1 : 0), b, depth + 1);
                        return;
                    }
                }
                if (DEV_ENV("SCMINER_FACE_TRACE")) {
                    std::cout << "      glyph at " << box.x + ink.area.x << "," << box.y + ink.area.y << " "
                              << box.width << "x" << box.height << ": best " << best << " " << score
                              << ", margin " << margin << std::endl;
                }
                glyphs.push_back({a, sure ? best : '?'});
                shapesAt[a] = shape;
                const cv::Rect inFrame(box.x + ink.area.x, box.y + ink.area.y, box.width, box.height);
                boxesAt[a] = inFrame;
                token.box = first ? inFrame : (token.box | inFrame);
                first = false;
            };
            for (const Cell& r : runs) emit(r.x0, r.x1, 0);
            for (int x : stops) glyphs.push_back({x, '.'});
            std::sort(glyphs.begin(), glyphs.end(),
                      [](const std::pair<int, char>& a, const std::pair<int, char>& b) { return a.first < b.first; });
            for (const auto& g : glyphs) {
                token.text += g.second;
                token.shapes.push_back(g.second == '.' ? cv::Mat() : shapesAt[g.first]);
                token.boxes.push_back(boxesAt[g.first]);
            }
            if (first) continue;          // nothing but stops
            token.x1 = token.box.x + token.box.width;
            line.tokens.push_back(token);
        }
        if (line.tokens.empty()) continue;
        line.rect = cv::Rect(ink.area.x, ink.area.y + lineTop, ink.area.width, lineBottom - lineTop);
        out.push_back(line);
    }
    return out;
}

bool readFiguresIn(const cv::Mat& frame, const cv::Rect& region, ScanPanel& panel) {
    const PanelInk ink = panelInk(frame, region);
    if (ink.ink.empty()) return false;

    const std::vector<FaceLine> lines = faceLinesOf(ink);
    if (lines.size() < 3) return false;

    // The figures a line could hold of one kind: a word that reads as the
    // format, with its label somewhere to its left. The label is only asked to
    // be a word of three glyphs or more - what it reads as does not matter.
    // MASS: came back as ?4?5. over a bright rock, its A and S close enough to
    // a 4 and a 5, and specks of rock run into a label's left end and move it.
    struct Figure {
        const FaceToken* label;
        const FaceToken* value;
        float v;
    };
    auto figuresOf = [](const FaceLine& line, int kind) {
        std::vector<Figure> out;
        for (size_t k = 1; k < line.tokens.size(); k++) {
            const FaceToken& t = line.tokens[k];
            const float v = kind == 0 ? faceWhole(t.text) : kind == 1 ? facePercent(t.text)
                                                                    : faceTwoPlaces(t.text, true);
            if (v < 0) continue;
            const int H = (std::max)(6, t.box.height);
            for (size_t j = k; j-- > 0;) {
                const FaceToken& l = line.tokens[j];
                if (l.text.size() < 3) continue;
                if (l.x1 <= t.x0 && t.x0 - l.x1 <= H * 12) out.push_back({&l, &t, v});
                break;
            }
        }
        return out;
    };
    std::vector<std::vector<Figure>> figures[3];
    for (int kind = 0; kind < 3; kind++) {
        for (const FaceLine& line : lines) figures[kind].push_back(figuresOf(line, kind));
    }

    // Mass, then resistance, then instability, in that order down the panel -
    // but not always on consecutive lines: the charge arc beside the panel
    // writes OPTIMAL at the height of the gap between two of them, and noise
    // makes lines of its own. The three figures stand under one another, left
    // edges together, a line's pitch apart.
    for (size_t i = 0; i < lines.size(); i++) {
      for (const Figure& fm : figures[0][i]) {
        if (fm.v < 1) continue;
        for (size_t j = i + 1; j < lines.size() && j <= i + 3; j++) {
          for (const Figure& fr : figures[1][j]) {
            for (size_t q = j + 1; q < lines.size() && q <= j + 3; q++) {
              for (const Figure& fi : figures[2][q]) {
        const FaceToken& massT = *fm.value;
        const FaceToken& resT = *fr.value;
        const FaceToken& instT = *fi.value;
        const int H = (std::max)({6, massT.box.height, instT.box.height});
        const int glyph = (std::max)(4, H * 3 / 4);
        const int values = (std::max)({massT.x0, resT.x0, instT.x0}) -
                           (std::min)({massT.x0, resT.x0, instT.x0});
        if (values > glyph * 2) continue;
        const int b0 = massT.box.y + massT.box.height;
        const int b1 = resT.box.y + resT.box.height;
        const int b2 = instT.box.y + instT.box.height;
        const int p0 = b1 - b0, p1 = b2 - b1;
        if (p0 < H || p1 < H || p0 > H * 3 || p1 > H * 3) continue;
        if (std::abs(p0 - p1) * 10 > (std::max)(p0, p1) * 3) continue;
        const FaceLine& a = lines[i];
        const FaceLine& c = lines[q];
        // the labels' left edge: the middle one of the three, as noise
        // stretches a label to the left and never to the right
        int labelEdge = (std::max)({(std::min)(fm.label->x0, fr.label->x0),
                                    (std::min)((std::max)(fm.label->x0, fr.label->x0), fi.label->x0)});
        labelEdge = (std::max)(labelEdge, massT.x0 - H * 16);
        const FaceToken* massL = fm.label;
        const float mass = fm.v, res = fr.v, inst = fi.v;

        panel.found = true;
        panel.stats.mass = mass;
        panel.stats.resistance = res;
        panel.stats.instability = inst;
        panel.stats.resistanceAdjusted = printedInColour(asBgr(frame), resT.box);
        panel.box = cv::Rect(cv::Point(labelEdge, (std::min)(massL->box.y, massT.box.y)),
                             cv::Point((std::max)({massT.x1, resT.x1, instT.x1}), b2));
        panel.headRule = a.rect.y;
        panel.bodyRule = c.rect.y + c.rect.height;
        // the ore's line is the one above, from the labels' edge on
        if (i >= 1) {
            const FaceLine& above = lines[i - 1];
            if (a.rect.y - (above.rect.y + above.rect.height) < a.rect.height * 3) {
                panel.oreRow = cv::Rect(labelEdge - 2, above.rect.y,
                                        (std::max)(10, ink.area.x + ink.area.width - labelEdge), above.rect.height);
            }
        }
        // the volume is on one of the next lines: "COMP.  21.30 SCU"
        for (size_t k = q + 1; k < lines.size() && k < q + 5; k++) {
            for (size_t t = 1; t < lines[k].tokens.size(); t++) {
                const float read = faceTwoPlaces(lines[k].tokens[t].text, false);
                if (read < 0 || read >= 1000.0f) continue;
                // (in thousandths where the mass says so: it reads no m)
                const float scu = volumeOfMass(read, panel.stats.mass, false, true);
                if (scu > 0) {
                    panel.stats.scu = scu;
                    break;
                }
            }
            if (panel.stats.scu > 0) break;
        }
        panel.note += "; face \"" + massT.text + "\" \"" + resT.text + "\" \"" + instT.text + "\"";
        return true;
              }
            }
          }
        }
      }
    }
    return false;
}

std::vector<std::pair<cv::Rect, std::string>> faceLinesIn(const cv::Mat& frame, const cv::Rect& region) {
    std::vector<std::pair<cv::Rect, std::string>> out;
    for (const FaceLine& line : faceLinesOf(panelInk(frame, region))) {
        std::string text;
        for (const FaceToken& t : line.tokens) text += (text.empty() ? "" : " | ") + t.text;
        out.push_back({line.rect, text});
    }
    return out;
}

std::vector<FaceLineInfo> faceLinesDetailed(const cv::Mat& frame, const cv::Rect& region) {
    std::vector<FaceLineInfo> out;
    for (const FaceLine& line : faceLinesOf(panelInk(frame, region))) {
        FaceLineInfo info;
        info.rect = line.rect;
        for (const FaceToken& t : line.tokens) info.tokens.push_back({t.text, t.box, t.shapes, t.boxes});
        out.push_back(info);
    }
    return out;
}

}  // namespace SCMiner
