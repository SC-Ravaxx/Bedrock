// The 5.0 figures as text: the formats' parsers (fiveWhole ... fiveShare), a
// row's figure and modifier out of the line reader's text, a list line's
// share and ore, the mass held against the list. Nothing here reads pixels.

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

bool fiveWhole(const std::string& text, float& value) {
    if (text.empty() || text.size() > 7) return false;
    for (char c : text) {
        if (c < '0' || c > '9') return false;
    }
    if (text.size() > 1 && text[0] == '0') return false;
    value = (float)std::atof(text.c_str());
    return true;
}

bool fivePercent(const std::string& text, float& value) {
    if (text.size() < 2 || text.back() != '%') return false;
    float v = 0;
    if (!fiveWhole(text.substr(0, text.size() - 1), v) || v > 100) return false;
    value = v;
    return true;
}

bool fiveDelta(const std::string& text, float& value) {
    if (text.size() < 3 || (text[0] != '+' && text[0] != '-')) return false;
    float v = 0;
    if (!fivePercent(text.substr(1), v)) return false;
    value = text[0] == '-' ? -v : v;
    return true;
}

bool fiveTwoPlaces(const std::string& text, float& value) {
    const size_t stop = text.find('.');
    if (stop == std::string::npos || stop == 0 || stop + 3 != text.size()) return false;
    float whole = 0;
    if (!fiveWhole(text.substr(0, stop), whole)) return false;
    for (size_t i = stop + 1; i < text.size(); i++) {
        if (text[i] < '0' || text[i] > '9') return false;
    }
    value = whole + (float)std::atoi(text.substr(stop + 1).c_str()) / 100.0f;
    return true;
}

bool fiveVolume(const std::string& text, float& scu) {
    if (!text.empty() && text.back() == 'm') {
        float milli = 0;
        if (!fiveTwoPlaces(text.substr(0, text.size() - 1), milli) || milli >= 1000.0f) return false;
        scu = milli / 1000.0f;
        return true;
    }
    return fiveTwoPlaces(text, scu);
}

bool fiveShare(const std::string& text, float& value) {
    if (text.size() < 5 || text.back() != '%') return false;
    float v = 0;
    if (!fiveTwoPlaces(text.substr(0, text.size() - 1), v) || v <= 0 || v > 100) return false;
    value = v;
    return true;
}

namespace five_detail {

// fiveLineFigure, and what stands in front of the figure and its modifier
// in the row's text (its letters made numerals as the figure's are)
bool lineFigure(const std::string& line, FiveRow row, std::string& value, std::string& modifier, std::string* before) {
    value.clear();
    modifier.clear();
    if (before) before->clear();
    // the full-width signs and dashes such a reader's alphabet has, as ASCII
    std::string t = line;
    for (const auto& [wide, plain] : {std::pair<const char*, char>{"\xEF\xBC\x85", '%'}, {"\xEF\xBC\x8E", '.'},
                                      {"\xEF\xBC\x8C", ','}, {"\xEF\xBC\x8B", '+'}, {"\xEF\xBC\x8D", '-'},
                                      {"\xE2\x80\x94", '-'}, {"\xE2\x80\x93", '-'}, {"\xE3\x80\x82", '.'}}) {
        for (size_t at; (at = t.find(wide)) != std::string::npos;) t.replace(at, std::strlen(wide), 1, plain);
    }
    for (char& c : t) {
        if (c == 'o' || c == 'O' || c == '@') c = '0';
        else if (c == 'l' || c == 'I' || c == '|') c = '1';
        else if (c == 'B') c = '8';
    }
    static const std::regex mass("([0-9]{1,7}) *$");
    static const std::regex res("(?:([+-][0-9]{1,3}%) *)?([0-9]{1,3}%) *$");
    static const std::regex inst("(?:([+-][0-9]{1,3}%) *)?([0-9]{1,5}\\.[0-9][0-9]) *$");
    static const std::regex volume("([0-9]{1,3}\\.[0-9][0-9])(m?) *SCU *$", std::regex::icase);
    std::smatch m;
    switch (row) {
        case FiveRow::MASS:
            if (!std::regex_search(t, m, mass)) return false;
            value = m[1].str();
            break;
        case FiveRow::RES:
        case FiveRow::INST:
            if (!std::regex_search(t, m, row == FiveRow::RES ? res : inst)) return false;
            value = m[2].str();
            modifier = m[1].matched ? m[1].str() : std::string();
            break;
        case FiveRow::VOLUME:
            if (!std::regex_search(t, m, volume)) return false;
            value = m[1].str() + m[2].str();
            break;
        default:
            return false;
    }
    if (before) *before = t.substr(0, (size_t)m.position(0));
    return true;
}

// The numerals and per cent sign of a modifier whose sign the row's text
// dropped ("35%145.70" for -35% 145.70): an unsigned "35%" right before the
// figure, where the row reads no signed modifier; empty otherwise
std::string unsignedModifier(const std::string& line, FiveRow row) {
    std::string value, modifier, before;
    if ((row != FiveRow::RES && row != FiveRow::INST) || !lineFigure(line, row, value, modifier, &before) ||
        !modifier.empty())
        return std::string();
    static const std::regex digits("(?:^|[^+0-9-])([0-9]{1,3}%) *$");
    std::smatch m;
    return std::regex_search(before, m, digits) ? m[1].str() : std::string();
}

// lineFigure, and where the row ends in one character more that is no
// numeral - a speck or the turret's marker after the figure ("4359.",
// "4314<", "12.03<") - the figure before it; the resistance's per cent sign
// is no such character
bool lineFigureTail(const std::string& line, FiveRow row, std::string& value, std::string& modifier, std::string* before) {
    if (lineFigure(line, row, value, modifier, before)) return true;
    std::string t = line;
    while (!t.empty() && t.back() == ' ') t.pop_back();
    if (t.empty()) return false;
    size_t at = t.size() - 1;
    while (at > 0 && (static_cast<unsigned char>(t[at]) & 0xC0) == 0x80) at--;
    const std::string last = t.substr(at);
    if (last.size() == 1) {
        // a numeral, as lineFigure reads them, is part of the figure
        if ((last[0] >= '0' && last[0] <= '9') || std::strchr("oO@lI|B", last[0])) return false;
        if (row == FiveRow::RES && last[0] == '%') return false;
    } else if (row == FiveRow::RES && last == "\xEF\xBC\x85") {
        return false;
    }
    t.erase(at);
    return lineFigure(t, row, value, modifier, before);
}

// The volume as lineFigure reads it, and where the line reads the U of
// SCU as a 0 or an O (" 30.20 sc0")
bool lineVolumeLoose(const std::string& line, std::string& value) {
    std::string modifier;
    if (lineFigure(line, FiveRow::VOLUME, value, modifier, nullptr)) return true;
    std::string t = line;
    while (!t.empty() && t.back() == ' ') t.pop_back();
    if (t.size() < 3) return false;
    const char s = t[t.size() - 3], c = t[t.size() - 2];
    if ((s != 'S' && s != 's') || (c != 'C' && c != 'c') || !std::strchr("0oO@", t.back())) return false;
    t.back() = 'U';
    return lineFigure(t, FiveRow::VOLUME, value, modifier, nullptr);
}

// lineFigure (the volume: lineVolumeLoose), and in the Gatac Hyun's
// lettering a figure whose point the line reader lost: the panel writes the
// instability and the volume with two places always, so the last two
// numerals of the run are they - "-35%105" for -35% 1.05, "188 SCU" for 1.88
// SCU. On his ground recording of 8 December 2026 (111333, Nyx I, daylight)
// the volume's row by label read so on 39 of 106 looks, the instability's on
// 28 of 105; each such look read no rock by label, and the volume's ended
// byOneLook before the list was read. The mass (whole) and the resistance (a
// per cent) have no point to lose. The caller holds the figure against a
// second look or the data (the mass against the volume and the list,
// fiveMassFits)
bool lineFigureHyun(const std::string& line, FiveRow row, std::string& value, std::string& modifier, std::string* before) {
    if (row == FiveRow::VOLUME) {
        modifier.clear();
        if (before) before->clear();
        if (lineVolumeLoose(line, value)) return true;
    } else if (lineFigure(line, row, value, modifier, before)) {
        return true;
    }
    value.clear();
    modifier.clear();
    if (before) before->clear();
    if (row != FiveRow::INST && row != FiveRow::VOLUME) return false;
    std::string t = line;
    for (const auto& [wide, plain] : {std::pair<const char*, char>{"\xEF\xBC\x85", '%'}, {"\xEF\xBC\x8B", '+'},
                                      {"\xEF\xBC\x8D", '-'}, {"\xE2\x80\x94", '-'}, {"\xE2\x80\x93", '-'}}) {
        for (size_t at; (at = t.find(wide)) != std::string::npos;) t.replace(at, std::strlen(wide), 1, plain);
    }
    for (char& c : t) {
        if (c == 'o' || c == 'O' || c == '@') c = '0';
        else if (c == 'l' || c == 'I' || c == '|') c = '1';
        else if (c == 'B') c = '8';
    }
    // the run of numerals at the row's end, after no numeral, point or comma
    static const std::regex inst("([0-9]{3,7}) *$");
    static const std::regex volume("([0-9]{3,5})(m?) *SC[U0] *$", std::regex::icase);
    std::smatch m;
    if (!std::regex_search(t, m, row == FiveRow::INST ? inst : volume)) return false;
    const size_t runAt = (size_t)m.position(1);
    if (runAt > 0 && std::strchr("0123456789.,", t[runAt - 1])) return false;
    const std::string run = m[1].str();
    value = run.substr(0, run.size() - 2) + "." + run.substr(run.size() - 2);
    if (row == FiveRow::VOLUME) value += m[2].str();
    float x = 0;
    if (!(row == FiveRow::INST ? fiveTwoPlaces(value, x) : fiveVolume(value, x))) {
        value.clear();
        return false;
    }
    // the instability's modifier right before the run, spaces between or
    // not, as lineFigure takes it; what stands before them
    std::string head = t.substr(0, runAt);
    if (row == FiveRow::INST) {
        while (!head.empty() && head.back() == ' ') head.pop_back();
        static const std::regex signedTail("([+-][0-9]{1,3}%)$");
        std::smatch s;
        if (std::regex_search(head, s, signedTail)) {
            modifier = s[1].str();
            head = head.substr(0, (size_t)s.position(1));
        } else {
            head = t.substr(0, runAt);
        }
    }
    if (before) *before = head;
    return true;
}

// The modifier in front of the figure, specks between them or not
// ("-34%.4.10", "-34% . 4.10"): the row's own, else the last signed one
// before the figure; empty for none
std::string signedModifier(const std::string& line, FiveRow row) {
    std::string value, modifier, before;
    if ((row != FiveRow::RES && row != FiveRow::INST) || !lineFigure(line, row, value, modifier, &before))
        return std::string();
    if (!modifier.empty()) return modifier;
    static const std::regex sign("[+-][0-9]{1,3}%");
    std::string last;
    for (std::sregex_iterator it(before.begin(), before.end(), sign), end; it != end; ++it) last = it->str();
    return last;
}

}  // namespace five_detail

bool fiveLineFigure(const std::string& line, FiveRow row, std::string& value, std::string& modifier) {
    return lineFigure(line, row, value, modifier, nullptr);
}

int fiveLineWords(const std::string& line, FiveRow row, const std::string& figure, std::string& modifier) {
    std::string value, before;
    if ((row != FiveRow::RES && row != FiveRow::INST) || !lineFigure(line, row, value, modifier, &before)) {
        modifier.clear();
        return -1;
    }
    if (figure.empty() || value.size() != figure.size()) {
        modifier.clear();
        return -1;
    }
    if (!modifier.empty()) return 1;
    return before.find_first_of("0123456789%+-") == std::string::npos ? 0 : -1;
}

bool fiveListByLine(const std::string& line, float& share, std::string& ore) {
    share = 0;
    ore.clear();
    std::string t = line;
    for (const auto& [wide, plain] : {std::pair<const char*, char>{"\xEF\xBC\x85", '%'}, {"\xEF\xBC\x8E", '.'},
                                      {"\xEF\xBC\x8C", ','}, {"\xE3\x80\x82", '.'}}) {
        for (size_t at; (at = t.find(wide)) != std::string::npos;) t.replace(at, std::strlen(wide), 1, plain);
    }
    // the share at the line's start - a speck or two may stand before it -
    // with its two places and its per cent sign, then the name and the quality.
    // The point may not read: a share has two places always, so its last two
    // numerals are they. On his live test of 1 December 2026 (Gatac Hyun, Nyx
    // I) 72 of the 92 list lines the reader could not take read so - "4134%"
    // for 41.34%, "356%" for 3.56%: the Hyun's fringed lettering loses the
    // dot - and each stopped its list there: lists late or never, and the
    // rocks before sunlit ground, whose figures only the list could vouch for
    // (byOneLook, byTwoReadings), never given. The lines must still add up to
    // the rock and fit its mass (readFiveContents).
    static const std::regex row("^ *[^0-9]{0,3}?([0-9]{1,3})[.,]?([0-9]{2}) *% *(.*?) *$");
    std::smatch m;
    if (!std::regex_search(t, m, row)) return false;
    const std::string rest = m[3].str();
    std::string letters;
    for (char c : rest) {
        const char up = (char)std::toupper((unsigned char)c);
        if (up >= 'A' && up <= 'Z') letters += up;
    }
    if (letters.find("NERT") != std::string::npos || letters.find("MATER") != std::string::npos)
        ore = "Inert";
    else
        ore = snapOreName(rest);
    if (ore.empty()) return false;
    share = (float)std::atof((m[1].str() + "." + m[2].str()).c_str());
    return true;
}

int fiveMassFits(float mass, float scu, const std::vector<std::pair<float, std::string>>& list) {
    if (mass <= 0 || scu <= 0 || list.empty()) return -1;
    // the ores whose density the sources disagree on (scmdb's 5.0 export,
    // Bedrock's measured 4.10 values): on the bank of 15 November 2026 gold
    // and savrilium rocks weigh 2.2 to 2.4 per cent more than the table says,
    // every iron, torite, ice and inert rock of 17 November within 0.1
    static const char* doubtful[] = {"Gold", "Savrilium", "Bexalite", "Borase", "Aslarite", "Tin", "Quartz", "Silicon"};
    double sum = 0, density = 0;
    bool wide = false, exact = true;
    for (const auto& [share, ore] : list) {
        const double d = ore == "Inert" ? 1.0 : oreDensity(ore);
        if (d <= 0) return -1;
        sum += share;
        density += share / 100.0 * d;
        for (const char* o : doubtful) wide = wide || ore == o;
        exact = exact && d == 1.0;
    }
    // each share is cut after its second place: 100 less a hundredth a line, to 100
    if (!(sum > 100.0 - 0.01 * (double)list.size() - 0.006 && sum < 100.006) || density <= 0) return -1;
    // Ice and the inert rest weigh exactly one unit a unit of volume: a rock
    // of nothing else weighs its volume to the kilogram and the volume's last
    // place (the shares' own sum taken as the whole), not to 0.3 per cent. At
    // the app's look times the Golem's mass of a rock of ice was read 5648
    // for 5646 kg at 39.52 SCU on one look by both readers - 0.04 per cent
    // off; every rock of ice and inert of the truth fits to the rounding
    // (NOTES_five_glyph, round 11)
    if (exact) density /= sum / 100.0;
    const double slack = (exact ? 0.0001 : wide ? 0.03 : 0.003) + 0.5 / (std::max)(1.0, (double)mass) +
                         0.005 / (std::max)(0.01, (double)scu);
    for (const RockModel* model : {&ROCKS_USUAL, &ROCKS_V5}) {
        if (std::fabs(mass / (scu * density * model->kgPerScuAtDensityOne) - 1.0) <= slack) return 1;
    }
    return 0;
}

int numeralsOff(const std::string& a, const std::string& b) {
    const size_t n = (std::max)(a.size(), b.size());
    int off = 0;
    for (size_t i = 0; i < n; i++) {
        const char x = i < a.size() ? a[a.size() - 1 - i] : 0;
        const char y = i < b.size() ? b[b.size() - 1 - i] : 0;
        if (x != y) off++;
    }
    return off;
}

}  // namespace SCMiner
