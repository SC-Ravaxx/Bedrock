// FiveTally: the plain tally of the line reader's reads that decides the 5.0 panel's figures - the port of
// simple_replay.py's tally() (the spec), function for function. No picture, no reader.

#include "FiveTally.h"

#include "DevSwitch.h"
#include "MiningAdvice.h"
#include "ScanPanel.h"   // (snapOreName)

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace SCMiner {

namespace {

// the ore's name of Raw Ice as the app writes it (snapOreName)
const char* const ICE = "Ice";

// A text as a row's figure: its value (the instability and the volume in hundredths) and the laser's modifier in
// front of it, where it fits the row's form
struct Figure {
    bool fits = false;
    int value = 0;
    bool modified = false;
    int modifier = 0;
    std::string numerals;   // the figure as written, where it fits
};

// how many numerals stand in a row from `at` on
size_t numeralsAt(const std::string& t, size_t at) {
    size_t n = 0;
    while (at + n < t.size() && t[at + n] >= '0' && t[at + n] <= '9') n++;
    return n;
}

int numberAt(const std::string& t, size_t at, size_t n) {
    int value = 0;
    for (size_t i = 0; i < n; i++) value = value * 10 + (t[at + i] - '0');
    return value;
}

// "N.NN" with `whole` numerals at most before its point, standing from `at` to the text's end, in hundredths
bool twoPlacesAt(const std::string& t, size_t at, size_t whole, int& hundredths) {
    const size_t n = numeralsAt(t, at);
    if (n < 1 || n > whole || at + n + 3 != t.size() || t[at + n] != '.' || numeralsAt(t, at + n + 1) != 2)
        return false;
    hundredths = numberAt(t, at, n) * 100 + numberAt(t, at + n + 1, 2);
    return true;
}

// The spec's forms, the text's spaces taken out first: MASS ^\d{1,5}$; RESISTANCE ^([+-]\d{1,3}%)?(\d{1,3})%$;
// INSTABILITY ^([+-]\d{1,3}%)?(\d{1,3}\.\d{2})$; the volume (\d{1,4}\.\d{2})SCU$ by line, ^\d{1,4}\.\d{2}$ by glyphs
Figure figureOf(int row, const std::string& text, bool byGlyphs) {
    std::string t;
    for (char c : text) {
        if (c != ' ') t += c;
    }
    Figure f;
    if (row == FiveReads::MASS) {
        const size_t n = numeralsAt(t, 0);
        f.fits = n >= 1 && n <= 5 && n == t.size();
        if (f.fits) f.value = numberAt(t, 0, n);
        if (f.fits) f.numerals = t;
        return f;
    }
    if (row == FiveReads::VOLUME) {
        if (byGlyphs) {
            f.fits = twoPlacesAt(t, 0, 4, f.value);
            if (f.fits) f.numerals = t;
            return f;
        }
        // (the label's letters may stand before it: the last four numerals before the point at most)
        static const std::string unit = "SCU";
        if (t.size() < 4 + unit.size() || t.compare(t.size() - unit.size(), unit.size(), unit) != 0) return f;
        t.erase(t.size() - unit.size());
        const size_t point = t.size() - 3;
        size_t from = point;
        while (from > 0 && point - from < 4 && t[from - 1] >= '0' && t[from - 1] <= '9') from--;
        f.fits = twoPlacesAt(t, from, 4, f.value);
        if (f.fits) f.numerals = t.substr(from);
        return f;
    }
    size_t at = 0;
    if (!t.empty() && (t[0] == '+' || t[0] == '-')) {
        const size_t n = numeralsAt(t, 1);
        if (n < 1 || n > 3 || 1 + n >= t.size() || t[1 + n] != '%') return f;
        f.modified = true;
        f.modifier = numberAt(t, 1, n) * (t[0] == '-' ? -1 : 1);
        at = n + 2;
    }
    if (row == FiveReads::RES) {
        const size_t n = numeralsAt(t, at);
        f.fits = n >= 1 && n <= 3 && at + n + 1 == t.size() && t[at + n] == '%';
        if (f.fits) f.value = numberAt(t, at, n);
        if (f.fits) f.numerals = t.substr(at, n);
    } else {
        f.fits = twoPlacesAt(t, at, 3, f.value);
        if (f.fits) f.numerals = t.substr(at);
    }
    return f;
}

// The bar is asked of the certainty as the log prints it, to four places: the log then replays what was decided
bool atBar(float certainty, double bar) {
    return std::lround((double)certainty * 10000.0) >= std::lround(bar * 10000.0);
}

bool sure(float certainty) {
    return atBar(certainty, FIVE_TALLY_SURE);
}

// '0.00 SCU' is the empty panel's volume - the game prints it before a rock's figures (a145519: its three reads held
// 15_251's 7.71 SCU unsettled) -, never a rock's: a volume read of it counts for nothing
bool emptyPanelVolume(int row, int value) {
    return row == FiveReads::VOLUME && value == 0;
}

// whether a line read of the row shows another figure than `value`, however sure
bool readsOtherwise(const FiveRowReads& reads, int row, int value) {
    for (const FiveLineRead* read : {&reads.line, &reads.label, &reads.twice, &reads.third}) {
        const Figure f = figureOf(row, read->text, false);
        if (f.fits && f.value != value) return true;
    }
    return false;
}

// the figures of the game's placeholder while it scans: 0 % and 0.00
bool placeholderShape(const int figure[3]) {
    return figure[FiveReads::RES] == 0 && figure[FiveReads::INST] == 0;
}

}  // namespace

bool FiveTally::Look::none() const {
    return std::all_of(std::begin(values), std::end(values), [](const std::vector<int>& v) { return v.empty(); });
}

FiveTally::Look FiveTally::readsOf(const FiveReads& look) {
    Look out;
    if (!look.seen) return out;
    for (int k = 0; k < FiveReads::ROWS; k++) {
        const FiveRowReads& row = look.rows[k];
        std::vector<int>& values = out.values[k];
        for (const FiveLineRead* read : {&row.line, &row.label, &row.twice, &row.third}) {
            if (read->text.empty() || !sure(read->certainty)) continue;
            Figure f = figureOf(k, read->text, false);
            if (!f.fits) continue;
            // the figure the row's pixels show counts in the read's place; a read they leave open counts for nothing
            if (!read->byPixels.empty()) {
                const Figure shown = figureOf(k, read->byPixels, false);
                if (!shown.fits) continue;
                f.value = shown.value;
            }
            if (emptyPanelVolume(k, f.value)) continue;
            values.push_back(f.value);
            if (f.modified) out.modifiers[k - FiveReads::RES].emplace_back(f.value, f.modifier);
        }
        // two readers alike: the glyph reader's value counts beside a line read of it, never alone
        if (!row.seen || !row.whole || row.text.empty()) continue;
        const Figure f = figureOf(k, row.text, true);
        if (f.fits && std::find(values.begin(), values.end(), f.value) != values.end()) values.push_back(f.value);
    }
    if (!look.ore.text.empty() && atBar(look.ore.certainty, FIVE_TALLY_ORE_SURE)) out.ore = snapOreName(look.ore.text);
    return out;
}

size_t FiveTally::leaderOf(const std::vector<Count>& counts) {
    size_t lead = 0;
    for (size_t i = 1; i < counts.size(); i++) {
        if (counts[i].reads > counts[lead].reads) lead = i;
    }
    return lead;
}

bool FiveTally::contradicts(const Look& now) {
    Pending next[3];
    int rows = 0;
    bool again = false;
    for (int k = 0; k < 3; k++) {
        const std::vector<int>& values = now.values[k];
        if (values.empty() || counts_[k].empty()) continue;
        const int lead = counts_[k][leaderOf(counts_[k])].value;
        if (std::find(values.begin(), values.end(), lead) != values.end()) continue;
        next[k].set = true;
        next[k].value = values.front();
        again = again || (pending_[k].set && pending_[k].value == next[k].value);
        rows++;
    }
    for (int k = 0; k < 3; k++) pending_[k] = next[k];
    return rows >= 2 || again;
}

void FiveTally::restart() {
    restarts_++;
    for (std::vector<Count>& counts : counts_) counts.clear();
    for (std::vector<Modifier>& modifiers : modifiers_) modifiers.clear();
    ores_.clear();
    for (Pending& p : pending_) p = Pending();
    stretch_++;
}

void FiveTally::clear() {
    restart();
    idle_ = 0;
}

int FiveTally::leadingMass() const {
    const std::vector<Count>& masses = counts_[FiveReads::MASS];
    return masses.empty() ? 0 : masses[leaderOf(masses)].value;
}

void FiveTally::count(const Look& now) {
    for (int k = 0; k < FiveReads::ROWS; k++) {
        const std::vector<int>& values = now.values[k];
        for (size_t i = 0; i < values.size(); i++) {
            auto at = std::find_if(counts_[k].begin(), counts_[k].end(),
                                   [&](const Count& c) { return c.value == values[i]; });
            if (at == counts_[k].end()) at = counts_[k].insert(at, Count{values[i], 0, 0});
            at->reads++;
            at->besideMass = at->besideMass || leadingMass() > 0;   // (the mass's row is counted first)
            // (a look counts once for a value: at its first read of it)
            if (std::find(values.begin(), values.begin() + (std::ptrdiff_t)i, values[i]) ==
                values.begin() + (std::ptrdiff_t)i)
                at->looks++;
        }
    }
    for (int row = 0; row < 2; row++) {
        for (const std::pair<int, int>& read : now.modifiers[row]) {
            auto at = std::find_if(modifiers_[row].begin(), modifiers_[row].end(), [&](const Modifier& m) {
                return m.value == read.first && m.modifier == read.second;
            });
            if (at == modifiers_[row].end()) at = modifiers_[row].insert(at, Modifier{read.first, read.second, 0});
            at->reads++;
        }
    }
    if (!now.ore.empty()) {
        auto at = std::find_if(ores_.begin(), ores_.end(), [&](const auto& ore) { return ore.first == now.ore; });
        if (at == ores_.end()) at = ores_.insert(at, {now.ore, 0});
        at->second++;
    }
}

bool FiveTally::settled(int row, int& value) const {
    const std::vector<Count>& counts = counts_[row];
    if (counts.empty()) return false;
    const size_t lead = leaderOf(counts);
    int runnerUp = 0;
    for (size_t i = 0; i < counts.size(); i++) {
        if (i != lead) runnerUp = (std::max)(runnerUp, counts[i].reads);
    }
    const Count& c = counts[lead];
    if (c.looks < FIVE_TALLY_LOOKS || c.reads < FIVE_TALLY_READS || runnerUp * FIVE_TALLY_LEAD > c.reads) return false;
    value = c.value;
    return true;
}

bool FiveTally::openingZero(const FiveReads& look) const {
    const auto opening = [&](int row) {
        const Count& lead = counts_[row][leaderOf(counts_[row])];
        return lead.value == 0 && !lead.besideMass && readsOtherwise(look.rows[row], row, 0);
    };
    return opening(FiveReads::RES) || opening(FiveReads::INST);
}

int FiveTally::modifierOf(int row, int value) const {
    const Modifier* most = nullptr;
    for (const Modifier& m : modifiers_[row]) {
        if (m.value == value && (!most || m.reads > most->reads)) most = &m;
    }
    return most ? most->modifier : 0;
}

bool FiveTally::given(const Look& now, RockStats& rock) const {
    int figure[3] = {0, 0, 0};
    for (int k = 0; k < 3; k++) {
        if (!settled(k, figure[k])) return false;
    }
    const bool inShape = placeholderShape(figure);
    if (inShape && !realRockInShape(figure[FiveReads::MASS]) && settledOre() != ICE) return false;
    // (0 % and 0.00 are those of every rock of ice: a look gives a rock in that shape where it reads its mass)
    bool read = false;
    for (int k = 0; k < 3; k++) {
        if (inShape && k != FiveReads::MASS) continue;
        read = read || std::find(now.values[k].begin(), now.values[k].end(), figure[k]) != now.values[k].end();
    }
    if (!read) return false;
    RockStats r;
    r.deltasRead = true;
    r.mass = (float)figure[FiveReads::MASS];
    r.resistance = (float)figure[FiveReads::RES];
    r.instability = (float)figure[FiveReads::INST] / 100.0f;
    r.resistanceDelta = (float)modifierOf(0, figure[FiveReads::RES]);
    r.instabilityDelta = (float)modifierOf(1, figure[FiveReads::INST]);
    r.resistanceAdjusted = r.resistanceDelta != 0;
    int volume = 0;
    if (settled(FiveReads::VOLUME, volume)) r.scu = (float)volume / 100.0f;
    rock = r;
    return true;
}

void FiveTally::learnPlaceholder() {
    int figure[3] = {0, 0, 0}, volume = 0;
    for (int k = 0; k < 3; k++) {
        if (!settled(k, figure[k])) return;
    }
    if (!placeholderShape(figure) || !settled(FiveReads::VOLUME, volume) || volume == 0) return;
    const int mass = figure[FiveReads::MASS];
    for (const Placeholder& p : placeholders_) {
        if (p.mass == mass && p.volume == volume) return;
    }
    const double kgPerScu = mass / (volume / 100.0);
    for (size_t i = 0; i < placeholders_.size() && kgPerScu_ == 0; i++) {
        const double other = placeholders_[i].mass / (placeholders_[i].volume / 100.0);
        if (placeholders_[i].volume != volume &&
            std::fabs(other - kgPerScu) <= FIVE_TALLY_PLACEHOLDER_SAME * (std::min)(other, kgPerScu))
            kgPerScu_ = (other + kgPerScu) / 2.0;
    }
    placeholders_.push_back({mass, volume});
}

bool FiveTally::realRockInShape(int mass) const {
    int volume = 0;
    if (kgPerScu_ == 0 || !settled(FiveReads::VOLUME, volume) || volume == 0) return false;
    const double scu = volume / 100.0;
    return std::fabs(mass - kgPerScu_ * scu) >
           FIVE_TALLY_PLACEHOLDER_FIT_KG + FIVE_TALLY_PLACEHOLDER_FIT_SHARE * kgPerScu_ * scu;
}

std::string FiveTally::settledOre() const {
    if (ores_.empty()) return std::string();
    size_t lead = 0;
    for (size_t i = 1; i < ores_.size(); i++) {
        if (ores_[i].second > ores_[lead].second) lead = i;
    }
    int runnerUp = 0;
    for (size_t i = 0; i < ores_.size(); i++) {
        if (i != lead) runnerUp = (std::max)(runnerUp, ores_[i].second);
    }
    const int reads = ores_[lead].second;
    if (reads < FIVE_TALLY_READS || runnerUp * FIVE_TALLY_LEAD > reads) return std::string();
    return ores_[lead].first;
}

bool FiveTally::asksOre(const FiveReads& look) const {
    if (!settledOre().empty()) return false;
    const Look now = readsOf(look);
    if (now.none()) return false;   // (a look without a read counts for nothing, its ore's name with it)
    const auto readsZero = [&](int row) {
        return std::find(now.values[row].begin(), now.values[row].end(), 0) != now.values[row].end();
    };
    int figure[3] = {0, -1, -1};
    const bool settledInShape =
        settled(FiveReads::RES, figure[FiveReads::RES]) && settled(FiveReads::INST, figure[FiveReads::INST]) &&
        placeholderShape(figure);
    return settledInShape || (readsZero(FiveReads::RES) && readsZero(FiveReads::INST));
}

bool FiveTally::add(const FiveReads& look, RockStats& rock) {
    const Look now = readsOf(look);
    counted_ = false;
    if (now.none()) {
        // (only the look that makes the row of looks without a read full restarts; the row counts no further)
        if (idle_ < FIVE_TALLY_NO_READ_LOOKS && ++idle_ == FIVE_TALLY_NO_READ_LOOKS) restart();
        return false;
    }
    idle_ = 0;
    const bool startsAgain = contradicts(now);
    if (startsAgain) restart();
    // (the look counts for its stretch where it starts it or leaves no row off its leader)
    counted_ = startsAgain ||
               std::none_of(std::begin(pending_), std::end(pending_), [](const Pending& p) { return p.set; });
    count(now);
    learnPlaceholder();
    RockStats settledRock;
    if (!given(now, settledRock)) return false;
    if (openingZero(look)) {
        restart();
        counted_ = true;
        count(now);
        if (!given(now, settledRock)) return false;
    }
    rock = settledRock;
    return true;
}

FiveTally::State FiveTally::state() const {
    State out;
    for (int k = 0; k < FiveReads::ROWS; k++) {
        for (const Count& c : counts_[k]) out.counts[k].push_back({c.value, c.reads, c.looks});
        int value = 0;
        if (settled(k, value)) out.settled[k] = value;
    }
    out.idle = idle_;
    out.restarts = restarts_;
    out.kgPerScu = kgPerScu_;
    out.ore = settledOre();
    return out;
}

bool fiveTallyFigure(int row, const std::string& text, std::string& figure) {
    const Figure f = figureOf(row, text, false);
    if (f.fits) figure = f.numerals;
    return f.fits;
}

bool fiveTallyDecides() {
    static const bool on = [] {
        const char* set = DEV_ENV("SCMINER_FIVE_TALLY");
        return !set || std::atoi(set) > 0;
    }();
    return on;
}

}  // namespace SCMiner
