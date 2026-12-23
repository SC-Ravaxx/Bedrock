// The commodity terminal's SHOP INVENTORY read off a picture
// (CommodityTerminal.h): the cards' lines found and read, and each card's
// name, stock level, quantity and price with how sure each reading is.
#include "CommodityTerminal.h"
#include "Lang.h"

#include "DevSwitch.h"
#include "TextLineReader.h"
#include "TextTools.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>

namespace SCMiner {

namespace {

// Letters and figures only, upper case: what two spellings of a name share
std::string folded(const std::string& s, bool figures) {
    std::string out;
    for (unsigned char c : s) {
        if (std::isalpha(c)) out += static_cast<char>(std::toupper(c));
        else if (figures && std::isdigit(c)) out += static_cast<char>(c);
    }
    return out;
}

// A figure's character as the reader may have taken it
char figureChar(char c) {
    switch (c) {
        case 'O': case 'o': case 'D': case 'Q': return '0';
        case 'l': case 'I': case 'i': case '|': case '!': return '1';
        case 'Z': case 'z': return '2';
        case 'S': case 's': return '5';
        case 'B': return '8';
        case '.': return ',';   // the terminal writes whole amounts, its thousands set off by commas
        default: return c;
    }
}

// "1,050", "24,000", "316": a whole amount, its thousands in threes set off
// by commas; -1 where the characters are not one - a nought in front
// among them: a figure lost before it ("000 SCU" for 6,000) is not a
// smaller amount
int wholeFigure(const std::string& s) {
    std::string t;
    for (char c : s) {
        if (c == ' ') continue;
        const char d = figureChar(c);
        if (!std::isdigit(static_cast<unsigned char>(d)) && d != ',') return -1;
        t += d;
    }
    if (t.size() > 1 && t[0] == '0') return -1;
    if (t.empty() || t.front() == ',' || t.back() == ',') return -1;
    const size_t first = t.find(',');
    // the terminal sets off every thousand: four figures in a row are a
    // misread - a currency sign taken for a 1, "1316" for 316
    if (first == std::string::npos && t.size() >= 4) return -1;
    if (first != std::string::npos) {
        if (first > 3) return -1;
        for (size_t at = first; at != std::string::npos;) {
            const size_t next = t.find(',', at + 1);
            if ((next == std::string::npos ? t.size() : next) - at - 1 != 3) return -1;
            at = next;
        }
    }
    std::string digits;
    for (char c : t) {
        if (c != ',') digits += c;
    }
    if (digits.empty() || digits.size() > 9) return -1;
    return std::stoi(digits);
}

struct Line {
    cv::Rect box;
    std::string text;
    double mean = 0;
};

// The lines of lettering right of the middle of the view, where the
// terminal's SHOP INVENTORY stands while it is used: what stands out of its
// ground by brightness or colour (the larger of the three channels - the
// levels are written in red, blue and green), small enough to be a line of
// text. The top hat - the picture less its opening - keeps strokes thinner
// than the kernel and drops filled shapes (the picked tab, the BUY button).
//
// Beside a name stand the commodity's icon and the level's bar, a slot
// filled from below in the level's colour - each about six pixels from the
// next in 1080, where letters stand one or two apart. So the letters are
// run together over four pixels only, a bar - a narrow, solid upright - is
// dropped (a full one already by its height), and a line's words are then
// joined where they are of a height - a quarter apart at most, as a piece
// of the icon beside IRON is not, or of a top where one hangs below the
// line ("Max Inventory") - and stand within a line's height and a half of
// each other: "4" and "SCU", "MAX" and "INVENTORY".
std::vector<cv::Rect> textLines(const cv::Mat& bgr, std::vector<cv::Rect>* allPieces = nullptr) {
    const int H = bgr.rows;
    const int half = (std::min)(bgr.cols / 2, static_cast<int>(std::lround(0.95 * H)));
    const int from = bgr.cols / 2 - static_cast<int>(std::lround(0.1 * H));
    const cv::Rect middle(from, 0, bgr.cols / 2 + half - from, H);
    std::vector<cv::Mat> channels;
    cv::split(bgr(middle), channels);
    const cv::Mat value = cv::max(cv::max(channels[0], channels[1]), channels[2]);
    const int k = (std::max)(9, static_cast<int>(std::lround(0.04 * H))) | 1;
    cv::Mat opened;
    cv::morphologyEx(value, opened, cv::MORPH_OPEN, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(k, k)));
    cv::Mat ink = (value - opened) >= 45;
    cv::Mat tall;
    const int barH = (std::max)(12, static_cast<int>(std::lround(0.028 * H)));
    cv::morphologyEx(ink, tall, cv::MORPH_OPEN, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(1, barH)));
    cv::dilate(tall, tall, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(3, 3)));
    ink.setTo(0, tall);
    const cv::Mat unclosed = ink.clone();   // a figure's hole still open in it
    const int gap = (std::max)(3, static_cast<int>(std::lround(0.0035 * H)));
    cv::morphologyEx(ink, ink, cv::MORPH_CLOSE, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(gap, 1)));
    cv::Mat labels, stats, centroids;
    const int n = cv::connectedComponentsWithStats(ink, labels, stats, centroids, 8);
    const int minH = (std::max)(6, static_cast<int>(std::lround(0.007 * H)));
    const int maxH = static_cast<int>(std::lround(0.034 * H));
    const int barW = (std::max)(3, static_cast<int>(std::lround(0.008 * H)));
    static const bool trace = DEV_ENV("SCMINER_COMMODITY_BLOBS") != nullptr;
    std::vector<cv::Rect> pieces;
    for (int i = 1; i < n; i++) {
        const cv::Rect r(stats.at<int>(i, cv::CC_STAT_LEFT) + middle.x, stats.at<int>(i, cv::CC_STAT_TOP),
                         stats.at<int>(i, cv::CC_STAT_WIDTH), stats.at<int>(i, cv::CC_STAT_HEIGHT));
        const int area = stats.at<int>(i, cv::CC_STAT_AREA);
        if (r.height < minH || r.height > maxH) continue;
        // a hairline upright - a card's edge, the scroll bar - is no letter
        // either, and would carry a line on to it
        // a bar is slender (a tall one, 5 by 28 at Checkmate) or all but
        // solid (a short fill, 7 by 11 at 94 %); a narrow figure is neither -
        // Baijini Point's 6 (7 by 13, 75 %) went for one, and 6,000 SCU read 0
        const bool slender = r.width * 5 <= r.height * 2 && area * 10 >= r.area() * 7;
        // ...but a figure with a hole the closing all but filled is no bar:
        // before it, a third of its rows or more have ink, a gap and ink
        // again (the 0 of "0 SCU", 8 by 14 at 90 % closed, 66 % open, went
        // for one and left "SCU" alone)
        auto holed = [&]() {
            const int left = stats.at<int>(i, cv::CC_STAT_LEFT);
            int rows = 0;
            for (int y = r.y; y < r.y + r.height; y++) {
                const uchar* row = unclosed.ptr<uchar>(y) + left;
                int first = -1, last = -1;
                for (int x = 0; x < r.width; x++) {
                    if (!row[x]) continue;
                    if (first < 0) first = x;
                    last = x;
                }
                bool apart = false;
                for (int x = first + 1; first >= 0 && x < last; x++) {
                    if (!row[x]) apart = true;
                }
                if (apart) rows++;
            }
            return rows * 3 >= r.height;
        };
        const bool solid = r.height * 5 >= r.width * 6 && area * 100 >= r.area() * 88 && !holed();
        const bool bar = (r.width <= barW && (slender || solid)) ||
                         r.width <= (std::max)(2, static_cast<int>(std::lround(0.003 * H)));
        if (trace) {
            std::printf("    piece %d,%d %dx%d, %d%% solid%s\n", r.x, r.y, r.width, r.height, area * 100 / (std::max)(1, r.area()),
                        bar ? " - a bar" : "");
        }
        if (bar) continue;
        pieces.push_back(r);
    }
    // one row's words, left to right, joined where they are of a height and
    // stand close
    std::sort(pieces.begin(), pieces.end(), [](const cv::Rect& a, const cv::Rect& b) { return a.x < b.x; });
    for (bool joined = true; joined;) {
        joined = false;
        for (size_t i = 0; i < pieces.size() && !joined; i++) {
            for (size_t j = 0; j < pieces.size(); j++) {
                if (i == j) continue;
                const cv::Rect& a = pieces[i];
                const cv::Rect& b = pieces[j];
                if (b.x < a.x) continue;
                const int lower = (std::min)(a.height, b.height), higher = (std::max)(a.height, b.height);
                const int overlap = (std::min)(a.y + a.height, b.y + b.height) - (std::max)(a.y, b.y);
                // of a height - or, a word with a descender ("Inventory"
                // beside "Max"), of a top, the one reaching below the other
                // no further than a descender, both shaped as words: the
                // bar and the icon beside a name share its top as well
                const bool height = higher * 4 <= lower * 5;
                const int below = std::abs((a.y + a.height) - (b.y + b.height));
                const bool words = a.width * 2 >= a.height * 3 && b.width * 2 >= b.height * 3;
                const bool top = words && std::abs(a.y - b.y) * 4 <= lower && below * 2 <= lower &&
                                 higher * 5 <= lower * 8;
                if (overlap < lower * 3 / 5 || (!height && !top)) continue;
                if (b.x - (a.x + a.width) > lower * 3 / 2) continue;
                pieces[i] = a | b;
                pieces.erase(pieces.begin() + j);
                joined = true;
                break;
            }
        }
    }
    std::vector<cv::Rect> lines;
    for (const cv::Rect& r : pieces) {
        if (r.width >= r.height * 2) lines.push_back(r);
    }
    std::sort(lines.begin(), lines.end(),
              [](const cv::Rect& a, const cv::Rect& b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
    // ...and every piece, the short ones too ("¤3,"), to make a line whole by
    if (allPieces) *allPieces = std::move(pieces);
    return lines;
}

// A line read with a margin of its ground around it. Walled, nothing left of
// the wall is: the margin there takes the ground's colour - a price's line cut
// after its currency sign, two pixels from the first figure, has the sign in
// its margin else, and the reader takes it for an 8 or a nought ("87,126" for
// 7,126 at Checkmate), and so has a line its sign stands apart from.
Line readLine(const cv::Mat& bgr, const cv::Rect& r, TextLineReader& reader, int wall = -1, int rightWall = -1) {
    const int mx = (std::max)(3, r.height / 2), my = (std::max)(2, r.height / 4);
    const cv::Rect box = cv::Rect(r.x - mx, r.y - my, r.width + 2 * mx, r.height + 2 * my) & cv::Rect(0, 0, bgr.cols, bgr.rows);
    cv::Mat piece = bgr(box);
    const bool rightWalled = rightWall >= 0 && rightWall < box.x + box.width;
    if ((wall > box.x || rightWalled) && box.area() > 0) {
        piece = piece.clone();
        std::vector<cv::Mat> channels;
        cv::split(piece, channels);
        cv::Scalar ground;
        for (size_t c = 0; c < channels.size() && c < 4; c++) {
            cv::Mat row = channels[c].reshape(1, 1).clone();
            std::vector<uchar> v(row.begin<uchar>(), row.end<uchar>());
            std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
            ground[static_cast<int>(c)] = v[v.size() / 2];
        }
        if (wall > box.x) piece.colRange(0, (std::min)(piece.cols, wall - box.x)).setTo(ground);
        // ...and right of `rightWall`, where a line beside it would come in
        if (rightWalled) piece.colRange((std::max)(0, rightWall - box.x), piece.cols).setTo(ground);
    }
    // brought up to the reader's own height, 48, with care - a 1080 picture's
    // small lines are 20 high with their margins, a 1440 one's 27
    if (piece.rows < 48) {
        const double k = 48.0 / piece.rows;
        cv::resize(piece, piece, cv::Size(), k, k, cv::INTER_CUBIC);
    }
    const TextLineReader::Line read = reader.read(piece);
    return {r, read.text, read.mean};
}

// A price's line without its currency sign: the sign, a small square with
// spikes at its corners, stands a gap apart from the first figure, and the
// reader takes it for a 1 or lets it swallow the figure beside it ("17,126"
// for 7,126, "868" for 6,868). An empty box where the first mark is not
// shaped as the sign - a mark as wide as a figure or two figures run
// together - or nothing follows it.
cv::Rect afterCurrency(const cv::Mat& bgr, const cv::Rect& line) {
    const cv::Rect box = line & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (box.width < 8 || box.height < 6) return cv::Rect();
    std::vector<cv::Mat> channels;
    cv::split(bgr(box), channels);
    const cv::Mat value = cv::max(cv::max(channels[0], channels[1]), channels[2]);
    double low = 0, high = 0;
    cv::minMaxLoc(value, &low, &high);
    if (high - low < 40) return cv::Rect();
    const cv::Mat ink = value >= low + (high - low) * 0.45;
    std::vector<int> columns(ink.cols);
    for (int x = 0; x < ink.cols; x++) columns[x] = cv::countNonZero(ink.col(x));
    int x0 = 0;
    while (x0 < ink.cols && columns[x0] == 0) x0++;
    int x1 = x0;
    while (x1 < ink.cols && columns[x1] > 0) x1++;
    int x2 = x1;
    while (x2 < ink.cols && columns[x2] == 0) x2++;
    const int h = box.height;
    // ...and is followed by a figure: a first mark with a mark less than half
    // its height after it is a figure before its comma - the sign left out of
    // the line - and nothing is cut. (Pyro's sign stands as tall as its
    // figures, Stanton's a little lower.)
    int x3 = x2;
    while (x3 < ink.cols && columns[x3] > 0) x3++;
    auto tallness = [&](int from, int to) {
        if (to <= from) return 0;
        std::vector<cv::Point> lit;
        cv::findNonZero(ink.colRange(from, to), lit);
        return lit.empty() ? 0 : cv::boundingRect(lit).height;
    };
    const int mark = tallness(x0, x1), next = tallness(x2, x3);
    static const bool trace = DEV_ENV("SCMINER_COMMODITY_TRACE") != nullptr;
    if (trace) {
        std::printf("      sign? first mark %d-%d (%d high) of %d, gap to %d, next %d high, line %dx%d\n", x0, x1, mark,
                    ink.cols, x2, next, box.width, h);
        std::printf("        marks:");
        for (int a = 0; a < ink.cols;) {
            if (columns[a] == 0) {
                a++;
                continue;
            }
            int b = a;
            while (b < ink.cols && columns[b] > 0) b++;
            std::vector<cv::Point> lit;
            cv::findNonZero(ink.colRange(a, b), lit);
            const cv::Rect m = cv::boundingRect(lit);
            std::printf(" [%d+%d y%d-%d %d%%]", a, b - a, m.y, m.y + m.height,
                        static_cast<int>(100.0 * lit.size() / (std::max)(1, m.area())));
            a = b;
        }
        std::printf("\n");
    }
    if (x1 - x0 < h * 7 / 20 || x1 - x0 > h * 6 / 5 || x2 == x1 || x2 > ink.cols - h) return cv::Rect();
    if (next <= 0 || next * 2 < mark) return cv::Rect();
    const int from = (x1 + x2) / 2;
    return cv::Rect(box.x + from, box.y, box.width - from, box.height);
}

// Where a price's currency sign stands apart, left of its line: a piece too
// small for a line of its own (Stanton's sign, 9 high at 1440), a gap off the
// figure after it - a 1 there, narrower than the gap the pieces are run
// together over. The line's first mark is a figure then, as tall as the next
// ("¤189") or not, and nothing is cut off it; the line is read walled in the
// middle of that gap. -1 where no sign stands there - Pyro's stands as tall as
// its figures and comes in the line with them.
int signApart(const cv::Mat& bgr, const cv::Rect& line) {
    const int h = line.height;
    const cv::Rect frame(0, 0, bgr.cols, bgr.rows);
    const cv::Rect box = line & frame;
    const cv::Rect beside = cv::Rect(line.x - h * 3 / 2, line.y, h * 3 / 2, line.height) & frame;
    if (box.width < 8 || box.height < 6 || beside.width < 3) return -1;
    auto valueOf = [&](const cv::Rect& r) {
        std::vector<cv::Mat> channels;
        cv::split(bgr(r), channels);
        const cv::Mat value = cv::max(cv::max(channels[0], channels[1]), channels[2]);
        return value;
    };
    double low = 0, high = 0;
    cv::minMaxLoc(valueOf(box), &low, &high);
    if (high - low < 40) return -1;
    const cv::Mat ink = valueOf(beside) >= low + (high - low) * 0.45;
    // from the line leftwards: past what touches it (the first figure's
    // fringe), past the gap, to the next mark
    int x = ink.cols - 1;
    while (x >= 0 && cv::countNonZero(ink.col(x)) > 0) x--;
    const int gapEnd = x + 1;
    while (x >= 0 && cv::countNonZero(ink.col(x)) == 0) x--;
    if (x < 0) return -1;
    const int end = x + 1;
    while (x >= 0 && cv::countNonZero(ink.col(x)) > 0) x--;
    std::vector<cv::Point> lit;
    cv::findNonZero(ink.colRange(x + 1, end), lit);
    const cv::Rect mark = cv::boundingRect(lit);
    if (mark.height * 5 < h * 2 || mark.width < 2) return -1;
    return beside.x + (end + gapEnd) / 2;
}

int right(const cv::Rect& r) { return r.x + r.width; }
int bottom(const cv::Rect& r) { return r.y + r.height; }

// The fill right of a tab's name: its ground, lighter on the tab picked; -1
// where the picture ends there
// The median of the brightest channel over a patch inside the picture; -1
// for a patch under 2 x 2
int medianValue(const cv::Mat& bgr, const cv::Rect& patch) {
    if (patch.width < 2 || patch.height < 2) return -1;
    std::vector<cv::Mat> channels;
    cv::split(bgr(patch), channels);
    cv::Mat value = cv::max(cv::max(channels[0], channels[1]), channels[2]);
    value = value.reshape(1, 1).clone();
    std::vector<uchar> v(value.begin<uchar>(), value.end<uchar>());
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return v[v.size() / 2];
}

int fillBeside(const cv::Mat& bgr, const cv::Rect& name) {
    const int h = name.height;
    const cv::Rect patch = cv::Rect(right(name) + h / 3, name.y, (std::max)(2, h * 2 / 3), h) &
                           cv::Rect(0, 0, bgr.cols, bgr.rows);
    return medianValue(bgr, patch);
}

// A stock's or a price's whole line: the pieces beside it on its row, two
// line heights apart at most - "¤3," stays apart from "128/SCU" where the
// sign stands lower than the slash, "SCU" from "6,868/" - and nothing else
// stands that near in the right column
cv::Rect wholeRow(const std::vector<cv::Rect>& boxes, cv::Rect line) {
    for (bool grew = true; grew;) {
        grew = false;
        for (const cv::Rect& b : boxes) {
            if ((b & line) == b) continue;
            const int overlap = (std::min)(bottom(b), bottom(line)) - (std::max)(b.y, line.y);
            if (overlap * 2 < (std::min)(b.height, line.height)) continue;
            const int gap = b.x >= right(line) ? b.x - right(line) : line.x - right(b);
            if (gap > 2 * line.height || (b.x < right(line) && right(b) > line.x)) continue;
            line |= b;
            grew = true;
        }
    }
    return line;
}

// Two lines on one row: overlapping by at least half the shorter one's height
bool sameRow(const cv::Rect& a, const cv::Rect& b) {
    const int overlap = (std::min)(bottom(a), bottom(b)) - (std::max)(a.y, b.y);
    return overlap * 2 >= (std::min)(a.height, b.height);
}

}  // namespace

int commodityLevelIn(const std::string& text, int* slips, int* margin) {
    // The game's words for the shop's stock, buying and selling alike
    // (shop_ui_CommodityKiosk_Supply_* and _Demand_*), on UEX's scale
    static const struct {
        const char* words;
        int level;
    } LEVELS[] = {{"OUTOFSTOCK", 1},      {"NOINVENTORY", 1},       {"VERYLOWINVENTORY", 2},
                  {"LOWINVENTORY", 3},    {"MEDIUMINVENTORY", 4},   {"HIGHINVENTORY", 5},
                  {"VERYHIGHINVENTORY", 6}, {"MAXINVENTORY", 7},    {"INVENTORYUPDATING", 0}};
    const std::string t = folded(text, false);
    if (t.size() < 6) return -1;
    int best = 1 << 20, second = 1 << 20, level = -1, allowed = 0;
    for (const auto& l : LEVELS) {
        const int d = TextTools::editDistance(t, l.words);
        if (d < best) {
            second = best;
            best = d;
            level = l.level;
            allowed = std::string(l.words).size() >= 14 ? 2 : 1;
        } else if (d < second) {
            second = d;
        }
    }
    // A slip in a short phrase, two in a long one, where no other level is as
    // near: "NAX" is MAX and "HEDIUN" MEDIUM, but "NOW" could be NO or LOW, and
    // a bare "INVENTORY" is not NO INVENTORY
    if (best > allowed || second <= best) return -1;
    if (slips) *slips = best;
    if (margin) *margin = second - best;
    return level;
}

// The letters a line ends in, the spaces after them left out - a stock's or a
// quantity's unit -, folded; [unit, end) where they stand
static std::string unitAtEnd(const std::string& text, size_t& unit, size_t& end) {
    end = text.size();
    while (end > 0 && text[end - 1] == ' ') end--;
    unit = end;
    while (unit > 0 && std::isalpha(static_cast<unsigned char>(text[unit - 1]))) unit--;
    return folded(text.substr(unit, end - unit), false);
}

// A line that ends in SCU, as a stock does: a price ends so too, after its
// slash
static bool stockLike(const std::string& text) {
    if (text.find('/') != std::string::npos) return false;
    size_t unit = 0, end = 0;
    const std::string letters = unitAtEnd(text, unit, end);
    return end - unit >= 2 && TextTools::editDistance(letters, "SCU") <= 1;
}

int parseShopQuantity(const std::string& text) {
    // the figure, then the unit: the letters at the end read as SCU
    size_t unit = 0, end = 0;
    const std::string letters = unitAtEnd(text, unit, end);
    // ...and a figure taken for a letter run into it: "OSCU" for 0 SCU
    if (letters.size() > 3 && letters.compare(letters.size() - 3, 3, "SCU") == 0) {
        const int figure = wholeFigure(text.substr(0, end - 3));
        if (figure >= 0) return figure;
    }
    if (end - unit < 2 || TextTools::editDistance(letters, "SCU") > 1) return -1;
    return wholeFigure(text.substr(0, unit));
}

int parseCargoTotal(const std::string& text) {
    // the word, then the amount in SCU: "Total: 8 SCU"
    size_t at = 0;
    while (at < text.size() && !std::isalpha(static_cast<unsigned char>(text[at]))) at++;
    const size_t word = at;
    while (at < text.size() && std::isalpha(static_cast<unsigned char>(text[at]))) at++;
    if (at == word || TextTools::editDistance(folded(text.substr(word, at - word), false), "TOTAL") > 1) return -1;
    while (at < text.size() && (text[at] == ':' || text[at] == ';' || text[at] == '.' || text[at] == ' ')) at++;
    // the 1 with its foot, written that small, comes as an L: one standing
    // alone or among figures ("Total:L SCU" at 1080 for 1 SCU at 1440)
    std::string rest = text.substr(at);
    auto figureSide = [&](size_t i) {
        return i >= rest.size() || rest[i] == ' ' || rest[i] == ',' || std::isdigit(static_cast<unsigned char>(rest[i]));
    };
    for (size_t i = 0; i < rest.size(); i++) {
        if (rest[i] == 'L' && figureSide(i + 1) && (i == 0 || figureSide(i - 1))) rest[i] = '1';
    }
    return parseShopQuantity(rest);
}

int parseCommodityPrice(const std::string& text, bool& perUnit) {
    const size_t slash = text.rfind('/');
    if (slash == std::string::npos) return -1;
    const std::string unit = folded(text.substr(slash + 1), false);
    if (TextTools::editDistance(unit, "SCU") <= 1) perUnit = false;
    else if (TextTools::editDistance(unit, "UNITS") <= 1 || TextTools::editDistance(unit, "UNIT") <= 1) perUnit = true;
    else return -1;
    // the figure right before the slash, back to the currency sign
    std::string figure;
    for (size_t i = slash; i-- > 0;) {
        const char c = text[i];
        const char d = figureChar(c);
        if (std::isdigit(static_cast<unsigned char>(d)) || d == ',') figure.insert(figure.begin(), c);
        else if (c != ' ') break;
    }
    return wholeFigure(figure);
}

bool commodityNamed(const std::string& read, const std::string& name) {
    // the letters with a slip or two, the figures exactly: SHIP AMMUNITION -
    // SIZE 1 is not SIZE 2
    const std::string a = folded(read, false), b = folded(name, false);
    if (a.empty() || b.empty()) return false;
    std::string figuresA, figuresB;
    for (unsigned char c : read) {
        if (std::isdigit(c)) figuresA += static_cast<char>(c);
    }
    for (unsigned char c : name) {
        if (std::isdigit(c)) figuresB += static_cast<char>(c);
    }
    const int slips = (std::max)(1, static_cast<int>(b.size()) / 6);
    if (figuresA == figuresB) return TextTools::editDistance(a, b) <= slips;
    // a name ending in figures whose last marks the reader took for letters,
    // as Pyro's 1 for an l ("Sizel"): those marks as figures
    if (figuresB.empty() || !figuresA.empty()) return false;
    size_t end = read.size();
    while (end > 0 && read[end - 1] == ' ') end--;
    std::string tail;
    while (end > 0 && tail.size() < figuresB.size()) {
        const char d = figureChar(read[end - 1]);
        if (!std::isdigit(static_cast<unsigned char>(d))) break;
        tail.insert(tail.begin(), d);
        end--;
    }
    return tail == figuresB && TextTools::editDistance(folded(read.substr(0, end), false), b) <= slips;
}

Certainty CommodityCard::levelSure() const {
    if (level < 1 || level > 7 || levelSlips < 0) return Certainty::Missing;
    // the game's words exactly - or with one slip, where no other level's
    // words come within three: "MAX INVENTOR" can be nothing else
    return levelSlips == 0 || (levelSlips == 1 && levelMargin >= 3) ? Certainty::Sure : Certainty::Check;
}

Certainty CommodityCard::stockSure() const {
    if (stock < 0) return Certainty::Missing;
    // out of stock with some in it, or stock with none: one of the two misread
    if (level == 1 && stock > 0) return Certainty::Check;
    return stockReads >= 2 ? Certainty::Sure : Certainty::Check;
}

Certainty CommodityCard::priceSure() const {
    // a picked card's price is one box's, not a SCU's: no price for UEX -
    // but for one unit of the 1 SCU box, which is a SCU
    if (price < 0 || (perUnit && !oneScuBox())) return Certainty::Missing;
    return priceReads >= 2 ? Certainty::Sure : Certainty::Check;
}

const char* commodityLevelWords(int level) {
    static const char* const WORDS[] = {"",
                                        TR_NOOP("OUT OF STOCK"),
                                        TR_NOOP("VERY LOW INVENTORY"),
                                        TR_NOOP("LOW INVENTORY"),
                                        TR_NOOP("MEDIUM INVENTORY"),
                                        TR_NOOP("HIGH INVENTORY"),
                                        TR_NOOP("VERY HIGH INVENTORY"),
                                        TR_NOOP("MAX INVENTORY")};
    return level >= 1 && level <= 7 ? WORDS[level] : "";
}

// The lines found at 1080 - on a 1440 picture the openings would cost four
// times as much and find the same - in the picture's own measure, to be read
// off the picture as it is
static std::vector<cv::Rect> linesOf(const cv::Mat& bgr, std::vector<cv::Rect>* pieces) {
    if (bgr.rows <= 1100) return textLines(bgr, pieces);
    const double k = 1080.0 / bgr.rows;
    cv::Mat reduced;
    cv::resize(bgr, reduced, cv::Size(), k, k, cv::INTER_AREA);
    std::vector<cv::Rect> smallPieces;
    const std::vector<cv::Rect> smallLines = textLines(reduced, pieces ? &smallPieces : nullptr);
    auto full = [&](const cv::Rect& r) {
        const int x0 = static_cast<int>(std::floor(r.x / k)), y0 = static_cast<int>(std::floor(r.y / k));
        const int x1 = static_cast<int>(std::ceil((r.x + r.width) / k)), y1 = static_cast<int>(std::ceil((r.y + r.height) / k));
        return cv::Rect(x0, y0, x1 - x0, y1 - y0) & cv::Rect(0, 0, bgr.cols, bgr.rows);
    };
    std::vector<cv::Rect> lines;
    for (const cv::Rect& r : smallLines) lines.push_back(full(r));
    if (pieces) {
        pieces->clear();
        for (const cv::Rect& r : smallPieces) pieces->push_back(full(r));
    }
    return lines;
}

// The piece of the picture around a line at the other size the reader takes
// a second look at: a picture over 1080 at 1080, a smaller one at three
// quarters. `inOther` is the line in it; the factor it was scaled by.
static double againAt(const cv::Mat& bgr, const cv::Rect& line, cv::Mat& other, cv::Rect& inOther) {
    const double k = bgr.rows > 1100 ? 1080.0 / bgr.rows : 0.75;
    const int pad = (std::max)(8, line.height);
    const cv::Rect around = cv::Rect(line.x - pad, line.y - pad, line.width + 2 * pad, line.height + 2 * pad) &
                            cv::Rect(0, 0, bgr.cols, bgr.rows);
    inOther = cv::Rect();
    if (around.area() <= 0) return k;
    cv::resize(bgr(around), other, cv::Size(), k, k, cv::INTER_AREA);
    inOther = cv::Rect(static_cast<int>(std::lround((line.x - around.x) * k)),
                       static_cast<int>(std::lround((line.y - around.y) * k)),
                       static_cast<int>(std::lround(line.width * k)), static_cast<int>(std::lround(line.height * k))) &
              cv::Rect(0, 0, other.cols, other.rows);
    return k;
}

// A card's row of cargo boxes whole under its AVAILABLE CARGO SIZE (SCU)
// label (`label`, `high` its height): the lowest third of the boxes' rows -
// from three and a third to five heights under the label's top, the boxes'
// lower edges and the card's frame under them - on the picture, and lit
// there at four tenths of the label's brightest at least. Where the list's
// edge cuts through the boxes it is the screen's dark ground there, or the
// picture ends (511: box edges and frame 60-80 by labels of 114-159, the
// ground 15-30).
static bool boxesUnder(const cv::Mat& bgr, const cv::Rect& label, int high) {
    const cv::Rect frame(0, 0, bgr.cols, bgr.rows);
    const cv::Rect word = label & frame;
    const int from = label.y + 10 * high / 3;
    const cv::Rect lower(label.x, from, label.width, label.y + 5 * high - from);
    if (word.area() <= 0 || high <= 0 || lower.area() <= 0 || (lower & frame) != lower) return false;
    auto brightest = [&](const cv::Rect& r) {
        std::vector<cv::Mat> channels;
        cv::split(bgr(r), channels);
        double most = 0;
        for (size_t i = 0; i < channels.size() && i < 3; i++) {
            double m = 0;
            cv::minMaxLoc(channels[i], nullptr, &m);
            most = (std::max)(most, m);
        }
        return most;
    };
    const double ink = brightest(word);
    return ink > 0 && brightest(lower) >= 0.4 * ink;
}

CommodityScreen readCommodityScreen(const cv::Mat& bgr, TextLineReader& reader) {
    const auto t0 = std::chrono::steady_clock::now();
    CommodityScreen screen;
    if (bgr.empty()) return screen;
    std::vector<cv::Rect> pieces;
    const std::vector<cv::Rect> boxes = linesOf(bgr, &pieces);
    // each line read when it is wanted, and once
    std::vector<std::optional<Line>> lines(boxes.size());
    static const bool trace = DEV_ENV("SCMINER_COMMODITY_TRACE") != nullptr;
    auto text = [&](size_t i) -> const std::string& {
        if (!lines[i]) {
            lines[i] = readLine(bgr, boxes[i], reader);
            screen.lines++;
            if (trace) {
                std::printf("      line %d,%d %dx%d: '%s' %.2f\n", boxes[i].x, boxes[i].y, boxes[i].width,
                            boxes[i].height, lines[i]->text.c_str(), lines[i]->mean);
            }
        }
        return lines[i]->text;
    };
    // SHOP QUANTITY, the stock and the price of a card stand flush right, one
    // close under the other, the stock the largest - flush with each other,
    // not with the next card's: a terminal seen at an angle moves the right
    // edge down the list. The first is read to be sure: under a card opened
    // for buying, AVAILABLE CARGO SIZE (SCU) and its row of boxes stand flush
    // right as well.
    std::vector<bool> used(boxes.size(), false);
    int firstH = 0;   // the first card's SHOP QUANTITY, how high
    // a line's right end with the pieces beside it on its row: a letter
    // that came apart moves it ("SHOP QUANTIT" and its Y, at Checkmate)
    std::vector<int> ends(boxes.size());
    for (size_t i = 0; i < boxes.size(); i++) ends[i] = right(wholeRow(pieces, boxes[i]));
    auto under = [&](size_t i) {
        const cv::Rect& a = boxes[i];
        for (size_t j = i + 1; j < boxes.size(); j++) {
            const cv::Rect& b = boxes[j];
            if (b.y > bottom(a) + a.height) break;
            if (used[j] || b.y < bottom(a) - a.height / 3) continue;
            if (std::abs(ends[j] - ends[i]) <= (std::max)(8, a.height * 3 / 2)) return j;
        }
        return boxes.size();
    };
    struct Column {
        size_t label, stock, price;   // label: boxes.size() where the card has none
    };
    std::vector<Column> columns;
    for (size_t i = 0; i < boxes.size(); i++) {
        if (used[i]) continue;
        const size_t qi = under(i);
        if (qi == boxes.size()) continue;
        const size_t pi = under(qi);
        if (pi == boxes.size()) continue;
        const cv::Rect& a = boxes[i];
        const cv::Rect& q = boxes[qi];
        const cv::Rect& p = boxes[pi];
        if (q.height < a.height || q.height < p.height || q.height > 2 * a.height) continue;
        if (TextTools::editDistance(folded(text(i), false), "SHOPQUANTITY") > 3) continue;
        used[i] = used[qi] = used[pi] = true;
        columns.push_back({i, qi, pi});
    }
    // A card of LOCAL MARKET VALUE, what the shop buys, has no SHOP QUANTITY:
    // the stock and the price stand flush right alone, the stock about as
    // tall as the price, the price about as wide or wider. Looked for where
    // the picture has no card of BUY.
    const bool labelled = !columns.empty();
    if (!labelled) {
        for (size_t i = 0; i < boxes.size(); i++) {
            if (used[i]) continue;
            const size_t pi = under(i);
            if (pi == boxes.size()) continue;
            const cv::Rect& q = boxes[i];
            const cv::Rect& p = boxes[pi];
            if (q.height * 4 < p.height * 3 || q.height > 2 * p.height || p.width * 5 < q.width * 4) continue;
            if (!stockLike(text(i))) continue;
            used[i] = used[pi] = true;
            columns.push_back({boxes.size(), i, pi});
        }
    }
    for (const Column& column : columns) {
        const size_t qi = column.stock, pi = column.price;
        const bool label = column.label < boxes.size();
        // SHOP QUANTITY's height - where the card has none, a fifth less
        // than the stock's, as it is beside one
        const int h = label ? boxes[column.label].height : (std::max)(1, boxes[qi].height * 4 / 5);
        CommodityCard card;
        cv::Rect band = boxes[qi] | boxes[pi];
        if (label) band |= boxes[column.label];
        const int columnX = band.x;
        // ...and left of them the name and the level, one under the other,
        // flush left: the lines within the card's height. A line on the row
        // of one of the column's own lines may reach past the column's left
        // edge, up to that line: a long name beside the stock, the price
        // wider under it (5.0, LOCAL MARKET VALUE: AUDIO-VISUAL EQUIPMENT up
        // to its 0 SCU)
        const int top = band.y - h, foot = bottom(band) + h;
        std::vector<size_t> columnLines = {qi, pi};
        if (label) columnLines.push_back(column.label);
        auto reach = [&](const cv::Rect& l) {
            for (size_t c : columnLines) {
                if (sameRow(l, boxes[c])) return boxes[c].x;
            }
            return columnX - h / 2;
        };
        std::vector<size_t> left;
        for (size_t i = 0; i < boxes.size(); i++) {
            const cv::Rect& l = boxes[i];
            const int middleY = l.y + l.height / 2;
            if (middleY < top || middleY > foot) continue;
            if (right(l) > reach(l) || l.x < columnX - 30 * h) continue;
            left.push_back(i);
        }
        if (trace) {
            std::printf("    card %d,%d %dx%d%s - left:", band.x, band.y, band.width, band.height,
                        label ? "" : " (no SHOP QUANTITY)");
            for (size_t i : left) std::printf(" %d,%d %dx%d", boxes[i].x, boxes[i].y, boxes[i].width, boxes[i].height);
            std::printf("\n");
        }
        if (left.empty()) continue;
        size_t levelLine = left.size();
        for (size_t k = left.size(); k-- > 0 && levelLine == left.size();) {
            int slips = -1, margin = 0;
            const int level = commodityLevelIn(text(left[k]), &slips, &margin);
            if (level >= 0) {
                card.level = level;
                card.levelSlips = slips;
                card.levelMargin = margin;
                levelLine = k;
            }
        }
        for (size_t k = 0; k < left.size(); k++) {
            const cv::Rect& l = boxes[left[k]];
            if (levelLine < left.size() && k >= levelLine) continue;
            // ...a name that reaches past the column's edge read walled off
            // the line beside it, halfway across the gap: its margin would
            // take in the stock's first figure (EQUIPMENTG for the 0)
            const int besideWall = right(l) > columnX - h / 2 ? (right(l) + reach(l) + 1) / 2 : -1;
            if (levelLine < left.size() && std::abs(l.x - boxes[left[levelLine]].x) > h * 3 / 2) {
                // the commodity's icon run into the name's line (Sunset
                // Berries): the name read from where the level's line
                // begins, walled off the icon
                const int from = boxes[left[levelLine]].x - h / 3;
                if (l.x >= from || right(l) < from + 2 * h) continue;
                const cv::Rect name(from, l.y, right(l) - from, l.height);
                const Line read = readLine(bgr, name, reader, from, besideWall);
                screen.lines++;
                if (trace) {
                    std::printf("      name without the icon %d,%d %dx%d: '%s'\n", name.x, name.y, name.width, name.height,
                                read.text.c_str());
                }
                card.name += (card.name.empty() ? "" : " ") + read.text;
                band |= name;
                continue;
            }
            if (besideWall >= 0) {
                const Line read = readLine(bgr, l, reader, -1, besideWall);
                screen.lines++;
                if (trace) std::printf("      name walled off at %d: '%s'\n", besideWall, read.text.c_str());
                card.name += (card.name.empty() ? "" : " ") + read.text;
            } else {
                card.name += (card.name.empty() ? "" : " ") + text(left[k]);
            }
            band |= l;
        }
        if (levelLine < left.size()) band |= boxes[left[levelLine]];
        // The stock's whole line - up to a name on its row, not into it: the
        // last word of AUDIO-VISUAL EQUIPMENT stands a gap's width off 0 SCU
        int wall = -1;
        for (size_t i : left) {
            if (sameRow(boxes[i], boxes[qi])) wall = (std::max)(wall, right(boxes[i]));
        }
        std::vector<cv::Rect> beside;
        if (wall >= 0) {
            for (const cv::Rect& b : pieces) {
                if (b.x >= wall) beside.push_back(b);
            }
        }
        const cv::Rect stockLine = wholeRow(wall >= 0 ? beside : pieces, boxes[qi]);
        card.stock = parseShopQuantity(stockLine == boxes[qi] ? text(qi) : readLine(bgr, stockLine, reader).text);
        card.stockReads = card.stock >= 0 ? 1 : 0;
        // ...and again at the other size: the 6 of 6,000 lost at one size
        // is seldom lost at both. Sure where the two say the same; where
        // they differ, the picture's own reading stands, to be checked.
        {
            cv::Mat other;
            cv::Rect inOther;
            againAt(bgr, stockLine, other, inOther);
            const int again = inOther.area() > 0 ? parseShopQuantity(readLine(other, inOther, reader).text) : -1;
            screen.lines++;
            if (trace) std::printf("      stock %d, again at the other size %d\n", card.stock, again);
            if (card.stock >= 0 && again == card.stock) card.stockReads = 2;
            else if (card.stock < 0 && again >= 0) {
                card.stock = again;
                card.stockReads = 1;
            }
        }
        // The price, read without its currency sign where it can be cut off,
        // and read again at the other size: the reader slips at one size
        // where it does not at the other (5,868 for 6,868 at 1440 alone, over
        // two recorded purchases). Sure where both say the same; where they
        // differ, the picture's own reading stands, to be checked.
        const cv::Rect priceLine = wholeRow(pieces, boxes[pi]);
        const int apart = signApart(bgr, priceLine);
        if (trace && apart >= 0) std::printf("      the sign stands apart from the price, %d left of it\n", priceLine.x - apart);
        // ...the line walled off the sign where it stands apart: it stands
        // within the line's margin else
        auto readPrice = [&](const cv::Mat& img, const cv::Rect& line, int wall, const char* what) {
            // without the sign where it comes off - the whole line only where
            // it does not, or that reading makes no price
            const cv::Rect bare = wall >= 0 ? cv::Rect() : afterCurrency(img, line);
            if (bare.area() > 0) {
                const Line again = readLine(img, bare, reader, bare.x);
                screen.lines++;
                bool bareUnit = false;
                const int barePrice = parseCommodityPrice(again.text, bareUnit);
                if (trace) std::printf("      price %s without its sign: '%s' -> %d\n", what, again.text.c_str(), barePrice);
                if (barePrice >= 0) return std::make_pair(barePrice, bareUnit);
            }
            bool unit = false;
            const Line whole = readLine(img, line, reader, wall);
            const int price = parseCommodityPrice(whole.text, unit);
            screen.lines++;
            if (trace) std::printf("      price %s: '%s' -> %d\n", what, whole.text.c_str(), price);
            return std::make_pair(price, unit);
        };
        const auto own = readPrice(bgr, priceLine, apart, "as it is");
        card.price = own.first;
        card.perUnit = own.second;
        card.priceReads = own.first >= 0 ? 1 : 0;
        {
            cv::Mat other;
            cv::Rect inOther;
            const double k = againAt(bgr, priceLine, other, inOther);
            const int otherWall = apart >= 0 ? static_cast<int>(std::lround((apart - priceLine.x) * k)) + inOther.x : -1;
            const auto again = inOther.area() > 0 ? readPrice(other, inOther, otherWall, bgr.rows > 1100 ? "at 1080" : "at 3/4")
                                                  : std::make_pair(-1, false);
            if (own.first >= 0 && again.first >= 0) {
                // two readings that differ: the picture's own stands, to be checked
                if (own == again) card.priceReads = 2;
            } else if (again.first >= 0) {
                card.price = again.first;
                card.perUnit = again.second;
                card.priceReads = 1;
            }
        }
        card.card = band;
        // A card opened for buying shows one box's price - and at the foot
        // of what opened, left, "Total: 1 SCU": the box picked times the
        // units. Read at both sizes, as the stock is: one unit of the 1 SCU
        // box is a SCU, its price the price per SCU (oneScuBox).
        int totalFoot = -1;   // ...where that line ends
        if (card.perUnit) {
            for (size_t j = 0; j < boxes.size(); j++) {
                const cv::Rect& t = boxes[j];
                if (used[j] || t.y <= bottom(band) || t.y > bottom(band) + 24 * h) continue;
                if (t.x < band.x - 8 * h || right(t) > columnX) continue;
                // the word alone first: "8 SCU" can come apart from it
                if (folded(text(j), false).rfind("TOT", 0) != 0) continue;
                const cv::Rect totalLine = wholeRow(pieces, t);
                const std::string read = totalLine == t ? text(j) : readLine(bgr, totalLine, reader).text;
                const int total = parseCargoTotal(read);
                if (total < 0) continue;
                used[j] = true;
                totalFoot = bottom(totalLine);
                card.totalScu = total;
                card.totalReads = 1;
                cv::Mat other;
                cv::Rect inOther;
                againAt(bgr, totalLine, other, inOther);
                const std::string readAgain = inOther.area() > 0 ? readLine(other, inOther, reader).text : std::string();
                const int again = parseCargoTotal(readAgain);
                screen.lines++;
                if (trace) {
                    std::printf("      total '%s' %d SCU, again at the other size '%s' %d\n", read.c_str(), total,
                                readAgain.c_str(), again);
                }
                if (again == total) card.totalReads = 2;
                break;
            }
        }
        // The card whole, its frame, in SHOP QUANTITY's heights (at 1080 on
        // his pictures, 12 or 13 pixels): six and a half left of the name -
        // the icon and the level's bar stand there -, one and a half right
        // of the right column, one and a fifth above it and below the card's
        // lines. A card that can be bought in boxes has AVAILABLE CARGO SIZE
        // (SCU) under its price - flush right or a little further, close
        // under it, wider than anything in the column - and its row of boxes
        // under that, about three of that line's heights to the frame. Its
        // total ends one opened.
        {
            const cv::Rect& price = boxes[pi];
            int columnWide = (std::max)(boxes[qi].width, price.width);
            if (label) columnWide = (std::max)(columnWide, boxes[column.label].width);
            int foot = bottom(band) + h * 6 / 5;
            // ...under the price, or under the level's word where a name of
            // two lines brings that lower (511's Ship Ammunition - Size 3)
            const int lowest = (std::max)(bottom(price), bottom(band));
            for (size_t j = 0; j < boxes.size(); j++) {
                const cv::Rect& b = boxes[j];
                if (used[j] || b.y < bottom(price) - h / 3) continue;
                if (b.y > lowest + 5 * h / 2) break;   // top to bottom
                if (trace) {
                    const cv::Rect row = wholeRow(pieces, b);
                    std::printf("      under the price? %d,%d %dx%d: its row %d,%d %dx%d, ends %d - the price's %d, "
                                "the column %d wide\n",
                                b.x, b.y, b.width, b.height, row.x, row.y, row.width, row.height, ends[j], ends[pi],
                                columnWide);
                }
                // flush right with the price, or a little further right: at
                // 511 the label and its boxes end 2.4 of SHOP QUANTITY's
                // heights right of it
                const int off = ends[j] - ends[pi];
                if (off < -(std::max)(8, 2 * h) || off > (std::max)(8, 3 * h)) continue;
                const cv::Rect sizes = wholeRow(pieces, b);
                if (sizes.width * 5 < columnWide * 7) continue;
                // the label's own height: its row can take in the boxes under
                // it or the frame beside it (511's Ship Decoy, 33 high) - as
                // high as SHOP QUANTITY at most
                const int labelHigh = (std::min)(sizes.height, h);
                foot = (std::max)(foot, sizes.y + 5 * labelHigh);
                card.boxed = boxesUnder(bgr, sizes, labelHigh);
                if (trace) std::printf("      cargo sizes %d,%d %dx%d\n", sizes.x, sizes.y, sizes.width, sizes.height);
                break;
            }
            if (totalFoot >= 0) foot = (std::max)(foot, totalFoot + 3 * h / 2);
            const int top = (std::min)(band.y - h / 2, boxes[label ? column.label : qi].y - h * 6 / 5);
            const int left = band.x - 13 * h / 2;
            const cv::Rect frame(left, top, right(band) + 3 * h / 2 - left, foot - top);
            card.whole = frame & cv::Rect(0, 0, bgr.cols, bgr.rows);
            card.closed = card.whole == frame;   // ...for now: inside the picture
        }
        // no stock, yet the game's word says there is some: one of the two
        // misread, and the stock not made out
        if (card.stock == 0 && card.level > 1) {
            card.stock = -1;
            card.stockReads = 0;
        }
        // ...one of LOCAL MARKET VALUE without a price is none: what was
        // taken for its stock may be another line
        if (!label && card.price < 0) continue;
        if (screen.cards.empty()) firstH = h;
        screen.cards.push_back(card);
    }
    // A card whole on the picture: inside it, and closed under it - by its
    // own row of boxes, or by the next card of the list, which begins below
    // its frame. A card the list's edge cuts at the bottom keeps its name,
    // level, stock and price, and shows neither.
    //
    // 5.0's BUY list shows its cards without boxes - they come with the card
    // picked: where no card of the picture has a row of boxes, a line of the
    // list close under a card's frame closes it too, the heading of the part
    // below (OUT OF STOCK under the last card IN STOCK, Theta's admin office,
    // 20 Nov 2026). Under a card the list's edge cuts, the list shows nothing.
    const bool noBoxes = std::none_of(screen.cards.begin(), screen.cards.end(),
                                      [](const CommodityCard& card) { return card.boxed; });
    for (CommodityCard& card : screen.cards) {
        if (!card.closed || card.boxed) continue;
        card.closed = std::any_of(screen.cards.begin(), screen.cards.end(), [&](const CommodityCard& next) {
            return &next != &card && next.whole.y + next.whole.height / 2 > bottom(card.whole) &&
                   (std::min)(right(next.whole), right(card.whole)) > (std::max)(next.whole.x, card.whole.x);
        });
        if (card.closed || !noBoxes) continue;
        for (const cv::Rect& b : boxes) {
            if (b.y < bottom(card.whole) || b.y > bottom(card.whole) + card.card.height) continue;
            if ((std::min)(right(b), right(card.whole)) <= (std::max)(b.x, card.whole.x)) continue;
            if (trace) std::printf("    card at %d,%d closed by the line %d,%d %dx%d under it\n", card.card.x, card.card.y,
                                   b.x, b.y, b.width, b.height);
            card.closed = true;
            break;
        }
    }
    // Which list it is: the tab picked - BUY, the shop's stock, or LOCAL
    // MARKET VALUE, what it buys - is filled lighter beside its name, and the
    // list's heading says IN STOCK or IN DEMAND where it is in sight
    if (!screen.cards.empty()) {
        const cv::Rect& top = screen.cards.front().card;
        int buyFill = -1, sellFill = -1, heading = 0;
        cv::Rect sellTab, buyTab;
        for (size_t i = 0; i < boxes.size(); i++) {
            const cv::Rect& b = boxes[i];
            // anywhere above the topmost card read - the list may be
            // scrolled, its first cards not made out
            if (bottom(b) > top.y - firstH / 2 || b.y < top.y - 30 * firstH) continue;
            if (b.x < top.x - 12 * firstH || b.x > right(top) + 4 * firstH) continue;
            const std::string t = folded(text(i), false);
            if (t.size() < 3) continue;
            // a heading is set in capitals; a card's level is not - Out of
            // Stock, of a card above the topmost read
            const std::string& read = text(i);
            const bool capitals =
                std::count_if(read.begin(), read.end(), [](char c) { return std::islower(static_cast<unsigned char>(c)) != 0; }) <= 1;
            if (capitals && (TextTools::editDistance(t, "INSTOCK") <= 1 || TextTools::editDistance(t, "NOSTOCK") <= 1 ||
                             TextTools::editDistance(t, "OUTOFSTOCK") <= 2)) {
                heading = 1;
            } else if (capitals &&
                       (TextTools::editDistance(t, "INDEMAND") <= 2 || TextTools::editDistance(t, "NODEMAND") <= 2 ||
                        TextTools::editDistance(t, "SELLABLECARGO") <= 2 ||
                        TextTools::editDistance(t, "READYFORTRADE") <= 2)) {
                heading = 2;
            }
            else if (t == "BUY") {
                buyFill = fillBeside(bgr, b);
                buyTab = b;
            }
            else if (TextTools::editDistance(t, "LOCALMARKETVALUE") <= 3) {
                sellFill = fillBeside(bgr, b);
                sellTab = b;
            }
        }
        if (!heading && buyFill < 0 && sellFill < 0) {
            // ...written dark on a light fill, as Pyro's tabs are: looked for
            // in the picture turned over, light for dark
            cv::Mat turned;
            cv::bitwise_not(bgr, turned);
            for (const cv::Rect& b : linesOf(turned, nullptr)) {
                if (bottom(b) > top.y - firstH / 2 || b.y < top.y - 30 * firstH) continue;
                if (b.x < top.x - 12 * firstH || b.x > right(top) + 4 * firstH) continue;
                const Line read = readLine(bgr, b, reader);
                screen.lines++;
                const std::string t = folded(read.text, false);
                if (trace) std::printf("      dark line %d,%d %dx%d: '%s'\n", b.x, b.y, b.width, b.height, read.text.c_str());
                if (t == "BUY") {
                    buyFill = fillBeside(bgr, b);
                    buyTab = b;
                }
                else if (TextTools::editDistance(t, "LOCALMARKETVALUE") <= 3) {
                    sellFill = fillBeside(bgr, b);
                    sellTab = b;
                }
            }
        }
        if (heading) screen.side = heading;
        else if (buyFill >= 0 && sellFill >= 0 && std::abs(buyFill - sellFill) >= 12) screen.side = buyFill > sellFill ? 1 : 2;
        else if (buyFill >= 0 && sellFill < 0) {
            // LOCAL MARKET VALUE not made out - Pyro's sets its letters wide
            // apart - its tab's fill where it stands, three fifths across the
            // list, a strip wide enough for the fill and not its letters
            const int h = buyTab.height;
            const int mid = top.x + top.width * 31 / 50;
            const cv::Rect strip = cv::Rect(mid - h, buyTab.y, 2 * h, h) & cv::Rect(0, 0, bgr.cols, bgr.rows);
            const int other = medianValue(bgr, strip);
            if (other >= 0) {
                if (trace) std::printf("    LOCAL MARKET VALUE's tab, where it stands: fill %d\n", other);
                if (std::abs(buyFill - other) >= 12) screen.side = buyFill > other ? 1 : 2;
            }
        }
        else if (sellFill >= 0 && buyFill < 0) {
            // BUY not made out - at Pyro's terminals it is dark on its light
            // fill when picked: its tab's fill left of LOCAL MARKET VALUE's
            const int h = sellTab.height;
            const cv::Rect beside = cv::Rect(sellTab.x - h * 3, sellTab.y, h, h) & cv::Rect(0, 0, bgr.cols, bgr.rows);
            if (beside.width >= 2) {
                cv::Rect probe = beside;
                probe.x = beside.x - h * 2 / 3 - 1;
                const int left = fillBeside(bgr, probe);
                if (trace) std::printf("    tab left of LOCAL MARKET VALUE: fill %d\n", left);
                if (left >= 0 && std::abs(left - sellFill) >= 12) screen.side = left > sellFill ? 1 : 2;
            }
        }
        // ...and the cards themselves: BUY's have SHOP QUANTITY, LOCAL MARKET
        // VALUE's not. They tell the list where the heading and the tabs are
        // out of sight - the list scrolled - or not made out; where those
        // say the other, the list is not made out.
        const int byCards = labelled ? 1 : 2;
        if (screen.side == 0) screen.side = byCards;
        else if (screen.side != byCards) screen.side = 0;
        if (trace) {
            std::printf("    side %d: heading %d, BUY fill %d, LOCAL MARKET VALUE fill %d, cards %d\n", screen.side, heading,
                        buyFill, sellFill, byCards);
        }
    }
    screen.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return screen;
}

}  // namespace SCMiner
