// The 5.0 panel's composition list: each line's share, ore and quality read
// by glyphs and by line (readFiveList), and the qualities an ore can have.
// Not the figures above it.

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
#include <iostream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "PanelFiveDetail.h"

namespace SCMiner {

namespace {

// How well a text fits a figure's glyphs, placed from its right end one by
// one as the harvest places them: the worst glyph's match, -1 where a glyph
// has no shape or falls off the line
double fitOf(const Line& line, int right, const std::string& text) {
    if (line.ink.empty() || line.top < 0 || text.empty()) return -1;
    const int baseTop = line.top - GLYPH_ABOVE;
    int x = right;
    double worst = 1;
    for (size_t i = text.size(); i-- > 0;) {
        const bool first = i + 1 == text.size();
        const int slackLeft = 2, slackRight = first ? 2 : 1;
        double best = -2;
        int at = x;
        for (const Known& k : knownGlyphs()) {
            if (k.c != text[i]) continue;
            const cv::Rect window(x - k.cell.cols - slackLeft, baseTop - 1, k.cell.cols + slackLeft + slackRight,
                                  GLYPH_H + 2);
            if ((window & cv::Rect(0, 0, line.ink.cols, line.ink.rows)) != window) continue;
            cv::Mat result;
            cv::matchTemplate(line.ink(window), k.cell, result, cv::TM_CCOEFF_NORMED);
            double score = 0;
            cv::Point p;
            cv::minMaxLoc(result, nullptr, &score, nullptr, &p);
            if (score > best) {
                best = score;
                at = window.x + p.x;
            }
        }
        if (best < -1) return -1;
        worst = (std::min)(worst, best);
        x = at;
    }
    return worst;
}

// Whether a figure is written in green (Positive, 64,224,49; about
// 207,254,117 in the recordings): its brightest pixels well greener than red
// and blue. White writing has the three alike.
bool greenOf(const cv::Mat& bgr, const cv::Rect& word) {
    const cv::Rect r = word & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (r.area() <= 0) return false;
    std::vector<cv::Vec3b> px;
    for (int y = r.y; y < r.y + r.height; y++) {
        for (int x = r.x; x < r.x + r.width; x++) px.push_back(bgr.at<cv::Vec3b>(y, x));
    }
    std::sort(px.begin(), px.end(), [](const cv::Vec3b& a, const cv::Vec3b& b) {
        return (std::max)({a[0], a[1], a[2]}) > (std::max)({b[0], b[1], b[2]});
    });
    const size_t n = (std::max)((size_t)1, px.size() * 3 / 10);
    double b = 0, g = 0, red = 0;
    for (size_t i = 0; i < n; i++) {
        b += px[i][0];
        g += px[i][1];
        red += px[i][2];
    }
    return (g - (std::max)(red, b)) / (double)n > 25.0;
}

}  // namespace

std::vector<FiveListLine> readFiveList(const cv::Mat& frame, const ScanPanel& panel, const std::vector<int>* qualities) {
    std::vector<FiveListLine> out;
    if (frame.empty() || panel.labels.x < 0 || panel.labelScale <= 0 || knownGlyphs().empty()) return out;
    const double s = panel.labelScale;
    const int L = panel.labels.x, T = panel.labels.y;
    const Layout& lay = layoutOf(panel.labels, frame.size());
    auto X = [&](double u) { return (int)std::lround(L + u * s); };
    auto Y = [&](double u) { return (int)std::lround(T + u * s); };
    // the list's ink, and its lines cut out of it
    const cv::Rect part = cv::Rect(cv::Point(X(lay.listLeft - 16), Y(lay.listTop - 12)),
                                   cv::Point(X(lay.listLeft + lay.listEnd + 16), Y(lay.listTop + 7.5 * lay.listPitch))) &
                          cv::Rect(0, 0, frame.cols, frame.rows);
    if (part.width < 100 * s || part.height < 2 * lay.listPitch * s) return out;
    const cv::Mat ink = inkOf(bgrOf(frame)(part), s);
    auto lineOf = [&](double top) {
        const cv::Rect r = cv::Rect(cv::Point(X(lay.listLeft - 8), Y(top - 4)),
                                    cv::Point(X(lay.listLeft + lay.listEnd + 8), Y(top + CAP + 4))) -
                           part.tl();
        return lineAt(ink, r, s, 12.0);
    };
    static const double sureScore = envOr("SCMINER_FIVE_SCORE", 0.80);
    static const double sureMargin = envOr("SCMINER_FIVE_MARGIN", 0.3);
    double brightest = 0;
    g_listWords.clear();
    for (int row = 0; row < 7; row++) {
        const Line line = lineOf(lay.listTop + row * lay.listPitch);
        g_listWords += wordsOf(("row" + std::to_string(row)).c_str(), line, X(lay.listLeft) - part.x, s);
        // A line of the list begins with its share at the labels' edge. Over a
        // bright rock the ground's ink can join the share's word on its left
        // (6 to 12 units on the MOLE, 17 November 2026), and the inert rest's
        // long name scrolls back and forth in its column until it touches
        // the share ("100.00%NERT MATERIALS" one word). So the share's word is
        // the first that reaches past the edge by 3 - a speck can stand
        // before it, and the faint inert share breaks into pieces as short as
        // 4 of 41.78% ending 5.5 after the edge (the MOLE's pilot seat, 17
        // November 2026 08:54) - beginning up to 16 units before the edge or
        // 8 after it (the Golem's shares begin 2 to 6 after it, the others' 0
        // to 4); nothing is read left of the edge less 4; and where the word
        // runs on past where shares end, or ends short of them, the share ends
        // at the glyph that reads best as one.
        const double edgeOfLine = line.unit(X(lay.listLeft) - part.x);
        auto shareWordOf = [&](const Line& l, double edge) {
            for (size_t w = 0; w < l.words.size(); w++) {
                if (l.right(w) < edge + 3) continue;   // a speck before it
                if (l.left(w) <= edge + 8 && l.left(w) >= edge - 16) return (int)w;
                break;
            }
            return -1;
        };
        // The inert rest's share is drawn faint beside its white name, and
        // the line's ink, cut at 0.4 of its brightest, leaves of it a few
        // specks (41.78% as 12-14 and 25-31 on the Golem, 17 November 2026):
        // so where the line has no share, the share's own stretch is looked
        // at alone - if a name follows it on the line.
        const Line* sl = &line;
        Line shareOnly;
        double edge = edgeOfLine;
        int sw = shareWordOf(line, edge);
        if (sw < 0) {
            shareOnly = lineAt(ink,
                               cv::Rect(cv::Point(X(lay.listLeft - 8), Y(lay.listTop + row * lay.listPitch - 4)),
                                        cv::Point(X(lay.listLeft + lay.shareEndsTo + 6),
                                                  Y(lay.listTop + row * lay.listPitch + CAP + 4))) -
                                   part.tl(),
                               s, 12.0);
            const double e = shareOnly.unit(X(lay.listLeft) - part.x);
            const int w = shareWordOf(shareOnly, e);
            // a name: a word of some length right of where shares end
            bool named = false;
            for (size_t k = 0; k < line.words.size(); k++) {
                named = named || (line.left(k) > edgeOfLine + lay.shareEndsTo && line.right(k) - line.left(k) >= 12);
            }
            if (w >= 0 && named) {
                sl = &shareOnly;
                sw = w;
                edge = e;
            }
        }
        const int leftmost = (int)std::floor(edge - 4);
        if (sw < 0 || (sl == &line && (size_t)sw + 1 == line.words.size() && line.right((size_t)sw) <= edge + lay.shareEndsTo))
            break;
        FiveListLine entry;
        int shareEnd = sl->right((size_t)sw);
        Reading share;
        if (shareEnd >= edge + lay.shareEndsFrom && shareEnd <= edge + lay.shareEndsTo) {
            share = slide(*sl, shareEnd, SHARE, 2, sureScore, sureMargin, leftmost);
        } else {
            // joined to the name, or broken by a gap: every glyph that ends
            // where shares end is tried, and every fourth unit there (a per
            // cent sign touching the name's first letter is one piece with it)
            std::vector<int> ends;
            for (size_t w = (size_t)sw; w < sl->words.size() && sl->left(w) < edge + lay.shareEndsTo; w++) {
                for (const cv::Rect& g : sl->words[w]) ends.push_back(g.x + g.width);
            }
            for (double u = lay.shareEndsFrom; u <= lay.shareEndsTo; u += 4) ends.push_back((int)std::lround(edge + u));
            double best = -2;
            for (const int end : ends) {
                if (end < edge + lay.shareEndsFrom || end > edge + lay.shareEndsTo) continue;
                const Reading r = slide(*sl, end, SHARE, 2, sureScore, sureMargin, leftmost);
                const double score = fills(std::string(r.text.rbegin(), r.text.rend()), SHARE) ? r.least : r.least - 1;
                if (score > best) {
                    best = score;
                    share = r;
                    shareEnd = r.boxes.empty() ? end : r.boxes.back().x + r.boxes.back().width;
                }
            }
        }
        entry.shareText = share.text;
        entry.shareSure =
            share.sure && share.left <= (std::max)(sl->left((size_t)sw), (int)std::lround(edge + 4)) + 2;
        float v = 0;
        if (entry.shareSure && fiveShare(share.text, v)) entry.share = v;
        else entry.shareSure = false;
        // the quality, the line's last word: it ends at 229 to 233 on the
        // Prospector and the MOLE and at 234 to 241 on the Golem's larger
        // numerals (17 November 2026); well right of the share
        const int q = wordEndingAt(line, line.unit(X(lay.listLeft + lay.qualityEnd) - part.x), 3.5, 12.0);
        if (q >= 0 && line.left((size_t)q) > edgeOfLine + lay.shareEndsTo) {
            const int qRight = textRight(line, (size_t)q);
            const Reading quality = slide(line, qRight, QUALITY, 2, sureScore, sureMargin);
            entry.qualityText = quality.text;
            entry.qualitySure = quality.sure && quality.left <= line.left((size_t)q) + 2;
            if (entry.qualitySure && fiveWhole(quality.text, v)) entry.quality = (int)v;
            else if (entry.qualitySure && quality.text == "0") entry.quality = 0;
            else entry.qualitySure = false;
            // Not sure numeral by numeral: a quality is one of the values the
            // rock's ores come in, and its colour narrows them - green from
            // 700, white from 300 to 699. Taken where exactly one of those
            // fits every glyph at 0.80 or better.
            if (!entry.qualitySure && qualities && !qualities->empty() && quality.boxes.size() >= 3) {
                const cv::Rect word = line.inFrame(cv::Rect(cv::Point(quality.left, line.top),
                                                            cv::Point(qRight, line.bottom))) +
                                      part.tl();
                const bool green = greenOf(bgrOf(frame), word);
                int fits = 0, chosen = -1;
                for (int value : *qualities) {
                    if (green ? value < 700 : (value < 300 || value >= 700)) continue;
                    if (fitOf(line, qRight, std::to_string(value)) >= sureScore) {
                        fits++;
                        chosen = value;
                    }
                }
                if (fits == 1) {
                    entry.quality = chosen;
                    entry.qualitySure = true;
                    entry.byValues = true;
                }
            }
        }
        // how bright the share is: the inert rest's line is drawn faint
        double most = 0;
        const cv::Rect shareBox = cv::Rect(cv::Point((std::max)(share.left, sl->left((size_t)sw)), sl->top),
                                           cv::Point(shareEnd, sl->bottom)) &
                                  cv::Rect(0, 0, sl->ink.cols, sl->ink.rows);
        if (shareBox.area() > 0) cv::minMaxLoc(sl->ink(shareBox), nullptr, &most);
        entry.bright = most;
        brightest = (std::max)(brightest, most);
        const double top = lay.listTop + row * lay.listPitch;
        entry.name = (cv::Rect(cv::Point(X(lay.listLeft + lay.nameFrom), Y(top - 3)),
                               cv::Point(X(lay.listLeft + lay.nameTo), Y(top + CAP + 3)))) &
                     cv::Rect(0, 0, frame.cols, frame.rows);
        out.push_back(entry);
        // The list ends where its shares add up to the rock (cut after the
        // second place: 100 less a hundredth a line, to 100 - as
        // readRockContents takes them): a line under it is the ground's ink
        double sum = 0;
        bool all = true;
        for (const FiveListLine& e : out) {
            float p = 0;
            if (fiveShare(e.shareText, p)) sum += p;
            else all = false;
        }
        if (all && sum > 100.0 - 0.01 * (double)out.size() - 0.006 && sum < 100.006) break;
    }
    for (FiveListLine& entry : out) entry.dim = entry.bright < 0.7 * brightest;
    return out;
}

std::vector<int> fiveQualities(const std::string& rockOre) {
    auto same = [](const char* a, const std::string& b) {
        if (std::strlen(a) != b.size()) return false;
        for (size_t i = 0; i < b.size(); i++) {
            if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
        }
        return true;
    };
    std::vector<int> out;
    for (int i = 0; i < ROCK_PART_COUNT; i++) {
        const RockPart& part = ROCK_PARTS[i];
        if (!same(part.rock, rockOre)) continue;
        for (int b = 0; b < ORE_BANDS_COUNT; b++) {
            if (!same(ORE_BANDS[b].ore, part.ore)) continue;
            for (int band = lowestQualityBand(part); band <= topQualityBand(part.qualityScale); band++) {
                out.push_back(ORE_BANDS[b].bands[band]);
            }
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

}  // namespace SCMiner
