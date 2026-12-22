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

// The shares are cut off after the second place, not rounded: measured
// lists add up to 99.97 to 99.99, never to 100.00 or over. So a list of n
// lines that is the whole rock adds up to between 100 less n hundredths
// and 100.
bool sumIsTheRock(double sum, size_t lines) {
    return sum > 100.0 - 0.01 * (double)lines - 0.006 && sum < 100.006;
}

}  // namespace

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
                        TextLineReader& fiveLines, RockContents& out, const FiveListMemory* kept) {
    out = RockContents();
    if (fiveContentsRegion(panel, frame.size()).area() <= 0) {
        out.note = "no label column";
        return false;
    }
    // (weighed by the look's own mass where it is another rock's: fiveListWeighedBy)
    float mass = rock.mass, scu = rock.scu;
    const bool own = fiveListWeighedBy(five, mass, scu);
    const bool whole = readFiveContents(five.list, rock.ore, mass, scu, fiveLines, out, kept);
    if (own) out.note += "; for " + std::to_string(std::lround(mass)) + " kg, the look's own";
    return whole;
}

}  // namespace SCMiner
