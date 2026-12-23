// The Missions window's Database - see MissionBook.h
#include "MissionBook.h"

#include <algorithm>
#include <map>
#include <set>

#include "CraftingData.h"

namespace SCMiner {
namespace MissionBook {
namespace {

// Letters and figures only, in lower case - the way the windows' finders
// compare (foldForSearch): "eradicate uee" finds "Eradicate UEE Threat: [target]"
std::string fold(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c >= 'A' && c <= 'Z') out += (char)(c - 'A' + 'a');
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (unsigned char)c >= 0x80) out += c;
    }
    return out;
}

// What is typed as the words looked for, as the windows' finders take it
// (searchWords): cut at the blanks, each folded; one that folds to nothing
// asks for nothing
std::vector<std::string> wordsOf(const std::string& typed) {
    std::vector<std::string> words;
    size_t from = 0;
    while (from < typed.size()) {
        while (from < typed.size() && (typed[from] == ' ' || typed[from] == '\t')) from++;
        size_t to = from;
        while (to < typed.size() && typed[to] != ' ' && typed[to] != '\t') to++;
        const std::string word = fold(typed.substr(from, to - from));
        if (!word.empty()) words.push_back(word);
        from = to;
    }
    return words;
}

// A title's place in the list: its letters and figures, case aside, the
// game's slots left out - "[target] Elimination" among the E's of its words
// would be found nowhere
std::string sortKey(const std::string& title) {
    std::string out;
    int depth = 0;
    for (char c : title) {
        if (c == '[') depth++;
        else if (c == ']') depth = (std::max)(0, depth - 1);
        else if (!depth && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ')) out += c;
        else if (!depth && c >= 'A' && c <= 'Z') out += (char)(c - 'A' + 'a');
        else if (!depth && (unsigned char)c >= 0x80) out += c;
    }
    const size_t first = out.find_first_not_of(' ');
    if (first != std::string::npos) return out.substr(first);
    // nothing but slots - "[Title]", a name only the game gives: after the rest
    std::string inner = "~";
    for (char c : title) {
        if (c >= 'A' && c <= 'Z') inner += (char)(c - 'A' + 'a');
        else if (c != '[' && c != ']') inner += c;
    }
    return inner;
}

unsigned systemsOf(const std::string& where) {
    unsigned mask = 0;
    if (where.find("Stanton") != std::string::npos) mask |= 1;
    if (where.find("Pyro") != std::string::npos) mask |= 2;
    if (where.find("Nyx") != std::string::npos) mask |= 4;
    return mask;
}

int rankStep(int contract) {
    const RepContract& c = REP_CONTRACTS[contract];
    return c.ladder >= 0 ? c.rank : -1;
}

// The award of a contract on one ladder, -1 when it awards nothing there
long long awardOn(int contract, int ladder) {
    const RepContract& c = REP_CONTRACTS[contract];
    for (int k = c.awardFirst; k < c.awardFirst + c.awardCount; k++) {
        if (REP_AWARDS[k].ladder == ladder) return REP_AWARDS[k].amount;
    }
    return -1;
}

// The least and the most of one of the facts over a mission's contracts
Span spanOf(const MissionEntry& mission, uint16_t MissionFacts::*minutes) {
    const auto ends = std::minmax_element(mission.contracts.begin(), mission.contracts.end(), [&](int a, int b) {
        return MISSION_FACTS[a].*minutes < MISSION_FACTS[b].*minutes;
    });
    return {MISSION_FACTS[*ends.first].*minutes, MISSION_FACTS[*ends.second].*minutes};
}

std::vector<MissionEntry> build() {
    // Which CRAFT_SOURCES rows are a mission's, by its title and outfit: the
    // planner's rows are one per contract and blueprint
    std::map<std::string, std::vector<int>> craft;
    for (int i = 0; i < CRAFT_SOURCE_COUNT; i++) {
        craft[std::string(CRAFT_SOURCES[i].title) + '\x1f' + CRAFT_SOURCES[i].faction].push_back(i);
    }
    std::map<std::string, size_t> at;   // title and outfit -> entry
    std::vector<MissionEntry> out;
    for (int i = 0; i < REP_CONTRACT_COUNT; i++) {
        const RepContract& c = REP_CONTRACTS[i];
        const MissionFacts& f = MISSION_FACTS[i];
        if (!*c.title || !f.offered) continue;
        const std::string key = std::string(c.title) + '\x1f' + f.contractor;
        auto found = at.find(key);
        if (found == at.end()) {
            found = at.emplace(key, out.size()).first;
            out.emplace_back();
            out.back().title = c.title;
            out.back().contractor = f.contractor;
        }
        out[found->second].contracts.push_back(i);
    }
    for (MissionEntry& e : out) {
        std::stable_sort(e.contracts.begin(), e.contracts.end(),
                         [](int a, int b) { return rankStep(a) < rankStep(b); });
        e.lowest = e.contracts.front();
        e.type = MISSION_FACTS[e.lowest].type;
        std::vector<std::string> places, regions;
        bool everywhere = false;   // a contract of it runs in Pyro as a whole
        for (int i : e.contracts) {
            const MissionFacts& f = MISSION_FACTS[i];
            e.legal |= f.illegal ? 2 : 1;
            e.systems |= systemsOf(f.where);
            const std::string where = f.where;
            const size_t colon = where.find(": ");
            const std::string system = colon == std::string::npos ? where : where.substr(0, colon);
            size_t from = 0;
            while (from < system.size()) {
                const size_t comma = system.find(", ", from);
                const std::string one = system.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
                if (!one.empty() && std::find(places.begin(), places.end(), one) == places.end()) places.push_back(one);
                if (comma == std::string::npos) break;
                from = comma + 2;
            }
            if (colon != std::string::npos) {
                const std::string region = where.substr(colon + 2);
                if (std::find(regions.begin(), regions.end(), region) == regions.end()) regions.push_back(region);
            } else if (systemsOf(where) & 2) {
                everywhere = true;
            }
        }
        // the systems in the game's own order, Stanton, Pyro, Nyx
        static const char* const ORDER[] = {"Stanton", "Pyro", "Nyx"};
        for (const char* name : ORDER) {
            if (std::find(places.begin(), places.end(), name) == places.end()) continue;
            if (!e.where.empty()) e.where += ", ";
            e.where += name;
        }
        if (!everywhere) {
            for (const std::string& region : regions) {
                if (!e.regions.empty()) e.regions += ", ";
                e.regions += region;
            }
        }
        // what a run adds: on the ladder of the rank it asks for, else on the
        // first ladder it awards on
        const RepContract& low = REP_CONTRACTS[e.lowest];
        int ladder = low.ladder;
        if (ladder < 0 || awardOn(e.lowest, ladder) < 0) {
            ladder = low.awardCount ? REP_AWARDS[low.awardFirst].ladder : -1;
        }
        e.gainLadder = ladder;
        bool first = true;
        for (int i : e.contracts) {
            const long long a = ladder >= 0 ? awardOn(i, ladder) : -1;
            if (a < 0) continue;
            e.gainLow = first ? a : (std::min)(e.gainLow, a);
            e.gainHigh = first ? a : (std::max)(e.gainHigh, a);
            first = false;
            const RepContract& c = REP_CONTRACTS[i];
            for (int k = c.awardFirst; k < c.awardFirst + c.awardCount; k++) {
                const RepAward& w = REP_AWARDS[k];
                if (w.ladder == ladder) continue;
                auto other = std::find_if(e.others.begin(), e.others.end(),
                                          [&](const MissionEntry::Other& o) { return o.ladder == w.ladder; });
                if (other == e.others.end()) e.others.push_back({w.ladder, w.amount, w.amount});
                else {
                    other->low = (std::min)(other->low, (long long)w.amount);
                    other->high = (std::max)(other->high, (long long)w.amount);
                }
            }
        }
        if (first) e.gainLadder = -1;
        // the blueprints its contracts pay out, each once
        auto rows = craft.find(e.title + '\x1f' + e.contractor);
        if (rows != craft.end()) {
            e.craftSource = rows->second.front();
            std::set<std::string> items;
            for (int r : rows->second) {
                const CraftSource& s = CRAFT_SOURCES[r];
                for (int k = s.poolFirst; k < s.poolFirst + s.poolCount; k++) items.insert(CRAFT_POOL_ITEMS[k]);
                for (int o = s.otherFirst; o < s.otherFirst + s.otherCount; o++) {
                    const CraftPoolRun& run = CRAFT_OTHER_POOLS[o];
                    for (int k = run.first; k < run.first + run.count; k++) items.insert(CRAFT_POOL_ITEMS[k]);
                }
            }
            e.recipes = (int)items.size();
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const MissionEntry& a, const MissionEntry& b) {
        const std::string ka = sortKey(a.title), kb = sortKey(b.title);
        if (ka != kb) return ka < kb;
        return a.contractor < b.contractor;
    });
    return out;
}

}  // namespace

const std::vector<MissionEntry>& all() {
    static const std::vector<MissionEntry> entries = build();
    return entries;
}

Terms termsOf(const MissionEntry& mission) {
    Terms out;
    out.cooldown = spanOf(mission, &MissionFacts::cooldown);
    out.abandon = spanOf(mission, &MissionFacts::abandonCd);
    out.onceOnly = std::all_of(mission.contracts.begin(), mission.contracts.end(),
                               [](int i) { return MISSION_FACTS[i].onceOnly; });
    return out;
}

std::optional<long long> blockLeft(const RepContract& contract, long long finished, long long now) {
    constexpr long long TOLD_PAST_END = 60;
    const long long block = 60LL * MISSION_FACTS[&contract - REP_CONTRACTS].cooldown;
    const long long left = finished + block - now;
    if (!block || left <= -TOLD_PAST_END) return std::nullopt;
    return left;
}

std::string shownTitle(const std::string& title) {
    // the same slots as fillSlots in the windows
    static const struct { const char* slot; const char* shown; } SLOTS[] = {
        {"[DEFENDLOCATIONWRAPPERLOCATION]", "[location]"},
        {"[LOCATION|ADDRESS]", "[location]"},
        {"[LOCATION|NAME]", "[location]"},
        {"[DESTINATION|NAME]", "[destination]"},
        {"[TARGETNAME|LAST]", "[target]"},
        {"[TARGETNAME]", "[target]"},
        {"[LOCATION]", "[location]"},
        {"[OBJECTS]", "[objects]"},
        {"[SHIP]", "[ship]"},
        {"[REPUTATIONRANK]", "[rank]"},
        {"[CARGOGRADETOKEN]", "[cargo grade]"},
    };
    std::string out = title;
    for (const auto& s : SLOTS) {
        const std::string slot = s.slot, shown = s.shown;
        for (size_t at = out.find(slot); at != std::string::npos; at = out.find(slot, at + shown.size())) {
            out.replace(at, slot.size(), shown);
        }
    }
    return out;
}

std::vector<int> pick(const Filter& filter) {
    const std::vector<MissionEntry>& entries = all();
    const std::vector<std::string> words = wordsOf(filter.query);
    std::vector<int> out;
    for (int i = 0; i < (int)entries.size(); i++) {
        const MissionEntry& e = entries[(size_t)i];
        if (e.systems && !(e.systems & filter.systems)) continue;
        if (!filter.contractors.empty() &&
            std::find(filter.contractors.begin(), filter.contractors.end(), e.contractor) == filter.contractors.end()) {
            continue;
        }
        if (!filter.type.empty() && e.type != filter.type) continue;
        if (filter.legal == 1 && !(e.legal & 1)) continue;
        if (filter.legal == 2 && !(e.legal & 2)) continue;
        if (!words.empty()) {
            // every word in one field or another: "headhunters mercs" is
            // Headhunters' Defend [location] From Mercs
            std::string fields[] = {shownTitle(e.title), e.contractor, e.type, e.where, e.regions};
            for (std::string& field : fields) field = fold(field);
            bool every = true;
            for (const std::string& word : words) {
                bool found = false;
                for (const std::string& field : fields) found = found || field.find(word) != std::string::npos;
                if (!found) {
                    every = false;
                    break;
                }
            }
            if (!every) continue;
        }
        out.push_back(i);
    }
    return out;
}

std::string rankName(int contract) {
    if (contract < 0 || contract >= REP_CONTRACT_COUNT) return "";
    const RepContract& c = REP_CONTRACTS[contract];
    if (c.ladder < 0 || c.ladder >= REP_LADDER_COUNT || c.rank < 0) return "";
    const RepLadder& lad = REP_LADDERS[c.ladder];
    if (c.rank >= lad.count) return "";
    return REP_RANKS[lad.first + c.rank].name;
}

std::vector<int> career(int contract) {
    std::vector<int> out;
    if (contract < 0 || contract >= REP_CONTRACT_COUNT) return out;
    const uint16_t handler = MISSION_FACTS[contract].handler;
    std::set<std::pair<int, std::string>> seen;
    for (int i = 0; i < REP_CONTRACT_COUNT; i++) {
        if (MISSION_FACTS[i].handler != handler || !*REP_CONTRACTS[i].title) continue;
        if (!seen.insert({rankStep(i), REP_CONTRACTS[i].title}).second) continue;
        out.push_back(i);
    }
    std::stable_sort(out.begin(), out.end(), [](int a, int b) { return rankStep(a) < rankStep(b); });
    return out;
}

namespace {
std::vector<std::string> mostFirst(std::string MissionEntry::*field) {
    std::map<std::string, int> count;
    for (const MissionEntry& e : all()) {
        if (!(e.*field).empty()) count[e.*field]++;
    }
    std::vector<std::pair<std::string, int>> order(count.begin(), count.end());
    std::stable_sort(order.begin(), order.end(),
                     [](const std::pair<std::string, int>& a, const std::pair<std::string, int>& b) {
                         return a.second > b.second;
                     });
    std::vector<std::string> out;
    for (const auto& o : order) out.push_back(o.first);
    return out;
}
}  // namespace

std::vector<std::string> contractors() { return mostFirst(&MissionEntry::contractor); }
std::vector<std::string> types() { return mostFirst(&MissionEntry::type); }

}  // namespace MissionBook
}  // namespace SCMiner
