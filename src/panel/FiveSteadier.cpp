// FiveSteadier: the 5.0 looks of one rock weighed against each other - one
// look, two readings, independent voices - until a figure is taken. No
// reading of the picture.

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

// A figure's shape: its text with each numeral a D and the modifier's sign
// an S - the same shape over the looks of one rock
std::string shapeOfText(const std::string& text) {
    std::string shape;
    for (char c : text) shape += (c >= '0' && c <= '9') ? 'D' : (c == '+' || c == '-') ? 'S' : c;
    return shape;
}
double steadyEnv(const char* name, double fallback) {
    const char* set = DEV_ENV(name);
    return set ? std::atof(set) : fallback;
}

// The volume a look read by line - the row's own cut, or the row where its
// label stands - where it is the volume the mass was weighed by (scu) and the
// composition by line says the mass is that volume's (fit 1, massFits); 0
// where not, and where only the glyphs read it so
float volumeByLine(const FiveFigure& volume, float scu, int fit) {
    if (fit != 1 || scu <= 0) return 0.0f;
    const std::pair<const std::string*, float> reads[2] = {{&volume.lineText, volume.lineMean},
                                                           {&volume.labelText, volume.labelMean}};
    for (const auto& [text, mean] : reads) {
        std::string value, modifier;
        float v = 0;
        if (mean >= 0 && fiveLineFigure(*text, FiveRow::VOLUME, value, modifier) && fiveVolume(value, v) &&
            std::fabs(v - scu) < 0.0005f)
            return scu;
    }
    return 0.0f;
}

// A row's figure by label (or its own row by line) as byOneLook, labelLook
// and keepTwoLooks take it: lineFigure, the volume lineVolumeLoose where
// `loose` - and in the Gatac Hyun's lettering (setPanelHyun) the instability
// and the volume whose point the line lost as well (lineFigureHyun)
bool rowFigure(const std::string& text, FiveRow kind, std::string& value, std::string& modifier, std::string* before,
               bool loose) {
    if (panelHyun() && (kind == FiveRow::INST || kind == FiveRow::VOLUME))
        return lineFigureHyun(text, kind, value, modifier, before);
    if (kind == FiveRow::VOLUME && loose) {
        modifier.clear();
        if (before) before->clear();
        return lineVolumeLoose(text, value);
    }
    return lineFigure(text, kind, value, modifier, before);
}

// The numerals of a modifier whose sign the line reader dropped, as labelLook
// takes them in the Gatac Hyun's lettering (setPanelHyun): "u35%" where what
// stands in front of a row's figure ends in a modifier's numerals without a
// sign ("35%62.27" for -35% 62.27, "25%62%" for +25% 62%) and holds
// nothing before them that could be part of one; empty otherwise. The sign is
// another look's of the same figures (twoLooksMeet)
std::string unsignedBefore(const std::string& before) {
    static const std::regex digits("(?:^|[^+0-9-])([0-9]{1,3}%) *$");
    std::smatch m;
    if (!std::regex_search(before, m, digits)) return std::string();
    if (before.substr(0, (size_t)m.position(1)).find_first_of("0123456789%+-") != std::string::npos) return std::string();
    return "u" + m[1].str();
}

// Reader round 24: the instability modifier's sign where the row's cuts read
// its numerals without one ("35%" of '35%7.02', or "u35%" as unsignedBefore
// gives them): "-35%" where the minus' own pixels show in the look's row by
// label (fiveMinusBefore; two digits only - the bar's place is measured for
// them), empty otherwise - the sign then stays another look's
// (modifiersMeet, twoLooksMeet). Never a plus, never against a sign read
std::string minusOf(const std::string& numerals, const FiveLook& look) {
    const std::string n = !numerals.empty() && numerals[0] == 'u' ? numerals.substr(1) : numerals;
    static const std::regex two("[0-9]{2}%");
    if (!std::regex_match(n, two) || !fiveMinusBefore(look.inst.labelRow, look.scale, look.instDeltaAt))
        return std::string();
    return "-" + n;
}

// Reader round 32: minusOf's twin for the plus - a modifier whose row's cuts
// read its numerals without a sign ("24%" of '24%51%', "u24%"), or with the
// plus read as a numeral in front of them ("424%" of '424%1%', "724%" of
// '724%63%': the reader makes 4, 7 or 1 of a plus on sunlit ground): "+24%"
// where the plus' own pixels show in the look's row by label
// (fivePlusBefore; the resistance's row, or the instability's), empty
// otherwise - the sign then stays another look's. Never a minus, never
// against a sign read
std::string plusOf(const std::string& numerals, const FiveLook& look, bool resistance) {
    const std::string n = !numerals.empty() && numerals[0] == 'u' ? numerals.substr(1) : numerals;
    static const std::regex two("[0-9]{2}%"), plusAsNumeral("[147]([0-9]{2}%)");
    std::smatch m;
    std::string digits;
    if (std::regex_match(n, two))
        digits = n;
    else if (std::regex_match(n, m, plusAsNumeral))
        digits = m[1].str();
    else
        return std::string();
    const FiveFigure& row = resistance ? look.res : look.inst;
    if (!fivePlusBefore(row.labelRow, look.scale, resistance ? look.resDeltaAt : look.instDeltaAt)) return std::string();
    return "+" + digits;
}

// A new start of the sums by label (massByLabelAnother) at the mass given
// last (lastGiven, kept over restarts) is no new rock for the list (values
// round 19c): the list sums go by the view's mass and restarts() (ContentsJob,
// the bench), and the view still shows that rock. On the PTU recording of 23
// November 2026 (205747) 865 kg was given by the game's data two looks before
// the sums - another rock's since their first look - started again by label
// at 865: counted as a restart, that threw the rock's own list look away, and
// its list came 13 to 20 looks later
bool restartAtGiven(bool byLabel, const std::string& why, float given) {
    static const std::string head = "mass by label ";
    if (!byLabel || given <= 0 || why.compare(0, head.size(), head) != 0) return false;
    return std::fabs((float)std::atof(why.c_str() + head.size()) - given) < 0.001f;
}

}  // namespace

void FiveSteadier::clear() {
    for (Figure& f : figures_) f = Figure();
    resWords_ = -1;
    instWords_ = -1;
    words_[0].clear();
    words_[1].clear();
    flips_[0].clear();
    flips_[1].clear();
    heard_.clear();
    heardLooks_ = 0;
    kept_.clear();
    doubted_ = false;
    given_ = false;
    lastGiven_[0] = 0;
    lastGiven_[1] = -1;
    lastGiven_[2] = -1;
    ore_.clear();
    list_.clear();
    for (std::vector<LineText>& l : labels_) l.clear();
    twoLooks_ = TwoLooks();
    waiting_ = Waiting();
    looks_ = 0;
}

bool FiveSteadier::listOf() {
    if (!list_.empty()) return true;
    std::vector<std::pair<float, std::string>> read;
    double sum = 0;
    for (FiveFigure& line : last_.list) {
        if (line.labelMean < 0 && lines_ && lines_->ready() && !line.labelRow.empty()) {
            const TextLineReader::Line r = lines_->read(line.labelRow);
            line.labelText = r.text;
            line.labelMean = (float)r.mean;
            line.labelLeast = (float)r.least;
            size_t cut = (std::min)(line.labelText.size(), (size_t)24);
            while (cut > 0 && cut < line.labelText.size() && (static_cast<unsigned char>(line.labelText[cut]) & 0xC0) == 0x80) cut--;
            lastRows_ += " c'" + line.labelText.substr(0, cut) + "'";
        }
        float share = 0;
        std::string ore;
        if (line.labelMean < 0 || !fiveListByLine(line.labelText, share, ore)) return false;
        read.emplace_back(share, ore);
        sum += share;
        if (sum > 100.0 - 0.01 * (double)read.size() - 0.006 && sum < 100.006) {
            list_ = read;
            return true;
        }
        if (sum >= 100.006) return false;
    }
    return false;
}

int FiveSteadier::massFits(float mass, float scu) {
    int fit = listOf() ? fiveMassFits(mass, scu, list_) : -1;
    if (fit == 0) {
        list_.clear();
        fit = listOf() ? fiveMassFits(mass, scu, list_) : -1;
    }
    return fit;
}

// The row by label reads the tally's or the own row's figure with one 1 more where its pixels show it, noted "bm+1'51'"
// (213016: 02_51's 5 wrong '5' gone, 13_55 given at 5.24 s; the replica's false 1s: 0 of 7,001 figures)
void FiveSteadier::thinOne(int k) {
    constexpr double CUT_ABOVE_TOP = 5.0;     // readPanelFive cuts the rows by label 5 units above their tops
    constexpr double PAST_MODIFIERS = 60.0;   // the figures end 60 units right of the modifiers' (233.5 - 173.5)
    if (!panelHyun() || (k != MASS && k != INST)) return;
    FiveFigure& row = k == MASS ? last_.mass : last_.inst;
    const double s = last_.scale;
    if (row.labelMean < 0 || row.labelRow.empty() || last_.instDeltaAt.x <= 0 || s <= 0) return;
    const FiveRow kind = k == MASS ? FiveRow::MASS : FiveRow::INST;
    std::string value, modifier;
    if (!lineFigure(row.labelText, kind, value, modifier, nullptr)) return;
    std::string t = row.labelText;
    while (!t.empty() && t.back() == ' ') t.pop_back();
    if (t.size() < value.size() || t.compare(t.size() - value.size(), value.size(), value) != 0) return;
    std::vector<std::string> others;
    for (const LineText& l : labels_[k]) others.push_back(l.text);
    std::string own, ownModifier;
    if (row.lineMean >= 0 && lineFigure(row.lineText, kind, own, ownModifier, nullptr)) others.push_back(own);
    // the figures' end and the row's top in its cut, whole pixels as the replica rounds them
    const cv::Point2d end(std::floor(last_.instDeltaAt.x + PAST_MODIFIERS * s + 0.5),
                          k == INST ? std::floor(last_.instDeltaAt.y + 0.5) : -std::floor(0.5 - CUT_ABOVE_TOP * s));
    for (const std::string& o : others) {
        if (!fiveThinOne(row.labelRow, s, end, k == MASS, value, o)) continue;
        row.labelText = t.substr(0, t.size() - value.size()) + o;
        lastRows_ += std::string(" ") + (k == MASS ? "bm" : "bi") + "+1'" + o + "'";
        return;
    }
}

bool FiveSteadier::byOneLook(const FiveLook& look, RockStats& rock) {
    static const char* tags[] = {"bm", "br", "bi", "bv"};
    FiveFigure* rows[4] = {&last_.mass, &last_.res, &last_.inst, &last_.volume};
    const FiveRow kinds[4] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST, FiveRow::VOLUME};
    std::string value[4], modifier[4], before[4];
    float x[4] = {};
    // the mass and the volume first, then the list, then the resistance and
    // the instability: a row that reads no figure ends it
    for (int k : {MASS, VOLUME, RES, INST}) {
        FiveFigure& row = *rows[k];
        if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
            const TextLineReader::Line read = lines_->read(row.labelRow);
            row.labelText = read.text;
            row.labelMean = (float)read.mean;
            row.labelLeast = (float)read.least;
            size_t cut = (std::min)(row.labelText.size(), (size_t)24);
            while (cut > 0 && cut < row.labelText.size() && (static_cast<unsigned char>(row.labelText[cut]) & 0xC0) == 0x80) cut--;
            lastRows_ += std::string(" ") + tags[k] + "'" + row.labelText.substr(0, cut) + "'";
            thinOne(k);
        }
        if (row.labelMean < 0 || !rowFigure(row.labelText, kinds[k], value[k], modifier[k], &before[k], false)) return false;
        if (!(k == MASS ? fiveWhole(value[k], x[k]) : k == RES ? fivePercent(value[k], x[k])
              : k == INST ? fiveTwoPlaces(value[k], x[k]) : fiveVolume(value[k], x[k])))
            return false;
        if (k == VOLUME) {
            if (x[MASS] <= 0 || x[VOLUME] <= 0 || massFits(x[MASS], x[VOLUME]) != 1) return false;
            if (std::all_of(list_.begin(), list_.end(), [](const auto& l) { return l.second == "Inert"; })) return false;
        }
    }
    // the words in front of the resistance and the instability as the
    // glyphs see them on this look: none where they saw none and the row
    // has nothing before the figure that could be part of one, the very
    // modifier they read where they saw one. Where they see two words they
    // cannot tell apart (specks beside the figure, or a speck and the
    // modifier), the row by label and the figure's own row by line must
    // read the same signed modifier right before the figure, or both
    // nothing before it that could be part of one (as fiveLineWords takes
    // none: "* 0%" is a speck before 0%); on the seven bench sets this
    // settled 4 more of 146 with one look, none wrong (NOTES_five_glyph,
    // round 6). Where the glyphs find no figure, nothing.
    float deltas[2] = {0, 0};
    for (int row = 0; row < 2; row++) {
        const int k = row == 0 ? RES : INST;
        const int words = row == 0 ? look.resWords : look.instWords;
        const FiveFigure& own = row == 0 ? look.resDelta : look.instDelta;
        if (words == 0) {
            if (!modifier[k].empty() || before[k].find_first_of("0123456789%+-") != std::string::npos) return false;
        } else if (words == 1) {
            if (modifier[k].empty() || modifier[k] != own.text || !fiveDelta(own.text, deltas[row])) return false;
        } else if (words == 2) {
            const FiveFigure& figureRow = *rows[k];
            std::string ownValue, ownModifier, ownBefore;
            if (figureRow.lineMean < 0 || !rowFigure(figureRow.lineText, kinds[k], ownValue, ownModifier, &ownBefore, false))
                return false;
            if (!modifier[k].empty()) {
                if (ownModifier != modifier[k] || !fiveDelta(modifier[k], deltas[row])) return false;
            } else if (!ownModifier.empty() || before[k].find_first_of("0123456789%+-") != std::string::npos ||
                       ownBefore.find_first_of("0123456789%+-") != std::string::npos) {
                return false;
            }
        } else {
            return false;
        }
    }
    // ...and each figure's own row by line - cut on the box the glyph reader
    // found, read where the rock was open - reads as its row by label: the
    // composition cannot tell a mass's last numerals (8 for 6 in 2136 kg is
    // 0.09 per cent), and nothing but a second reading checks a resistance
    // or an instability (0.87 read 8.87 by label on the bank of 15 November)
    for (int k : {MASS, RES, INST}) {
        const FiveFigure& row = *rows[k];
        std::string own, ownModifier;
        if (row.lineMean < 0 || !rowFigure(row.lineText, kinds[k], own, ownModifier, nullptr, false) || own != value[k]) return false;
    }
    RockStats r;
    r.deltasRead = true;
    r.mass = x[MASS];
    r.resistance = x[RES];
    r.instability = x[INST];
    r.resistanceDelta = deltas[0];
    r.instabilityDelta = deltas[1];
    r.resistanceAdjusted = r.resistanceDelta != 0;
    r.scu = x[VOLUME];
    rock = r;
    return true;
}

bool FiveSteadier::byTwoReadings(const FiveLook& look, RockStats& rock) {
    static const char* tags[] = {"bm", "br", "bi", "bv"};
    static const char* tightTags[] = {"tm", "tr", "ti"};
    static const char* thirdTags[] = {"fm", "fr", "fi"};
    FiveFigure* rows[4] = {&last_.mass, &last_.res, &last_.inst, &last_.volume};
    const FiveRow kinds[4] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST, FiveRow::VOLUME};
    auto note = [&](const char* tag, const std::string& text) {
        size_t cut = (std::min)(text.size(), (size_t)24);
        while (cut > 0 && cut < text.size() && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) cut--;
        lastRows_ += std::string(" ") + tag + "'" + text.substr(0, cut) + "'";
    };
    // a figure's readings: its row by label, its own row by line on the
    // glyphs' box (where the steadier read it) and its row by label on the
    // tighter cut, each read here only where needed
    struct Reading {
        bool ok = false;
        std::string value, modifier, before, text;
    };
    auto parse = [&](int k, const std::string& text) {
        Reading r;
        r.text = text;
        r.ok = lineFigureTail(text, kinds[k], r.value, r.modifier, &r.before);
        return r;
    };
    auto byLabel = [&](int k) {
        FiveFigure& row = *rows[k];
        if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
            const TextLineReader::Line read = lines_->read(row.labelRow);
            row.labelText = read.text;
            row.labelMean = (float)read.mean;
            row.labelLeast = (float)read.least;
            note(tags[k], row.labelText);
            thinOne(k);
        }
        return row.labelMean < 0 ? Reading() : parse(k, row.labelText);
    };
    auto own = [&](int k) {
        const FiveFigure& row = *rows[k];
        return row.lineMean < 0 ? Reading() : parse(k, row.lineText);
    };
    auto tight = [&](int k) {
        if (k >= (int)last_.tight.size()) return Reading();
        FiveLook::Tight& row = last_.tight[(size_t)k];
        if (row.mean < 0 && lines_ && lines_->ready() && !row.row.empty()) {
            const TextLineReader::Line read = lines_->read(row.row);
            row.text = read.text;
            row.mean = (float)read.mean;
            note(tightTags[k], row.text);
        }
        return row.mean < 0 ? Reading() : parse(k, row.text);
    };
    // The pairs that may stand for a figure, in turn: its row by label and
    // its own row reading the same figure; the tighter cut and its own row
    // reading the same figure and modifier (where the row by label reads
    // a speck as a numeral or does not parse - the two cuts of one span
    // fail alike, the own row starts where the glyphs found the figure);
    // where there is no own row, the row by label and the tighter cut the
    // same, unless the third reading reads another figure. Then the third
    // voice: the figure's own part read stretched (FiveLook::third) and the
    // row by label the same, or it and the tighter cut where the row by
    // label does not read another figure - or does, but the own row reads
    // what these two read; the modifier from the row by label or the
    // tighter cut (the stretched cut starts right of it). `take` judges a
    // pair; the first it takes is the figure.
    auto third = [&](int k) {
        const size_t at = (size_t)k * 2 + 1;
        if (at >= last_.third.size()) return Reading();
        FiveLook::Tight& row = last_.third[at];
        if (row.mean < 0 && lines_ && lines_->ready() && !row.row.empty()) {
            const TextLineReader::Line read = lines_->read(row.row);
            row.text = read.text;
            row.mean = (float)read.mean;
            note(thirdTags[k], row.text);
        }
        return row.mean < 0 ? Reading() : parse(k, row.text);
    };
    bool viaThird = false;
    auto figureOf = [&](int k, const auto& take, Reading& got) {
        const bool hasOwn = rows[k]->lineMean >= 0;
        const Reading o = hasOwn ? own(k) : Reading();
        const Reading b = byLabel(k);
        if (o.ok) {
            if (b.ok && b.value == o.value && take(b, o)) {
                got = b;
                return true;
            }
            // (the tighter cut and the row by label are two cuts of one span:
            // where the row by label reads another figure than the own row,
            // the tighter cut does not outvote it - on the bank of 15
            // November the tighter cut and the own row read the second 6 of
            // +24% 66% as a B, the row by label read it right)
            if (!b.ok || b.value == o.value) {
                const Reading t = tight(k);
                if (t.ok && t.value == o.value && t.modifier == o.modifier && take(t, o)) {
                    got = t;
                    return true;
                }
            }
        } else if (!hasOwn && b.ok) {
            const Reading t = tight(k);
            if (t.ok && t.value == b.value && t.modifier == b.modifier) {
                // (app, 17 November: '40%' by label and on the tighter cut
                // for 0%, a bright spot of the rock right left of the 0; the
                // stretched cut read it as a letter, '- A0%')
                const Reading f = k != INST ? third(k) : Reading();
                if (!(f.ok && f.value != b.value) && take(b, t)) {
                    got = b;
                    return true;
                }
            }
        }
        // (not for the instability: on the bank of 15 November its modifier
        // stood white on a white rock, the row by label read 7.21 alone, and
        // the stretched cut, which starts right of any modifier, agreed)
        if (k == INST) return false;
        const Reading f = third(k);
        if (!f.ok) return false;
        if (b.ok && b.value == f.value && (f.modifier.empty() || f.modifier == b.modifier) && take(b, f)) {
            got = b;
            viaThird = true;
            return true;
        }
        const Reading t = tight(k);
        if (t.ok && t.value == f.value && (f.modifier.empty() || f.modifier == t.modifier) &&
            (!b.ok || b.value == f.value || (o.ok && o.value == f.value && t.modifier == o.modifier)) && take(t, f)) {
            got = t;
            viaThird = true;
            return true;
        }
        return false;
    };
    auto any = [](const Reading&, const Reading&) { return true; };
    float x[4] = {};
    Reading mass;
    if (!figureOf(MASS, any, mass) || !fiveWhole(mass.value, x[MASS])) return false;
    // the volume by label (a U of SCU read as a 0 too), then the mass
    // against the composition as byOneLook has it
    {
        FiveFigure& row = *rows[VOLUME];
        if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
            const TextLineReader::Line read = lines_->read(row.labelRow);
            row.labelText = read.text;
            row.labelMean = (float)read.mean;
            row.labelLeast = (float)read.least;
            note(tags[VOLUME], row.labelText);
        }
        std::string value;
        if (row.labelMean < 0 || !lineVolumeLoose(row.labelText, value) || !fiveVolume(value, x[VOLUME])) return false;
    }
    if (x[MASS] <= 0 || x[VOLUME] <= 0 || massFits(x[MASS], x[VOLUME]) != 1) return false;
    if (std::all_of(list_.begin(), list_.end(), [](const auto& l) { return l.second == "Inert"; })) return false;
    // The words in front of the resistance and the instability: where the
    // glyphs read the modifier, the pair's is theirs; where they see none,
    // the pair has none and nothing before the figure that could be part of
    // one; where they cannot tell (two words, or none counted), the pair's
    // signed modifier both read, or none and nothing such before it in both
    float deltas[2] = {0, 0};
    for (int row = 0; row < 2; row++) {
        const int k = row == 0 ? RES : INST;
        const int words = row == 0 ? look.resWords : look.instWords;
        const FiveFigure& glyphs = row == 0 ? look.resDelta : look.instDelta;
        auto clean = [](const Reading& r) { return r.before.find_first_of("0123456789%+-") == std::string::npos; };
        // ...where they see none and the own row reads the figure with
        // nothing before it, a speck the row by label reads as a numeral
        // ('1 0%', '* 0%') is outvoted: it stands apart from the figure and
        // holds no sign or per cent sign of a modifier. On the six tuning
        // sets such a pair stood on 18 looks, the truth's modifier none on
        // each; of the 42 looks where the glyphs saw no word before a
        // modifier the truth has (the bank's -35 % mostly), none had such a
        // pair; it settled 3 more sightings of 132, none wrong
        // (NOTES_five_glyph, round 8).
        auto speck = [](const Reading& r) {
            return !r.before.empty() && r.before.back() == ' ' && r.before.find_first_of("%+-") == std::string::npos;
        };
        const bool ownRow = rows[k]->lineMean >= 0;
        auto take = [&](const Reading& a, const Reading& b) {
            if (words == 1) return !a.modifier.empty() && a.modifier == glyphs.text;
            if (words == 0) {
                if (!a.modifier.empty()) return false;
                if (clean(a) && clean(b)) return true;
                const Reading o = ownRow ? own(k) : Reading();
                return o.ok && o.modifier.empty() && clean(o) && (clean(a) || speck(a)) && (clean(b) || speck(b));
            }
            if (words == 2 || words == -1)
                return a.modifier.empty() ? b.modifier.empty() && clean(a) && clean(b) : b.modifier == a.modifier;
            return false;
        };
        Reading got;
        if (!figureOf(k, take, got)) return false;
        if (!(k == RES ? fivePercent(got.value, x[k]) : fiveTwoPlaces(got.value, x[k]))) return false;
        if (!got.modifier.empty() && !fiveDelta(got.modifier, deltas[row])) return false;
    }
    // A look the third voice opens: its stretched cut reads the mass the
    // same - the mass check cannot see a last numeral, and on the recording
    // of 17 November the row by label, the tighter cut and the own row all
    // read the last 6 of 5646 as a B (made an 8) where the stretched cut
    // read 5646. On the six tuning sets the third voice settled 6 more
    // sightings of 132 (93 -> 99), none wrong (NOTES_five_glyph, round 8).
    if (viaThird) {
        const Reading f = third(MASS);
        if (!f.ok || f.value != mass.value) return false;
    }
    RockStats r;
    r.deltasRead = true;
    r.mass = x[MASS];
    r.resistance = x[RES];
    r.instability = x[INST];
    r.resistanceDelta = deltas[0];
    r.instabilityDelta = deltas[1];
    r.resistanceAdjusted = r.resistanceDelta != 0;
    r.scu = x[VOLUME];
    rock = r;
    return true;
}

// Two looks by label (light round 6, 2 December 2026). Before bright ground
// the glyphs read nothing or noise, and the rules above want a figure's own
// row by line, a tighter cut or a stretched cut beside its row by label -
// none of which a look whose glyphs found no figure has. The line reader
// still reads the resistance, the instability and the volume by label right
// on nearly every such look, and the mass where its row reads at all. So the
// line reader is the voice there and the game data the check: this look's
// four rows by label, each read already (labelLook: the mass whole, the
// resistance and the instability with the modifiers their rows tell - a
// signed one, or none and nothing before the figure that could be part of
// one; where the glyphs see one word or none, the same -, the volume; no B
// that reads another figure as a 6 than as an 8), read the same on an
// earlier look since clear() - another picture, over the sums' restarts;
// each of the four the best of its tally over every row by label read since,
// three times as heavy as the rest (faded as the sums: a narrow 1 the line
// drops on two looks, '11.05' for 111.05, is outvoted by the looks that read
// it); no rock given at that mass and those modifiers with another
// resistance or instability ('T9%' for 19% on two looks after a restart);
// and the mass the volume times the composition's densities (fiveMassFits)
// by the list kept (list_), else this look's lines as read already - where
// the last line read names the inert rest but its share does not read
// ('5240 INERTMATERIALS0'; the Golem's LOCK / TARGET / AUTO row runs through
// it), its share the rest to 100 of the lines above it (inertRest) -, else
// the last such list; the list not the inert rest alone. No line is read
// here. The scan's stand-in, a panel too small, the mass against the
// composition and the evidence (add) hold its rock as any other.
// Replica over the bench outputs (ptu1201_light round6\rep6.py, rule R4i):
// the rule without the tally and the given rock gave those two values wrong;
// with them none on the live sets, the eleven older sets, 130134 and the
// gate's variants, and 06_1919 (222823) given for the first time (NOTES.md,
// round 6).
namespace {
std::vector<std::pair<float, std::string>> inertRest(const std::vector<FiveFigure>& lines) {
    std::vector<std::pair<float, std::string>> out;
    double sum = 0;
    for (const FiveFigure& line : lines) {
        if (line.labelMean < 0) break;
        float share = 0;
        std::string ore;
        if (fiveListByLine(line.labelText, share, ore)) {
            out.emplace_back(share, ore);
            sum += share;
            if (sum > 100.0 - 0.01 * (double)out.size() - 0.006 && sum < 100.006) return out;
            if (sum >= 100.006) break;
            continue;
        }
        std::string letters;
        for (char c : line.labelText) {
            const char up = (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
            if (up >= 'A' && up <= 'Z') letters += up;
        }
        if ((letters.find("NERT") != std::string::npos || letters.find("MATER") != std::string::npos) && !out.empty() &&
            sum > 0 && sum < 100.0) {
            out.emplace_back((float)(std::round((100.0 - sum) * 100.0) / 100.0), "Inert");
            return out;
        }
        break;
    }
    return {};
}
}  // namespace

bool FiveSteadier::labelLook(const FiveLook& look, LabelLook& out) const {
    const FiveFigure* rows[4] = {&last_.mass, &last_.res, &last_.inst, &last_.volume};
    const FiveRow kinds[4] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST, FiveRow::VOLUME};
    for (int k : {MASS, RES, INST, VOLUME}) {
        const FiveFigure& row = *rows[k];
        if (row.labelMean < 0) return false;
        if (row.labelText.find('B') != std::string::npos) {
            std::string six = row.labelText, value, other, modifier;
            std::replace(six.begin(), six.end(), 'B', '6');
            if (!lineFigure(row.labelText, kinds[k], value, modifier, nullptr) ||
                !lineFigure(six, kinds[k], other, modifier, nullptr) || other != value)
                return false;
        }
    }
    std::string value, modifier, before;
    float x = 0;
    if (!lineFigure(last_.mass.labelText, FiveRow::MASS, value, modifier, &before) || !fiveWhole(value, x)) return false;
    out.mass = value;
    for (int row = 0; row < 2; row++) {
        const int k = row == 0 ? RES : INST;
        if (!rowFigure(rows[k]->labelText, kinds[k], value, modifier, &before, false)) return false;
        if (!(k == RES ? fivePercent(value, x) : fiveTwoPlaces(value, x))) return false;
        float delta = 0;
        if (modifier.empty() && k == INST) modifier = minusOf(unsignedBefore(before), last_);
        if (modifier.empty()) modifier = plusOf(unsignedBefore(before), last_, k == RES);
        if (modifier.empty() && panelHyun()) modifier = unsignedBefore(before);
        if (!modifier.empty() ? modifier[0] != 'u' && !fiveDelta(modifier, delta)
                              : before.find_first_of("0123456789%+-") != std::string::npos)
            return false;
        const int words = row == 0 ? look.resWords : look.instWords;
        const FiveFigure& glyphs = row == 0 ? look.resDelta : look.instDelta;
        if ((words == 0 && !modifier.empty()) || (words == 1 && modifier != glyphs.text)) return false;
        (row == 0 ? out.res : out.inst) = value;
        (row == 0 ? out.resDelta : out.instDelta) = modifier;
    }
    if (!rowFigure(last_.volume.labelText, FiveRow::VOLUME, value, modifier, nullptr, true) || !fiveVolume(value, x)) return false;
    out.volume = value;
    return true;
}

bool FiveSteadier::byTwoLooks(const FiveLook& look, RockStats& rock) {
    LabelLook now;
    if (!labelLook(look, now)) return false;
    if (!twoLooksMeet(now)) return false;
    static const double fade = steadyEnv("SCMINER_FIVE_FADE", 0.75);
    static const double lineOver = steadyEnv("SCMINER_FIVE_LINE_OVER", 3.0);
    const std::string* texts[4] = {&now.mass, &now.res, &now.inst, &now.volume};
    for (int k = 0; k < 4; k++) {
        // the tally with this look's row in
        double mine = 1.0, rest = 0;
        for (const auto& [text, weight] : twoLooks_.votes[k]) (text == *texts[k] ? mine : rest) += weight * fade;
        if (rest > 0 && mine < lineOver * rest) {
            held_ = "two looks, the rows' tally";
            return false;
        }
    }
    float x[4] = {}, deltas[2] = {0, 0};
    fiveWhole(now.mass, x[MASS]);
    fivePercent(now.res, x[RES]);
    fiveTwoPlaces(now.inst, x[INST]);
    fiveVolume(now.volume, x[VOLUME]);
    if (!now.resDelta.empty()) fiveDelta(now.resDelta, deltas[0]);
    if (!now.instDelta.empty()) fiveDelta(now.instDelta, deltas[1]);
    for (const TwoLooks::Given& g : twoLooks_.given) {
        if (std::fabs(g.mass - x[MASS]) < 0.5f && std::fabs(g.resDelta - deltas[0]) < 0.5f &&
            std::fabs(g.instDelta - deltas[1]) < 0.5f &&
            (std::fabs(g.res - x[RES]) >= 0.5f || std::fabs(g.inst - x[INST]) >= 0.005f)) {
            held_ = "two looks, the rock given at that mass";
            return false;
        }
    }
    if (x[MASS] <= 0 || x[VOLUME] <= 0) return false;
    // the list kept, else this look's lines as read already (no line read
    // here), else the last list kept here
    auto fitOf = [&](const std::vector<std::pair<float, std::string>>& l) {
        return l.empty() ? -1 : fiveMassFits(x[MASS], x[VOLUME], l);
    };
    std::vector<std::pair<float, std::string>> list = list_;
    int fit = fitOf(list);
    if (fit != 1) {
        list = inertRest(last_.list);
        if (!list.empty()) twoLooks_.inertList = list;
        else list = twoLooks_.inertList;
        fit = fitOf(list);
    }
    if (fit != 1) {
        if (fit == 0) held_ = "two looks, the mass against the composition";
        return false;
    }
    if (std::all_of(list.begin(), list.end(), [](const auto& l) { return l.second == "Inert"; })) return false;
    twoLooks_.fit = list;
    RockStats r;
    r.deltasRead = true;
    r.mass = x[MASS];
    r.resistance = x[RES];
    r.instability = x[INST];
    r.resistanceDelta = deltas[0];
    r.instabilityDelta = deltas[1];
    r.resistanceAdjusted = r.resistanceDelta != 0;
    r.scu = x[VOLUME];
    rock = r;
    return true;
}

// Hyun round 2 (8 December 2026): on his ground recording (111333, Nyx I,
// daylight) the line reader read a modifier by label without its sign on 31
// of 105 looks of the instability ('35%62.27' for -35% 62.27) and 9 of 106 of
// the resistance ('25%62%'), and such a look was no look by label at all: the
// 1385 kg rock waited for two looks that both read every sign. In the Gatac
// Hyun's lettering (setPanelHyun) labelLook keeps such a modifier's numerals
// ("u35%", unsignedBefore), and two looks of the same figures meet where one
// read the modifier signed and the other its numerals alone (modifiersMeet,
// light round 14's rule for the sign); never two unsigned, and never where
// the earlier looks that meet give the modifiers two ways. `now` takes the
// signs. Without the Hyun rule, the same LabelLook read before
bool FiveSteadier::twoLooksMeet(LabelLook& now) {
    if (!panelHyun()) return std::find(twoLooks_.looks.begin(), twoLooks_.looks.end(), now) != twoLooks_.looks.end();
    bool met = false;
    std::string resDelta, instDelta;
    for (const LabelLook& o : twoLooks_.looks) {
        if (o.mass != now.mass || o.res != now.res || o.inst != now.inst || o.volume != now.volume) continue;
        std::string rd, id;
        if (!modifiersMeet(o.resDelta, now.resDelta, rd) || !modifiersMeet(o.instDelta, now.instDelta, id)) continue;
        if (met && (rd != resDelta || id != instDelta)) {
            held_ = "two looks, the modifier's sign two ways";
            return false;
        }
        resDelta = rd;
        instDelta = id;
        met = true;
    }
    if (!met) return false;
    now.resDelta = resDelta;
    now.instDelta = instDelta;
    return true;
}

// Hyun round 3 (8 December 2026): after a rock's values the panel shows the
// game's zeros for a few seconds - 0.00, 0 %, 0.00 and 0.00 SCU -, and the
// scan's stand-in shows 0 % and 0.00 beside the volume as its mass. The rows
// by label read them, while the tally by label (addLook) still holds the mass
// the looks before read: on his ground recording (111333, Gatac Hyun) the
// bench gave 91 kg, 0 %, 0.00 on three looks of the zeros - the mass of two
// looks before, the zeros of these. The app showed nothing there only because
// it had let the rock go after eight misses (RockViewHold); with fewer misses
// before it would have. A rock of 0 % and 0.00 without modifiers is given
// only where this look reads its mass too - its row by label, its own row by
// line or its glyphs -, where its mass is its volume times the kilograms of
// an SCU at density 1 (a rock of ice, whose rocks show 0 % and 0.00, or the
// stand-in, which addLook holds by its ore), or where its ore was read as
// ice. On the bench sets of 17 November 2026 the Raw Ice rocks of the
// recording (5265 kg at 36.85 SCU and five more) were given on looks that
// read their mass on none of the three.
bool FiveSteadier::zerosBesideKeptMass(const RockStats& rock) {
    if (rock.mass <= 0 || rock.resistance >= 0.5f || rock.instability >= 0.005f || rock.resistanceDelta != 0 ||
        rock.instabilityDelta != 0)
        return false;
    if (ore_ == "Ice") return false;
    for (const RockModel* model : {&ROCKS_USUAL, &ROCKS_V5}) {
        if (rock.scu > 0 &&
            std::fabs(rock.mass - rock.scu * model->kgPerScuAtDensityOne) <= (std::max)(1.5f, 0.006f * rock.mass))
            return false;
    }
    const FiveFigure& mass = last_.mass;
    auto reads = [&](const std::string& text) {
        std::string value, modifier;
        float x = 0;
        return fiveLineFigure(text, FiveRow::MASS, value, modifier) && fiveWhole(value, x) &&
               std::fabs(x - rock.mass) < 0.5f;
    };
    if (mass.labelMean >= 0 && reads(mass.labelText)) return false;
    if (mass.lineMean >= 0 && reads(mass.lineText)) return false;
    float x = 0;
    if (mass.seen && fiveWhole(mass.text, x) && std::fabs(x - rock.mass) < 0.5f) return false;
    held_ = "the game's zeros beside a mass of looks before";
    return true;
}

namespace {

// gameZerosLook on every ship (Hyun round 5); dev BEDROCK_FIVE_ZEROS_ALL=0:
// only in the Gatac Hyun's lettering, as before
bool zerosOnEveryShip() {
    static const bool all = steadyEnv("BEDROCK_FIVE_ZEROS_ALL", 1) > 0;
    return all;
}

}  // namespace

// Hyun round 4 (8 December 2026): the game's zeros counted as any look of
// the rock - on his ground recording (111333, Gatac Hyun) the Laranite rock
// of 286 kg showed its values, then the zeros on two looks, then its values
// again; the zeros' '00', '0%', '0.00' and '0.00 SCU' held its two looks of
// the same figures in the rows' tally ("two looks, the rows' tally": 286 at
// 2.30 against 0.98 x 3), and their instability 0.00 beside its 8.00 held it
// as a line reading one numeral off, so it was never given. A mass of 0.00
// (two places) is no rock's, nor a volume of 0.00 SCU: in the Gatac Hyun's
// lettering such a look votes in no tally (addLook's tally by label,
// keepTwoLooks), its readings are no voice of a rock (add), and it gives
// nothing - with its votes left out the tallies stand at the figures of the
// looks before, of this rock or of the rock before. Hyun round 5: so on
// every ship - leaving their votes out changed a tally on 40 of the 51 bench
// sets of other ships, and the gate of all 51 lost no rock and no list and
// gave no wrong figure (hyun_1208_live NOTES, round 5).
bool FiveSteadier::gameZerosLook() const {
    if (!panelHyun() && !zerosOnEveryShip()) return false;
    if (last_.mass.labelMean >= 0) {
        std::string t = last_.mass.labelText;
        for (char& c : t) {
            if (c == 'o' || c == 'O' || c == '@') c = '0';
            else if (c == 'l' || c == 'I' || c == '|') c = '1';
            else if (c == 'B') c = '8';
        }
        static const std::regex zeros("(?:^|[^0-9.,])0[.,]00 *$");
        if (std::regex_search(t, zeros)) return true;
    }
    std::string value, modifier;
    float scu = 0;
    return last_.volume.labelMean >= 0 &&
           rowFigure(last_.volume.labelText, FiveRow::VOLUME, value, modifier, nullptr, true) &&
           fiveVolume(value, scu) && scu == 0;
}

bool FiveSteadier::heldOnGameZeros() {
    if (!gameZerosLook()) return false;
    heldForVoice_ = false;
    held_ = "the game's zeros, no rock's figures";
    return true;
}

bool FiveSteadier::twoLooksRuleOut(float mass, float scu) const {
    return labelled_ == "two looks" && scu > 0 && !twoLooks_.fit.empty() && fiveMassFits(mass, scu, twoLooks_.fit) == 0;
}

void FiveSteadier::keepTwoLooks(const FiveLook& look, bool given, const RockStats& rock) {
    static const double fade = steadyEnv("SCMINER_FIVE_FADE", 0.75);
    // (a look seen by colour only below the sure bar votes in no tally and is
    // no look of the two: see addLook)
    const bool weakLook = last_.colourBelowBar;
    const bool zerosLook = gameZerosLook();
    const FiveFigure* rows[4] = {&last_.mass, &last_.res, &last_.inst, &last_.volume};
    const FiveRow kinds[4] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST, FiveRow::VOLUME};
    for (int k = 0; k < 4 && !weakLook && !zerosLook; k++) {
        const FiveFigure& row = *rows[k];
        std::string value, modifier;
        if (row.labelMean < 0) continue;
        if (!rowFigure(row.labelText, kinds[k], value, modifier, nullptr, true)) continue;
        if (value.empty()) continue;
        auto& votes = twoLooks_.votes[k];
        for (auto& v : votes) v.second *= fade;
        auto it = std::find_if(votes.begin(), votes.end(), [&](const auto& v) { return v.first == value; });
        if (it == votes.end()) votes.emplace_back(value, 1.0);
        else it->second += 1.0;
    }
    // (a look the sums left out before any look counted starts the looks over)
    if (looks_ == 0) twoLooks_.looks.clear();
    LabelLook now;
    if (!weakLook && labelLook(look, now)) twoLooks_.looks.push_back(now);
    std::vector<std::pair<float, std::string>> list = inertRest(last_.list);
    if (!list.empty()) twoLooks_.inertList = list;
    if (given) {
        TwoLooks::Given g;
        g.mass = std::round(rock.mass);
        g.resDelta = rock.resistanceDelta;
        g.instDelta = rock.instabilityDelta;
        g.res = rock.resistance;
        g.inst = rock.instability;
        auto it = std::find_if(twoLooks_.given.begin(), twoLooks_.given.end(), [&](const TwoLooks::Given& o) {
            return std::fabs(o.mass - g.mass) < 0.5f && std::fabs(o.resDelta - g.resDelta) < 0.5f &&
                   std::fabs(o.instDelta - g.instDelta) < 0.5f;
        });
        if (it == twoLooks_.given.end()) twoLooks_.given.push_back(g);
        else *it = g;
    }
}

int FiveSteadier::wordsOf(int row, std::string& lineModifier) const {
    lineModifier.clear();
    const int glyphs = row == 0 ? resWords_ : instWords_;
    if (glyphs >= 0 && glyphs <= 1) return glyphs;
    // the second reader's votes, as its texts of a figure are taken
    // (judge): on two looks or more, three times the rest, and a modifier
    // only off a line sure of itself
    static const int least = (int)steadyEnv("SCMINER_FIVE_STEADY_LOOKS", 2);
    static const double lineSure = steadyEnv("SCMINER_FIVE_LINE_SURE", 0.90);
    static const double lineOver = steadyEnv("SCMINER_FIVE_LINE_OVER", 3.0);
    const std::vector<LineText>& votes = words_[row];
    if (votes.empty()) return -1;
    const LineText* best = &votes[0];
    double all = 0;
    for (const LineText& v : votes) {
        all += v.weight;
        if (v.weight > best->weight) best = &v;
    }
    const double rest = all - best->weight;
    if (best->looks < least || (rest > 0 && best->weight < lineOver * rest)) return -1;
    if (!best->text.empty() && best->certainty / best->looks < lineSure) return -1;
    lineModifier = best->text;
    return best->text.empty() ? 0 : 1;
}

bool FiveSteadier::open(const Place& p, char glyph, double weight) const {
    // In the Gatac Hyun's lettering the sums close no numeral: its split of
    // colour has the glyphs sure of a wrong one in its place, 0 for 9 and 5
    // for 6 (setPanelHyun), and the line reads the figure. So too while the
    // glyphs are in doubt (doubted_, see addLook)
    if (panelHyun() || doubted_) return true;
    static const double margin = steadyEnv("SCMINER_FIVE_STEADY_MARGIN", 0.3);
    const size_t n = p.glyphs.size();
    if (n == 0 || p.sums.size() != n || p.apart.size() != n * n) return false;
    size_t b = 0;
    for (size_t i = 1; i < n; i++) {
        if (p.sums[i] > p.sums[b]) b = i;
    }
    if (p.glyphs[b] == glyph) return true;
    const size_t d = p.glyphs.find(glyph);
    if (d == std::string::npos) return false;
    if (p.apart[b * n + d] > 1e-6 * weight && (p.sums[b] - p.sums[d]) / p.apart[b * n + d] < margin) return true;
    // a zero or an eight whose counters do not say which
    const char c = p.glyphs[b];
    if ((c == '0' || c == '8') && (glyph == '0' || glyph == '8') && p.countersWeight > 0) {
        const double counters = p.counters / p.countersWeight;
        const double zero = toneMapped_ ? ZERO_COUNTERS_TONE_MAPPED : ZERO_COUNTERS;
        if ((c == '0' ? counters - zero : EIGHT_COUNTERS - counters) < 0) return true;
    }
    return false;
}

void FiveSteadier::judge(Figure& f) const {
    // The bars a single look must pass, on the sums: each place's likeliest
    // glyph matching at 0.80 or better on average, 0.3 of the way from
    // halfway to every other glyph allowed there, a zero's or an eight's
    // counters on their side of the limits - and two looks at the least.
    static const double score = steadyEnv("SCMINER_FIVE_STEADY_SCORE", 0.80);
    static const double margin = steadyEnv("SCMINER_FIVE_STEADY_MARGIN", 0.3);
    static const int least = (int)steadyEnv("SCMINER_FIVE_STEADY_LOOKS", 2);
    f.text.clear();
    f.settled = false;
    f.byLine = false;
    if (f.looks == 0 || f.weight <= 0) return;
    double worst = 1, nearest = 0.5, zeroEight = 9;
    for (const Place& p : f.places) {
        const size_t n = p.glyphs.size();
        if (n == 0 || p.sums.size() != n || p.apart.size() != n * n) return;
        size_t b = 0;
        for (size_t i = 1; i < n; i++) {
            if (p.sums[i] > p.sums[b]) b = i;
        }
        worst = (std::min)(worst, p.sums[b] / f.weight);
        for (size_t d = 0; d < n; d++) {
            if (d == b || p.apart[b * n + d] <= 1e-6 * f.weight) continue;
            nearest = (std::min)(nearest, (p.sums[b] - p.sums[d]) / p.apart[b * n + d]);
        }
        const char c = p.glyphs[b];
        if ((c == '0' || c == '8') && p.countersWeight > 0) {
            const double counters = p.counters / p.countersWeight;
            const double zero = toneMapped_ ? ZERO_COUNTERS_TONE_MAPPED : ZERO_COUNTERS;
            zeroEight = (std::min)(zeroEight, c == '0' ? counters - zero : EIGHT_COUNTERS - counters);
        }
        f.text += c;
    }
    f.settled = f.looks >= least && worst >= score && nearest >= margin && zeroEight >= 0;
    f.byLine = false;
    // The second reader's text, where the sums do not settle the figure
    // and their least sure place still matches at the bar: the text it read
    // on two looks or more and three times as often (faded) as any other
    // text of the figure, and either the sums' own reading or, where the
    // line is sure of itself (0.90 on average), one the sums' margin leaves
    // open at every place. On the 17 November pictures and recording and
    // the 15 November bank this settled 43 of 128 rocks and none wrong,
    // the glyphs' sums alone none (NOTES_five_glyph).
    static const double lineSure = steadyEnv("SCMINER_FIVE_LINE_SURE", 0.90);
    static const double lineOver = steadyEnv("SCMINER_FIVE_LINE_OVER", 3.0);
    // A modifier whose sums' least sure place matches under the bar, from
    // 0.70: where the line reads the sums' own text, sure of itself. On the
    // app's HDR pictures the modifiers' glyphs match at 0.68 to 0.79 where
    // the line reads them the same on two to five looks at 0.95 to 0.99;
    // this settled 2 more rocks of the hold-out and 2 of the afternoon's,
    // 1 of the snapshots', none wrong (NOTES_five_glyph, round 2).
    static const double modifierBar = steadyEnv("SCMINER_FIVE_MODIFIER_LEAST", 0.70);
    const bool modifier = &f == &figures_[RES_DELTA] || &f == &figures_[INST_DELTA];
    if (f.settled || f.lines.empty()) return;
    // A figure with one look in its sums: the line's text of that look,
    // where the line is sure of itself (0.98) and reads the glyphs' own
    // text or one their margin leaves open at every place, their least sure
    // place at the bar. Most sightings on the app's pictures are one or two
    // looks long; this settled 26 more rocks of 146 on the seven sets, 17 of
    // them on the afternoon's hold-out, none wrong; at 0.95 one wrong, an
    // instability whose first numeral a rock in front hid from both readers
    // (NOTES_five_glyph, round 4).
    static const double firstSure = steadyEnv("SCMINER_FIVE_FIRST_SURE", 0.98);
    if (f.looks < least) {
        if (f.looks != 1 || worst < score || f.lines.size() != 1 || f.lines[0].looks != 1) return;
        const LineText& once = f.lines[0];
        if (once.certainty < firstSure) return;
        if (once.text != f.text) {
            if (once.text.size() != f.places.size()) return;
            for (size_t i = 0; i < f.places.size(); i++) {
                if (!open(f.places[i], once.text[i], f.weight)) return;
            }
        }
        f.text = once.text;
        f.settled = true;
        f.byLine = true;
        return;
    }
    if (worst < score && !(modifier && worst >= modifierBar)) return;
    const LineText* best = &f.lines[0];
    double all = 0;
    for (const LineText& l : f.lines) {
        all += l.weight;
        if (l.weight > best->weight) best = &l;
    }
    const double rest = all - best->weight;
    if (best->looks < least || (rest > 0 && best->weight < lineOver * rest)) return;
    if (worst < score) {
        if (best->text != f.text || best->certainty / best->looks < lineSure) return;
    } else if (best->text != f.text) {
        if (best->text.size() != f.places.size() || best->certainty / best->looks < lineSure) return;
        for (size_t i = 0; i < f.places.size(); i++) {
            if (!open(f.places[i], best->text[i], f.weight)) return;
        }
    }
    f.text = best->text;
    f.settled = true;
    f.byLine = true;
}

// One look, and its rock given only on independent evidence (twoVoices).
// Round 9 found the panel at every size, but under softer lettering (a
// 1080-line screen resampled, strokes a pixel bolder, the panel 5 % smaller,
// another hue, a JPEG re-encode) the line reader read round numerals wrong
// (8 as 0, 6 as the B it makes an 8, 9 as 0) on every cut of a row alike -
// the cuts are crops of the same pixels read by one reader - and the rules
// that settle on one look took two such cuts as two voices: 39 sightings
// given wrong over the variants. So the rock is given only where
//  - the resistance and the instability each have two voices: this look's
//    line reading (every cut of its row together one), this look's glyphs
//    reading it whole (another reader), each earlier look of the rock that
//    read it - or the glyph sums settled on it over two looks or more; the
//    mass has its composition beside it (massFits);
//  - no line reading of the rock, on this look or an earlier one, has the
//    figure one numeral off at its length: the round numerals are in doubt
//    for this rock then;
//  - this look's glyphs, where they read the figure whole at its length, are
//    sure of no other numeral in it (0.80, 0.3 of the way from halfway);
//  - a reading with a B in its figure (the line reader's 6 or 8) counts for
//    neither (NOTES_five_glyph, round 10).
bool FiveSteadier::add(const FiveLook& look, RockStats& rock) {
    // A look found by the learned finder and weak (FiveLook::byModel) is read
    // only where it may be the second voice the rock waits for: right after
    // a clean look whose rock was held for want of one (twoVoices), the rock
    // not given yet and its mass, resistance and instability each read on a
    // clean look of it before (byColourAgrees asks it of the values).
    // Elsewhere it is no look, as before the finder - nothing read, nothing
    // counted: on the dense frames of 222229, 224632 and 232327 such looks
    // read four to eleven rows each before a rock's first clean look, after
    // it was given and between clean looks that could not give it, and the
    // time those rows take had five rocks later (panel model round 2)
    const bool waits = heldForVoice_;
    heldForVoice_ = false;
    Waiting waited;
    std::swap(waited, waiting_);
    auto heardClean = [&](int k) {
        return std::any_of(heard_.begin(), heard_.end(), [&](const Heard& h) { return !h.byColour && h.figure == k; });
    };
    if (look.seen && look.byModel && look.colourBelowBar &&
        (!waits || given_ || !heardClean(0) || !heardClean(1) || !heardClean(2))) {
        RockStats none;
        addLook(FiveLook(), none);
        return false;
    }
    RockStats r;
    // A look seen only because a look before read its mass at the panel's
    // right edge (FiveLook::edgeAgreed, reader round 18) is kept unread, the
    // steadier otherwise as after a look without the panel: one of its rows is
    // read only where a clean look of the rock has one voice for its
    // resistance or instability (keptVoice, below). Read at once as a look by
    // colour under the sure bar, such looks cost five lines each, and on the
    // dense frames of the MOLE session of 1 December 2026 (232327) the 1051 kg
    // rock's second sighting came 0.18 s later
    if (look.seen && look.edgeAgreed) {
        addLook(FiveLook(), r);
        held_ = "a look seen by a look before's mass only, kept";
        if (byLabel_ && twoVoices_) {
            kept_.push_back(look);
            if (kept_.size() > 3) kept_.erase(kept_.begin());
        }
        return false;
    }
    const bool given = addLook(look, r);
    if (!look.seen) return false;
    // the look's rock by two cuts of each row, for byGameData - on a look
    // found by colour under the sure bar the cuts read here where not yet
    static const bool dataOn = steadyEnv("SCMINER_FIVE_DATA_VOUCH", 1) > 0;
    const bool dataRead = dataOn && byLabel_ && dataLook(look.colourBelowBar && twoVoices_ && !given);
    std::vector<Heard> now;
    hear(now);
    for (Heard& h : now) h.byColour = look.byColourOnly;
    if (restartByLabel_) apartFromLabel(now);
    bool ok = given;
    if (ok && twoVoices_) {
        std::string why;
        std::vector<Heard> before = agreeing(heard_, now, r);
        ok = byColourAgrees(r, why) && evidence(r, before, agreeing(now, now, r), why);
        // ...one voice for the resistance or the instability: a look kept
        // unread that reads it lends the second (keptVoice; light round 18,
        // 232327's 1051 kg rock: its instability 70.47 by line only, read so
        // by a look kept three looks before)
        for (int tries = 0; tries < 2 && !ok && !kept_.empty(); tries++) {
            const int k = why == "one voice for the resistance" ? 1 : why == "one voice for the instability" ? 2 : 0;
            if (k == 0 || !keptVoice(r, k, before)) break;
            why.clear();
            ok = evidence(r, before, agreeing(now, now, r), why);
        }
        if (!ok) held_ = why;
    }
    if (!ok && dataRead && look.colourBelowBar && twoVoices_) ok = byGameData(look, now, r);
    if (!ok && twoVoices_ && voiceOfNextLook(look, waited, now, r)) ok = true;
    if (!ok && !given && dataOn && byLabel_ && twoVoices_ && byWeakLookBefore(look, now, r)) ok = true;
    heldForVoice_ = given && !ok && !look.byColourOnly;
    // ...and never the game's zeros beside a mass of looks before (zerosBesideKeptMass)
    if (ok && zerosBesideKeptMass(r)) ok = false;
    // ...nor on the game's zeros in the Gatac Hyun's lettering, whose readings
    // are no voice of a rock either (heldOnGameZeros)
    if (heldOnGameZeros()) {
        ok = false;
        now.clear();
    }
    if (heldForVoice_) keepWaiting(r, now);
    for (Heard& h : now) {
        h.look = heardLooks_;
        heard_.push_back(h);
    }
    heardLooks_++;
    if (byLabel_) keepDataLook(look, dataRead, ok);
    if (byLabel_) keepTwoLooks(look, ok, r);
    if (ok) {
        rock = r;
        given_ = true;
        kept_.clear();
        lastGiven_[0] = r.mass;
        lastGiven_[1] = r.resistance;
        lastGiven_[2] = r.instability;
    }
    return ok;
}

// Reader round 18: the second voice a look kept unread (add) lends the
// resistance or the instability of the rock: a kept look of the rock's mass
// whose row - its own row by line, its row by label (read now, noted with
// the look's rows) - reads the figure, every reading of that row the same;
// the newest kept look first. A kept look never holds a rock.
bool FiveSteadier::keptVoice(const RockStats& rock, int k, std::vector<Heard>& into) {
    if (k < 1 || k > 2) return false;
    const float value = k == 1 ? rock.resistance : rock.instability;
    char mass[32];
    std::snprintf(mass, sizeof(mass), "%.0f", (double)rock.mass);
    const FiveRow kind = k == 1 ? FiveRow::RES : FiveRow::INST;
    for (size_t i = kept_.size(); i-- > 0;) {
        FiveLook& look = kept_[i];
        if (look.edgeMass != mass) continue;
        FiveFigure& row = k == 1 ? look.res : look.inst;
        if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
            const TextLineReader::Line read = lines_->read(row.labelRow);
            row.labelText = read.text;
            row.labelMean = (float)read.mean;
            row.labelLeast = (float)read.least;
            size_t cut = (std::min)(row.labelText.size(), (size_t)24);
            while (cut > 0 && cut < row.labelText.size() && (static_cast<unsigned char>(row.labelText[cut]) & 0xC0) == 0x80) cut--;
            lastRows_ += std::string(k == 1 ? " kr'" : " ki'") + row.labelText.substr(0, cut) + "'";
        }
        bool match = false, other = false;
        for (int s = 0; s < 2; s++) {
            const std::string& t = s == 0 ? row.lineText : row.labelText;
            if ((s == 0 ? row.lineMean : row.labelMean) < 0) continue;
            std::string v, modifier;
            if (!lineFigure(t, kind, v, modifier, nullptr) || v.empty()) continue;
            if (t.find('B') != std::string::npos) {
                other = true;   // (a B: the line reader's 6 or 8, no voice)
                continue;
            }
            (std::fabs((float)std::atof(v.c_str()) - value) < 0.001f ? match : other) = true;
        }
        if (match && !other) {
            Heard h;
            h.look = -2 - (int)i;
            h.figure = k;
            h.value = value;
            into.push_back(h);
            return true;
        }
    }
    return false;
}

// Reader round 20 (class V: the short windows, 1 to 5 s). A clean look's
// rock held for want of a second voice for its resistance or instability -
// the line alone read it, its cuts one picture - waits for the next look,
// and on a short window that look is the last: on the MOLE session of
// 1 December 2026 (232327, 23_1176, its values on the panel for 1.0 s) the
// next look read the instability by label as the held look had it, another
// picture, but its glyphs read the figure unclearly ('1442.50' for 42.50) and
// the look was left out - a voice no rock heard. So the next look lends the
// held rock that voice where it gives no rock itself: a clean look, the
// panel not too small, its line reading the held rock's mass and the waiting
// figure, and no line reading of the mass, the resistance or the instability
// otherwise, nor another modifier in front of them. The held rock is then
// weighed by the evidence as on a look that gave it (two voices each, a line
// reading one numeral off on any look, this look's glyphs sure of another
// numeral), the holding look's readings heard where the sums started again
// between. SCMINER_FIVE_NEXT_VOICE=0 (dev) turns it off.
void FiveSteadier::keepWaiting(const RockStats& rock, const std::vector<Heard>& now) {
    const int k = held_ == "one voice for the resistance" ? 1 : held_ == "one voice for the instability" ? 2 : 0;
    if (k == 0) return;
    waiting_ = Waiting();
    waiting_.figure = k;
    waiting_.mass = rock.mass;
    waiting_.res = rock.resistance;
    waiting_.inst = rock.instability;
    waiting_.scu = rock.scu;
    waiting_.resDelta = rock.resistanceDelta;
    waiting_.instDelta = rock.instabilityDelta;
    waiting_.restarts = restarts_;
    waiting_.readings = now;
    for (Heard& h : waiting_.readings) h.look = heardLooks_;
}

bool FiveSteadier::voiceOfNextLook(const FiveLook& look, const Waiting& waited, const std::vector<Heard>& now,
                                   RockStats& rock) {
    // (not in the Gatac Hyun's lettering: its readers' rules are its own)
    static const bool on = steadyEnv("SCMINER_FIVE_NEXT_VOICE", 1) > 0;
    if (!on || panelHyun() || waited.figure < 1 || waited.figure > 2 || !look.seen || look.byColourOnly ||
        look.colourBelowBar)
        return false;
    static const double smallest = steadyEnv("SCMINER_FIVE_SMALLEST", 0.74);
    if (look.scale > 0 && look.scale < smallest) return false;
    RockStats held;
    held.deltasRead = true;
    held.mass = waited.mass;
    held.resistance = waited.res;
    held.instability = waited.inst;
    held.scu = waited.scu;
    held.resistanceDelta = waited.resDelta;
    held.instabilityDelta = waited.instDelta;
    held.resistanceAdjusted = held.resistanceDelta != 0;
    // ...never the rock given last at that mass with another resistance or
    // instability (light round 12's guard, kept over the sums' restarts): on
    // the dense frames of 1 December 2026 (105752) a 283 kg rock showed its
    // values without the laser's modifiers for two looks between its given
    // ones (29% / 78.81 for +25% 36% / -34% 51.23) - a flip
    if (lastGiven_[0] > 0 && std::fabs(lastGiven_[0] - held.mass) < 0.5f &&
        (std::fabs(lastGiven_[1] - held.resistance) >= 0.5f || std::fabs(lastGiven_[2] - held.instability) >= 0.005f))
        return false;
    const float value[3] = {held.mass, held.resistance, held.instability};
    const float delta[3] = {0.0f, held.resistanceDelta, held.instabilityDelta};
    bool mass = false, figure = false;
    for (const Heard& h : now) {
        if (h.glyph || h.figure < 0 || h.figure > 2) continue;
        if (std::fabs(h.value - value[h.figure]) >= 0.001f) return false;
        if (h.modified && std::fabs(h.modifier - delta[h.figure]) > 0.5f) return false;
        mass = mass || h.figure == 0;
        figure = figure || h.figure == waited.figure;
    }
    if (!mass || !figure) return false;
    std::vector<Heard> before = heard_;
    if (restarts_ != waited.restarts) before.insert(before.end(), waited.readings.begin(), waited.readings.end());
    std::string why;
    if (!evidence(held, agreeing(before, now, held), agreeing(now, now, held), why)) return false;
    rock = held;
    held_.clear();
    labelled_ = "the held rock's next look";
    return true;
}

void FiveSteadier::hear(std::vector<Heard>& into) const {
    const FiveFigure* figs[3] = {&last_.mass, &last_.res, &last_.inst};
    const FiveRow kinds[3] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST};
    for (int k = 0; k < 3; k++) {
        const FiveFigure& f = *figs[k];
        // every cut of the row this look carries read: its own row, its row
        // by label, the tighter cut, the two stretched cuts
        std::vector<const std::string*> texts;
        if (f.lineMean >= 0) texts.push_back(&f.lineText);
        if (f.labelMean >= 0) texts.push_back(&f.labelText);
        if ((size_t)k < last_.tight.size() && last_.tight[(size_t)k].mean >= 0) texts.push_back(&last_.tight[(size_t)k].text);
        for (size_t v = 0; v < 2; v++) {
            const size_t at = (size_t)k * 2 + v;
            if (at < last_.third.size() && last_.third[at].mean >= 0) texts.push_back(&last_.third[at].text);
        }
        std::vector<float> values, modifiers;
        std::vector<char> modified;
        for (const std::string* t : texts) {
            std::string value, modifier;
            if (!rowFigure(*t, kinds[k], value, modifier, nullptr, false)) continue;
            float d = 0;
            const bool withModifier = !modifier.empty() && fiveDelta(modifier, d);
            // a B read as a 6 must give the same figure as read as an 8
            if (t->find('B') != std::string::npos) {
                std::string six = *t, other;
                std::replace(six.begin(), six.end(), 'B', '6');
                if (!rowFigure(six, kinds[k], other, modifier, nullptr, false) || other != value) continue;
            }
            values.push_back((float)std::atof(value.c_str()));
            modified.push_back(withModifier ? 1 : 0);
            modifiers.push_back(d);
        }
        // ...in the Gatac Hyun's lettering only where they agree: on the
        // recording of 22 November 2026 two cuts of its resistance's row read
        // "+25% 1%" as 51% on looks whose own row read 1% (setPanelHyun)
        const bool split = panelHyun() && std::any_of(values.begin(), values.end(), [&](float v) {
                               return std::fabs(v - values[0]) >= 0.001f;
                           });
        for (size_t i = 0; i < values.size() && !split; i++) {
            Heard h{0, k, values[i], false};
            h.modified = modified[i] != 0;
            h.modifier = modifiers[i];
            into.push_back(h);
        }
        // the glyphs' text, where they read the figure whole - not on a
        // look kept by label only (addLook): the glyphs misread there
        if (!labelOnly_ && f.seen && f.whole && !f.text.empty()) {
            std::string digits;
            for (char c : f.text) {
                if (c != '%') digits += c;
            }
            static const std::regex number("^[0-9]+(\\.[0-9]+)?$");
            if (std::regex_match(digits, number)) into.push_back(Heard{0, k, (float)std::atof(digits.c_str()), true});
        }
    }
}

// The look that started the sums again by label (massByLabelAnother, values
// round 19b): its line cuts that read a figure other than its row by label -
// the row sure of itself, a figure, and its own row the same where read -
// stay out of its readings, and so out of the new sums' evidence, where no
// other cut of the look reads that value too. On the PTU recording of 23
// November 2026 (201553) the 535 kg rock's first look read its resistance
// '6%' on one stretched cut, its row by label and the tighter cut 0 %: that
// one cut held the rock on four looks ("the line read the resistance 6% too"):
// seven looks later than without the new start by label, where glyph
// restarts had emptied the sums by chance. A value two cuts read stays: on 2
// December (145519) the row by label lost 1159 kg's first numeral ('159',
// the mass that started the sums again), and the tighter and the stretched
// cut read 1159
void FiveSteadier::apartFromLabel(std::vector<Heard>& now) const {
    static const double labelSure = steadyEnv("SCMINER_FIVE_LABEL_SURE", 0.85);
    const FiveFigure* figs[3] = {&last_.mass, &last_.res, &last_.inst};
    const FiveRow kinds[3] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST};
    auto same = [](float a, float b) { return std::fabs(a - b) < 0.001f; };
    std::vector<char> out(now.size(), 0);
    for (int k = 0; k < 3; k++) {
        const FiveFigure& f = *figs[k];
        std::string value, modifier;
        if (f.labelMean < labelSure || f.labelText.find('B') != std::string::npos ||
            !rowFigure(f.labelText, kinds[k], value, modifier, nullptr, false) || value.empty())
            continue;
        const float label = (float)std::atof(value.c_str());
        if (f.lineMean >= 0 && rowFigure(f.lineText, kinds[k], value, modifier, nullptr, false) &&
            !same((float)std::atof(value.c_str()), label))
            continue;
        for (size_t i = 0; i < now.size(); i++) {
            const Heard& h = now[i];
            if (h.glyph || h.figure != k || same(h.value, label)) continue;
            const auto cuts = std::count_if(now.begin(), now.end(), [&](const Heard& o) {
                return !o.glyph && o.figure == k && same(o.value, h.value);
            });
            if (cuts == 1) out[i] = 1;
        }
    }
    std::vector<Heard> kept;
    for (size_t i = 0; i < now.size(); i++) {
        if (!out[i]) kept.push_back(now[i]);
    }
    now.swap(kept);
}

// Reader round 10: the label column found by the labels' own colour (round
// 9) shows the panel on looks the ink did not - a panel covered by sunlit
// leaves of the labels' colour (bank 1151, 15 November 2026: the mass read
// 1451), or the game's zeros before the values (145519 23_707, 2 December
// 2026: 0% read before 1%) - and their readings, one numeral off, held the
// right value on the clean looks after. A look seen by colour only
// (FiveLook::byColourOnly) may agree with clean looks, never hold or give a
// value alone: its reading of a figure stays for the evidence only where it
// is the rock's value and a clean look read that value too.
std::vector<FiveSteadier::Heard> FiveSteadier::agreeing(const std::vector<Heard>& readings,
                                                        const std::vector<Heard>& now, const RockStats& rock) const {
    const float value[3] = {rock.mass, rock.resistance, rock.instability};
    auto same = [](float a, float b) { return std::fabs(a - b) < 0.001f; };
    std::vector<Heard> kept;
    for (const Heard& h : readings) {
        if (h.byColour) {
            if (h.figure < 0 || h.figure > 2 || !same(h.value, value[h.figure])) continue;
            auto clean = [&](const Heard& o) { return !o.byColour && o.figure == h.figure && same(o.value, h.value); };
            if (std::none_of(heard_.begin(), heard_.end(), clean) && std::none_of(now.begin(), now.end(), clean))
                continue;
        }
        kept.push_back(h);
    }
    return kept;
}

// ...and gives a rock only where a clean look of it read each figure before
// (on the bench the rock of such looks waits for the next clean look)
bool FiveSteadier::byColourAgrees(const RockStats& rock, std::string& why) const {
    if (!last_.byColourOnly) return true;
    // ...and one under the sure bar never gives the rock given last with other
    // values (reader round 12: on the dense frames of 224632 such looks gave
    // the Golem's 07_1200 with its laser's modifiers after its values without
    // them - a flip)
    auto other = [](float a, float b) { return std::fabs(a - b) >= 0.001f; };
    if (last_.colourBelowBar && lastGiven_[0] > 0 && !other(lastGiven_[0], rock.mass) &&
        (other(lastGiven_[1], rock.resistance) || other(lastGiven_[2], rock.instability))) {
        why = "a look by colour below the bar, the rock given last read otherwise";
        return false;
    }
    static const char* names[3] = {"mass", "resistance", "instability"};
    const float value[3] = {rock.mass, rock.resistance, rock.instability};
    for (int k = 0; k < 3; k++) {
        const bool read = std::any_of(heard_.begin(), heard_.end(), [&](const Heard& h) {
            return !h.byColour && h.figure == k && std::fabs(h.value - value[k]) < 0.001f;
        });
        if (!read) {
            why = std::string("a look by colour only, the ") + names[k] + " read on no clean look";
            return false;
        }
    }
    return true;
}

// Reader round 13 of light-1201 (experiment g): a look found by the labels'
// colour under the sure bar (FiveLook::colourBelowBar) gives no rock where no
// clean look read each figure (byColourAgrees) - on bright ground, where the
// ink finds no column, often no clean look of the rock at all (his session of
// 2 December 2026, 145519: 11_450, 20_1656; the Golem's 14_574 on 1 December).
// Such a look gives the rock alone where the game's data vouch for it:
//  - each of the mass, the resistance and the instability read alike by two
//    cuts of its row or more (its row by label, the tighter cut, the stretched
//    ones; read here where not yet), no cut reading another figure, no B that
//    reads another figure as a 6 than as an 8, and the modifier in front of
//    the resistance and the instability as the cuts that cover it read it -
//    none on each, or one signed modifier, a cut that read its numerals without
//    the sign taking the sign another cut read ('35%0.95' beside '-35%0.95');
//  - an earlier look, at most six looks before, read the same rock so - another
//    picture -, a look found so or a clean one, no clean look given between;
//  - the volume by label read, and the mass the volume times the composition's
//    shares and densities as read by line (fiveMassFits: 0.3 per cent, 3 with
//    an ore whose density the sources disagree on) - the list kept, this look's
//    lines, or the inert rest to 100 where the Golem's LOCK row runs through
//    the last line -, not the inert rest alone, not the scan's stand-in, the
//    panel not too small;
//  - and as add() holds any rock: no line reading one numeral off since the
//    sums started, no glyph of this look sure of another numeral (evidence,
//    every look's readings heard), not the rock given last at that mass with
//    another resistance or instability (byColourAgrees' guard).
// Replica over 22e8303's benches (ptu1201_light round13\rep13g.py): see
// NOTES.md, round 13.
namespace {
// the numerals of a signed modifier, "35%" of "-35%"
std::string numeralsOf(const std::string& modifier) {
    return modifier.size() > 1 && (modifier[0] == '+' || modifier[0] == '-') ? modifier.substr(1) : modifier;
}
}  // namespace

bool FiveSteadier::cutsAgree(int k, bool readMore, std::string& value, std::string& modifier) {
    static const char* labelTags[3] = {"bm", "br", "bi"};
    static const char* tightTags[3] = {"tm", "tr", "ti"};
    static const char* thirdTags[3] = {"fm", "fr", "fi"};
    FiveFigure& row = k == MASS ? last_.mass : k == RES ? last_.res : last_.inst;
    const FiveRow kind = k == MASS ? FiveRow::MASS : k == RES ? FiveRow::RES : FiveRow::INST;
    auto note = [&](const char* tag, const std::string& text) {
        size_t cut = (std::min)(text.size(), (size_t)24);
        while (cut > 0 && cut < text.size() && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) cut--;
        lastRows_ += std::string(" ") + tag + "'" + text.substr(0, cut) + "'";
    };
    const bool canRead = readMore && lines_ && lines_->ready();
    if (canRead && row.labelMean < 0 && !row.labelRow.empty()) {
        const TextLineReader::Line read = lines_->read(row.labelRow);
        row.labelText = read.text;
        row.labelMean = (float)read.mean;
        row.labelLeast = (float)read.least;
        note(labelTags[k], row.labelText);
    }
    FiveLook::Tight* tight = (size_t)k < last_.tight.size() ? &last_.tight[(size_t)k] : nullptr;
    if (canRead && tight && tight->mean < 0 && !tight->row.empty()) {
        const TextLineReader::Line read = lines_->read(tight->row);
        tight->text = read.text;
        tight->mean = (float)read.mean;
        note(tightTags[k], tight->text);
    }
    // ...the stretched cut where no tighter one could be cut
    FiveLook::Tight* third = (size_t)k * 2 + 1 < last_.third.size() ? &last_.third[(size_t)k * 2 + 1] : nullptr;
    if (canRead && (!tight || tight->row.empty()) && third && third->mean < 0 && !third->row.empty()) {
        const TextLineReader::Line read = lines_->read(third->row);
        third->text = read.text;
        third->mean = (float)read.mean;
        note(thirdTags[k], third->text);
    }
    // every cut read, and whether it covers the modifier (the own row starts
    // where the glyphs found the figure, the stretched cuts right of it)
    std::vector<std::pair<const std::string*, bool>> texts;
    if (row.lineMean >= 0) texts.emplace_back(&row.lineText, false);
    if (row.labelMean >= 0) texts.emplace_back(&row.labelText, true);
    if (tight && tight->mean >= 0) texts.emplace_back(&tight->text, true);
    for (size_t v = 0; v < 2; v++) {
        const size_t at = (size_t)k * 2 + v;
        if (at < last_.third.size() && last_.third[at].mean >= 0) texts.emplace_back(&last_.third[at].text, false);
    }
    value.clear();
    modifier.clear();
    int read = 0;
    bool none = false;
    std::string signedOne, unsignedOne;
    for (const auto& [text, covers] : texts) {
        std::string v, mod, before;
        if (!lineFigure(*text, kind, v, mod, &before)) continue;
        if (text->find('B') != std::string::npos) {
            std::string six = *text, other, sixMod;
            std::replace(six.begin(), six.end(), 'B', '6');
            if (!lineFigure(six, kind, other, sixMod, nullptr) || other != v) return false;
        }
        if (read > 0 && v != value) return false;
        value = v;
        read++;
        if (k == MASS || !covers) continue;
        float d = 0;
        if (!mod.empty()) {
            if (!fiveDelta(mod, d) || (!signedOne.empty() && mod != signedOne)) return false;
            signedOne = mod;
        } else if (const std::string u = unsignedModifier(*text, kind); !u.empty()) {
            if (!unsignedOne.empty() && u != unsignedOne) return false;
            unsignedOne = u;
        } else if (before.find_first_of("0123456789%+-") != std::string::npos) {
            return false;
        } else {
            none = true;
        }
    }
    if (read < 2) return false;
    if (k == MASS) return true;
    if (none) return signedOne.empty() && unsignedOne.empty();
    if (signedOne.empty()) {
        // every covering cut read the modifier's numerals without its sign:
        // kept so ("u35%"), byGameData takes the sign from another look of
        // the rock whose cuts read it (modifiersMeet)
        if (unsignedOne.empty()) return false;
        const std::string minus = k == INST ? minusOf(unsignedOne, last_) : std::string();
        const std::string plus = minus.empty() ? plusOf(unsignedOne, last_, k == RES) : std::string();
        modifier = !minus.empty() ? minus : !plus.empty() ? plus : "u" + unsignedOne;
        return true;
    }
    if (!unsignedOne.empty() && unsignedOne != numeralsOf(signedOne)) return false;
    modifier = signedOne;
    return true;
}

bool FiveSteadier::dataLook(bool readMore) {
    DataLook d;
    float x = 0;
    std::string none;
    if (!cutsAgree(MASS, readMore, d.mass, none) || !fiveWhole(d.mass, x) || x <= 0) return false;
    if (!cutsAgree(RES, readMore, d.res, d.resDelta) || !fivePercent(d.res, x)) return false;
    if (!cutsAgree(INST, readMore, d.inst, d.instDelta) || !fiveTwoPlaces(d.inst, x)) return false;
    d.look = twoLooks_.counted;
    d.weak = last_.colourBelowBar;
    dataNow_ = d;
    return true;
}

bool FiveSteadier::byGameData(const FiveLook& look, const std::vector<Heard>& now, RockStats& rock) {
    const DataLook& d = dataNow_;
    static const int within = (int)steadyEnv("SCMINER_FIVE_DATA_LOOKS", 6);
    // (the modifiers as the two looks read them together - a sign one look's
    // cuts left out taken from the other's, never two signs)
    std::string resDelta, instDelta;
    bool earlier = false;
    for (const DataLook& o : twoLooks_.data) {
        if (o.look >= d.look || d.look - o.look > within || o.mass != d.mass || o.res != d.res || o.inst != d.inst)
            continue;
        std::string rd, id;
        if (!modifiersMeet(o.resDelta, d.resDelta, rd) || !modifiersMeet(o.instDelta, d.instDelta, id)) continue;
        if (earlier && (rd != resDelta || id != instDelta)) return false;
        resDelta = rd;
        instDelta = id;
        earlier = true;
    }
    if (!earlier) return false;
    static const double smallest = steadyEnv("SCMINER_FIVE_SMALLEST", 0.74);
    if (look.scale > 0 && look.scale < smallest) return false;
    RockStats r;
    r.deltasRead = true;
    if (!fiveWhole(d.mass, r.mass) || !fivePercent(d.res, r.resistance) || !fiveTwoPlaces(d.inst, r.instability)) return false;
    if ((!resDelta.empty() && !fiveDelta(resDelta, r.resistanceDelta)) ||
        (!instDelta.empty() && !fiveDelta(instDelta, r.instabilityDelta)))
        return false;
    r.resistanceAdjusted = r.resistanceDelta != 0;
    // the volume by label, read here where not yet
    FiveFigure& volume = last_.volume;
    if (volume.labelMean < 0 && lines_ && lines_->ready() && !volume.labelRow.empty()) {
        const TextLineReader::Line read = lines_->read(volume.labelRow);
        volume.labelText = read.text;
        volume.labelMean = (float)read.mean;
        volume.labelLeast = (float)read.least;
        size_t cut = (std::min)(volume.labelText.size(), (size_t)24);
        while (cut > 0 && cut < volume.labelText.size() && (static_cast<unsigned char>(volume.labelText[cut]) & 0xC0) == 0x80) cut--;
        lastRows_ += " bv'" + volume.labelText.substr(0, cut) + "'";
    }
    std::string value;
    float scu = 0;
    if (volume.labelMean < 0 || !lineVolumeLoose(volume.labelText, value) || !fiveVolume(value, scu) || scu <= 0) return false;
    // not the scan's stand-in: the volume as the mass, 0 % and 0.00
    if (r.resistance < 0.5f && r.instability < 0.005f && r.resistanceDelta == 0 && r.instabilityDelta == 0) {
        for (const RockModel* model : {&ROCKS_USUAL, &ROCKS_V5}) {
            if (std::fabs(r.mass - scu * model->kgPerScuAtDensityOne) <= (std::max)(1.5f, 0.006f * r.mass)) return false;
        }
    }
    // the mass against the composition by line
    int fit = massFits(r.mass, scu);
    std::vector<std::pair<float, std::string>> list = list_;
    if (fit != 1) {
        list = inertRest(last_.list);
        if (list.empty()) list = twoLooks_.inertList;
        fit = list.empty() ? -1 : fiveMassFits(r.mass, scu, list);
    }
    if (fit != 1 || std::all_of(list.begin(), list.end(), [](const auto& l) { return l.second == "Inert"; })) {
        if (fit == 0) held_ = "game data, the mass against the composition";
        return false;
    }
    r.scu = scu;
    // ...and held as add() holds any rock, every look's readings heard
    std::string why;
    auto other = [](float a, float b) { return std::fabs(a - b) >= 0.001f; };
    if (lastGiven_[0] > 0 && !other(lastGiven_[0], r.mass) &&
        (other(lastGiven_[1], r.resistance) || other(lastGiven_[2], r.instability))) {
        held_ = "game data, the rock given last read otherwise";
        return false;
    }
    if (!evidence(r, heard_, now, why)) {
        held_ = "game data, " + why;
        return false;
    }
    held_.clear();
    labelled_ = "game data";
    rock = r;
    return true;
}

void FiveSteadier::keepDataLook(const FiveLook& look, bool read, bool given) {
    static const int within = (int)steadyEnv("SCMINER_FIVE_DATA_LOOKS", 6);
    std::vector<DataLook>& data = twoLooks_.data;
    // (a clean look given ends the run of the looks found by colour)
    if (given && !look.colourBelowBar) {
        data.erase(std::remove_if(data.begin(), data.end(), [](const DataLook& o) { return o.weak; }), data.end());
    }
    if (read) data.push_back(dataNow_);
    twoLooks_.counted++;
    data.erase(std::remove_if(data.begin(), data.end(), [&](const DataLook& o) { return twoLooks_.counted - o.look > within; }),
               data.end());
}

// Reader round 21 (class V, the short windows): a look found by colour under
// the sure bar whose rock the game's data vouch for (each figure alike on two
// cuts of its row, cutsAgree) gives nothing without an earlier look of the
// rock - another picture (byGameData). On his session of 2 December 2026
// (145519, 21_688, its values on the panel for 3.5 s before sunlit orange
// gravel) such a look read 688 / +24% 1% / -35% 0.90 on two cuts each, the
// next look was no look, and the one after it, a clean look, read 688, 1 %
// and 0.90 by line but gave no rock itself (its tighter cut read the
// resistance '+2461%', its row by label the instability without its sign):
// the rock was never shown. The other picture may come after the look: a
// clean look that gives no rock itself gives the rock of such a look before
// it - at most as many looks back as byGameData looks (SCMINER_FIVE_DATA_LOOKS),
// no clean look given since (keepDataLook), nothing given since the sums
// started, one such rock only - where this look's line readings read its
// mass, resistance and instability, each at least once and none of the three
// otherwise (a reading that is no figure of its row - a resistance above
// 100 % - reads none), no modifier other than the rock's; and as byGameData
// holds the rock: a signed modifier or none on each row, the panel not too
// small, not the rock given last at that mass with other figures, the volume
// by label and the mass the volume times the composition, not the scan's
// stand-in, and the evidence as for any clean look's rock (two voices each,
// the look before one of them; no line reading one numeral off). The order of
// the two pictures is all that differs from byGameData's (and from a clean
// look's rock that a look found by colour after it agrees with,
// byColourAgrees). Not in the Gatac Hyun's lettering (its readers' rules are
// its own). SCMINER_FIVE_WEAK_BEFORE=0 (dev) turns it off.
bool FiveSteadier::byWeakLookBefore(const FiveLook& look, const std::vector<Heard>& now, RockStats& rock) {
    static const bool on = steadyEnv("SCMINER_FIVE_WEAK_BEFORE", 1) > 0;
    if (!on || panelHyun() || given_ || !look.seen || look.byColourOnly || look.colourBelowBar) return false;
    static const double smallest = steadyEnv("SCMINER_FIVE_SMALLEST", 0.74);
    if (look.scale > 0 && look.scale < smallest) return false;
    static const int within = (int)steadyEnv("SCMINER_FIVE_DATA_LOOKS", 6);
    auto same = [](float a, float b) { return std::fabs(a - b) < 0.001f; };
    // (a reading that is no figure of its row reads none)
    auto aFigure = [](const Heard& h) {
        return !h.glyph && h.figure >= 0 && h.figure <= 2 && (h.figure != 1 || h.value <= 100.0f);
    };
    // the rock of a look found by colour before this one whose mass this
    // look's lines read - one such rock only
    const DataLook* found = nullptr;
    for (const DataLook& o : twoLooks_.data) {
        if (!o.weak || o.look >= twoLooks_.counted || twoLooks_.counted - o.look > within) continue;
        float m = 0;
        if (!fiveWhole(o.mass, m)) continue;
        if (std::none_of(now.begin(), now.end(), [&](const Heard& h) { return aFigure(h) && h.figure == 0 && same(h.value, m); }))
            continue;
        if (found && !found->sameRock(o)) return false;
        found = &o;
    }
    if (!found) return false;
    const DataLook d = *found;
    RockStats r;
    r.deltasRead = true;
    if (!fiveWhole(d.mass, r.mass) || !fivePercent(d.res, r.resistance) || !fiveTwoPlaces(d.inst, r.instability)) return false;
    for (const std::string* modifier : {&d.resDelta, &d.instDelta}) {
        if (!modifier->empty() && (*modifier)[0] == 'u') return false;
    }
    if ((!d.resDelta.empty() && !fiveDelta(d.resDelta, r.resistanceDelta)) ||
        (!d.instDelta.empty() && !fiveDelta(d.instDelta, r.instabilityDelta)))
        return false;
    r.resistanceAdjusted = r.resistanceDelta != 0;
    // this look's line readings: each figure at least once, none otherwise
    const float value[3] = {r.mass, r.resistance, r.instability};
    const float delta[3] = {0.0f, r.resistanceDelta, r.instabilityDelta};
    bool read[3] = {false, false, false};
    for (const Heard& h : now) {
        if (!aFigure(h)) continue;
        if (!same(h.value, value[h.figure])) return false;
        if (h.modified && std::fabs(h.modifier - delta[h.figure]) > 0.5f) return false;
        read[h.figure] = true;
    }
    if (!read[0] || !read[1] || !read[2]) return false;
    // ...never the rock given last at that mass with other figures
    if (lastGiven_[0] > 0 && !(std::fabs(lastGiven_[0] - r.mass) >= 0.001f) &&
        (std::fabs(lastGiven_[1] - r.resistance) >= 0.001f || std::fabs(lastGiven_[2] - r.instability) >= 0.001f))
        return false;
    // the volume by label, read here where not yet (as byGameData)
    FiveFigure& volume = last_.volume;
    if (volume.labelMean < 0 && lines_ && lines_->ready() && !volume.labelRow.empty()) {
        const TextLineReader::Line read = lines_->read(volume.labelRow);
        volume.labelText = read.text;
        volume.labelMean = (float)read.mean;
        volume.labelLeast = (float)read.least;
        size_t cut = (std::min)(volume.labelText.size(), (size_t)24);
        while (cut > 0 && cut < volume.labelText.size() && (static_cast<unsigned char>(volume.labelText[cut]) & 0xC0) == 0x80) cut--;
        lastRows_ += " bv'" + volume.labelText.substr(0, cut) + "'";
    }
    std::string text;
    float scu = 0;
    if (volume.labelMean < 0 || !lineVolumeLoose(volume.labelText, text) || !fiveVolume(text, scu) || scu <= 0) return false;
    // not the scan's stand-in: the volume as the mass, 0 % and 0.00
    if (r.resistance < 0.5f && r.instability < 0.005f && r.resistanceDelta == 0 && r.instabilityDelta == 0) {
        for (const RockModel* model : {&ROCKS_USUAL, &ROCKS_V5}) {
            if (std::fabs(r.mass - scu * model->kgPerScuAtDensityOne) <= (std::max)(1.5f, 0.006f * r.mass)) return false;
        }
    }
    // the mass against the composition by line (as byGameData)
    int fit = massFits(r.mass, scu);
    std::vector<std::pair<float, std::string>> list = list_;
    if (fit != 1) {
        list = inertRest(last_.list);
        if (list.empty()) list = twoLooks_.inertList;
        fit = list.empty() ? -1 : fiveMassFits(r.mass, scu, list);
    }
    if (fit != 1 || std::all_of(list.begin(), list.end(), [](const auto& l) { return l.second == "Inert"; })) return false;
    r.scu = scu;
    // ...and the evidence, as for a clean look's rock
    std::string why;
    if (!evidence(r, agreeing(heard_, now, r), agreeing(now, now, r), why)) return false;
    held_.clear();
    labelled_ = "game data, a look by colour before";
    rock = r;
    return true;
}

// Reader round 14 of light-1201: on his session of 2 December 2026 (145519)
// the line reader read the instability's modifier of 20_1656 as '35%' -
// without its minus, a short stroke on sunlit orange gravel - on every cut of
// ten looks found by colour under the bar, and as '-35%' on one cut of the
// eleventh: no look alone read the rock with its modifier (cutsAgree), and
// it was never shown. Two looks of the rock whose figures read alike may
// share the modifier's sign: the one look's cuts read its numerals without a
// sign ("u35%", none signed otherwise), the other's read them signed. The
// sign is read on the panel; the 5.0 panel draws a modifier in the figures'
// colour whatever its sign (+24 % and -35 % alike, 145519), so no colour
// tells it.
bool FiveSteadier::modifiersMeet(const std::string& a, const std::string& b, std::string& out) {
    const bool ua = !a.empty() && a[0] == 'u', ub = !b.empty() && b[0] == 'u';
    if (!ua && !ub) {
        out = a;
        return a == b;
    }
    if (ua && ub) return false;
    const std::string& bare = ua ? a : b;
    const std::string& sign = ua ? b : a;
    if (sign.size() < 2 || (sign[0] != '+' && sign[0] != '-') || sign.compare(1, std::string::npos, bare, 1) != 0) return false;
    out = sign;
    return true;
}

// Reader round 11 of light-1201: on the recording 145519 (2 December 2026)
// the label line read the instability 0.08 once on the first look of a
// 251 kg rock (0.00), then 0.00 on the next two looks, and the glyphs read
// 0.00 on the 125 looks after - the one reading held the rock for 45 s. A
// line reading one numeral off now holds only while it may come back: the
// line read the value itself on two looks after it (before this one) and
// never the contrary again release it. Not where a line reading of any
// figure of the rock is longer than its value and ends in it: there the
// value may be a figure whose first numeral a rock in front hides (bank
// n1b_125721, 15 November 2026: 1.10 for 11.10, both readers alike), and
// the hold is all that keeps it - nor where a line read a modifier in
// front of the resistance or the instability other than the rock's: the
// rock would show it wrong (bank n1b_125944, the panel 5 % smaller: the
// instability's modifier word not counted, -35% shown as none)
bool FiveSteadier::contraryGone(const Heard& contrary, const std::vector<Heard>& before, const std::vector<Heard>& now,
                                const RockStats& rock) {
    const float value[3] = {rock.mass, rock.resistance, rock.instability};
    const float delta[3] = {0.0f, rock.resistanceDelta, rock.instabilityDelta};
    auto same = [](float a, float b) { return std::fabs(a - b) < 0.001f; };
    auto textOf = [](int k, float v) {
        char t[32];
        std::snprintf(t, sizeof(t), k == 0 ? "%.0f" : k == 1 ? "%.0f%%" : "%.2f", (double)v);
        return std::string(t);
    };
    for (const std::vector<Heard>* from : {&before, &now}) {
        for (const Heard& h : *from) {
            if (h.glyph || h.figure < 0 || h.figure > 2) continue;
            const std::string t = textOf(h.figure, value[h.figure]), o = textOf(h.figure, h.value);
            if (o.size() > t.size() && o.compare(o.size() - t.size(), t.size(), t) == 0) return false;
            if (h.modified && std::fabs(h.modifier - delta[h.figure]) > 0.5f) return false;
        }
    }
    const int k = contrary.figure;
    std::vector<int> confirmed;
    for (const Heard& h : before) {
        if (h.glyph || h.figure != k || h.look <= contrary.look) continue;
        if (same(h.value, contrary.value)) return false;
        if (same(h.value, value[k]) && std::find(confirmed.begin(), confirmed.end(), h.look) == confirmed.end())
            confirmed.push_back(h.look);
    }
    for (const Heard& h : now) {
        if (!h.glyph && h.figure == k && same(h.value, contrary.value)) return false;
    }
    return confirmed.size() >= 2;
}

// ...while a glyph reading the other way may hide behind a hold that is
// not there: on 145519 the glyphs read 0.00 for the instability 0.88 of a
// 615 kg rock where the line read 0.88 on two looks (two numerals off, no
// hold) - the view showed 0.00 for a look. A line reading off only in 0
// and 8, in two places or more, holds the rock where the line read it on
// two looks
bool FiveSteadier::zeroEightTwice(const Heard& reading, const std::string& text, const std::string& valueText,
                                  const std::vector<Heard>& before, const std::vector<Heard>& now) {
    if (reading.glyph || text.size() != valueText.size()) return false;
    int off = 0;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == valueText[i]) continue;
        if (!((text[i] == '0' && valueText[i] == '8') || (text[i] == '8' && valueText[i] == '0'))) return false;
        off++;
    }
    if (off < 2) return false;
    auto same = [](float a, float b) { return std::fabs(a - b) < 0.001f; };
    std::vector<int> looks;
    for (const Heard& h : before) {
        if (h.glyph || h.figure != reading.figure || !same(h.value, reading.value)) continue;
        if (std::find(looks.begin(), looks.end(), h.look) == looks.end()) looks.push_back(h.look);
    }
    const bool nowToo = std::any_of(now.begin(), now.end(), [&](const Heard& h) {
        return !h.glyph && h.figure == reading.figure && same(h.value, reading.value);
    });
    return looks.size() + (nowToo ? 1 : 0) >= 2;
}

bool FiveSteadier::evidence(const RockStats& rock, const std::vector<Heard>& before, const std::vector<Heard>& now,
                            std::string& why) const {
    static const char* names[3] = {"mass", "resistance", "instability"};
    const float value[3] = {rock.mass, rock.resistance, rock.instability};
    auto same = [](float a, float b) { return std::fabs(a - b) < 0.001f; };
    auto textOf = [](int k, float v) {
        char t[32];
        std::snprintf(t, sizeof(t), k == 0 ? "%.0f" : k == 1 ? "%.0f%%" : "%.2f", (double)v);
        return std::string(t);
    };
    // two voices for the resistance and the instability
    for (int k = 1; k < 3; k++) {
        const Figure& f = figures_[k == 1 ? RES : INST];
        if (f.settled && !f.byLine) {
            std::string digits;
            for (char c : f.text) {
                if (c != '%') digits += c;
            }
            if (!digits.empty() && same((float)std::atof(digits.c_str()), value[k])) continue;
        }
        bool line = false, glyph = false;
        for (const Heard& h : now) {
            if (h.figure != k || !same(h.value, value[k])) continue;
            (h.glyph ? glyph : line) = true;
        }
        int voices = (line ? 1 : 0) + (glyph ? 1 : 0);
        int last = -1;
        for (const Heard& h : before) {
            if (h.figure != k || !same(h.value, value[k]) || h.look == last) continue;
            last = h.look;
            voices++;
        }
        if (voices < 2) {
            why = std::string("one voice for the ") + names[k];
            return false;
        }
    }
    // a line reading one numeral off at the figure's length, on any look
    for (int k = 0; k < 3; k++) {
        const std::string t = textOf(k, value[k]);
        for (const std::vector<Heard>* from : {&before, &now}) {
            for (const Heard& h : *from) {
                if (h.figure != k || h.glyph || same(h.value, value[k])) continue;
                const std::string o = textOf(k, h.value);
                if (o.size() != t.size()) continue;
                int off = 0;
                for (size_t i = 0; i < t.size(); i++) off += o[i] != t[i];
                // (a rock by two looks: not a mass the composition its own
                // mass fits rules out, 1219 beside 1919 at 16.09 SCU -
                // twoLooksRuleOut)
                if (off == 1 && !(k == 0 && twoLooksRuleOut(h.value, rock.scu))) {
                    if (from == &before && contraryGone(h, before, now, rock)) continue;
                    why = std::string("the line read the ") + names[k] + " " + o + " too";
                    return false;
                }
                if (zeroEightTwice(h, o, t, before, now)) {
                    why = std::string("the lines read the ") + names[k] + " " + o + " on two looks";
                    return false;
                }
            }
        }
    }
    // this look's glyphs sure of another numeral - in the Gatac Hyun's
    // lettering only where they read the figure sure as a whole: there
    // they are sure of a wrong numeral in its place (setPanelHyun). Where
    // the glyphs are in doubt (doubted_), only a figure they read the same
    // on an earlier look of the rock: before Nyx I's ground they were sure
    // of another numeral on every other look (955, 005, 050 for 865), each
    // holding the rock; while on the recording of 17 November 2026 such a
    // veto - the glyphs reading 19% look after look - held a resistance the
    // line read as 'T9%' on two looks in a row
    const FiveFigure* figs[3] = {&last_.mass, &last_.res, &last_.inst};
    const bool hyun = panelHyun();
    for (int k = 0; k < 3; k++) {
        const FiveFigure& f = *figs[k];
        if (!f.seen || !f.whole || f.places.empty()) continue;
        if (hyun && !f.sure) continue;
        const std::string t = textOf(k, value[k]);
        if (f.text.size() != t.size() || f.places.size() != t.size()) continue;
        if (doubted_) {
            std::string digits;
            for (char c : f.text) {
                if (c != '%') digits += c;
            }
            const float claim = (float)std::atof(digits.c_str());
            const bool again = std::any_of(before.begin(), before.end(), [&](const Heard& h) {
                return h.glyph && h.figure == k && same(h.value, claim);
            });
            if (!again) continue;
        }
        for (size_t i = 0; i < t.size(); i++) {
            const FivePlace& p = f.places[i];
            const size_t n = p.glyphs.size();
            if (n == 0 || p.scores.size() != n || p.apart.size() != n * n) continue;
            size_t b = 0;
            for (size_t j = 1; j < n; j++) {
                if (p.scores[j] > p.scores[b]) b = j;
            }
            if (p.glyphs[b] == t[i]) continue;
            const size_t d = p.glyphs.find(t[i]);
            const bool sure = d == std::string::npos ||
                              (p.scores[b] >= 0.80f && p.apart[b * n + d] > 1e-6f &&
                               (p.scores[b] - p.scores[d]) / p.apart[b * n + d] >= 0.3f);
            if (sure) {
                why = std::string("the glyphs read the ") + names[k] + " " + f.text;
                return false;
            }
        }
    }
    return true;
}

// Reader round 23: whether the sums' line readings (heard_, not the glyphs')
// read a figure two ways one numeral apart at its length - the contrary
// evidence() holds a rock on, on any look (8.99 beside 8.39). Kept over the
// view's miss, such sums held the hold-out's 429 kg rock of reader round 22
// for good; past the eighth miss they now go with a look the steadier took
// as no look (fiveKeptOverMissAgreeing), sums read alike stay
bool FiveSteadier::linesOneNumeralApart() const {
    auto textOf = [](int k, float v) {
        char t[32];
        std::snprintf(t, sizeof(t), k == 0 ? "%.0f" : k == 1 ? "%.0f%%" : "%.2f", (double)v);
        return std::string(t);
    };
    for (size_t a = 0; a < heard_.size(); a++) {
        if (heard_[a].glyph) continue;
        const std::string s = textOf(heard_[a].figure, heard_[a].value);
        for (size_t b = a + 1; b < heard_.size(); b++) {
            const Heard& h = heard_[b];
            if (h.glyph || h.figure != heard_[a].figure || std::fabs(h.value - heard_[a].value) < 0.001f) continue;
            const std::string t = textOf(h.figure, h.value);
            if (t.size() != s.size()) continue;
            int off = 0;
            for (size_t i = 0; i < s.size(); i++) off += s[i] != t[i];
            if (off == 1) return true;
        }
    }
    return false;
}

// A new rock read by label alone (values round 19). On bright ground the
// glyphs often read no mass at all, and the next rock's modifiers are often
// the same words: nothing then starts the sums again - a shape or a glyph of
// another rock needs glyphs, the modifier words did not change -, so the rock
// before's sums and evidence stay, and its figures hold the new rock's one
// numeral off (1 December 2026, 113146: 529 kg's 29 % held 344 kg's 24 % for
// 18 s; 2 December, 145519: 502 kg's 1 % held 450 kg's 2 %). Where a look's
// glyphs did not read the mass whole - or read it where the sums hold no mass
// of the glyphs to set it against (the rock before read by label alone: on
// 145519 the scan's stand-in after 450 kg, 241 kg read whole, started nothing,
// and 450's 2 % held 1159 kg's 0 % for 38 s) -, its mass by label - sure of
// itself - is another rock's than the tally by label stands for and than the
// sums read (more than a numeral off, or another length), and its resistance or
// instability by label - sure - reads other than its tally has it, the panel
// shows another rock: the sums start again from this look, and so does the
// rows' tally of the two looks (byTwoLooks) - the rock before's votes there
// outweighed the new rock's rows by label. A mass by label
// misread alone (265 for 2653, 95 for 595: the other rows as the rock has
// them) starts nothing. Not in the Gatac Hyun's lettering (its own rules).
// SCMINER_FIVE_LABEL_RESTART=0 turns it off.
std::string FiveSteadier::massByLabelAnother(const FiveLook& look) {
    static const bool on = steadyEnv("SCMINER_FIVE_LABEL_RESTART", 1) > 0;
    if (!on || panelHyun() || !byLabel_ || looks_ == 0) return "";
    if (look.mass.seen && look.mass.whole && figures_[MASS].looks > 0) return "";
    static const double labelSure = steadyEnv("SCMINER_FIVE_LABEL_SURE", 0.85);
    static const char* tags[] = {"bm", "br", "bi"};
    const FiveRow kinds[3] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST};
    auto tallied = [&](int k) -> const LineText* {
        const LineText* best = nullptr;
        for (const LineText& l : labels_[k]) {
            if (!best || l.weight > best->weight) best = &l;
        }
        return best;
    };
    // (each row by label read here where the look has not read it yet: the
    // mass row as the label block below reads it on such a look anyway - on
    // 145519 the stand-in's 241 by label was read only there, after this -,
    // the other two only where the mass says another rock)
    auto byLabel = [&](int k, std::string& v) {
        FiveFigure& row = k == MASS ? last_.mass : k == RES ? last_.res : last_.inst;
        if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
            const TextLineReader::Line read = lines_->read(row.labelRow);
            row.labelText = read.text;
            row.labelMean = (float)read.mean;
            row.labelLeast = (float)read.least;
            size_t cut = (std::min)(row.labelText.size(), (size_t)24);
            while (cut > 0 && cut < row.labelText.size() && (static_cast<unsigned char>(row.labelText[cut]) & 0xC0) == 0x80) cut--;
            lastRows_ += std::string(" ") + tags[k] + "'" + row.labelText.substr(0, cut) + "'";
        }
        std::string modifier;
        float x = 0;
        if (row.labelMean < labelSure) return false;
        if (!fiveLineFigure(row.labelText, kinds[k], v, modifier) || v.empty()) return false;
        return k == MASS ? fiveWhole(v, x) : k == RES ? fivePercent(v, x) : fiveTwoPlaces(v, x);
    };
    auto otherRock = [](const std::string& a, const std::string& b) {
        return a.size() != b.size() || numeralsOff(a, b) > 1;
    };
    const LineText* massBest = tallied(MASS);
    std::string mass;
    if (!massBest || !byLabel(MASS, mass) || !otherRock(mass, massBest->text)) return "";
    if (figures_[MASS].looks > 0 && !figures_[MASS].text.empty() && !otherRock(mass, figures_[MASS].text)) return "";
    for (int k = RES; k <= INST; k++) {
        const LineText* best = tallied(k);
        std::string v;
        if (best && byLabel(k, v) && v != best->text) return mass;
    }
    return "";
}

bool FiveSteadier::addLook(const FiveLook& look, RockStats& rock) {
    last_ = look;
    lastRows_.clear();
    held_.clear();
    labelled_.clear();
    doubtNote_.clear();
    labelOnly_ = false;
    restartByLabel_ = false;
    if (!look.seen) return false;
    // how much an older look still counts, as in PanelSteadier
    static const double fade = steadyEnv("SCMINER_FIVE_FADE", 0.75);
    // A look clearly of another glyph somewhere is of another rock: its own
    // glyph that far from halfway to the one the sums read there, and the
    // sums as far the other way
    static const double change = steadyEnv("SCMINER_FIVE_CHANGE", 0.3);
    // A look seen by colour only from a column under the sure bar
    // (FiveLook::colourBelowBar, reader round 12) is taken by label only: it
    // starts no rock - no restart of the sums, no modifier words -, puts
    // nothing into the glyphs' sums or the tallies by label, its glyphs are
    // not heard, and it gives the rock only by its own rows where clean looks
    // read each figure before (byColourAgrees). On his session of 2 December
    // 2026 (145519) the game's zeros before 23_707's values, found so,
    // restarted the sums and 23_707 came a look later; the looks of 22_727
    // filled the tallies with 727 and held 23_707 (707) all along.
    const bool weakLook = look.colourBelowBar;
    const FiveFigure* in[FIGURES] = {&look.mass, &look.res, &look.inst, &look.volume, &look.resDelta, &look.instDelta};
    auto best = [](const std::vector<float>& v) {
        size_t b = 0;
        for (size_t i = 1; i < v.size(); i++) {
            if (v[i] > v[b]) b = i;
        }
        return b;
    };
    // Another shape is another rock only where every glyph of it matches at
    // the bar a sure glyph must pass. On the app's pictures and the
    // recordings of 17 November 2026 a leading glyph that is not there
    // (716782 and 918782 for 18782, 10% for 0%) matched at 0.50 to 0.71
    // and started the sums again at every such look. A look with a figure
    // of another shape not so clearly read is left out: it is neither
    // another rock nor surely this one.
    static const double clearGlyph = steadyEnv("SCMINER_FIVE_STEADY_SCORE", 0.80);
    auto clearlyRead = [](const FiveFigure& f) {
        for (const FivePlace& p : f.places) {
            if (p.scores.empty() || *std::max_element(p.scores.begin(), p.scores.end()) < clearGlyph) return false;
        }
        return !f.places.empty();
    };
    bool unclear = false;
    std::string why = looks_ == 0 && !weakLook ? "first" : "";
    int disputed = -1;   // the figure whose glyphs call it another rock
    // the laser's modifier come or gone: the figures carry it, so they change
    if (!weakLook && look.resWords >= 0 && look.resWords <= 1 && resWords_ >= 0 && resWords_ <= 1 &&
        look.resWords != resWords_)
        why = "res modifier";
    if (!weakLook && look.instWords >= 0 && look.instWords <= 1 && instWords_ >= 0 && instWords_ <= 1 &&
        look.instWords != instWords_)
        why = "inst modifier";
    // (every figure looked at: the first that calls it another rock named,
    // each such figure and each read unclearly flagged for the rows below)
    bool flagged[FIGURES] = {};
    const bool asked = why.empty() && !weakLook;
    for (int k = 0; k < FIGURES && asked; k++) {
        const FiveFigure& f = *in[k];
        const Figure& was = figures_[k];
        if (!f.seen || !f.whole || was.looks == 0) continue;
        if (shapeOfText(f.text) != was.shape) {
            flagged[k] = true;
            if (!clearlyRead(f)) {
                unclear = true;
                continue;
            }
            if (disputed < 0) {
                why = "shape " + f.text;
                disputed = k;
            }
            continue;
        }
        for (size_t g = 0; g < f.places.size() && g < was.places.size(); g++) {
            const FivePlace& now = f.places[g];
            const Place& then = was.places[g];
            const size_t n = now.glyphs.size();
            if (now.glyphs != then.glyphs || now.scores.size() != n || now.apart.size() != n * n ||
                then.sums.size() != n)
                continue;
            const size_t a = best(now.scores);
            size_t b = 0;
            for (size_t i = 1; i < n; i++) {
                if (then.sums[i] > then.sums[b]) b = i;
            }
            if (a == b || now.apart[a * n + b] <= 1e-6f || then.apart[b * n + a] <= 1e-6) continue;
            const double nowMargin = (now.scores[a] - now.scores[b]) / now.apart[a * n + b];
            const double thenMargin = (then.sums[b] - then.sums[a]) / then.apart[b * n + a];
            if (nowMargin >= change && thenMargin >= change * fade) {
                if (disputed < 0) {
                    why = std::string("glyph ") + now.glyphs[a] + " for " + then.glyphs[b];
                    disputed = k;
                }
                flagged[k] = true;
                break;
            }
        }
    }
    // The glyphs against the rows by label. Where a look's glyphs call it
    // another rock (above) but the rows by label read its mass and each
    // flagged figure as the rock has them - settled, or as their tallies
    // stand over its looks, each row sure of itself - the glyphs misread and
    // the rock did not change. Before Nyx I's ground (recording of 23
    // November 2026) the glyphs misread a round numeral on every other look,
    // and each such look started the rock again while the line read every
    // look the same: rocks took 7 to 13 s. Such a look stays with the rock
    // by label only, none of its glyphs in the sums, and the glyphs are in
    // doubt from then on (doubted_). A look whose glyphs read a shape not
    // clearly enough to say either way was left out; where the rows say the
    // rock is the one before, it stays the same way, the glyphs not in doubt.
    bool byLabelOnly = false;
    static const bool doubtOn = steadyEnv("SCMINER_FIVE_DOUBT", 1) > 0;
    const bool modifierFlagged = flagged[RES_DELTA] || flagged[INST_DELTA];
    const bool glyphsSay = disputed >= MASS && !modifierFlagged;
    const bool unclearOnly = why.empty() && unclear && !modifierFlagged;
    // (an unclear look's rows by label as the second reading of a tally, or
    // its mass by label another rock's: see unclearByLabel)
    static const bool unclearByLabel = steadyEnv("SCMINER_FIVE_UNCLEAR_LABEL", 1) > 0;
    std::string anotherByLabel;
    if (doubtOn && byLabel_ && (glyphsSay || unclearOnly)) {
        static const double labelSure = steadyEnv("SCMINER_FIVE_LABEL_SURE", 0.85);
        static const double lineOver = steadyEnv("SCMINER_FIVE_LINE_OVER", 3.0);
        static const int least = (int)steadyEnv("SCMINER_FIVE_STEADY_LOOKS", 2);
        static const char* tags[] = {"bm", "br", "bi", "bv"};
        const FiveRow kinds[4] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST, FiveRow::VOLUME};
        static const char* names[] = {"m", "r", "i", "v"};
        auto asBefore = [&](int k) {
            FiveFigure& row = k == MASS ? last_.mass : k == RES ? last_.res : k == INST ? last_.inst : last_.volume;
            auto no = [&](const std::string& why) {
                doubtNote_ = std::string(names[k]) + " " + why;
                return false;
            };
            if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
                const TextLineReader::Line read = lines_->read(row.labelRow);
                row.labelText = read.text;
                row.labelMean = (float)read.mean;
                row.labelLeast = (float)read.least;
                size_t cut = (std::min)(row.labelText.size(), (size_t)24);
                while (cut > 0 && cut < row.labelText.size() && (static_cast<unsigned char>(row.labelText[cut]) & 0xC0) == 0x80) cut--;
                lastRows_ += std::string(" ") + tags[k] + "'" + row.labelText.substr(0, cut) + "'";
                thinOne(k);
            }
            std::string v, modifier;
            float x = 0;
            if (row.labelMean < 0) return no("not read");
            if (row.labelMean < labelSure) return no("unsure");
            if (!fiveLineFigure(row.labelText, kinds[k], v, modifier) || v.empty()) return no("no figure");
            if (!(k == MASS ? fiveWhole(v, x) : k == RES ? fivePercent(v, x) : k == INST ? fiveTwoPlaces(v, x) : fiveVolume(v, x)))
                return no("no figure");
            // ...as the rock has it settled, or as its tally stands
            if (figures_[k].settled && figures_[k].text == v) return true;
            const LineText* best = nullptr;
            double all = 0;
            for (const LineText& l : labels_[k]) {
                all += l.weight;
                if (!best || l.weight > best->weight) best = &l;
            }
            // An unclear look alone (unclearByLabel), its mass row: a sure
            // mass by label that the tally has not, or more than a numeral off
            // its best, is another rock's - the sums start again from this
            // look rather than leave it out (anotherByLabel) - and a mass read
            // as the tally's best of one look is its second reading, so the
            // look counts by label. Left out, no such look ever added to the
            // tally: on his live test of 1 December 2026 (Gatac Hyun, 222229)
            // the scan's stand-in ('21' for 211 kg) held the rock's 530 kg
            // that way until a modifier came. (Not the other rows: on the
            // Golem's looks of the same evening an instability by label read
            // 861.92 for 161.92 on two looks.)
            const bool unclearHere = unclearOnly && unclearByLabel && k == MASS;
            if (!best) {
                if (unclearHere && k == MASS) anotherByLabel = v;
                return no(v + " no tally");
            }
            if (best->text != v) {
                if (unclearHere && k == MASS && (best->text.size() != v.size() || numeralsOff(best->text, v) > 1))
                    anotherByLabel = v;
                return no(v + " for " + best->text);
            }
            if (best->looks < least && !(unclearHere && best->looks + 1 >= least)) return no(v + " one look");
            if (best->certainty / best->looks < labelSure) return no(v + " tally unsure");
            const double rest = all - best->weight;
            if (rest > 0 && best->weight < lineOver * rest) return no(v + " tally split");
            return true;
        };
        bool rowsSay = asBefore(MASS);
        for (int k = RES; k <= VOLUME && rowsSay; k++) {
            if (flagged[k]) rowsSay = asBefore(k);
        }
        if (rowsSay) {
            byLabelOnly = true;
            if (glyphsSay) {
                doubted_ = true;
                doubts_++;
            }
            doubtNote_ = glyphsSay ? "glyphs misread" : "by label only";
            labelOnly_ = true;
            why.clear();
        } else if (unclearOnly && !anotherByLabel.empty()) {
            why = "mass by label " + anotherByLabel;
        }
    }
    // a new rock read by label alone (massByLabelAnother); the rows' tally of
    // the two looks is the rock before's too and starts again with the sums
    if (why.empty() && !weakLook && !byLabelOnly && !unclear) {
        const std::string other = massByLabelAnother(look);
        if (!other.empty()) {
            why = "mass by label " + other;
            for (auto& votes : twoLooks_.votes) votes.clear();
            restartByLabel_ = true;
        }
    }
    if (weakLook) {
        byLabelOnly = true;
        labelOnly_ = true;
        doubtNote_ = "by colour below the bar";
    }
    if (why.empty() && unclear && !byLabelOnly) return false;
    if (!why.empty()) {
        // the rows' texts by label keep their own say on another rock, and
        // glyphs in doubt stay so: it is the ground behind the panel that
        // has them misread, and it stays until the panel goes (clear)
        std::vector<LineText> kept[4];
        if (byLabel_) {
            for (int k = 0; k < 4; k++) kept[k].swap(labels_[k]);
        }
        // ...and so does the composition read: a modifier come or gone or
        // a glyph misread starts the sums again on the same panel, and the
        // next look that would give the rock read its two to six lines again
        // (four rocks of fourteen on 1 December 2026, 105752, on the app's
        // looks or on every picture). Another rock's list does not fit its
        // mass and is read again there (massFits); the scan's stand-in's
        // (the inert rest alone) is not kept: a rock of ice weighs as much
        std::vector<std::pair<float, std::string>> list;
        list.swap(list_);
        if (std::all_of(list.begin(), list.end(), [](const auto& l) { return l.second == "Inert"; })) list.clear();
        const bool doubted = doubted_;
        const float lastGiven[3] = {lastGiven_[0], lastGiven_[1], lastGiven_[2]};
        TwoLooks twoLooks = std::move(twoLooks_);
        // (the looks kept unread stay too: each lends a voice only to a rock
        // of the mass it was kept for - keptVoice)
        std::vector<FiveLook> keptLooks;
        keptLooks.swap(kept_);
        clear();
        doubted_ = doubted;
        std::copy(lastGiven, lastGiven + 3, lastGiven_);
        twoLooks_ = std::move(twoLooks);
        kept_.swap(keptLooks);
        list_.swap(list);
        if (byLabel_) {
            for (int k = 0; k < 4; k++) labels_[k].swap(kept[k]);
        }
        if (why != "first" && !restartAtGiven(restartByLabel_, why, lastGiven_[0])) restarts_++;
        why_ = why;
    }
    looks_++;
    toneMapped_ = look.toneMapped;
    // Words that are neither none nor the one modifier say nothing about it.
    // On the recording of 17 November 2026 the Golem's resistance line had
    // two words before its figure on 17 of its 27 looks, and each such look
    // kept the rock from being given - unless the row's text by line tells
    // (wordsOf).
    if (!weakLook && look.resWords >= 0 && look.resWords <= 1) resWords_ = look.resWords;
    if (!weakLook && look.instWords >= 0 && look.instWords <= 1) instWords_ = look.instWords;
    // which figures this look went into: the rock is given only on a look
    // that went into all three, so a rock settled earlier is not given again
    // on a look of something else
    bool took[FIGURES] = {};
    for (int k = 0; k < FIGURES && !byLabelOnly; k++) {
        const FiveFigure& f = *in[k];
        Figure& fig = figures_[k];
        if (!f.seen || !f.whole || f.places.empty()) continue;
        // one shape to the sums of a figure
        if (fig.looks > 0 && shapeOfText(f.text) != fig.shape) continue;
        if (fig.looks == 0) {
            fig = Figure();
            fig.shape = shapeOfText(f.text);
            for (const FivePlace& p : f.places) {
                Place place;
                place.glyphs = p.glyphs;
                place.sums.assign(p.glyphs.size(), 0.0);
                place.apart.assign(p.glyphs.size() * p.glyphs.size(), 0.0);
                fig.places.push_back(place);
            }
        }
        // a place whose glyphs could not all be tried this time leaves the
        // look out of this figure
        bool fits = f.places.size() == fig.places.size();
        for (size_t g = 0; fits && g < f.places.size(); g++) {
            fits = f.places[g].glyphs == fig.places[g].glyphs && f.places[g].scores.size() == f.places[g].glyphs.size() &&
                   f.places[g].apart.size() == fig.places[g].apart.size();
        }
        if (!fits) continue;
        for (size_t g = 0; g < f.places.size(); g++) {
            const FivePlace& p = f.places[g];
            Place& sum = fig.places[g];
            for (size_t i = 0; i < sum.sums.size(); i++) sum.sums[i] = sum.sums[i] * fade + p.scores[i];
            for (size_t i = 0; i < sum.apart.size(); i++) sum.apart[i] = sum.apart[i] * fade + p.apart[i];
            if (p.counters >= 0) {
                sum.counters = sum.counters * fade + p.counters;
                sum.countersWeight = sum.countersWeight * fade + 1;
            }
        }
        fig.weight = fig.weight * fade + 1;
        fig.looks++;
        took[k] = true;
    }
    // The second reader's texts of each figure that took the look fade with
    // its sums, and so do the votes on the words in front of it
    for (int k = 0; k < FIGURES; k++) {
        if (!took[k]) continue;
        for (LineText& l : figures_[k].lines) l.weight *= fade;
    }
    for (int row = 0; row < 2; row++) {
        if (!took[row == 0 ? RES : INST]) continue;
        for (LineText& v : words_[row]) v.weight *= fade;
    }
    for (Figure& f : figures_) judge(f);
    // ...and then the rows the rock still needs, read by line where the
    // look carries them unread: the mass, the resistance and the
    // instability only while the rock is not settled, each where its figure
    // took the look and is open (rowOpen), and none after the rock settles;
    // the volume, for the rock's SCU, wherever it took the look and is not
    // settled. A row costs the second reader 50-60 ms, and the app looks
    // every 0.7 s; reading all four on every look took the bench's looks
    // from 340 to 580-640 ms. On the bench sets this read 1.1 to 3.0 rows
    // per look where all were 2.7 to 3.6, settled the same rocks and kept
    // the volume with them (NOTES_five_glyph, round 2).
    auto readRow = [&](int k) {
        FiveFigure& row = k == MASS ? last_.mass : k == RES ? last_.res : k == INST ? last_.inst : last_.volume;
        if (row.lineMean < 0 && lines_ && lines_->ready() && !row.row.empty()) {
            const TextLineReader::Line read = lines_->read(row.row);
            row.lineText = read.text;
            row.lineMean = (float)read.mean;
            row.lineLeast = (float)read.least;
        }
        if (row.lineMean < 0) return;
        static const char* names[] = {"m", "r", "i", "v"};
        // the text for the note, cut short where no character is cut in two
        size_t cut = (std::min)(row.lineText.size(), (size_t)24);
        while (cut > 0 && cut < row.lineText.size() && (static_cast<unsigned char>(row.lineText[cut]) & 0xC0) == 0x80) cut--;
        lastRows_ += std::string(" ") + names[k] + "'" + row.lineText.substr(0, cut) + "'";
        takeRow(k, row, took, k == RES ? look.resWords : k == INST ? look.instWords : -1);
        judge(figures_[k]);
        if (k == RES) judge(figures_[RES_DELTA]);
        if (k == INST) judge(figures_[INST_DELTA]);
    };
    RockStats settled;
    bool volumeTried = false;
    if (!rockOf(settled)) {
        for (int k : {MASS, RES, INST, VOLUME}) {
            if (!rowOpen(k, took)) continue;
            volumeTried = volumeTried || k == VOLUME;
            readRow(k);
            if (rockOf(settled)) break;
        }
    }
    if (!volumeTried && rowOpen(VOLUME, took)) readRow(VOLUME);

    // A modifier the panel changes within one rock: on the bank of 15
    // November 2026 a 929 kg rock's instability read -34%, -35% and -34%
    // again within a minute, and its settled text held until the sums
    // started again. So where this look's own glyphs read the modifier
    // otherwise than the rock has it, its row is read again (its text adds
    // no vote), and where the line reads what the glyphs read, sure of
    // itself, that is the rock's modifier from now on. While such a change
    // holds, a look with no modifier glyphs of its own has its row read too,
    // and the line's modifier, if it is the settled text or the changed one,
    // is the newest. On the bench sets this changed no settled rock and no
    // look with a truth (NOTES_five_glyph, round 3).
    static const double flipSure = steadyEnv("SCMINER_FIVE_LINE_SURE", 0.90);
    auto rowText = [&](int k) -> const FiveFigure& {
        FiveFigure& row = k == RES ? last_.res : last_.inst;
        if (row.lineMean < 0 && lines_ && lines_->ready() && !row.row.empty()) {
            const TextLineReader::Line read = lines_->read(row.row);
            row.lineText = read.text;
            row.lineMean = (float)read.mean;
            row.lineLeast = (float)read.least;
            size_t cut = (std::min)(row.lineText.size(), (size_t)24);
            while (cut > 0 && cut < row.lineText.size() && (static_cast<unsigned char>(row.lineText[cut]) & 0xC0) == 0x80) cut--;
            lastRows_ += std::string(" ") + (k == RES ? "r" : "i") + "'" + row.lineText.substr(0, cut) + "'";
        }
        return row;
    };
    for (int row = 0; row < 2; row++) {
        const int k = row == 0 ? RES : INST, d = row == 0 ? RES_DELTA : INST_DELTA;
        const Figure& f = figures_[d];
        const FiveFigure& own = row == 0 ? look.resDelta : look.instDelta;
        float v = 0;
        if (!took[d] || !f.settled || !fiveDelta(own.text, v)) continue;
        if (own.text == (flips_[row].empty() ? f.text : flips_[row])) continue;
        const FiveFigure& read = rowText(k);
        std::string value, modifier;
        if (read.lineMean < 0 || !fiveLineFigure(read.lineText, row == 0 ? FiveRow::RES : FiveRow::INST, value, modifier))
            continue;
        if (modifier == own.text && read.lineMean >= flipSure)
            flips_[row] = own.text == f.text ? std::string() : own.text;
    }
    for (int row = 0; row < 2; row++) {
        const int k = row == 0 ? RES : INST, d = row == 0 ? RES_DELTA : INST_DELTA;
        const Figure& f = figures_[d];
        if (flips_[row].empty() || !f.settled || !took[k] || (row == 0 ? look.resWords : look.instWords) == 1) continue;
        const FiveFigure& read = rowText(k);
        if (read.lineMean < 0) continue;
        const std::string modifier = signedModifier(read.lineText, row == 0 ? FiveRow::RES : FiveRow::INST);
        if ((modifier == f.text || modifier == flips_[row]) && modifier != flips_[row] && read.lineMean >= flipSure)
            flips_[row] = modifier == f.text ? std::string() : modifier;
    }

    // The rock: given on a look that went into all three figures
    RockStats r;
    const bool built = took[MASS] && took[RES] && took[INST] && rockOf(r);
    // ...or, read by label (readByLabel), on a look that gives no rock
    // otherwise. The rows of the figures the sums have not settled or that
    // missed this look, and the volume while open, are read by line where
    // their labels stand, whatever the glyphs found there
    // (FiveFigure::labelRow), and each text is tallied over the rock's looks,
    // fading as the sums do. The tallies are kept when the sums start again
    // - the glyphs' figures come and go with the light - and emptied where a
    // mass read sure differs from their best by more than one numeral or in
    // length. A figure the sums leave open is taken from its tally: the text
    // read on two looks or more, three times as often (faded) as any other,
    // the line sure of itself at 0.85 on average, and every glyph of it open
    // in the sums where those have the figure; one the sums settled that
    // missed this look only where this look's row says the same. The
    // modifiers come from the glyphs and the rows as before (rockOf), and the
    // stand-in is held as below. On the seven bench sets this settled 3 more
    // rocks of 138 - one each of the recording, the bank and the pm hold-out
    // - none wrong; at 0.80 two more and one wrong, an instability the sums
    // had settled before its modifier came (NOTES_five_glyph, round 5).
    bool viaLabel = false;
    std::string labelVolume;   // this look's volume by label, for the checks below
    if (!built && byLabel_) {
        static const double labelSure = steadyEnv("SCMINER_FIVE_LABEL_SURE", 0.85);
        static const double lineOver = steadyEnv("SCMINER_FIVE_LINE_OVER", 3.0);
        static const int least = (int)steadyEnv("SCMINER_FIVE_STEADY_LOOKS", 2);
        static const char* tags[] = {"bm", "br", "bi", "bv"};
        FiveFigure* rows[4] = {&last_.mass, &last_.res, &last_.inst, &last_.volume};
        const FiveRow kinds[4] = {FiveRow::MASS, FiveRow::RES, FiveRow::INST, FiveRow::VOLUME};
        std::string value[4];
        float sure[4] = {-1, -1, -1, -1};
        for (int k : {MASS, RES, INST, VOLUME}) {
            if (figures_[k].settled && (k == VOLUME || took[k])) continue;
            FiveFigure& row = *rows[k];
            if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
                const TextLineReader::Line read = lines_->read(row.labelRow);
                row.labelText = read.text;
                row.labelMean = (float)read.mean;
                row.labelLeast = (float)read.least;
                size_t cut = (std::min)(row.labelText.size(), (size_t)24);
                while (cut > 0 && cut < row.labelText.size() && (static_cast<unsigned char>(row.labelText[cut]) & 0xC0) == 0x80) cut--;
                lastRows_ += std::string(" ") + tags[k] + "'" + row.labelText.substr(0, cut) + "'";
                thinOne(k);
            }
            std::string v, modifier;
            float x = 0;
            if (row.labelMean < 0 || !fiveLineFigure(row.labelText, kinds[k], v, modifier) || v.empty()) continue;
            if (!(k == MASS ? fiveWhole(v, x) : k == RES ? fivePercent(v, x) : k == INST ? fiveTwoPlaces(v, x) : fiveVolume(v, x)))
                continue;
            value[k] = v;
            sure[k] = row.labelMean;
        }
        auto bestOf = [](const std::vector<LineText>& texts, double& rest) -> const LineText* {
            const LineText* best = nullptr;
            double all = 0;
            for (const LineText& l : texts) {
                all += l.weight;
                if (!best || l.weight > best->weight) best = &l;
            }
            rest = best ? all - best->weight : 0;
            return best;
        };
        if (sure[MASS] >= labelSure && !weakLook) {
            double rest = 0;
            const LineText* best = bestOf(labels_[MASS], rest);
            if (best && best->text != value[MASS] &&
                (best->text.size() != value[MASS].size() || numeralsOff(best->text, value[MASS]) > 1)) {
                for (std::vector<LineText>& l : labels_) l.clear();
            }
        }
        const bool zerosLook = gameZerosLook();
        for (int k = 0; k < 4 && !weakLook && !zerosLook; k++) {
            if (sure[k] < 0) continue;
            for (LineText& l : labels_[k]) l.weight *= fade;
            auto it = std::find_if(labels_[k].begin(), labels_[k].end(), [&](const LineText& l) { return l.text == value[k]; });
            if (it == labels_[k].end()) {
                labels_[k].push_back(LineText{value[k]});
                it = labels_[k].end() - 1;
            }
            it->weight += 1;
            it->looks++;
            it->certainty += sure[k];
        }
        if (sure[VOLUME] >= 0) labelVolume = value[VOLUME];
        // the tally's text of a figure where it stands and the sums leave
        // every glyph of it open, where they have the figure; "" where not
        auto standing = [&](int k) -> std::string {
            double rest = 0;
            const LineText* best = bestOf(labels_[k], rest);
            if (!best || best->looks < least || (rest > 0 && best->weight < lineOver * rest) ||
                best->certainty / best->looks < labelSure)
                return "";
            // ...and while the glyphs are in doubt, which then close no
            // numeral (open), only as this look's own row reads it: on the
            // bank of 15 November 2026 a mass kept in the tally from the rock
            // before stood for a panel whose rows read 0.00
            if (doubted_ && (sure[k] < 0 || value[k] != best->text)) return "";
            const Figure& f = figures_[k];
            if (f.looks > 0 && !f.places.empty()) {
                if (f.settled && f.text != best->text) return "";
                // ...in the Gatac Hyun's lettering whatever numerals the
                // glyphs count (setPanelHyun): they read 14.10 as 0.30
                if (!panelHyun()) {
                    if (best->text.size() != f.places.size()) return "";
                    for (size_t i = 0; i < f.places.size(); i++) {
                        if (!open(f.places[i], best->text[i], f.weight)) return "";
                    }
                }
            }
            return best->text;
        };
        bool ok = true;
        std::string text[3];
        for (int k : {MASS, RES, INST}) {
            const Figure& f = figures_[k];
            // the look carries each figure: its glyphs took it, or its row by
            // label read one; a figure settled before that this look's glyphs
            // missed, where its row says the same
            if (!took[k] && sure[k] < 0)
                ok = false;
            else if (f.settled)
                ok = took[k] || value[k] == f.text;
            else
                ok = !(text[k] = standing(k)).empty();
            if (!ok) break;
        }
        if (ok) {
            std::string savedText[3], by;
            bool savedSettled[3] = {};
            for (int k : {MASS, RES, INST}) {
                savedText[k] = figures_[k].text;
                savedSettled[k] = figures_[k].settled;
                if (figures_[k].settled) continue;
                figures_[k].text = text[k];
                figures_[k].settled = true;
                by += std::string(by.empty() ? "" : ",") + (k == MASS ? "m" : k == RES ? "r" : "i");
            }
            viaLabel = rockOf(r);
            for (int k : {MASS, RES, INST}) {
                figures_[k].text = savedText[k];
                figures_[k].settled = savedSettled[k];
            }
            if (viaLabel) {
                labelled_ = by;
                float v = 0;
                const std::string volume = r.scu > 0 ? std::string() : standing(VOLUME);
                if (!volume.empty() && fiveVolume(volume, v) && v > 0) r.scu = v;
            }
        }
    }
    // ...or, read by label, on this one look alone where its composition
    // vouches for it (byOneLook): the mass, the volume, the resistance and
    // the instability as their rows by label read, where the composition's
    // lines read by line add up to 100 and the mass is the volume times
    // their densities (fiveMassFits) - which a numeral too many, a rock
    // behind or a figure of the stand-in does not pass -, the words in
    // front of the resistance and the instability as the glyphs see them on
    // this look, and each figure's own row by line the same. Most sightings
    // are one or two looks long: on the seven bench sets this settled 13 more
    // of 146 (96), 12 of them on the app's own pictures, none wrong; without
    // the own rows 5 wrong, the bank's 8 for 0 among them (NOTES_five_glyph,
    // round 6).
    // Where that gives nothing, the same on two readings of each figure that
    // agree: its row by label, its own row, its row by label on a cut three
    // units tighter (another cut and scale), read only here (byTwoReadings)
    // - a speck after the figure left out, a speck read as a numeral before
    // it outvoted by the two other readings, a row the glyphs found no
    // figure in read alike on both cuts. On the six tuning sets this
    // settled 7 more of 128 sightings (83 -> 90), none wrong (four looks
    // of other rocks inside the bank's truth ranges show what their panels
    // show); the hold-out none more of 18 (NOTES_five_glyph, round 7).
    bool oneLook = false;
    if (!built && !viaLabel && byLabel_) {
        oneLook = byOneLook(look, r);
        if (oneLook) labelled_ = "one look";
        else if ((oneLook = byTwoReadings(look, r))) labelled_ = "two readings";
        else if ((oneLook = byTwoLooks(look, r))) labelled_ = "two looks";
    }
    if (!built && !viaLabel && !oneLook) return false;
    // ...and only where the panel stands as large as the readers read it
    // right at. On the bench frames resampled to a 16:9 screen of 1920x1080
    // the panels stood at 0.68 to 0.83 of the Prospector's at 1440 lines and
    // the readers misread the round numerals there - with the rules above
    // (independent evidence, the exact ice check) still 26102 for 26182 at
    // 0.731 and 98% for 96% at 0.720, and nothing wrong from 0.74 on, in two
    // layouts, at one look a second and at the app's own look times; the
    // smallest panel a native set settled is 0.853. So 0.74 (round 10's
    // calibration: the resampled frames are harsher than the game's own
    // 1080 lines; it was 0.845 before, NOTES_five_glyph rounds 9-11). Under
    // that size the look still counts in the sums, but no rock is given on
    // it: quiet, not wrong.
    static const double smallest = steadyEnv("SCMINER_FIVE_SMALLEST", 0.74);
    if (look.scale > 0 && look.scale < smallest) {
        held_ = "a panel too small to read";
        return false;
    }
    // ...where its figures can be a rock's (a resistance over 100 % fivePercent
    // takes from neither reader). Before the game has worked out what a rock
    // holds, the panel shows a stand-in: the rock's volume as its mass - its
    // SCU times the kilograms of an SCU at density 1, 142.857 or Nyx I's
    // 13.141 - and 0 % and 0.00, for a second or two, at times half a minute
    // (RockScans::notScannedYet). A rock of Raw Ice shows the same figures
    // and is one, so the ore's row is read by line once the figures look so,
    // and a name of another ore holds the rock; no name read holds nothing,
    // as in the 4.10 view. On the seven bench sets this held 11 looks the
    // steadier gave: four rocks of the bank (Tin 245 kg at 18.67 SCU,
    // Aslarite, Titanium, Laranite), one of the hold-out, three whose truth
    // records the stand-in; the 0 % / 0.00 ice rocks all passed, their ore
    // read as ice (NOTES_five_glyph, round 5).
    float scu = r.scu;
    if (scu <= 0) {
        // this look's volume: its row by label where the rock was read so,
        // its row by line where read, else its glyphs where sure
        std::string value, modifier;
        float v = 0;
        if (viaLabel && !labelVolume.empty() && fiveVolume(labelVolume, v))
            scu = v;
        else if (last_.volume.lineMean >= 0 && fiveLineFigure(last_.volume.lineText, FiveRow::VOLUME, value, modifier) &&
                 fiveVolume(value, v))
            scu = v;
        else if (look.volume.sure && fiveVolume(look.volume.text, v))
            scu = v;
    }
    const bool noneOfThem = r.resistance < 0.5f && r.instability < 0.005f && r.resistanceDelta == 0 && r.instabilityDelta == 0;
    if (scu <= 0) {
        // ...and where none of those has it, the volume's row where its label
        // stands, read by line now: on the app's pictures the Golem's
        // stand-in (3755 kg, 0 %, 0.00) was given on a look whose volume the
        // glyphs did not find (NOTES_five_glyph, round 5); the composition's
        // check below wants it as well
        FiveFigure& row = last_.volume;
        if (row.labelMean < 0 && lines_ && lines_->ready() && !row.labelRow.empty()) {
            const TextLineReader::Line read = lines_->read(row.labelRow);
            row.labelText = read.text;
            row.labelMean = (float)read.mean;
            row.labelLeast = (float)read.least;
            size_t cut = (std::min)(row.labelText.size(), (size_t)24);
            while (cut > 0 && cut < row.labelText.size() && (static_cast<unsigned char>(row.labelText[cut]) & 0xC0) == 0x80) cut--;
            lastRows_ += " bv'" + row.labelText.substr(0, cut) + "'";
        }
        std::string value, modifier;
        float v = 0;
        if (row.labelMean >= 0 && fiveLineFigure(row.labelText, FiveRow::VOLUME, value, modifier) && fiveVolume(value, v))
            scu = v;
    }
    bool volumeAsMass = false;
    if (scu > 0 && noneOfThem) {
        for (const RockModel* model : {&ROCKS_USUAL, &ROCKS_V5}) {
            volumeAsMass = volumeAsMass || std::fabs(r.mass - scu * model->kgPerScuAtDensityOne) <=
                                               (std::max)(1.5f, 0.006f * r.mass);
        }
    }
    if (volumeAsMass) {
        // a name as oreByLine takes one (LINE_ORE_SURE): a name has no format to gate it
        static constexpr double ORE_SURE = 0.70;
        FiveFigure& oreRow = last_.ore;
        if (ore_.empty() && oreRow.lineMean < 0 && lines_ && lines_->ready() && !oreRow.row.empty()) {
            const TextLineReader::Line read = lines_->read(oreRow.row);
            oreRow.lineText = read.text;
            oreRow.lineMean = (float)read.mean;
            oreRow.lineLeast = (float)read.least;
            size_t cut = (std::min)(oreRow.lineText.size(), (size_t)24);
            while (cut > 0 && cut < oreRow.lineText.size() && (static_cast<unsigned char>(oreRow.lineText[cut]) & 0xC0) == 0x80) cut--;
            lastRows_ += " o'" + oreRow.lineText.substr(0, cut) + "'";
        }
        if (ore_.empty() && oreRow.lineMean >= ORE_SURE) ore_ = snapOreName(oreRow.lineText);
        if (!ore_.empty() && ore_ != "Ice") {
            held_ = "the scan's stand-in, " + ore_;
            return false;
        }
    }
    // ...and where its mass is its volume times its composition's densities
    // (fiveMassFits) by the list's lines read by line - a mass read wrong, a
    // rock behind or the figures of two rocks are held, and so is the
    // stand-in whose list is the inert rest alone. The list is read once for
    // the rock and again where it does not fit (the list of a rock the sums
    // did not part from); where the lines give no list adding up to 100,
    // nothing is held. On the app's pictures of 17 November 2026 the lines
    // by line read 97 per cent of the shares right and named no ore wrong;
    // on the seven bench sets the check rejected none of 533 looks whose
    // mass and SCU by label were right, and caught 24 of 29 masses one look
    // by label read wrong on the app's pictures (NOTES_five_glyph, round 6).
    if (scu > 0 && r.mass > 0) {
        const int fit = massFits(r.mass, scu);
        if (fit == 0) {
            held_ = "the mass against the composition";
            return false;
        }
        const bool inertOnly = !list_.empty() && std::all_of(list_.begin(), list_.end(), [](const auto& l) { return l.second == "Inert"; });
        if (volumeAsMass && inertOnly) {
            held_ = "the scan's stand-in, by its list";
            return false;
        }
        // ...and the rock's SCU, where the sums have not settled the volume,
        // is the one the line read and the composition vouches for
        // (volumeByLine): the composition's list job weighs a list by the
        // rock's SCU alone. On his session of 1 December 2026 (113146) the
        // glyphs read a rock's 18.36 SCU as 10.30 on ten looks running, the
        // line 18.36 from the first, and its list came ten looks after its
        // figures. On the eleven bench sets 50 given looks carry a volume so
        // that carried none, each the truth's or the one the sums settle on,
        // and no figure, panel note or line read changed (light round 3)
        if (r.scu <= 0 && !inertOnly) r.scu = volumeByLine(last_.volume, scu, fit);
    }
    rock = r;
    return true;
}

void FiveSteadier::takeRow(int k, const FiveFigure& read, const bool* took, int lookWords) {
    auto vote = [](std::vector<LineText>& votes, const std::string& text, double certainty) {
        auto it = std::find_if(votes.begin(), votes.end(), [&text](const LineText& l) { return l.text == text; });
        if (it == votes.end()) {
            votes.push_back(LineText{text});
            it = votes.end() - 1;
        }
        it->weight += 1;
        it->looks++;
        it->certainty += certainty;
    };
    const FiveRow kind = k == MASS ? FiveRow::MASS : k == RES ? FiveRow::RES : k == INST ? FiveRow::INST : FiveRow::VOLUME;
    const int delta = k == RES ? RES_DELTA : k == INST ? INST_DELTA : -1;
    // the figure's own text from its row, a modifier's from the row it
    // stands in
    std::string value, modifier;
    if (fiveLineFigure(read.lineText, kind, value, modifier)) {
        if (took[k] && !value.empty()) vote(figures_[k].lines, value, read.lineMean);
        if (delta >= 0 && took[delta] && !modifier.empty()) vote(figures_[delta].lines, modifier, read.lineMean);
    }
    // The row often drops the modifier's sign ("35%145.70" for -35% 145.70,
    // on about half the looks of a rock of 15 November 2026). An unsigned
    // modifier right before the figure votes for the modifier the glyphs'
    // sums read, where those read a sign and the same numerals: the
    // numerals by line, the sign by the glyphs. On the bank this settled 2
    // rocks more, none wrong, and nothing else changed (NOTES_five_glyph,
    // round 3).
    if (delta >= 0 && took[delta] && modifier.empty()) {
        const std::string numerals = unsignedModifier(read.lineText, kind);
        std::string sums;
        for (const Place& p : figures_[delta].places) {
            const size_t n = p.glyphs.size();
            if (n == 0 || p.sums.size() != n) {
                sums.clear();
                break;
            }
            size_t b = 0;
            for (size_t i = 1; i < n; i++) {
                if (p.sums[i] > p.sums[b]) b = i;
            }
            sums += p.glyphs[b];
        }
        if (!numerals.empty() && sums.size() >= 3 && (sums[0] == '+' || sums[0] == '-') && sums.substr(1) == numerals)
            vote(figures_[delta].lines, sums, read.lineMean);
    }
    // ...and where the glyph reader saw two words in front of the
    // resistance or the instability, what the row's text says of them
    // (fiveLineWords), tallied with the figure. On the recording of 17
    // November 2026 such looks held 15 of its 27 rocks: specks before the
    // Golem's figures ("* 0%", "~0.00"), each read by line with nothing in
    // front of the figure.
    if (delta >= 0 && took[k] && lookWords == 2) {
        std::string said;
        if (fiveLineWords(read.lineText, kind, read.text, said) >= 0) vote(words_[k == RES ? 0 : 1], said, read.lineMean);
    }
}

bool FiveSteadier::rowOpen(int k, const bool* took) const {
    if (k == MASS || k == VOLUME) return took[k] && !figures_[k].settled;
    const int delta = k == RES ? RES_DELTA : INST_DELTA;
    if (!took[k] && !took[delta]) return false;
    std::string lineModifier;
    const int words = wordsOf(k == RES ? 0 : 1, lineModifier);
    return !figures_[k].settled || words < 0 || (words == 1 && lineModifier.empty() && !figures_[delta].settled);
}

bool FiveSteadier::rockOf(RockStats& rock) const {
    // the three figures settled, and the modifier in front of the
    // resistance and the instability settled where one stands
    const Figure& mass = figures_[MASS];
    const Figure& res = figures_[RES];
    const Figure& inst = figures_[INST];
    if (!mass.settled || !res.settled || !inst.settled) return false;
    std::string resLine, instLine;
    const int resWords = wordsOf(0, resLine), instWords = wordsOf(1, instLine);
    if (resWords < 0 || instWords < 0) return false;
    if (resWords == 1 && resLine.empty() && !figures_[RES_DELTA].settled) return false;
    if (instWords == 1 && instLine.empty() && !figures_[INST_DELTA].settled) return false;
    RockStats r;
    r.deltasRead = true;
    float v = 0;
    if (!fiveWhole(mass.text, v) || v <= 0) return false;
    r.mass = v;
    if (!fivePercent(res.text, r.resistance) || !fiveTwoPlaces(inst.text, r.instability)) return false;
    // the glyphs' modifier, or the newest the panel changed it to (add)
    const std::string& resGlyphs = flips_[0].empty() ? figures_[RES_DELTA].text : flips_[0];
    const std::string& instGlyphs = flips_[1].empty() ? figures_[INST_DELTA].text : flips_[1];
    if (resWords == 1 && !fiveDelta(resLine.empty() ? resGlyphs : resLine, r.resistanceDelta)) return false;
    if (instWords == 1 && !fiveDelta(instLine.empty() ? instGlyphs : instLine, r.instabilityDelta)) return false;
    r.resistanceAdjusted = r.resistanceDelta != 0;
    if (figures_[VOLUME].settled && fiveVolume(figures_[VOLUME].text, v) && v > 0) r.scu = v;
    rock = r;
    return true;
}

std::string FiveSteadier::note() const {
    std::string out = "steady " + std::to_string(looks_) + " looks";
    const char* names[FIGURES] = {"m", "r", "i", "v", "rd", "id"};
    for (int k = 0; k < FIGURES; k++) {
        const Figure& f = figures_[k];
        if (f.looks == 0) continue;
        out += std::string(" ") + names[k] + "=" + f.text + (f.settled ? "" : "?") + "/" + std::to_string(f.looks);
    }
    std::string byLine;
    for (int k = 0; k < FIGURES; k++) {
        if (figures_[k].looks > 0 && figures_[k].byLine) byLine += std::string(byLine.empty() ? "" : ",") + names[k];
    }
    if (!byLine.empty()) out += " by line " + byLine;
    if (!labelled_.empty()) out += " by label " + labelled_;
    out += " w" + std::to_string(resWords_) + std::to_string(instWords_);
    for (int row = 0; row < 2; row++) {
        std::string modifier;
        const int glyphs = row == 0 ? resWords_ : instWords_;
        if ((glyphs < 0 || glyphs > 1) && wordsOf(row, modifier) >= 0)
            out += std::string(" line words ") + (row == 0 ? "r " : "i ") + (modifier.empty() ? "none" : modifier);
    }
    for (int row = 0; row < 2; row++) {
        if (!flips_[row].empty()) out += std::string(" changed ") + (row == 0 ? "rd " : "id ") + flips_[row];
    }
    if (!why_.empty()) out += " (" + why_ + ", " + std::to_string(restarts_) + " again)";
    if (doubted_) out += " glyphs doubted (" + std::to_string(doubts_) + ")";
    if (!doubtNote_.empty()) out += " doubt: " + doubtNote_;
    if (!held_.empty()) out += " held: " + held_;
    if (!lastRows_.empty()) out += "; lines" + lastRows_;
    return out;
}

}  // namespace SCMiner
