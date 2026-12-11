// What a rock is made of, off the panel's composition list: 4.10's list by its
// table, 5.0's by line, named by the rock's kind and checked against it.
#include "RockContents.h"

#include "DevSwitch.h"
#include "LoadoutReader.h"
#include "MiningHardware.h"
#include "MiningLocations.h"
#include "PanelFive.h"
#include "RockScans.h"
#include "ScanPanel.h"
#include "TextLineReader.h"
#include "TextTools.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <regex>

namespace SCMiner {

namespace {

// Where the list is looked for, at size 1, from the labels' left edge and the
// MASS label's top. Every seat sets the same table - the share, the name
// beginning 58 right of where the share does, the quality ending 214 right
// of it, the lines 18.5 to 19.7 apart - but not at the same place: the
// Prospector's, the Golem's and the MOLE's own seat begin it at the labels'
// edge with the first line's middle 170 to 174 down, while a MOLE turret's
// panel leans, and its list begins 8 to 12 LEFT of the labels and a little
// further left with every line. So the table is found, not assumed: the
// column most lines begin at, the column most of them end at, and the lean
// between the lines. Its words are then cut where the table has them - a
// share never reaches 0.24 of the way across and a name begins at 0.274 -
// and not by the gaps in the lettering, which the ground behind a
// see-through HUD fills in at will (on Daymar's sand a ridge can run into
// a figure, a pole into a share).
constexpr double REGION_LEFT = -26.0;
constexpr double REGION_RIGHT = 236.0;
constexpr double REGION_TOP = 146.0;      // through the composition bar, which ends by 153
constexpr double REGION_BOTTOM = 300.0;   // six lines and some room
constexpr double LIST_FROM = 158.0;       // no line's middle is higher than this: the bar's ticks are, at 146
constexpr double FIRST_BY = 186.0;        // the first line's middle is no lower than this
constexpr double SHARE_FROM = -20.0;      // where the shares may begin, from the labels' edge
constexpr double SHARE_BY = 8.0;
constexpr double TABLE_LEAST = 190.0;     // from where a share begins to where a quality ends
constexpr double TABLE_MOST = 228.0;
constexpr double PITCH_LEAST = 15.5;      // from one line's middle to the next
constexpr double PITCH_MOST = 23.0;
constexpr double SAME_COLUMN = 3.0;       // how far a line's edge may stand off the column
constexpr double LEAN_MOST = 0.15;        // sideways per line of height
constexpr double SHARE_ENDS = 0.257;      // of the table's width: between the widest share and the names
constexpr double NAME_BEGINS = 0.262;
constexpr double SHARE_NUMERAL = 7.5;     // a share's numeral, at size 1: "100.00%" fits 0.257 of the table
constexpr double QUALITY_BEGINS = 0.85;   // three numerals' room before the table's end, and clear of a turret's INERT MATERIALS
constexpr double QUALITY_HOLDS = 0.135;   // of the table's width: what three numerals take at its end
constexpr double NUMERAL_GAP = 6.5;       // the most room between two numerals: a 1 stands narrow in a numeral's width
constexpr double SAME_TONE = 0.22;        // how far a quality's colour may be off its share's, each channel as its part of the three: 0.05 to 0.15 measured, 0.35 and more for ice and rock

const OreBands* bandsOf(const std::string& ore) {
    for (int b = 0; b < ORE_BANDS_COUNT; b++) {
        if (TextTools::sameAscii(ORE_BANDS[b].ore, ore)) return &ORE_BANDS[b];
    }
    return nullptr;
}

// Which of an ore's eight values a quality is, -1 for none of them
int bandOf(const std::string& ore, int quality) {
    const OreBands* bands = bandsOf(ore);
    if (!bands) return -1;
    for (int k = 0; k < 8; k++) {
        if (bands->bands[k] == quality) return k;
    }
    return -1;
}

// The numerals of a line the reader gave, with a full stop where it wrote
// one: a reader of words puts O for 0, I or l for 1, S for 5, B for 8 - and
// has a full-width stop and comma in its alphabet besides
std::string numerals(std::string text) {
    for (const auto& [wide, plain] : {std::pair<const char*, char>{"\xEF\xBC\x8C", ','},
                                      std::pair<const char*, char>{"\xEF\xBC\x8E", '.'},
                                      std::pair<const char*, char>{"\xEF\xBC\x85", '%'}}) {
        for (size_t at; (at = text.find(wide)) != std::string::npos;) text.replace(at, std::strlen(wide), 1, plain);
    }
    std::string out;
    for (unsigned char c : text) {
        if (c >= '0' && c <= '9') out += (char)c;
        else if (c == 'O' || c == 'o' || c == 'D' || c == 'Q') out += '0';
        else if (c == 'I' || c == 'l' || c == '|' || c == 'i') out += '1';
        else if (c == 'Z' || c == 'z') out += '2';
        else if (c == 'S' || c == 's') out += '5';
        else if (c == 'B') out += '8';
        else if (c == '.' || c == ',') out += '.';
        else if (c == '%') out += '%';
    }
    return out;
}

// Whether a line's name is the inert rest's: INERT MATERIALS, with a letter
// or two of it lost to the ground behind - "?DNERT MATEUAUS" and "?THERT
// MATERUAUS" over an ice asteroid. No ore has NERT or MATER in its name.
bool saysInert(const std::string& name) {
    std::string letters;
    for (char c : name) {
        const char up = (char)std::toupper((unsigned char)c);
        if (up >= 'A' && up <= 'Z') letters += up;
    }
    return letters.find("NERT") != std::string::npos || letters.find("MATER") != std::string::npos;
}

// The shares are cut off after the second place, not rounded: measured
// lists add up to 99.97 to 99.99, never to 100.00 or over. So a list of n
// lines that is the whole rock adds up to between 100 less n hundredths
// and 100.
bool sumIsTheRock(double sum, size_t lines) {
    return sum > 100.0 - 0.01 * (double)lines - 0.006 && sum < 100.006;
}

}  // namespace

bool parseShare(const std::string& text, float& percent) {
    const std::string seen = numerals(text);
    std::string digits;
    int stop = -1;
    for (char c : seen) {
        if (c == '%') break;
        if (c == '.') {
            if (stop < 0 && !digits.empty()) stop = (int)digits.size();
            continue;
        }
        digits += c;
    }
    // Always to two places, "0.01%" to "100.00%": the last two numerals are
    // the hundredths, with the stop read or lost. One read elsewhere - a
    // numeral lost behind it - is no share.
    if (digits.size() < 3 || digits.size() > 5) return false;
    const int whole = (int)digits.size() - 2;
    if (stop >= 0 && stop != whole) return false;
    const double value = std::atoi(digits.substr(0, (size_t)whole).c_str()) + std::atoi(digits.substr((size_t)whole).c_str()) / 100.0;
    if (value <= 0.0 || value > 100.0) return false;
    percent = (float)value;
    return true;
}

bool parseQuality(const std::string& text, int& quality) {
    const std::string seen = numerals(text);
    if (seen.empty() || seen.size() > 4) return false;
    for (char c : seen) {
        if (c < '0' || c > '9') return false;
    }
    const int value = std::atoi(seen.c_str());
    if (value > 1000) return false;
    quality = value;
    return true;
}

bool qualityOfOre(const std::string& ore, int quality) {
    return bandOf(ore, quality) >= 0;
}

namespace {

// Lines the quality alone leaves to two ores, named by the parts of the rock:
// each part is one line at the most, at a quality its roll can come to -
// lowestQualityBand to topQualityBand. A Hephaestanite rock's bulk at 330
// could be Quartz by its value, but where Quartz has its own line at 522 it
// is not. Where that still leaves two ways, the rock's weight decides: its
// kg per SCU is 142.857 times its parts' densities by their shares, the
// inert rest at 1.0, within a few per cent for each rock read so far, and the
// bulk named the other ore is an eighth off.
bool nameByParts(const std::vector<const RockPart*>& parts, const RockContents& contents, double kgPerScu,
                 std::vector<std::string>& named) {
    const size_t lines = contents.parts.size();
    std::vector<std::vector<size_t>> fits(lines);
    for (size_t i = 0; i < lines; i++) {
        const RockPartRead& line = contents.parts[i];
        if (line.inert || line.quality == 0) continue;
        for (size_t p = 0; p < parts.size(); p++) {
            const int band = bandOf(parts[p]->ore, line.quality);
            if (band >= 0 && band >= lowestQualityBand(*parts[p]) && band <= topQualityBand(parts[p]->qualityScale)) {
                fits[i].push_back(p);
            }
        }
        if (fits[i].empty()) return false;
    }
    std::vector<std::vector<std::string>> ways;
    std::vector<bool> taken(parts.size(), false);
    std::vector<std::string> way(lines);
    std::function<void(size_t)> place = [&](size_t i) {
        if (ways.size() > 16) return;
        if (i == lines) {
            if (std::find(ways.begin(), ways.end(), way) == ways.end()) ways.push_back(way);
            return;
        }
        if (fits[i].empty()) {   // the inert rest
            way[i].clear();
            place(i + 1);
            return;
        }
        for (size_t p : fits[i]) {
            if (taken[p]) continue;
            taken[p] = true;
            way[i] = parts[p]->ore;
            place(i + 1);
            taken[p] = false;
        }
    };
    place(0);
    if (ways.size() == 1) {
        named = ways[0];
        return true;
    }
    if (ways.empty() || kgPerScu <= 0) return false;
    // Within 4 % - each ore's rocks shared so far weigh within 1 % of their
    // parts as a rule, Savrilium's 2 % - and every other way 8 % off at the
    // least. A small line of 3 % is not told apart that way: it moves the
    // weight by under 1 %.
    double best = 1e9, second = 1e9;
    size_t at = 0;
    for (size_t w = 0; w < ways.size(); w++) {
        double density = 0;
        for (size_t i = 0; i < lines; i++) {
            density += contents.parts[i].percent / 100.0 * (ways[w][i].empty() ? 1.0 : oreDensity(ways[w][i]));
        }
        if (density <= 0) continue;
        const double off = std::fabs(kgPerScu / (RockScans::KG_PER_SCU_AT_DENSITY_ONE * density) - 1.0);
        if (off < best) {
            second = best;
            best = off;
            at = w;
        } else if (off < second) {
            second = off;
        }
    }
    if (best > 0.04 || second < 0.08) return false;
    named = ways[at];
    return true;
}

}  // namespace

bool nameContentsByRock(const std::string& rockOre, RockContents& contents, double kgPerScu) {
    std::vector<const RockPart*> parts;
    for (int i = 0; i < ROCK_PART_COUNT; i++) {
        if (TextTools::sameAscii(ROCK_PARTS[i].rock, rockOre)) parts.push_back(&ROCK_PARTS[i]);
    }
    if (parts.empty() || contents.parts.empty()) return false;
    // A line is the ore whose value its quality is - of the ores a rock of
    // this kind holds, and within what that part of it can come to. The
    // panel does not keep the files' order - a Hephaestanite rock can list
    // Silicon first, a Bexalite rock Gold before Borase - and a piece broken
    // off a rock holds whatever share of a part fell to it: all Iron at 325,
    // or a seventh Iron at 664 and the rest inert. So neither the order nor
    // the share says which line is what; the quality does, wherever the
    // rock's ores share no value - all but two kinds: Hephaestanite and
    // Quartz, each the other's side ore, both begin at 330. Their lines at
    // 330 are named by the parts the other lines took, or by the rock's
    // weight (nameByParts); failing both, they are read by name. The line
    // without a quality is the inert rest.
    std::vector<std::string> named(contents.parts.size());
    bool twoOres = false;
    int rests = 0;
    for (size_t i = 0; i < contents.parts.size(); i++) {
        const RockPartRead& line = contents.parts[i];
        if (line.inert || line.quality == 0) {
            rests++;
            continue;
        }
        for (const RockPart* part : parts) {
            const int band = bandOf(part->ore, line.quality);
            if (band < 0 || band > topQualityBand(part->qualityScale)) continue;
            // two ores have that value
            if (!named[i].empty() && !TextTools::sameAscii(part->ore, named[i])) twoOres = true;
            named[i] = part->ore;
        }
        if (named[i].empty()) return false;
    }
    if (rests > 1) return false;
    if (twoOres && !nameByParts(parts, contents, kgPerScu, named)) return false;
    for (size_t i = 0; i < contents.parts.size(); i++) {
        contents.parts[i].ore = named[i];
        contents.parts[i].inert = named[i].empty();
    }
    return true;
}

bool contentsFitRock(const std::string& rockOre, const RockContents& contents) {
    std::vector<const RockPart*> parts;
    for (int i = 0; i < ROCK_PART_COUNT; i++) {
        if (TextTools::sameAscii(ROCK_PARTS[i].rock, rockOre)) parts.push_back(&ROCK_PARTS[i]);
    }
    // Ore by ore, of the ores the rock is built of: its lines' bands, the
    // highest first, against what its parts can come to, the furthest first.
    // A line too many, or one above its part's reach, and they are not this
    // rock's.
    for (const RockPart* part : parts) {
        std::vector<int> reach, bands;
        for (const RockPart* other : parts) {
            if (TextTools::sameAscii(other->ore, part->ore)) reach.push_back(topQualityBand(other->qualityScale));
        }
        for (const RockPartRead& line : contents.parts) {
            if (!line.inert && TextTools::sameAscii(part->ore, line.ore)) {
                bands.push_back(bandOf(line.ore, line.quality));
            }
        }
        if (bands.size() > reach.size()) return false;
        std::sort(reach.rbegin(), reach.rend());
        std::sort(bands.rbegin(), bands.rend());
        for (size_t i = 0; i < bands.size(); i++) {
            if (bands[i] > reach[i]) return false;
        }
    }
    return true;
}

bool contentsHold(RockContents& contents) {
    double sum = 0;
    bool named = !contents.parts.empty();
    for (const RockPartRead& part : contents.parts) {
        sum += part.percent;
        if (part.inert) {
            if (part.quality != 0) named = false;
        } else if (part.ore.empty() || bandOf(part.ore, part.quality) < 0) {
            named = false;
        }
    }
    contents.sum = (float)sum;
    contents.whole = named && sumIsTheRock(sum, contents.parts.size());
    return contents.whole;
}

cv::Rect rockContentsRegion(const ScanPanel& panel, const cv::Size& frame) {
    if (panel.labelGlyph == FIVE_PANEL) return fiveContentsRegion(panel, frame);
    if (panel.labels.x < 0 || panel.labelScale <= 0) return cv::Rect();
    const double u = panel.labelScale;
    const cv::Rect wanted(cv::Point((int)std::lround(panel.labels.x + REGION_LEFT * u), (int)std::lround(panel.labels.y + REGION_TOP * u)),
                          cv::Point((int)std::lround(panel.labels.x + REGION_RIGHT * u), (int)std::lround(panel.labels.y + REGION_BOTTOM * u)));
    return wanted & cv::Rect(0, 0, frame.width, frame.height);
}

namespace {

// One reading of the list: the lines found in `ink`, the lettering of the
// region as white on black, and read off the picture itself. `edge` is the
// labels' left edge in the region.
bool readList(const cv::Mat& frame, const cv::Rect& region, const cv::Mat& ink, double u, int edge,
              const std::string& rockOre, double kgPerScu, TextLineReader& lines, RockContents& out,
              const std::string& dumpAs) {
    out = RockContents();
    auto done = [&](bool ok, const std::string& why) {
        if (!why.empty()) out.note = why;
        return ok;
    };
    const cv::Rect picture(0, 0, frame.cols, frame.rows);
    const char* dump = dumpAs.empty() ? nullptr : dumpAs.c_str();
    cv::Mat drawn;
    if (dump) {
        cv::imwrite(std::string(dump) + "_region.png", frame(region));
        cv::imwrite(std::string(dump) + "_ink.png", ink);
        drawn = frame(region).clone();
    }

    // The letters, and the rows they stand in: a letter joins the row its
    // middle falls in, and a row is never taller than a bracket
    cv::Mat labels, stats, centres;
    const int count = cv::connectedComponentsWithStats(ink, labels, stats, centres, 8, CV_32S);
    std::vector<cv::Rect> letters;
    for (int i = 1; i < count; i++) {
        const cv::Rect r(stats.at<int>(i, cv::CC_STAT_LEFT), stats.at<int>(i, cv::CC_STAT_TOP),
                         stats.at<int>(i, cv::CC_STAT_WIDTH), stats.at<int>(i, cv::CC_STAT_HEIGHT));
        if (r.height < 5 * u || r.height > 17 * u) continue;
        if (stats.at<int>(i, cv::CC_STAT_AREA) < 4) continue;
        if (r.width <= 20 * u) {
            letters.push_back(r);
            continue;
        }
        // Numerals run together: the panel sways with the pilot's head, and at a
        // scale of 0.95 "05%" can come out as one piece 20 px wide and "70%" as
        // one of 28. Such a piece is cut where it is thinnest, about a numeral's
        // width apart; wider than a word it is no lettering at all.
        if (r.width > 90 * u) continue;
        const int n = (std::max)(2, (int)std::lround(r.width / (0.62 * r.height)));
        std::vector<int> column((size_t)r.width, 0);
        for (int y = r.y; y < r.y + r.height; y++) {
            const int* row = labels.ptr<int>(y);
            for (int x = r.x; x < r.x + r.width; x++) column[(size_t)(x - r.x)] += row[x] == i ? 1 : 0;
        }
        int from = 0;
        for (int k = 1; k < n; k++) {
            const int guess = k * r.width / n, reach = (std::max)(1, r.width / n / 3);
            int cut = guess;
            for (int x = (std::max)(from + 2, guess - reach); x <= (std::min)(r.width - 2, guess + reach); x++) {
                if (column[(size_t)x] < column[(size_t)cut]) cut = x;
            }
            if (cut <= from + 1) continue;
            letters.push_back(cv::Rect(r.x + from, r.y, cut - from, r.height));
            from = cut;
        }
        letters.push_back(cv::Rect(r.x + from, r.y, r.width - from, r.height));
    }
    struct Row {
        int top, bottom;
        std::vector<cv::Rect> parts;
    };
    std::vector<Row> rows;
    std::sort(letters.begin(), letters.end(), [](const cv::Rect& a, const cv::Rect& b) {
        return a.y * 2 + a.height < b.y * 2 + b.height;
    });
    for (const cv::Rect& p : letters) {
        const int middle = p.y + p.height / 2;
        Row* into = nullptr;
        for (Row& r : rows) {
            if (middle >= r.top && middle <= r.bottom) into = &r;
        }
        if (!into) {
            rows.push_back({p.y, p.y + p.height - 1, {}});
            into = &rows.back();
        }
        into->parts.push_back(p);
        const int top = (std::min)(into->top, p.y), bottom = (std::max)(into->bottom, p.y + p.height - 1);
        if (bottom - top + 1 <= 17 * u) {
            into->top = top;
            into->bottom = bottom;
        }
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.top < b.top; });

    // The column most rows have a letter's edge at - the left edge where the
    // shares begin, the right edge where the qualities end. A row has a say
    // with every letter it has between `from` and `to`; rock and sky put a
    // letter anywhere, but not in the same place line after line. Of two
    // columns as many rows stand at, the outer is the table's: the shares'
    // second numerals line up as well as their first. Not every row has a
    // say, though: over an ice asteroid the ground makes rows of its own,
    // enough to outvote a short list. So where the shares begin is said by
    // rows that begin like a share - three letters at the least within a
    // share's width - and where the qualities end by the rows that do begin
    // there, with a letter that ends like a quality: as tall as the share's
    // numerals and of their colour - every seat sets the two in one ink, and
    // the names in another - and a numeral wide or a numeral's gap after the
    // letter before it. Ice right of the list can put a letter beside every
    // line, further out than the qualities, and widen the table. Not level
    // with the share, though: the panel sways with the pilot's head, and a
    // line's end can stand five pixels under its beginning.
    struct Column {
        int at = -1;                           // -1: none
        std::vector<std::pair<int, int>> has;  // row, and that row's own edge there
    };
    const int same = (std::max)(2, (int)std::lround(SAME_COLUMN * u));
    auto columnOf = [&](bool leftEdges, double from, double to, const std::function<bool(size_t, int)>& hasSay) {
        Column best;
        std::vector<int> edges;
        for (size_t r = 0; r < rows.size(); r++) {
            for (const cv::Rect& p : rows[r].parts) {
                const int e = leftEdges ? p.x : p.x + p.width;
                if (e >= from && e <= to && hasSay(r, e)) edges.push_back(e);
            }
        }
        std::sort(edges.begin(), edges.end());
        if (!leftEdges) std::reverse(edges.begin(), edges.end());
        for (int at : edges) {
            Column column;
            column.at = at;
            for (size_t r = 0; r < rows.size(); r++) {
                int nearest = -1;
                for (const cv::Rect& p : rows[r].parts) {
                    const int e = leftEdges ? p.x : p.x + p.width;
                    if (std::abs(e - at) > same || !hasSay(r, e)) continue;
                    if (nearest < 0 || std::abs(e - at) < std::abs(nearest - at)) nearest = e;
                }
                if (nearest >= 0) column.has.push_back({(int)r, nearest});
            }
            if (column.has.size() > best.has.size()) best = column;   // (the outermost first, so it wins a tie)
        }
        return best;
    };
    const Column begins = columnOf(true, edge + SHARE_FROM * u, edge + SHARE_BY * u, [&](size_t r, int from) {
        int letters = 0;
        for (const cv::Rect& p : rows[r].parts) {
            if (p.x >= from && p.x + p.width / 2.0 <= from + SHARE_ENDS * TABLE_LEAST * u) letters++;
        }
        return letters >= 3;
    });
    if (begins.at < 0) return done(false, "no lines under the bar");
    // (the share's numerals in each of those rows: how tall the middle one is, and their colour)
    const cv::Mat regionPicture = frame(region);
    auto toneOf = [&](const cv::Rect& box) {
        const cv::Scalar mean = cv::mean(regionPicture(box), ink(box));
        const double all = mean[0] + mean[1] + mean[2];
        return all > 0 ? cv::Vec3d(mean[0] / all, mean[1] / all, mean[2] / all) : cv::Vec3d(0, 0, 0);
    };
    struct Share {
        int tall = 0;
        cv::Vec3d tone;
    };
    std::map<int, Share> shareOfRow;
    for (const auto& [row, from] : begins.has) {
        std::vector<int> tall;
        cv::Rect box;
        for (const cv::Rect& p : rows[(size_t)row].parts) {
            if (p.x >= from && p.x + p.width / 2.0 <= from + SHARE_ENDS * TABLE_LEAST * u) {
                tall.push_back(p.height);
                box = tall.size() == 1 ? p : (box | p);
            }
        }
        if (tall.empty()) continue;
        std::sort(tall.begin(), tall.end());
        shareOfRow[row] = {tall[tall.size() / 2], toneOf(box)};
    }
    const int asTall = (std::max)(2, (int)std::lround(2 * u));
    if (dump) {
        for (const auto& [row, share] : shareOfRow) {
            for (const cv::Rect& p : rows[(size_t)row].parts) {
                const int end = p.x + p.width;
                if (end < begins.at + TABLE_LEAST * u - 30 * u || end > begins.at + TABLE_MOST * u) continue;
                const cv::Vec3d tone = toneOf(p);
                std::cerr << "row " << row << " share tall " << share.tall << " tone " << share.tone << " | piece ends "
                          << (end - edge) / u << " tall " << p.height << " wide " << p.width << " tone off "
                          << std::abs(tone[0] - share.tone[0]) + std::abs(tone[1] - share.tone[1]) + std::abs(tone[2] - share.tone[2])
                          << std::endl;
            }
        }
    }
    const Column ends = columnOf(false, begins.at + TABLE_LEAST * u, begins.at + TABLE_MOST * u, [&](size_t r, int end) {
        const auto share = shareOfRow.find((int)r);
        if (share == shareOfRow.end()) return false;
        for (const cv::Rect& p : rows[r].parts) {
            if (p.x + p.width != end || std::abs(p.height - share->second.tall) > asTall) continue;
            const cv::Vec3d tone = toneOf(p);
            const cv::Vec3d& wanted = share->second.tone;
            if (std::abs(tone[0] - wanted[0]) + std::abs(tone[1] - wanted[1]) + std::abs(tone[2] - wanted[2]) > SAME_TONE) continue;
            if (p.width >= 4.5 * u) return true;
            for (const cv::Rect& q : rows[r].parts) {
                const int gap = p.x - (q.x + q.width);
                if (&q != &p && gap >= 0 && gap <= NUMERAL_GAP * u) return true;
            }
        }
        return false;
    });
    if (ends.at < 0) return done(false, "no qualities beside the lines");
    auto middleOf = [&](int r) { return (rows[(size_t)r].top + rows[(size_t)r].bottom) / 2.0; };
    // The lean: how far the lines' beginnings move sideways from one line to
    // the next, by the straight line through them - with three at the least,
    // and no steeper than a turret's panel leans
    double lean = 0;
    if (begins.has.size() >= 3) {
        double sy = 0, sx = 0, syy = 0, sxy = 0;
        for (const auto& [r, x] : begins.has) {
            const double y = middleOf(r);
            sy += y;
            sx += x;
            syy += y * y;
            sxy += x * y;
        }
        const double n = (double)begins.has.size(), spread = n * syy - sy * sy;
        if (spread > 1) lean = (std::max)(-LEAN_MOST, (std::min)(LEAN_MOST, (n * sxy - sx * sy) / spread));
    }
    auto standsAt = [&](const Column& column) {
        // where the column stands at the region's top, by the middle one of its rows
        std::vector<double> at;
        for (const auto& [r, x] : column.has) at.push_back(x - lean * middleOf(r));
        std::sort(at.begin(), at.end());
        return at[at.size() / 2];
    };
    const double beginsAt = standsAt(begins), endsAt = standsAt(ends);
    const double width = endsAt - beginsAt;
    if (width < TABLE_LEAST * u || width > TABLE_MOST * u) return done(false, "no table between the columns");
    const std::string table = "; table " + std::to_string((int)std::lround((beginsAt - edge) / u)) + " to " +
                              std::to_string((int)std::lround((endsAt - edge) / u)) + " by " +
                              std::to_string((int)begins.has.size()) + " and " + std::to_string((int)ends.has.size()) +
                              " rows, lean " + std::to_string((int)std::lround(lean * 100)) + " %";

    // The lines: every stretch of the picture in which the shares' column
    // has lettering. Not the rows of letters above - at 1080 lines the glow
    // runs a share's numerals into one piece, too wide for a letter, and a
    // line whose numerals do not stand apart is a line all the same (the Tin
    // rock of tests/scanpanel: one line of its four was found by letters).
    struct Entry {
        int top = 0, bottom = 0;     // of the share's lettering, in the region
        double from = 0, to = 0;     // where the line begins and ends
        double column = 0;           // ...and where the shares' column begins at its height
        double qualityFrom = 0;      // where its quality begins
    };
    std::vector<Entry> entries;
    std::vector<int> inked((size_t)ink.rows, 0);
    for (int y = 0; y < ink.rows; y++) {
        const int x0 = (std::max)(0, (int)std::lround(beginsAt + lean * y));
        const int x1 = (std::min)(ink.cols, (int)std::lround(beginsAt + lean * y + SHARE_ENDS * width));
        if (x1 > x0) inked[(size_t)y] = cv::countNonZero(ink.row(y).colRange(x0, x1));
    }
    const int inkLeast = (std::max)(3, (int)std::lround(4 * u));
    for (int y = 0; y < ink.rows; y++) {
        if (inked[(size_t)y] < inkLeast) continue;
        int end = y;
        while (end + 1 < ink.rows && inked[(size_t)end + 1] >= inkLeast) end++;
        Entry entry;
        entry.top = y;
        entry.bottom = end + 1;
        y = end;
        const int tall = entry.bottom - entry.top;
        const double middle = (entry.top + entry.bottom) / 2.0;
        if (tall < 6 * u || tall > 16 * u) continue;
        if (middle < (LIST_FROM - REGION_TOP) * u) continue;   // the composition bar's own row of ticks
        entry.from = beginsAt + lean * middle;
        entry.column = entry.from;
        entry.to = endsAt + lean * middle;
        // Where its letters do stand apart, the line's own edges are taken
        // for the column's, and its quality is the word it ends with: from
        // the letter that ends it leftwards while they stand a numeral
        // apart. Where the ground has run into the numerals there is no
        // such letter, and the quality is looked for where three numerals
        // would stand - a turret sets its names wider than the other seats,
        // and INERT MATERIALS ends where a fourth would begin.
        std::vector<cv::Rect> across;
        for (size_t r = 0; r < rows.size(); r++) {
            const double m = middleOf((int)r);
            if (m < entry.top || m > entry.bottom) continue;
            across.insert(across.end(), rows[r].parts.begin(), rows[r].parts.end());
            for (const auto& [has, x] : begins.has) {
                if (has == (int)r) entry.from = x;
            }
            for (const auto& [has, x] : ends.has) {
                if (has == (int)r) entry.to = x;
            }
        }
        std::sort(across.begin(), across.end(), [](const cv::Rect& a, const cv::Rect& b) { return a.x < b.x; });
        int last = -1;
        for (size_t i = 0; i < across.size(); i++) {
            if (std::abs(across[i].x + across[i].width - entry.to) <= same) last = (int)i;
        }
        entry.qualityFrom = entry.from + QUALITY_BEGINS * width;
        if (last >= 0) {
            // three numerals' room, and a fourth before them for the 1000 a
            // rock's best part can come to
            auto joins = [&](int i) {
                return i > 0 && across[(size_t)i].x - (across[(size_t)i - 1].x + across[(size_t)i - 1].width) <= NUMERAL_GAP * u;
            };
            int first = last;
            while (joins(first) && across[(size_t)first - 1].x + across[(size_t)first - 1].width / 2.0 >= entry.to - QUALITY_HOLDS * width) first--;
            if (last - first == 2 && joins(first) && across[(size_t)first - 1].x >= entry.from + 0.78 * width) first--;
            entry.qualityFrom = across[(size_t)first].x - 3 * u;
        }
        entries.push_back(entry);
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.top < b.top; });

    // A word as the reader wants it: a letter's room either side and a few
    // pixels above and below - a line, not ink shaved to its edge
    const int pad = (std::max)(3, (int)std::lround(5 * u));
    const int lift = (std::max)(2, (int)std::lround(3 * u));
    auto cropOf = [&](const Entry& entry, double from, double to) {
        return cv::Rect(cv::Point(region.x + (int)std::lround(from), region.y + entry.top - lift),
                        cv::Point(region.x + (int)std::lround(to), region.y + entry.bottom + lift)) & picture;
    };
    // ...the share from the shares' column at the latest: they all begin there,
    // and a line whose first numeral is too thin or too faint to stand out -
    // the 1 of 1.04 % over a bright sky - has its own beginning found at the
    // numeral after it. Cut there, 10.75 came back as 0.75 and 1.04 as .04,
    // which is no share, and the list ended a line early (turret, 21 October
    // 2026).
    auto shareOf = [&](const Entry& e, double shift) {
        const double from = (std::min)(e.from, e.column) + shift;
        return cropOf(e, from - pad, from + SHARE_ENDS * width);
    };
    auto nameOf = [&](const Entry& e) {
        return cropOf(e, (std::min)(e.from, e.column) + NAME_BEGINS * width, e.qualityFrom - u);
    };
    auto qualityOf = [&](const Entry& e) { return cropOf(e, e.qualityFrom, e.to + pad); };
    // The lines, from the first that begins with a share, one under the
    // other, until the rock is accounted for or something else follows -
    // the Golem has LOCK, TARG and AUTO a line's pitch under its list. The
    // shares read `shift` off their column.
    int cut = 0;
    auto pass = [&](double shift) -> bool {
        out = RockContents();
        std::vector<const Entry*> list;
        bool read = true;
        double sum = 0;
        for (const Entry& entry : entries) {
            const int middle = (entry.top + entry.bottom) / 2;
            if (list.empty()) {
                if (middle > (FIRST_BY - REGION_TOP) * u) break;
            } else {
                const int step = middle - (list.back()->top + list.back()->bottom) / 2;
                if (step < PITCH_LEAST * u) continue;
                if (step > PITCH_MOST * u) break;
            }
            RockPartRead part;
            const cv::Rect share = shareOf(entry, shift), quality = qualityOf(entry);
            if (share.width < 20 * u || quality.width < 8 * u) continue;
            part.shareText = lines.read(frame(share)).text;
            if (dump) {
                cv::imwrite(std::string(dump) + "_share" + std::to_string(cut) + ".png", frame(share));
                cv::imwrite(std::string(dump) + "_quality" + std::to_string(cut) + ".png", frame(quality));
                cv::imwrite(std::string(dump) + "_name" + std::to_string(cut) + ".png", frame(nameOf(entry)));
                cv::rectangle(drawn, share - region.tl(), cv::Scalar(0, 255, 0));
                cv::rectangle(drawn, nameOf(entry) - region.tl(), cv::Scalar(255, 160, 0));
                cv::rectangle(drawn, quality - region.tl(), cv::Scalar(0, 0, 255));
                cut++;
            }
            if (!parseShare(part.shareText, part.percent)) {
                if (list.empty()) continue;
                break;
            }
            // The quality: three or four numerals, one of the ore's values - no
            // ore's is under 262. Anything else is the inert rest's 0 or a quality
            // that did not read, and the 0 itself does not say which: a dotted zero
            // on its own comes back from the reader as 0, as @, as an 8 or as a
            // Chinese character, and so does the one numeral left of a 917 the
            // ground has swallowed the rest of. The line's name says it: INERT
            // MATERIALS, in every seat.
            part.qualityText = lines.read(frame(quality)).text;
            int value = 0;
            if (parseQuality(part.qualityText, value) && value >= 100) {
                part.quality = value;
            } else {
                const cv::Rect name = nameOf(entry);
                if (name.width >= 20 * u) part.nameText = lines.read(frame(name)).text;
                if (saysInert(part.nameText)) {
                    part.quality = 0;
                    part.inert = true;
                } else {
                    part.quality = -1;
                    read = false;
                }
            }
            out.parts.push_back(part);
            list.push_back(&entry);
            sum += part.percent;
            if (sumIsTheRock(sum, list.size()) || sum > 100.006 || list.size() == 7) break;
        }
        if (dump) cv::imwrite(std::string(dump) + "_words.png", drawn);
        if (list.empty()) return done(false, "no lines under the bar" + table);
        if (!read) {
            contentsHold(out);
            out.whole = false;
            return done(false, "a quality did not read" + table);
        }
        // The names: by the rock's kind where that fits, else read. Either way
        // the lines have to be a rock's of that kind - see contentsFitRock.
        auto holds = [&]() {
            if (!contentsHold(out)) return false;
            if (rockOre.empty() || contentsFitRock(rockOre, out)) return true;
            out.whole = false;
            return false;
        };
        if (!rockOre.empty() && nameContentsByRock(rockOre, out, kgPerScu)) {
            return done(holds(), "named by the rock's kind" + table);
        }
        for (size_t i = 0; i < list.size(); i++) {
            RockPartRead& part = out.parts[i];
            if (part.inert) continue;
            const cv::Rect name = nameOf(*list[i]);
            if (name.width < 20 * u) continue;
            part.nameText = lines.read(frame(name)).text;
            // (a line with a quality that calls itself inert is no line of the list)
            if (!saysInert(part.nameText)) part.ore = snapOreName(part.nameText);
        }
        return done(holds(), "names read" + table);
    };
    if (pass(0)) return true;
    // ...and once more a numeral further left, where the list did not come
    // out whole. Where every share's first numeral was too faint to stand out
    // - a turret's 10.75, 38.47 and 50.76 over a bright sky - the column
    // itself was found a numeral to the right, and each share lost its first
    // numeral and took the name's first letter: 0.75%T, 3.47%T, 0.76%IN. The
    // lines have to add up to the rock again, so a wrong one does not pass.
    const RockContents first = out;
    if (pass(-SHARE_NUMERAL * u)) {
        out.note += ", a numeral left";
        return true;
    }
    out = first;
    return false;
}

}  // namespace

bool readRockContents(const cv::Mat& frame, const ScanPanel& panel, const std::string& rockOre,
                      TextLineReader& lines, RockContents& out, double kgPerScu) {
    out = RockContents();
    const auto started = std::chrono::steady_clock::now();
    auto done = [&](bool ok) {
        out.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        return ok;
    };
    if (frame.empty() || panel.labels.x < 0 || panel.labelScale <= 0) {
        out.note = "no label column";
        return done(false);
    }
    // a 5.0 panel's list is read by line off the panel's look (readFiveContents)
    if (panel.labelGlyph == FIVE_PANEL) {
        out.note = "5.0: read by line off the panel's look";
        return done(false);
    }
    const double u = panel.labelScale;
    const cv::Rect region = rockContentsRegion(panel, frame.size());
    if (region.width < 215 * u || region.height < 40 * u) {
        out.note = "the list is off the picture";
        return done(false);
    }
    const int edge = panel.labels.x - region.x;
    const char* dump = DEV_ENV("SCMINER_CONTENTS_DUMP");
    if (readList(frame, region, hudLetteringInk(frame(region), u), u, edge, rockOre, kgPerScu, lines, out,
                 dump ? dump : "")) {
        return done(true);
    }
    // Over snow the lettering is the darker of the two: a turret's orange
    // shares measure 219/146/113 where they are most themselves, on a ground
    // of 200/198/204 - a shade over it in red, well under it in green and
    // blue - and what stands out of the ground finds only a few strokes of
    // them. So a list that did not come out whole is looked for once more
    // in what stands out of the picture's negative: the shares and the
    // qualities, which is all the table is found by. The words are read off
    // the picture as it is either way.
    cv::Mat negative;
    cv::bitwise_not(frame(region), negative);
    RockContents dark;
    if (readList(frame, region, hudLetteringInk(negative, u), u, edge, rockOre, kgPerScu, lines, dark,
                 dump ? std::string(dump) + "_dark" : std::string())) {
        out = dark;
        out.note += "; dark on bright";
        return done(true);
    }
    if (out.parts.empty() && !dark.parts.empty()) {
        out = dark;
        out.note += "; dark on bright";
    }
    return done(false);
}

bool sameMassRead(float a, float b) {
    if (a <= 0 || b <= 0) return false;
    const std::string x = std::to_string(std::lround(a)), y = std::to_string(std::lround(b));
    if (x == y) return true;
    if (x.size() != y.size()) return false;
    int differ = 0;
    for (size_t i = 0; i < x.size(); i++) differ += x[i] != y[i] ? 1 : 0;
    return differ == 1;
}

namespace {

// A 5.0 look's own reading of its mass or its volume: the value its readings
// of the row give most often - the glyph reader's where its text is whole,
// the second reader's on the glyph's box and where the row's label stands -
// and how many gave it; 0 where none reads, or two give others once each
float ownFigure(const FiveFigure& row, bool volume, int& said) {
    std::vector<float> values;
    auto take = [&](const std::string& text, bool byLine) {
        std::string value = text, modifier;
        if (byLine && !fiveLineFigure(text, volume ? FiveRow::VOLUME : FiveRow::MASS, value, modifier)) return;
        float v = 0;
        if ((volume ? fiveVolume(value, v) : fiveWhole(value, v)) && v > 0) values.push_back(v);
    };
    if (row.whole) take(row.text, false);
    if (row.lineMean >= 0) take(row.lineText, true);
    if (row.labelMean >= 0) take(row.labelText, true);
    const float apart = volume ? 0.0005f : 0.5f;
    float best = 0;
    bool tie = false;
    said = 0;
    for (float v : values) {
        const int n = (int)std::count_if(values.begin(), values.end(), [&](float w) { return std::fabs(w - v) < apart; });
        if (n > said) {
            best = v;
            said = n;
            tie = false;
        } else if (n == said && std::fabs(best - v) >= apart) {
            tie = true;
        }
    }
    if (tie) said = 0;
    return tie ? 0.0f : best;
}

// The values a 5.0 look's readings of its mass or its volume give, one per
// reading that reads a value (ownFigure counts them)
std::vector<float> ownFigureValues(const FiveFigure& row, bool volume) {
    std::vector<float> values;
    auto take = [&](const std::string& text, bool byLine) {
        std::string value = text, modifier;
        if (byLine && !fiveLineFigure(text, volume ? FiveRow::VOLUME : FiveRow::MASS, value, modifier)) return;
        float v = 0;
        if ((volume ? fiveVolume(value, v) : fiveWhole(value, v)) && v > 0) values.push_back(v);
    };
    if (row.whole) take(row.text, false);
    if (row.lineMean >= 0) take(row.lineText, true);
    if (row.labelMean >= 0) take(row.labelText, true);
    return values;
}

}  // namespace

// The panel shows the rock the look is of, its list with it: where the look
// reads its own mass on two of its readings alike and that mass is not the
// rock on view's - the panel moved on to the next rock, and the view still
// shows the last one until the steadier gives the new one -, the list is
// that rock's and is weighed by its mass and its volume (none where the look
// did not read its volume alike twice), never by the rock on view's. On the
// app's looks of session 145519 every line of 1,159 kg's list read right on
// 27 looks, each weighed by the 502 kg rock on view before it and refused
// (line bright round 4); and a list that fitted the rock on view would have
// been taken for that rock.
bool fiveListWeighedBy(const FiveLook& look, float& mass, float& scu) {
    int said = 0, scuSaid = 0;
    const float own = ownFigure(look.mass, false, said);
    if (own <= 0 || said < 2 || sameMassRead(own, mass)) return false;
    const float ownScu = ownFigure(look.volume, true, scuSaid);
    mass = own;
    scu = scuSaid >= 2 ? ownScu : 0.0f;
    return true;
}

namespace {

// A line of the list as one look read it (FiveListSlot): its share, ore and
// quality as readFiveContents takes them, the share's numerals before its
// per cent sign (before the first letter where it has none), and whether it
// reads no line of a list at all - neither a share nor an ore's name
FiveListSlot listSlotOf(const std::string& read) {
    FiveListSlot slot;
    std::string t = read;
    for (const auto& [wide, plain] : {std::pair<const char*, char>{"\xEF\xBC\x85", '%'}, {"\xEF\xBC\x8E", '.'},
                                      {"\xEF\xBC\x8C", ','}, {"\xE3\x80\x82", '.'}}) {
        for (size_t at; (at = t.find(wide)) != std::string::npos;) t.replace(at, std::strlen(wide), 1, plain);
    }
    size_t cut = t.find('%');
    if (cut == std::string::npos) {
        cut = 0;
        while (cut < t.size() && !std::isalpha((unsigned char)t[cut])) cut++;
    }
    for (size_t i = 0; i < cut; i++) {
        if (t[i] >= '0' && t[i] <= '9') slot.numerals += t[i];
    }
    float share = 0;
    std::string ore;
    if (fiveListByLine(read, share, ore)) {
        slot.percent = share;
        slot.ore = ore;
        if (ore == "Inert") {
            slot.parsed = true;
        } else {
            const size_t end = read.find_last_not_of(" ");
            size_t from = end == std::string::npos ? std::string::npos : read.find_last_not_of("0123456789", end);
            from = from == std::string::npos ? 0 : from + 1;
            const std::string quality = end == std::string::npos ? std::string() : read.substr(from, end + 1 - from);
            slot.parsed = quality.size() >= 3 && quality.size() <= 4;
            if (slot.parsed) slot.quality = std::atoi(quality.c_str());
        }
    }
    static const std::regex shareAhead("^ *[^0-9]{0,3}?[0-9]{1,3}[.,]?[0-9]{2} *%");
    std::string letters;
    for (char c : t) {
        if (std::isalpha((unsigned char)c)) letters += (char)std::toupper((unsigned char)c);
    }
    slot.empty = !std::regex_search(t, shareAhead) && letters.find("NERT") == std::string::npos &&
                 letters.find("MATER") == std::string::npos && snapOreName(t).empty();
    return slot;
}

// Two readings of a line that say the same: share, ore and quality
bool sameValue(const FiveListSlot& a, const FiveListSlot& b) {
    return std::lround(a.percent * 100) == std::lround(b.percent * 100) && a.ore == b.ore &&
           (a.ore == "Inert" || a.quality == b.quality);
}

// The values of a line read alike on two readings or more
std::vector<FiveListSlot> readTwice(const std::vector<FiveListSlot>& readings) {
    std::vector<FiveListSlot> twice;
    for (size_t i = 0; i < readings.size(); i++) {
        if (!readings[i].parsed) continue;
        if (std::any_of(twice.begin(), twice.end(), [&](const FiveListSlot& v) { return sameValue(v, readings[i]); }))
            continue;
        int n = 0;
        for (const FiveListSlot& r : readings) n += r.parsed && sameValue(r, readings[i]) ? 1 : 0;
        if (n >= 2) twice.push_back(readings[i]);
    }
    return twice;
}

// A list of such values, as readFiveContents gives one
RockContents listOfValues(const std::vector<FiveListSlot>& values) {
    RockContents out;
    for (const FiveListSlot& v : values) {
        RockPartRead part;
        part.percent = v.percent;
        part.shareText = v.numerals;
        if (v.ore == "Inert") {
            part.inert = true;
        } else {
            part.ore = v.ore;
            part.quality = v.quality;
        }
        out.parts.push_back(part);
    }
    return out;
}

std::string keyOfList(const RockContents& list) {
    std::string key;
    char text[96];
    for (const RockPartRead& part : list.parts) {
        std::snprintf(text, sizeof(text), "%s:%.2f:%d;", part.inert ? "-" : part.ore.c_str(), part.percent, part.quality);
        key += text;
    }
    return key;
}

// readFiveContents' checks of a list whose lines add up: none where it
// passes, else why not
const char* fiveListFails(RockContents& out, const std::string& rockOre, float mass, float scu) {
    if (std::all_of(out.parts.begin(), out.parts.end(), [](const RockPartRead& p) { return p.inert; }))
        return "5.0: the scan's stand-in";
    if (!contentsHold(out)) return "5.0: a quality none of its ore's";
    if (!rockOre.empty() && !contentsFitRock(rockOre, out)) return "5.0: not a rock of its kind";
    std::vector<std::pair<float, std::string>> shares;
    for (const RockPartRead& part : out.parts) shares.emplace_back(part.percent, part.inert ? "Inert" : part.ore);
    if (mass <= 0 || scu <= 0) return "5.0: no mass and SCU to weigh it by";
    if (fiveMassFits(mass, scu, shares) != 1) return "5.0: the mass against the list";
    return nullptr;
}

// (c) Every line a value read alike on two readings of the rock's looks,
// this one counting: the lists of the fewest lines that add up and pass
// every check - one, or none where two do. A value read once is no voice:
// one look's 6.28 for 6.29, completed by the others' inert rest, added up
// as well (line bright round 4, 145519's 1,959 kg rock).
bool byTwoLooks(const std::vector<std::vector<FiveListSlot>>& readings, const std::string& rockOre, float mass,
                float scu, RockContents& out) {
    std::vector<std::vector<FiveListSlot>> twice;
    for (const std::vector<FiveListSlot>& r : readings) twice.push_back(readTwice(r));
    std::map<size_t, std::map<std::string, RockContents>> passing;   // by lines, each list once
    std::vector<FiveListSlot> chosen;
    int tries = 0;
    std::function<void(size_t, double)> walk = [&](size_t k, double sum) {
        if (k >= twice.size()) return;
        for (const FiveListSlot& v : twice[k]) {
            if (++tries > 6000) return;
            chosen.push_back(v);
            const double s = sum + v.percent;
            if (sumIsTheRock(s, chosen.size())) {
                RockContents list = listOfValues(chosen);
                if (!fiveListFails(list, rockOre, mass, scu)) passing[chosen.size()][keyOfList(list)] = list;
            } else if (s < 100.006) {
                walk(k + 1, s);
            }
            chosen.pop_back();
        }
    };
    walk(0, 0);
    if (tries > 6000 || passing.empty() || passing.begin()->second.size() != 1) return false;
    out = passing.begin()->second.begin()->second;
    return true;
}

// (d) One share as 100 less the rest, in the window the panel's cut-off
// shares leave (sumIsTheRock): every other line one value read alike on two
// readings, the line's ore and quality read alike on two, and the share the
// one of the window whose numerals stand before the line's per cent sign on
// `reads` readings of it - none where another of the window stands on any.
// The list is the `lines` above the first line that reads no line.
bool byTheSum(const std::vector<std::vector<FiveListSlot>>& readings, size_t lines, int reads,
              const std::string& rockOre, float mass, float scu, RockContents& out) {
    std::map<std::string, RockContents> found;
    for (size_t j = 0; j < lines; j++) {
        std::vector<FiveListSlot> values(lines);
        double rest = 0;
        bool others = true;
        for (size_t k = 0; k < lines && others; k++) {
            if (k == j) continue;
            const std::vector<FiveListSlot> twice = readTwice(readings[k]);
            others = twice.size() == 1;
            if (others) {
                values[k] = twice[0];
                rest += twice[0].percent;
            }
        }
        if (!others) continue;
        // the line's ore and quality, whatever its share read
        std::vector<FiveListSlot> named;
        for (const FiveListSlot& r : readings[j]) {
            if (!r.parsed) continue;
            int n = 0;
            for (const FiveListSlot& o : readings[j]) n += o.parsed && o.ore == r.ore && (r.ore == "Inert" || o.quality == r.quality) ? 1 : 0;
            if (n >= 2 && std::none_of(named.begin(), named.end(), [&](const FiveListSlot& v) {
                    return v.ore == r.ore && (r.ore == "Inert" || v.quality == r.quality);
                }))
                named.push_back(r);
        }
        if (named.size() != 1) continue;
        const double low = 100.0 - 0.01 * (double)lines - 0.006 - rest, high = 100.006 - rest;
        std::vector<long> seen, sure;
        for (long c = std::max(1L, (long)std::floor(low * 100) - 1); c <= (long)std::ceil(high * 100) + 1; c++) {
            if (!(c / 100.0 > low && c / 100.0 < high)) continue;
            const std::string numerals = std::to_string(c / 100) + (c % 100 < 10 ? "0" : "") + std::to_string(c % 100);
            int n = 0;
            for (const FiveListSlot& r : readings[j]) n += r.numerals == numerals ? 1 : 0;
            if (n >= 1) seen.push_back(c);
            if (n >= reads) sure.push_back(c);
        }
        if (seen.size() != 1 || sure.size() != 1) continue;
        values[j] = named[0];
        values[j].percent = (float)(sure[0] / 100.0);
        double sum = 0;
        size_t upTo = 0;
        for (size_t k = 0; k < lines; k++) {
            sum += values[k].percent;
            if (sumIsTheRock(sum, k + 1) || sum >= 100.006) {
                upTo = k + 1;
                break;
            }
        }
        if (upTo != lines || !sumIsTheRock(sum, lines)) continue;
        RockContents list = listOfValues(values);
        if (!fiveListFails(list, rockOre, mass, scu)) found[keyOfList(list)] = list;
    }
    if (found.size() != 1) return false;
    out = found.begin()->second;
    return true;
}

}  // namespace

void FiveListMemory::forRock(float viewMass, int steadierRestarts) {
    if (sameMassRead(mass, viewMass) && restarts == steadierRestarts) return;
    slots.clear();
    mass = viewMass;
    restarts = steadierRestarts;
}

void FiveListMemory::add(const RockContents& read) {
    if (slots.size() < read.lines.size()) slots.resize(read.lines.size());
    for (size_t k = 0; k < read.lines.size(); k++) slots[k].push_back(read.lines[k]);
}

void forgetRockLists(FiveListMemory& memory, FiveListSum& sum) {
    memory = FiveListMemory();
    sum = FiveListSum();
}

void FiveListVotes::add(float mass, const std::string& key) {
    if (mass <= 0 || key.empty()) return;
    for (Rock& rock : rocks) {
        if (sameMassRead(rock.mass, mass)) {
            rock.keys.push_back(key);
            return;
        }
    }
    rocks.push_back({mass, {key}});
    if (rocks.size() > 8) rocks.erase(rocks.begin());
}

namespace {

// Two lists as one line each ("Iron:10.55:664;-:53.33:0;"): the same lines,
// ore and quality, but for one line's share
bool oneShareOff(const std::string& a, const std::string& b) {
    struct Line {
        std::string ore, share, quality;
    };
    const auto linesOf = [](const std::string& key) {
        std::vector<Line> out;
        size_t from = 0;
        for (size_t end; (end = key.find(';', from)) != std::string::npos; from = end + 1) {
            const std::string line = key.substr(from, end - from);
            const size_t q = line.rfind(':');
            const size_t s = q == std::string::npos || q == 0 ? std::string::npos : line.rfind(':', q - 1);
            if (s == std::string::npos) return std::vector<Line>();
            out.push_back({line.substr(0, s), line.substr(s + 1, q - s - 1), line.substr(q + 1)});
        }
        return out;
    };
    const std::vector<Line> la = linesOf(a), lb = linesOf(b);
    if (la.empty() || la.size() != lb.size()) return false;
    int shares = 0;
    for (size_t k = 0; k < la.size(); k++) {
        if (la[k].ore != lb[k].ore || la[k].quality != lb[k].quality) return false;
        if (la[k].share != lb[k].share) shares++;
    }
    return shares == 1;
}

}  // namespace

bool FiveListVotes::inDoubt(float mass, const std::string& key) const {
    for (const Rock& rock : rocks) {
        if (!sameMassRead(rock.mass, mass)) continue;
        const long mine = (long)std::count(rock.keys.begin(), rock.keys.end(), key);
        for (const std::string& other : rock.keys) {
            if (other == key || !oneShareOff(key, other)) continue;
            if (mine - (long)std::count(rock.keys.begin(), rock.keys.end(), other) < 2) return true;
        }
        return false;
    }
    return false;
}

bool fiveListLinesAlike(const RockContents& read, float mass, const FiveListMemory& memory,
                        const std::vector<FiveLookBefore>& before, TextLineReader& lines, int* rowsRead) {
    const size_t n = read.parts.size();
    if (!read.whole || n == 0 || read.lines.size() < n) return false;
    for (size_t k = 0; k < n; k++) {
        const FiveListSlot& line = read.lines[k];
        if (!line.parsed) return false;
        bool alike = false;
        if (k < memory.slots.size()) {
            alike = std::any_of(memory.slots[k].begin(), memory.slots[k].end(),
                                [&](const FiveListSlot& other) { return other.parsed && sameValue(other, line); });
        }
        for (auto look = before.rbegin(); !alike && look != before.rend(); ++look) {
            if (!sameMassRead(look->mass, mass) || k >= look->list.size()) continue;
            // (down to the first line the look did not cut, as readFiveContents reads a list)
            bool cut = true;
            for (size_t j = 0; j <= k && cut; j++) cut = look->list[j].labelMean >= 0 || !look->list[j].labelRow.empty();
            if (!cut) continue;
            const FiveFigure& row = look->list[k];
            std::string text = row.labelText;
            if (row.labelMean < 0) {
                if (!lines.ready()) continue;
                text = lines.read(row.labelRow).text;
                if (rowsRead) ++*rowsRead;
            }
            const FiveListSlot other = listSlotOf(text);
            alike = other.parsed && sameValue(other, line);
        }
        if (!alike) return false;   // (a line no other look said)
    }
    return true;
}

namespace {

// A line of a list put together that was read alike on two looks as another
// value too - one its ore can have (qualityOfOre), or the inert rest's -: the
// line is in dispute, and no list is put together of it
bool lineInDispute(const RockContents& list, const std::vector<std::vector<FiveListSlot>>& readings) {
    for (size_t k = 0; k < list.parts.size(); k++) {
        if (k >= readings.size()) return true;
        const RockPartRead& part = list.parts[k];
        for (const FiveListSlot& v : readTwice(readings[k])) {
            const bool inert = v.ore == "Inert";
            const bool same = std::lround(v.percent * 100) == std::lround(part.percent * 100) && inert == part.inert &&
                              (inert || (v.ore == part.ore && v.quality == part.quality));
            if (!same && (inert || qualityOfOre(v.ore, v.quality))) return true;
        }
    }
    return false;
}

// One row of a look's list as readFiveContents reads it: false where the look
// did not cut it (the rows under it are no lines of the list)
bool readListRow(const FiveFigure& row, TextLineReader& lines, FiveListSlot& slot, int* rowsRead) {
    std::string text = row.labelText;
    if (row.labelMean < 0) {
        if (row.labelRow.empty() || !lines.ready()) return false;
        text = lines.read(row.labelRow).text;
        if (rowsRead) ++*rowsRead;
    }
    slot = listSlotOf(text);
    return true;
}

}  // namespace

bool fiveListPutTogether(const RockContents& read, const std::vector<FiveFigure>& list, const std::string& rockOre,
                         float mass, float scu, const FiveListMemory& memory, const std::vector<FiveLookBefore>& before,
                         TextLineReader& lines, RockContents& out, int* rowsRead) {
    out = RockContents();
    if (read.whole || mass <= 0) return false;
    // this look's rows: those the reading read, then the rest it cut
    std::vector<FiveListSlot> own = read.lines;
    for (size_t k = own.size(); k < list.size(); k++) {
        FiveListSlot slot;
        if (!readListRow(list[k], lines, slot, rowsRead)) break;
        own.push_back(slot);
    }
    std::vector<std::vector<FiveListSlot>> readings((std::max)(memory.slots.size(), own.size()));
    for (size_t k = 0; k < readings.size(); k++) {
        if (k < memory.slots.size()) readings[k] = memory.slots[k];
        if (k < own.size()) readings[k].push_back(own[k]);
    }
    // ...and the looks of its mass from before its figures came
    for (const FiveLookBefore& look : before) {
        if (!sameMassRead(look.mass, mass)) continue;
        for (size_t k = 0; k < look.list.size(); k++) {
            FiveListSlot slot;
            if (!readListRow(look.list[k], lines, slot, rowsRead)) break;
            if (readings.size() <= k) readings.resize(k + 1);
            readings[k].push_back(slot);
        }
    }
    RockContents together;
    if (!byTwoLooks(readings, rockOre, mass, scu, together) || lineInDispute(together, readings)) return false;
    together.lines = own;
    together.note = "5.0: put together by its lines";
    out = together;
    return out.whole;
}

void readFiveListSum(const std::vector<FiveFigure>& list, const std::vector<std::array<int, 6>>& words,
                     const std::string& rockOre, float mass, float scu, TextLineReader& lines, FiveListSum& sum,
                     RockContents& out) {
    fiveListSumGives(fiveListLookOf(list, words, lines), rockOre, mass, scu, sum, out);
}

void fiveListSumGives(const FiveListLook& look, const std::string& rockOre, float mass, float scu, FiveListSum& sum,
                      RockContents& out) {
    auto read = std::make_shared<FiveListSumRead>();
    read->look = look;
    read->counted = sum.add(read->look);
    read->choice = sum.choose();
    const FiveListChoice& c = read->choice;
    RockContents& given = read->list;
    char note[96];
    std::snprintf(note, sizeof(note), "5.0: summed over %d looks, lead %.1f", c.looks, c.lead);
    given.note = note;
    if (c.any) {
        for (size_t k = 0; k < c.shares.size(); k++) {
            RockPartRead part;
            part.inert = c.ores[k] == "Inert";
            part.ore = part.inert ? std::string() : c.ores[k];
            part.percent = (float)(c.shares[k] / 100.0);
            part.quality = c.qualities[k];
            given.parts.push_back(part);
        }
    }
    given.whole = false;
    if (!c.given) {
        given.note += "; " + c.note;
    } else if (const char* fails = fiveListFails(given, rockOre, mass, scu)) {
        given.whole = false;
        given.note += std::string("; ") + fails;
    } else {
        given.whole = true;
    }
    out.summed = read;
}

bool fiveListVoices() {
    static const bool on = [] {
        const char* set = DEV_ENV("SCMINER_FIVE_LIST_VOICES");
        return set != nullptr && *set == '1';
    }();
    return on;
}

bool fiveOwnMassIs(const FiveLook& look, float mass) {
    int said = 0;
    const float own = ownFigure(look.mass, false, said);
    return (said >= 1 && sameMassRead(own, mass)) || fiveOwnMassTied(look, mass);
}

// Two readings of the panel's mass that say two values once each give the
// look no mass of its own (ownFigure), and its list went to no voice and no
// sum: the 189 kg rock of session 105752 read 180 by its glyphs and 189 by the
// line reader on its one look with its figures, read its list whole there and
// never had it on view - that look summed alone leads 12.0, and the sum would
// have given it on that reading. Where every value read is the mass on view or
// it with one figure misread, the look shows that rock whichever value is
// right; one value of another mass (180 and 198 for 189 kg) and it shows none.
// Replayed over the 61 sets and variants: right lists in the view 274 -> 275
// (that rock), 20 sooner, none lost, later or another rock's.
bool fiveOwnMassTied(const FiveLook& look, float mass) {
    int said = 0;
    ownFigure(look.mass, false, said);
    const std::vector<float> values = ownFigureValues(look.mass, false);
    if (said != 0 || values.size() < 2) return false;
    return std::all_of(values.begin(), values.end(), [&](float v) { return sameMassRead(v, mass); });
}

namespace {

// One row of a 5.0 list as readFiveContents reads it by line: its share and
// ore (fiveListByLine), its quality - the line's last word of three or four
// numerals -, and whether it is a line of a list: the inert rest, or an ore
// at one of its values
struct ListRow {
    bool valid = false;
    float share = 0;
    std::string ore;       // "Inert" for the inert rest
    std::string quality;   // the line's last numerals, as read
    int value = 0;
    std::string text;
};

// The full-width signs a line may read with, as ASCII (as fiveListByLine
// reads them)
std::string plainSigns(std::string t) {
    for (const auto& [wide, plain] : {std::pair<const char*, char>{"\xEF\xBC\x85", '%'}, {"\xEF\xBC\x8E", '.'},
                                      {"\xEF\xBC\x8C", ','}, {"\xE3\x80\x82", '.'}}) {
        for (size_t at; (at = t.find(wide)) != std::string::npos;) t.replace(at, std::strlen(wide), 1, plain);
    }
    return t;
}

ListRow listRowOf(const std::string& text) {
    ListRow row;
    row.text = text;
    if (!fiveListByLine(text, row.share, row.ore)) {
        row.ore.clear();
        return row;
    }
    const size_t end = text.find_last_not_of(" ");
    size_t from = end == std::string::npos ? std::string::npos : text.find_last_not_of("0123456789", end);
    from = from == std::string::npos ? 0 : from + 1;
    row.quality = end == std::string::npos ? std::string() : text.substr(from, end + 1 - from);
    if (row.ore == "Inert") {
        row.valid = true;
    } else if (row.quality.size() >= 3 && row.quality.size() <= 4) {
        row.value = std::atoi(row.quality.c_str());
        row.valid = qualityOfOre(row.ore, row.value);
    }
    return row;
}

ListRow valued(const ListRow& row, int value) {
    ListRow out = row;
    out.value = value;
    out.quality = std::to_string(value);
    out.valid = true;
    return out;
}

// The repairs of ONE row that is no line of a list as read, by the known
// faults of the lettering: its stray point after the quality left out, the
// one value of its ore a numeral more gives (where that numeral can be a 1),
// each value of its ore one numeral off its quality - a row each, distinct by
// the quality
std::vector<ListRow> lineRepairs(const ListRow& row) {
    std::map<int, ListRow> found;
    if (row.valid || row.ore.empty() || row.ore == "Inert") return {};
    // a point after the quality
    std::string t = row.text;
    bool point = false;
    for (;;) {
        const size_t end = t.find_last_not_of(" ");
        if (end == std::string::npos || (t[end] != '.' && t[end] != ',')) break;
        t.erase(end);
        point = true;
    }
    if (point) {
        const ListRow mended = listRowOf(t);
        if (mended.valid) found.emplace(mended.value, mended);
    }
    // a numeral lost: the one value of the ore any numeral more gives, a 1 among them
    if (row.quality.size() >= 2 && row.quality.size() <= 3) {
        std::map<int, std::string> values;
        for (size_t at = 0; at <= row.quality.size(); at++) {
            for (char d = '0'; d <= '9'; d++) {
                const std::string numerals = row.quality.substr(0, at) + d + row.quality.substr(at);
                if (numerals[0] == '0') continue;
                const int value = std::atoi(numerals.c_str());
                if (qualityOfOre(row.ore, value)) values[value] += d;
            }
        }
        if (values.size() == 1 && values.begin()->second.find('1') != std::string::npos)
            found.emplace(values.begin()->first, valued(row, values.begin()->first));
    }
    // ...or a quality none of its ore's one numeral off one of them
    if (row.quality.size() >= 3 && row.quality.size() <= 4) {
        for (size_t at = 0; at < row.quality.size(); at++) {
            for (char d = '0'; d <= '9'; d++) {
                if (d == row.quality[at]) continue;
                std::string numerals = row.quality;
                numerals[at] = d;
                if (numerals[0] == '0') continue;
                const int value = std::atoi(numerals.c_str());
                if (qualityOfOre(row.ore, value)) found.emplace(value, valued(row, value));
            }
        }
    }
    std::vector<ListRow> out;
    for (const auto& entry : found) out.push_back(entry.second);
    return out;
}

// The shares a 1 lost from a row's share gives (the list's sum says which)
std::vector<float> sharesWithOne(const ListRow& row) {
    std::vector<float> out;
    const long hundredths = std::lround(row.share * 100);
    std::string numerals = std::to_string(hundredths);
    while (numerals.size() < 3) numerals = "0" + numerals;
    for (size_t at = 0; at <= numerals.size(); at++) {
        const std::string more = numerals.substr(0, at) + "1" + numerals.substr(at);
        if (more.size() > 5) continue;
        const double share = std::atoi(more.substr(0, more.size() - 2).c_str()) + std::atoi(more.substr(more.size() - 2).c_str()) / 100.0;
        if (share <= 0 || share > 100.0 || std::lround(share * 100) == hundredths) continue;
        out.push_back((float)share);
    }
    return out;
}

// A list of rows, as readFiveContents gives one: none where a row is no line
// of a list, the shares do not add up to 99.96 to 100, or a check fails
bool listOfRows(const std::vector<ListRow>& rows, const std::string& rockOre, float mass, float scu,
                RockContents& out) {
    out = RockContents();
    double sum = 0;
    for (const ListRow& row : rows) {
        if (!row.valid) return false;
        RockPartRead part;
        part.shareText = row.text;
        part.percent = row.share;
        part.inert = row.ore == "Inert";
        if (!part.inert) {
            part.ore = row.ore;
            part.qualityText = row.quality;
            part.quality = row.value;
        }
        out.parts.push_back(part);
        sum += row.share;
    }
    if (!sumIsTheRock(sum, rows.size()) || std::lround(sum * 100) < 9996) return false;
    return fiveListFails(out, rockOre, mass, scu) == nullptr;
}

// The rest of the list's rows a look cut, after those `texts` holds, down to
// the first that reads no line of a list - read for fiveListMended, not
// counted as the reading's lines
void readRestOfList(const std::vector<FiveFigure>& list, TextLineReader& lines, std::vector<std::string>& texts) {
    for (size_t k = texts.size(); k < list.size(); k++) {
        if (!texts.empty() && listSlotOf(texts.back()).empty) return;
        std::string text = list[k].labelText;
        if (list[k].labelMean < 0) {
            if (list[k].labelRow.empty() || !lines.ready()) return;
            text = lines.read(list[k].labelRow).text;
        }
        texts.push_back(text);
    }
}

// A 5.0 list whose lines as read give none, mended by the known faults of
// the Gatac Hyun's fringed lettering, whose thin 1 drops out tight against
// its neighbour: each row that is no line of a list as read takes its ONE
// fitting repair (lineRepairs) - a stray point after its quality ("516."),
// a 1 dropped from it ("56": of 156, 516 and 561 only 516 is one of
// Titanium's values, and no other numeral dropped gives one), a quality one
// numeral off its ore's value ("267" for Aslarite's 287) - or the list none
// at all; where the list still fails, a 1 dropped from ONE share ("7.85%"
// for 71.85%) where one list alone passes so. `rows` are the texts of the
// list's rows from the top, down to the first that reads no line of a list.
// The mended list adds up to 99.96 to 100 and passes every check of a list,
// the rock's mass against it as well (fiveListFails). `out` gets it, "5.0:
// by line, a line mended".
bool fiveListMended(const std::vector<std::string>& rows, const std::string& rockOre, float mass, float scu,
                    RockContents& out) {
    out = RockContents();
    std::vector<ListRow> read;
    for (const std::string& text : rows) {
        if (listSlotOf(text).empty) break;   // the list's end
        read.push_back(listRowOf(plainSigns(text)));
    }
    if (read.empty()) return false;
    RockContents list;
    if (listOfRows(read, rockOre, mass, scu, list)) return false;   // no fault to mend
    std::vector<ListRow> mended = read;
    bool repaired = false;
    for (size_t i = 0; i < read.size(); i++) {
        if (read[i].valid) continue;
        const std::vector<ListRow> repairs = lineRepairs(read[i]);
        if (repairs.size() != 1) return false;   // none, or two that fit: the row stays failed
        mended[i] = repairs[0];
        repaired = true;
    }
    if (repaired && listOfRows(mended, rockOre, mass, scu, list)) {
        out = list;
        out.note = "5.0: by line, a line mended";
        return true;
    }
    std::map<std::string, RockContents> found;
    for (size_t i = 0; i < read.size(); i++) {
        if (!read[i].valid) continue;   // (a share of a row read so)
        for (const float share : sharesWithOne(read[i])) {
            std::vector<ListRow> more = mended;
            more[i].share = share;
            if (listOfRows(more, rockOre, mass, scu, list)) found[keyOfList(list)] = list;
        }
    }
    if (found.size() != 1) return false;
    out = found.begin()->second;
    out.note = "5.0: by line, a line mended";
    return true;
}

}  // namespace

bool readFiveContents(const std::vector<FiveFigure>& list, const std::string& rockOre, float mass, float scu,
                      TextLineReader& lines, RockContents& out, const FiveListMemory* kept) {
    out = RockContents();
    const auto started = std::chrono::steady_clock::now();
    auto done = [&](bool ok, const char* note) {
        out.note = note;
        if (!ok) out.whole = false;
        out.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        return ok;
    };
    // each line as read goes into out.lines, for the rock's next looks
    std::vector<std::string> texts;   // (and its text, for fiveListMended)
    auto readLine = [&](const FiveFigure& row, std::string& text) {
        text = row.labelText;
        if (row.labelMean < 0) {
            if (row.labelRow.empty() || !lines.ready()) return false;
            text = lines.read(row.labelRow).text;
        }
        out.lines.push_back(listSlotOf(text));
        texts.push_back(text);
        return true;
    };
    auto byLine = [&]() {
        double sum = 0;
        for (const FiveFigure& row : list) {
            std::string text;
            if (!readLine(row, text)) break;
            float share = 0;
            std::string ore;
            if (!fiveListByLine(text, share, ore)) {
                return done(false, out.parts.empty() ? "5.0: no share read" : "5.0: a line did not read");
            }
            RockPartRead part;
            part.shareText = text;
            part.percent = share;
            if (ore == "Inert") {
                part.inert = true;
                part.quality = 0;
            } else {
                // the quality: the line's last word, three or four numerals
                size_t end = text.find_last_not_of(" ");
                size_t from = end == std::string::npos ? std::string::npos : text.find_last_not_of("0123456789", end);
                from = from == std::string::npos ? 0 : from + 1;
                part.ore = ore;
                part.qualityText = end == std::string::npos ? std::string() : text.substr(from, end + 1 - from);
                if (part.qualityText.size() < 3 || part.qualityText.size() > 4) return done(false, "5.0: a quality did not read");
                part.quality = std::atoi(part.qualityText.c_str());
            }
            out.parts.push_back(part);
            sum += share;
            if (sumIsTheRock(sum, out.parts.size()) || sum > 100.006) break;
        }
        if (out.parts.empty()) return done(false, "5.0: no lines under the bar");
        if (!sumIsTheRock(sum, out.parts.size())) return done(false, "5.0: the shares do not add up");
        if (const char* fails = fiveListFails(out, rockOre, mass, scu)) return done(false, fails);
        return done(true, "5.0: by line");
    };
    if (byLine()) return out.whole;
    // Every line the look cut is read where the rock's other looks are a
    // voice (kept), for its next looks as well; else the list's rows down to
    // its end, for fiveListMended alone (the reading's lines as before)
    if (kept) {
        for (size_t k = out.lines.size(); k < list.size(); k++) {
            std::string text;
            if (!readLine(list[k], text)) break;
        }
    } else {
        readRestOfList(list, lines, texts);
    }
    // A line failed by one known fault of the lettering: the list mended
    // where one edit of one line fits (fiveListMended)
    RockContents mended;
    if (fiveListMended(texts, rockOre, mass, scu, mended)) {
        mended.lines = out.lines;
        out = mended;
        return done(true, "5.0: by line, a line mended");
    }
    if (!kept) return out.whole;
    // The rock's other looks as a second voice, where the look's own lines
    // give no list (line bright round 4): on the bright looks of 145519 and
    // 232327, of 249 that gave no list 80 had every line parse and the list
    // break all the same - a share off the sum, a quality none of its ore's.
    std::vector<std::vector<FiveListSlot>> readings((std::max)(kept->slots.size(), out.lines.size()));
    for (size_t k = 0; k < readings.size(); k++) {
        if (k < kept->slots.size()) readings[k] = kept->slots[k];
        if (k < out.lines.size()) readings[k].push_back(out.lines[k]);
    }
    size_t listLines = 0;
    while (listLines < out.lines.size() && !out.lines[listLines].empty) listLines++;
    const bool endSeen = listLines < out.lines.size() && listLines > 0;
    RockContents voiced;
    const char* how = nullptr;
    if (byTwoLooks(readings, rockOre, mass, scu, voiced)) how = "5.0: by two looks";
    else if (endSeen && byTheSum(readings, listLines, 2, rockOre, mass, scu, voiced)) how = "5.0: a share by the sum, read twice";
    else if (endSeen && byTheSum(readings, listLines, 1, rockOre, mass, scu, voiced)) how = "5.0: a share by the sum";
    if (!how) return false;
    voiced.lines = out.lines;
    out = voiced;
    return done(true, how);
}

bool readContentsOnLook(const cv::Mat& frame, const ScanPanel& panel, const FiveLook& five, const RockStats& rock,
                        TextLineReader& lines, TextLineReader& fiveLines, RockContents& out,
                        const FiveListMemory* kept) {
    out = RockContents();
    const cv::Rect part = rockContentsRegion(panel, frame.size());
    if (part.area() <= 0) {
        out.note = "no label column";
        return false;
    }
    if (panel.labelGlyph == FIVE_PANEL) {
        // (weighed by the look's own mass where it is another rock's: fiveListWeighedBy)
        float mass = rock.mass, scu = rock.scu;
        const bool own = fiveListWeighedBy(five, mass, scu);
        const bool whole = readFiveContents(five.list, rock.ore, mass, scu, fiveLines, out, kept);
        if (own) out.note += "; for " + std::to_string(std::lround(mass)) + " kg, the look's own";
        return whole;
    }
    ScanPanel moved = panel;
    moved.labels -= part.tl();
    return readRockContents(frame(part).clone(), moved, rock.ore, lines, out, RockScans::usualKgPerScu(rock));
}

}  // namespace SCMiner
