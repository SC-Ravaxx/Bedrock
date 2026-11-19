// The Tesseract path: a candidate box read row by row (readOnePanel), each row
// made ready for Tesseract (forOcr) and its zeros and eights settled by the
// HUD's own numerals, and the panel's glyphs cut for the tools. No face,
// shape or line reading.

#include "ScanPanel.h"
#include "DevSwitch.h"
#include "PanelFive.h"
#include "PanelGlyphs.h"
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

namespace {

// The bands of text inside a box, top to bottom, in the box's own rows.
std::vector<cv::Range> textBands(const cv::Mat& cut, const cv::Rect& box) {
    std::vector<cv::Range> bands;
    const int need = (std::max)(3, box.width / 20);
    const int JOIN = 5;
    int start = -1, dark = JOIN + 1;
    for (int y = 0; y < box.height; y++) {
        const int row = box.y + y;
        if (row < 0 || row >= cut.rows) continue;
        const bool lit = cv::countNonZero(cut.row(row).colRange(box.x, box.x + box.width)) >= need;
        if (lit) {
            if (dark > JOIN) start = y;
            dark = 0;
        } else {
            if (dark == JOIN && start >= 0) {
                bands.push_back(cv::Range(start, y));
                start = -1;
            }
            dark++;
        }
    }
    if (start >= 0) bands.push_back(cv::Range(start, box.height));

    // A band far taller than the rest is two lines of text that ran together:
    // in weak light a row loses enough lit pixels to leave no clear gap under
    // it, and then the row below is read as part of it. That is how a
    // resistance came back as 434 % - the instability from the line beneath.
    // Split it down the middle, which is where the gap would have been.
    if (bands.size() >= 2) {
        std::vector<int> heights;
        for (const cv::Range& b : bands) heights.push_back(b.end - b.start);
        std::sort(heights.begin(), heights.end());
        const int middling = heights[heights.size() / 2];
        std::vector<cv::Range> split;
        for (const cv::Range& b : bands) {
            const int tall = b.end - b.start;
            if (middling > 0 && tall > middling * 9 / 5) {
                const int cut = b.start + tall / 2;
                split.push_back(cv::Range(b.start, cut));
                split.push_back(cv::Range(cut, b.end));
            } else {
                split.push_back(b);
            }
        }
        bands.swap(split);
    }
    return bands;
}

}  // namespace

namespace panel_detail {

// One row of the panel, several ways, each blown up and turned dark-on-light
// - which is what Tesseract was trained on. Several, for two reasons:
//
// Brightness alone fails over a lit rock. The panel is drawn over whatever
// is behind it, and on a sunlit face the background is BRIGHTER than the
// glyphs - so a threshold learnt from brightness keeps the rock and throws
// the text away. What holds whatever the ground does is that the glyphs are
// white: neutral, and with no channel missing. The signature locator relies
// on the same property.
//
// And one rendering gives one answer, right or wrong. The same pixels
// thresholded the same way make the same mistake every time (a mass of
// 116,195 read as 118,195 on every look), and a median over repeats cannot
// mend that. Three renderings disagree about different digits, so the one
// they agree on is the one that is there.
std::vector<cv::Mat> forOcr(const cv::Mat& bgr, const cv::Rect& where) {
    std::vector<cv::Mat> out;
    cv::Rect safe = where & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (safe.width < 6 || safe.height < 6) return out;

    std::vector<cv::Mat> planes;
    cv::split(bgr(safe), planes);
    const cv::Mat high = cv::max(planes[0], cv::max(planes[1], planes[2]));
    const cv::Mat low = cv::min(planes[0], cv::min(planes[1], planes[2]));
    cv::Mat neutral = 255 - (high - low);

    // Four times, not two. The glyphs come off the screen about 20 px tall,
    // and a threshold at that size closes the gap in the HUD's 6 - which is
    // exactly how 116,195 was read as 118,195, over and over, by all three
    // renderings at once. Enlarging BEFORE the threshold keeps the gap open,
    // and cubic interpolation is what makes the enlarged stroke smooth
    // enough for the threshold to follow it.
    const double by = (std::max)(4.0, 68.0 / safe.height);
    std::vector<cv::Mat> loosePass;
    for (const cv::Mat& channel : {high, low, neutral}) {
        cv::Mat big;
        cv::resize(channel, big, cv::Size(), by, by, cv::INTER_CUBIC);

        cv::Mat loose;
        const double level =
            cv::threshold(big, loose, 0, 255, cv::THRESH_BINARY_INV | cv::THRESH_OTSU);

        // ...and a tighter cut, on the core of the stroke alone. The HUD draws
        // its glyphs with a glow around them, and Otsu takes the glow with the
        // stroke: at four times the size the digits come out fat enough to
        // close the gap in a 6 and the tail of a 9, which is how 116,195 read
        // as 118,185 through every rendering at once. Raising the level past
        // Otsu leaves the core, and the core has the gaps.
        cv::Mat tight;
        cv::threshold(big, tight, level + (255.0 - level) * 0.35, 255, cv::THRESH_BINARY_INV);

        // Tight first. Where the two disagree the tight one is the one that
        // still has the gaps in its 6 and its 9, and the vote below takes the
        // first answer that two renderings share - so the order is the
        // preference.
        for (cv::Mat cut : {tight, loose}) {
            // Otsu splits whatever is in front of it, so on a row that is
            // mostly background it can come back inverted - the text black on
            // white is what Tesseract wants.
            if (cv::countNonZero(cut) < cut.total() / 2) cut = 255 - cut;
            cv::copyMakeBorder(cut, cut, 8, 8, 8, 8, cv::BORDER_CONSTANT, cv::Scalar(255));
            (cut.data == nullptr ? out : out).push_back(cut);
        }
    }
    (void)loosePass;
    return out;
}

}  // namespace panel_detail

namespace {

// The digits of one row, read with the templates harvested from the game's
// own HUD font rather than with Tesseract.
//
// Tesseract is trained on print, and this is not print: the HUD's 6, 8 and 9
// share a shape that general OCR mixes up, which is how 116,195 came back as
// 118,185 twice in a row with three different renderings agreeing on the
// wrong answer. GlyphReader was built for exactly this font, for the
// signature marker - the panel is the same face at the same size.
//
// The count of decimals is not read; it does not have to be. The panel
// writes its figures to a fixed shape: the mass whole, the resistance whole,
// the instability and the volume to two places. So the digits are read and
// the point is put where the panel always puts it.
std::string digitsWithGlyphs(const cv::Mat& bgr, const cv::Rect& where, GlyphReader& reader) {
    cv::Rect safe = where & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (safe.width < 8 || safe.height < 8) return std::string();
    cv::Mat crop = bgr(safe).clone();
    // The reader wants glyphs about 20 px tall, which is what the marker
    // gives it; a panel row at 1440 is near that already, a smaller viewport
    // is not.
    const double by = 20.0 / (double)safe.height;
    if (by > 1.2 || by < 0.8) {
        cv::resize(crop, crop, cv::Size(), by, by,
                   by < 1 ? cv::INTER_AREA : cv::INTER_CUBIC);
    }

    std::vector<GlyphReader::Glyph> glyphs =
        GlyphReader::extractGlyphs(crop, nullptr, /*requirePin=*/false, 0.0, nullptr);
    if (glyphs.empty()) return std::string();
    std::sort(glyphs.begin(), glyphs.end(),
              [](const GlyphReader::Glyph& a, const GlyphReader::Glyph& b) {
                  return a.box.x < b.box.x;
              });

    std::string out;
    for (size_t i = 0; i < glyphs.size(); i++) {
        const GlyphReader::Glyph& glyph = glyphs[i];
        // A decimal point and the % sign are not digits: both are far shorter
        // than a numeral.
        if (glyph.box.height < 8) continue;
        double best = 0;
        int digit = reader.classify(glyph, &best, nullptr, nullptr, false);
        if (reader.templateCount(true) > 0) {
            double bestPanel = 0;
            const int panelDigit = reader.classify(glyph, &bestPanel, nullptr, nullptr, true);
            if (panelDigit >= 0 && bestPanel > best) { digit = panelDigit; best = bestPanel; }
        }
        if (digit < 0 || best < 0.80) {
            // Strict at the front, forgiving at the back. A figure whose
            // FIRST glyph is unsure is a figure that may be missing a digit,
            // and a mass short of a digit is a rock the player is told they
            // can break. After the figure comes the unit - "54.17 SCU" - and
            // stopping there is how the S is left out.
            if (out.empty()) return std::string();
            break;
        }
        out += (char)('0' + digit);
    }
    return out;
}

// Which digit one glyph is, by the HUD's own numerals, or -1 when unsure.
int panelDigitOf(const PanelGlyph& glyph, double* howSure) {
    int best = -1;
    double bestScore = -2, secondScore = -2;
    for (int t = 0; t < PANEL_TEMPLATE_COUNT; t++) {
        const cv::Mat shape(PANEL_GLYPH_H, PANEL_GLYPH_W, CV_8U,
                            const_cast<unsigned char*>(PANEL_TEMPLATES[t].pixels));
        cv::Mat asFloat;
        shape.convertTo(asFloat, CV_32F, 1.0 / 255.0);
        cv::Mat score;
        cv::matchTemplate(glyph.shape, asFloat, score, cv::TM_CCOEFF_NORMED);
        const double how = score.at<float>(0, 0);
        if (how > bestScore) {
            if (PANEL_TEMPLATES[t].digit != best) secondScore = bestScore;
            bestScore = how;
            best = PANEL_TEMPLATES[t].digit;
        } else if (PANEL_TEMPLATES[t].digit != best && how > secondScore) {
            secondScore = how;
        }
    }
    if (howSure) *howSure = bestScore - secondScore;
    return bestScore >= 0.70 ? best : -1;
}

// Tesseract's answer for a row, with its zeros and eights settled by the
// HUD's own numerals.
//
// It corrects rather than replaces, and that is the point. Reading a whole
// row from shapes needs the row cut into exactly as many pieces as it has
// numerals, which is a hard thing to get right in every light. Correcting
// needs only that the counts agree - and it is aimed at the one fault that
// every other fix left standing: the slashed zero, which Tesseract takes for
// an 8 about as often as not. 12,560 as 12,568. 40 % as 48. 0 % as 8.
//
// Anything else Tesseract says is left alone. The templates were harvested
// from three captures and cover nine of the ten digits; they are trusted for
// the pair they were built to tell apart and nothing more.
std::string settleZerosAndEights(const cv::Mat& frame, const cv::Rect& row,
                                 const std::string& asRead) {
    std::string digits;
    for (char c : asRead) {
        if (c >= '0' && c <= '9') digits += c;
    }
    if (digits.empty()) return asRead;
    if (digits.find('0') == std::string::npos && digits.find('8') == std::string::npos) {
        return asRead;   // nothing this can help with
    }

    // Lined up from the LEFT, and the count need only be big enough.
    //
    // The figure starts at the left of the crop and what follows it does not:
    // a per cent sign, the letters of SCU, a speck of background. The cutter
    // returns one or two extra pieces on nearly every row, at the end, so an
    // exact count would almost never let the correction run. The digits are
    // where the figure is.
    const std::vector<PanelGlyph> cut = cutPanelGlyphs(frame, row);
    if (cut.size() < digits.size()) return asRead;

    std::string fixed = asRead;
    size_t at = 0;
    for (size_t i = 0; i < digits.size(); i++) {
        while (at < fixed.size() && !(fixed[at] >= '0' && fixed[at] <= '9')) at++;
        if (at >= fixed.size()) break;
        if (digits[i] == '0' || digits[i] == '8') {
            double margin = 0;
            const int says = panelDigitOf(cut[i], &margin);
            // Only this pair, and only when the shape is clearly one of them
            if ((says == 0 || says == 8) && margin >= 0.05) {
                fixed[at] = (char)('0' + says);
            }
        }
        at++;
    }
    return fixed;
}

// "9521" / "40%" / "120.10" / "14.71 SCU" -> the number in it, or -1
float numberIn(const std::string& text) {
    std::string digits;
    for (char c : text) {
        if ((c >= '0' && c <= '9')) digits += c;
        else if (c == '.' && !digits.empty() && digits.find('.') == std::string::npos) digits += c;
        else if (!digits.empty()) break;   // the figure has ended
    }
    if (digits.empty() || digits == ".") return -1;
    return (float)std::atof(digits.c_str());
}

}  // namespace

namespace panel_detail {

// Whether the figure in a row is printed in colour rather than white.
//
// The panel draws a resistance in white while nothing has changed it, in
// green once the laser on the rock has brought it down and in red once it has
// pushed it up. Which of the two does not matter here - either means the
// laser is already in the figure. Asked only of the brightest pixels, which
// are the digits: the glass behind them is the blue of space, and that has
// green in it too.
bool printedInColour(const cv::Mat& bgr, const cv::Rect& where) {
    const cv::Rect safe = where & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (safe.width < 4 || safe.height < 4) return false;
    const cv::Mat roi = bgr(safe);
    int brightest = 0;
    for (int y = 0; y < roi.rows; y++) {
        const cv::Vec3b* px = roi.ptr<cv::Vec3b>(y);
        for (int x = 0; x < roi.cols; x++) {
            const int top = (std::max)((int)px[x][0], (std::max)((int)px[x][1], (int)px[x][2]));
            if (top > brightest) brightest = top;
        }
    }
    if (brightest < 120) return false;
    int lit = 0, coloured = 0;
    for (int y = 0; y < roi.rows; y++) {
        const cv::Vec3b* px = roi.ptr<cv::Vec3b>(y);
        for (int x = 0; x < roi.cols; x++) {
            const int b = px[x][0], g = px[x][1], r = px[x][2];
            if ((std::max)(b, (std::max)(g, r)) * 10 < brightest * 7) continue;
            lit++;
            const bool green = g > r + 50 && g > b + 30;
            const bool red = r > g + 50 && r > b + 30;
            if (green || red) coloured++;
        }
    }
    return lit >= 12 && coloured * 2 > lit;
}

}  // namespace panel_detail

// Which pair of rules is the panel is settled by reading it. A cockpit draws
// plenty of long horizontal lines and some of them pair up better than the
// panel's own do; what none of them has is a mass behind the word MASS.
std::vector<cv::Rect> panelValueRows(const cv::Mat& frame, const ScanPanel& panel) {
    std::vector<cv::Rect> out;
    if (!panel.found) return out;
    const cv::Mat bgr = asBgr(frame);
    const std::vector<cv::Range> all = textBands(brightStructure(bgr), panel.box);

    const int valueX = panel.box.x + panel.box.width * 33 / 100;
    const int valueW = panel.box.width - (valueX - panel.box.x);
    for (const cv::Range& b : all) {
        const int y = panel.box.y + b.start;
        if (y < panel.headRule || y >= panel.bodyRule) continue;   // between the rules
        out.push_back(cv::Rect(valueX, y - 2, valueW, b.end - b.start + 4));
    }
    return out;
}

// Cuts the glyphs out of one row of a panel.
//
// Blown up first, because the glyphs come off the screen about 20 px tall and
// every later step - the threshold, the connected components, the shape that
// is compared - works better with room. The three channels the rest of this
// file uses are ORed together, so a row is found whether it stands out by
// brightness, by neutrality or by whiteness: that is what carries it from a
// dark rock face to a sunlit ice field.
std::vector<PanelGlyph> cutPanelGlyphs(const cv::Mat& frame, const cv::Rect& row) {
    std::vector<PanelGlyph> out;
    const cv::Mat bgr = asBgr(frame);
    const cv::Rect safe = row & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (safe.width < 8 || safe.height < 6) return out;

    const double by = (std::max)(3.0, 60.0 / safe.height);
    cv::Mat big;
    cv::resize(bgr(safe), big, cv::Size(), by, by, cv::INTER_CUBIC);

    std::vector<cv::Mat> planes;
    cv::split(big, planes);
    const cv::Mat high = cv::max(planes[0], cv::max(planes[1], planes[2]));
    const cv::Mat low = cv::min(planes[0], cv::min(planes[1], planes[2]));
    const cv::Mat neutral = 255 - (high - low);

    cv::Mat lit = cv::Mat::zeros(big.size(), CV_8U);
    for (const cv::Mat& channel : {high, neutral, low}) {
        cv::Mat cut;
        cv::threshold(channel, cut, 0, 255, cv::THRESH_BINARY | cv::THRESH_OTSU);
        // a row is mostly ground, so the smaller half is the text
        if (cv::countNonZero(cut) > (int)cut.total() / 2) cut = 255 - cut;
        cv::bitwise_or(lit, cut, lit);
    }

    cv::Mat labels, stats, centres;
    const int found = cv::connectedComponentsWithStats(lit, labels, stats, centres, 8, CV_32S);

    // First pass: keep what could be part of a figure at all, and learn how
    // wide one numeral is from the ones that stand alone.
    //
    // The width is LEARNT rather than taken as a share of the height. A share
    // cuts a five-digit row into seven: the face is not as regular as a
    // formula, and the row itself says what a numeral looks like better than
    // any constant can.
    struct Piece { int x, y, w, h; };
    std::vector<Piece> pieces;
    const int tall = (int)std::lround(12 * by);
    for (int i = 1; i < found; i++) {
        const int w = stats.at<int>(i, cv::CC_STAT_WIDTH);
        const int h = stats.at<int>(i, cv::CC_STAT_HEIGHT);
        const int x = stats.at<int>(i, cv::CC_STAT_LEFT);
        const int y = stats.at<int>(i, cv::CC_STAT_TOP);
        const int lit_ = stats.at<int>(i, cv::CC_STAT_AREA);
        if (h < tall * 0.6 || h > tall * 2.0) continue;   // not a numeral's height
        if (w < 2) continue;
        if (lit_ < w * h / 8) continue;                   // a wisp, not a stroke
        pieces.push_back({x, y, w, h});
    }
    if (pieces.empty()) return out;

    std::vector<int> singles;
    for (const Piece& one : pieces) {
        if (one.w <= one.h * 0.8) singles.push_back(one.w);
    }
    int oneWide = 0;
    if (!singles.empty()) {
        std::sort(singles.begin(), singles.end());
        oneWide = singles[singles.size() / 2];
    } else {
        int narrowest = pieces.front().w;
        for (const Piece& one : pieces) narrowest = (std::min)(narrowest, one.w);
        oneWide = narrowest;
    }
    if (oneWide < 2) return out;

    // Second pass: anything a good deal wider than one numeral is several
    // that touch, and this face is monospaced, so equal columns are right.
    for (const Piece& one : pieces) {
        int count = 1;
        if (one.w > oneWide * 3 / 2) {
            count = (int)std::lround((double)one.w / oneWide);
            if (count < 1) count = 1;
            if (count > 8) continue;
        }
        for (int k = 0; k < count; k++) {
            const int from = one.x + one.w * k / count;
            const int wide = one.w * (k + 1) / count - one.w * k / count;
            if (wide < 2) continue;
            cv::Mat piece = lit(cv::Rect(from, one.y, wide, one.h));
            cv::Mat shaped;
            cv::resize(piece, shaped, cv::Size(PANEL_GLYPH_W, PANEL_GLYPH_H), 0, 0,
                       cv::INTER_AREA);
            shaped.convertTo(shaped, CV_32F, 1.0 / 255.0);
            out.push_back({shaped, cv::Rect((int)(from / by), (int)(one.y / by),
                                            (int)(wide / by), (int)(one.h / by))});
        }
    }
    std::sort(out.begin(), out.end(), [](const PanelGlyph& a, const PanelGlyph& b) {
        return a.box.x < b.box.x;
    });
    return out;
}

void readOnePanel(const cv::Mat& frame, ScanPanel& panel, OCREngine& ocr, GlyphReader* glyphs) {
    if (!panel.found) return;

    const cv::Mat bgr = asBgr(frame);
    const cv::Mat cut = brightStructure(bgr);
    const std::vector<cv::Range> all = textBands(cut, panel.box);
    // Between the rules: the ore, the mass, the resistance, the instability.
    // Above the first rule is the heading, below the second the composition.
    std::vector<cv::Range> bands, after;
    for (const cv::Range& b : all) {
        const int y = panel.box.y + b.start;
        if (y < panel.headRule) continue;             // the heading
        if (y < panel.bodyRule) bands.push_back(b);
        else after.push_back(b);
    }
    if (bands.size() < 4) {
        panel.note += ", only " + std::to_string(bands.size()) + " rows between the rules";
        return;
    }

    // The value sits on the right of its label, in every row that has one.
    // The labels - MASS:, RES:, INST:, COMP. - end around a fifth of the way
    // across; the figures are set right. A crop from 42 % cuts into a
    // six-digit mass, so it starts at a third.
    const int valueX = panel.box.x + panel.box.width * 33 / 100;
    const int valueW = panel.box.width - (valueX - panel.box.x);

    // What the renderings agree on. Two out of three is enough; with three
    // different answers the row is not read at all, because a figure nothing
    // confirms is a guess, and a guess here becomes a rock the player is told
    // they can or cannot break.
    // decimals: 0 for a whole number, 2 for the ones the panel writes to two
    auto agreedNumber = [&](const cv::Rect& where, int decimals = 0,
                            bool wholeRow = false) -> float {
        if (wholeRow) return -1;
        const std::vector<cv::Mat> shots = forOcr(bgr, where);
        std::vector<float> answers;

        // The signature marker's reader gets a vote too, because it is
        // the only one of them that has seen this typeface. The HUD writes a
        // SLASHED zero, which general OCR reads as an 8 as often as not -
        // "40 %" came back as 48 and "120.10" as 120.18 through every
        // rendering at once, and no amount of thresholding mends a digit that
        // is being recognised as a different digit. It is a vote rather than
        // the answer: built for the signature marker's plate, it segments a
        // panel row less surely, so it has to be confirmed like the rest.
        if (glyphs) {
            const std::string digits = digitsWithGlyphs(bgr, where, *glyphs);
            if ((int)digits.size() > decimals) {
                std::string shaped = digits;
                if (decimals > 0) shaped.insert(shaped.size() - decimals, ".");
                answers.push_back((float)std::atof(shaped.c_str()));
            }
        }
        for (const cv::Mat& shot : shots) {
            // Every reading goes past the HUD's own numerals on its way in,
            // so a zero read as an eight is put right before it votes rather
            // than after six renderings have agreed on it.
            const std::string said = ocr.recognizeLine(shot, "0123456789.%");
            const float v = numberIn(settleZerosAndEights(bgr, where, said));
            if (v >= 0) answers.push_back(v);
        }
        // Three agreeing is the bar, and where nothing reaches it, two.
        //
        // Three alone is too strict in hard light. Over a bright ice field the
        // row still renders cleanly, but the seven readings scatter over the
        // last digit and none of them gathers three, so the figure would come
        // back as nothing and the view would not switch.
        //
        // What makes two safe enough is the caller: the panel is read every
        // second and a half and what is shown is the median of five, so a
        // single reading carried on two votes is one vote in a larger count,
        // not the answer. One rendering alone still says nothing.
        for (int need = 3; need >= 2; need--) {
            for (size_t i = 0; i < answers.size(); i++) {
                int votes = 0;
                for (size_t j = 0; j < answers.size(); j++) {
                    if (std::fabs(answers[i] - answers[j]) < 0.005f) votes++;
                }
                if (votes >= need) return answers[i];
            }
        }
        return -1;
    };

    // SCMINER_PANEL_DEBUG=<dir> writes every row the reader looks at, raw and
    // as each rendering hands it to Tesseract. Without seeing those, tuning a
    // reader is guessing at which of five stages lost the digit.
    const char* debugDir = DEV_ENV("SCMINER_PANEL_DEBUG");
    int debugRow = 0;

    auto valueOf = [&](size_t row, int decimals) -> float {
        if (row >= bands.size()) return -1;
        if (debugDir) {
            const cv::Rect whole(panel.box.x, panel.box.y + bands[row].start - 2,
                                 panel.box.width, bands[row].end - bands[row].start + 4);
            const cv::Rect safe = whole & cv::Rect(0, 0, bgr.cols, bgr.rows);
            if (safe.width > 4 && safe.height > 4) {
                const std::string tag = std::string(debugDir) + "/row" + std::to_string(debugRow);
                cv::Mat big;
                cv::resize(bgr(safe), big, cv::Size(), 4, 4, cv::INTER_NEAREST);
                cv::imwrite(tag + "_raw.png", big);
                int k = 0;
                for (const cv::Mat& shot : forOcr(bgr, safe)) {
                    cv::imwrite(tag + "_cut" + std::to_string(k++) + ".png", shot);
                }
            }
            debugRow++;
        }
        const cv::Rect right(valueX, panel.box.y + bands[row].start - 2, valueW,
                             bands[row].end - bands[row].start + 4);
        return agreedNumber(right, decimals);
    };

    // The first row between the rules is the ore, and it is a name.
    {
        const cv::Rect where(panel.box.x, panel.box.y + bands[0].start - 2, panel.box.width,
                             bands[0].end - bands[0].start + 4);
        std::map<std::string, int> votes;
        for (const cv::Mat& shot : forOcr(bgr, where)) {
            std::string ore = ocr.recognizeLine(shot, "ABCDEFGHIJKLMNOPQRSTUVWXYZ() -");
            while (!ore.empty() && (ore.back() == ' ' || ore.back() == '-')) ore.pop_back();
            if (ore.size() >= 3) votes[ore]++;
        }
        for (const auto& v : votes) {
            if (v.second >= 2) { panel.stats.ore = v.first; break; }
        }
        if (panel.stats.ore.empty() && votes.size() == 1) panel.stats.ore = votes.begin()->first;
    }

    // As the panel writes them: mass whole, resistance whole per cent,
    // instability to two places.
    //
    // And each inside what it can possibly be. A resistance of 434 % is not a
    // resistance - it is the instability on the line below, picked up because
    // two rows of faint text ran together into one band. A figure that cannot
    // be what it claims to be must be dropped rather than shown: it goes on to
    // pick a gadget, and at 434 % the app would recommend bringing down a
    // resistance that is not there.
    panel.stats.mass = valueOf(1, 0);
    if (panel.stats.mass > 0 && panel.stats.mass < 100) panel.stats.mass = -1;

    panel.stats.resistance = valueOf(2, 0);
    if (panel.stats.resistance > 100) panel.stats.resistance = -1;
    // ...and in which colour: white is the rock's own, green or red is after
    // the laser on it has had its say. See rockOwnResistance.
    if (panel.stats.resistance >= 0 && bands.size() > 2) {
        const cv::Rect right(valueX, panel.box.y + bands[2].start - 2, valueW,
                             bands[2].end - bands[2].start + 4);
        panel.stats.resistanceAdjusted = printedInColour(bgr, right);
    }

    panel.stats.instability = valueOf(3, 2);
    if (panel.stats.instability > 100000) panel.stats.instability = -1;

    // ...and the same figure twice over is two readings of one row, not two
    // rows: the bands ran together. Keep the one that is in range for its own
    // line and drop the other.
    if (panel.stats.resistance >= 0 && panel.stats.instability >= 0 &&
        std::fabs(panel.stats.resistance - panel.stats.instability) < 1.0f &&
        panel.stats.instability > 100) {
        panel.stats.resistance = -1;
    }

    // The volume - "COMP.  14.71 SCU" - is the row after the four figures,
    // and which side of the second rule it lands on depends on which rule was
    // found. The composition bar under COMP. is a long horizontal run of lit
    // pixels, so the search takes IT for the second rule as readily as the
    // thin line above the heading: then COMP. counts as a fifth row between
    // the rules and what sits below is the bar itself.
    //
    // So both sides are tried, the figures' side first, and a reading only
    // counts if it could be a rock's contents: a few dozen SCU. Read as
    // digits the bar comes back as 11,750.
    {
        std::vector<cv::Rect> candidates;
        for (size_t i = 4; i < bands.size(); i++) {
            candidates.push_back(cv::Rect(valueX, panel.box.y + bands[i].start - 2, valueW,
                                          bands[i].end - bands[i].start + 4));
        }
        for (size_t i = 0; i < after.size() && i < 2; i++) {
            candidates.push_back(cv::Rect(valueX, panel.box.y + after[i].start - 2, valueW,
                                          after[i].end - after[i].start + 4));
        }
        for (const cv::Rect& where : candidates) {
            const float read = agreedNumber(where, 2);
            if (read <= 0.05f || read >= 1000.0f) continue;
            const float scu = volumeOfMass(read, panel.stats.mass, false, true);
            if (scu > 0) {
                panel.stats.scu = scu;
                break;
            }
        }
    }

    panel.note += "; mass " + std::to_string((int)panel.stats.mass) +
                  ", res " + std::to_string((int)panel.stats.resistance) +
                  ", inst " + std::to_string(panel.stats.instability) +
                  ", " + std::to_string(panel.stats.scu) + " SCU" +
                  (panel.stats.ore.empty() ? "" : ", " + panel.stats.ore);
}

}  // namespace SCMiner
