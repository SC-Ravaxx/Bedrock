// FiveListRule: the plain rule that decides the 5.0 panel's composition list in the stretch of the figures' tally -
// the port of list_replay.py's list_reading() and list_rule() (the spec), function for function. No picture, no
// reader.

#include "FiveListRule.h"

#include "FiveListSum.h"
#include "PanelFive.h"
#include "RockContents.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace SCMiner {

namespace {

const char* const INERT = "Inert";

// One row as a line of a list, as readFiveContents takes it: its share and name (fiveListByLine) and, an ore's, its
// quality - the row's last word of three or four numerals; false where the row reads none
bool lineOf(const std::string& row, FiveListEntry& line) {
    float share = 0;
    if (!fiveListByLine(row, share, line.ore)) return false;
    line.share = (int)std::lround((double)share * 100.0);
    line.quality = 0;
    if (line.ore == INERT) return true;
    const size_t end = row.find_last_not_of(' ');
    if (end == std::string::npos) return false;
    size_t from = row.find_last_not_of("0123456789", end);
    from = from == std::string::npos ? 0 : from + 1;
    const size_t numerals = end + 1 - from;
    if (numerals < 3 || numerals > 4) return false;
    line.quality = std::atoi(row.substr(from, numerals).c_str());
    return true;
}

// The shares are cut off after their second place: a list of n lines that is the whole rock adds up to 100 less a
// hundredth a line, to 100 (RockContents.cpp's sumIsTheRock, in hundredths)
bool sumIsTheRock(int hundredths, size_t lines) {
    return hundredths >= 10000 - (int)lines && hundredths <= 10000;
}

// The walk of a look's rows from the top (readFiveContents' byLine): open while every row reads and the shares fall
// short of the rock, done where they add up to it, none where a row does not read or they pass it
enum class Walk { Open, Done, None };

Walk walk(const std::vector<FiveListRowRead>& rows, FiveList& lines) {
    lines.clear();
    int sum = 0;
    for (const FiveListRowRead& row : rows) {
        FiveListEntry line;
        if (!lineOf(row.text, line)) return Walk::None;
        lines.push_back(line);
        sum += line.share;
        if (sumIsTheRock(sum, lines.size())) return Walk::Done;
        if (sum > 10000) return Walk::None;
    }
    return Walk::Open;
}

// Whether a list counts: its shares add up, every quality is one of its ore's values (contentsHold), and it is not
// the scan's stand-in, the inert rest alone
bool holds(const FiveList& list) {
    bool standIn = true;
    int sum = 0;
    for (const FiveListEntry& line : list) {
        sum += line.share;
        if (line.ore == INERT) {
            if (line.quality != 0) return false;
            continue;
        }
        standIn = false;
        if (!qualityOfOre(line.ore, line.quality)) return false;
    }
    return !standIn && sumIsTheRock(sum, list.size());
}

}  // namespace

FiveList fiveListReading(const std::vector<FiveListRowRead>& rows) {
    FiveList lines;
    if (walk(rows, lines) != Walk::Done || !holds(lines)) lines.clear();
    return lines;
}

bool fiveListWalkOpen(const std::vector<FiveListRowRead>& rows) {
    FiveList lines;
    return walk(rows, lines) == Walk::Open;
}

std::string fiveListKey(const FiveList& list) {
    std::string key;
    char part[96];
    for (const FiveListEntry& line : list) {
        std::snprintf(part, sizeof(part), "%s:%d.%02d:%d;", line.ore == INERT ? "-" : line.ore.c_str(),
                      line.share / 100, line.share % 100, line.quality);
        key += part;
    }
    return key;
}

RockContents fiveListContents(const FiveList& list) {
    RockContents out;
    for (const FiveListEntry& line : list) {
        RockPartRead part;
        part.inert = line.ore == INERT;
        if (!part.inert) part.ore = line.ore;
        part.percent = (float)(line.share / 100.0);
        part.quality = line.quality;
        out.parts.push_back(part);
    }
    contentsHold(out);
    out.note = "5.0: by the tally's stretch";
    return out;
}

bool FiveListRule::asks(int stretch, bool counted, int mass) const {
    return counted && mass > 0 && (stretch != stretch_ || mass != mass_ || proved_.empty());
}

void FiveListRule::count(const FiveList& reading) {
    auto at = std::find_if(counts_.begin(), counts_.end(), [&](const Count& c) { return c.list == reading; });
    if (at == counts_.end()) at = counts_.insert(at, Count{reading, 0});
    at->readings++;
}

FiveList FiveListRule::settled() const {
    if (counts_.empty()) return {};
    size_t lead = 0;
    for (size_t i = 1; i < counts_.size(); i++) {
        if (counts_[i].readings > counts_[lead].readings) lead = i;
    }
    int runnerUp = 0;
    for (size_t i = 0; i < counts_.size(); i++) {
        if (i != lead) runnerUp = (std::max)(runnerUp, counts_[i].readings);
    }
    const Count& c = counts_[lead];
    if (c.readings < FIVE_LIST_READINGS || runnerUp * FIVE_LIST_LEAD > c.readings) return {};
    return c.list;
}

bool FiveListRule::saysKept(const FiveList& reading, int mass) const {
    const auto kept = kept_.find(mass);
    return mass > 0 && kept != kept_.end() && kept->second == reading;
}

// The bar is asked of the lead as the log prints it, to three places: the log then replays what was decided
bool FiveListRule::provedBySum(const FiveListSummed& summed) {
    return summed.looks > 0 && !summed.list.empty() &&
           std::lround(summed.lead * 1000.0) >= std::lround(FIVE_LIST_SUM_BAR * 1000.0) && holds(summed.list);
}

const FiveList& FiveListRule::add(const FiveListReads& look) {
    const bool asked = asks(look.stretch, look.counted, look.mass);
    if (look.stretch != stretch_ || look.mass != mass_) {
        counts_.clear();
        proved_.clear();
        stretch_ = look.stretch;
        mass_ = look.mass;
    }
    if (asked) {
        const FiveList reading = fiveListReading(look.rows);
        if (!reading.empty()) {
            count(reading);
            if (saysKept(reading, look.mass)) proved_ = reading;
        }
        if (provedBySum(look.summed)) proved_ = look.summed.list;
    }
    list_ = proved_.empty() ? settled() : proved_;
    if (!list_.empty() && look.mass > 0) kept_[look.mass] = list_;
    return list_;
}

void FiveListView::gone() {
    stretch_ = -1;
    list_.clear();
}

void FiveListView::given(int stretch) {
    if (stretch != stretch_) list_.clear();
    stretch_ = stretch;
}

const FiveList& FiveListView::look(bool rockOnView, int stretch, const FiveList& list) {
    if (rockOnView && stretch == stretch_) list_ = list;
    return list_;
}

}  // namespace SCMiner
