// Places by the names the log gives them - route starts, quantum destinations,
// terminal codes - with the ore tables' location under each, and the place a
// rock scan is sent with (rockPlace).
#include "GamePlaces.h"
#include "MiningLocations.h"
#include "TextTools.h"
#include <cctype>
#include <cstring>
#include <regex>
#include <vector>

namespace SCMiner {
namespace {

bool startsWith(std::string_view s, std::string_view head) {
    return s.size() >= head.size() && TextTools::sameAscii(s.substr(0, head.size()), head);
}

// The named places. Where the ore tables list the place, its spelling
// there; where they do not (a city, a station, a gas giant), no ore
// location - the filter then falls back to the system.
// surface: 1 on the body (a city counts - there is ground under it), 0 in
// space. On a body the 2,000 family of signatures is harvestables as much
// as salvage; out in space it is salvage alone.
struct Named { const char* name; const char* system; const char* ore; int surface; };
const Named NAMED[] = {
    // Stanton: planets and moons
    {"Hurston", "Stanton", "Hurston", 1},       {"Aberdeen", "Stanton", "Aberdeen", 1},
    {"Arial", "Stanton", "Arial", 1},           {"Ita", "Stanton", "Ita", 1},
    {"Magda", "Stanton", "Magda", 1},           {"Crusader", "Stanton", "", 0},
    {"Cellin", "Stanton", "Cellin", 1},         {"Daymar", "Stanton", "Daymar", 1},
    {"Yela", "Stanton", "Yela", 1},             {"ArcCorp", "Stanton", "", 1},
    {"Lyria", "Stanton", "Lyria", 1},           {"Wala", "Stanton", "Wala", 1},
    {"microTech", "Stanton", "microTech", 1},   {"Calliope", "Stanton", "Calliope", 1},
    {"Clio", "Stanton", "Clio", 1},             {"Euterpe", "Stanton", "Euterpe", 1},
    // Stanton: cities and stations. Grim HEX sits in Yela's belt, where
    // the rocks are; the rest have nothing to mine within reach.
    {"Lorville", "Stanton", "", 1},             {"Area18", "Stanton", "", 1},
    {"Orison", "Stanton", "", 1},               {"New Babbage", "Stanton", "", 1},
    {"Everus Harbor", "Stanton", "", 0},        {"Seraphim Station", "Stanton", "", 0},
    {"Port Tressler", "Stanton", "", 0},        {"Baijini Point", "Stanton", "", 0},
    {"Grim HEX", "Stanton", "Yela Asteroid Belt", 0},
    {"Aaron Halo", "Stanton", "Aaron Halo", 0}, {"Yela Asteroid Belt", "Stanton", "Yela Asteroid Belt", 0},
    // Pyro: the ore tables name the bodies by their number
    {"Pyro I", "Pyro", "Pyro I", 1},            {"Monox", "Pyro", "Pyro II (Monox)", 1},
    {"Bloom", "Pyro", "Pyro III (Bloom)", 1},   {"Pyro IV", "Pyro", "Pyro IV", 1},
    {"Pyro V", "Pyro", "", 0},                  {"Ignis", "Pyro", "Pyro V-a (Ignis)", 1},
    {"Vatra", "Pyro", "Pyro V-b (Vatra)", 1},   {"Adir", "Pyro", "Pyro V-c (Adir)", 1},
    {"Fairo", "Pyro", "Pyro V-d (Fairo)", 1},   {"Fuego", "Pyro", "Pyro V-e (Fuego)", 1},
    {"Vuur", "Pyro", "Pyro V-f (Vuur)", 1},     {"Terminus", "Pyro", "Pyro VI (Terminus)", 1},
    {"Checkmate", "Pyro", "", 0},               {"Ruin Station", "Pyro", "", 0},
    {"Orbituary", "Pyro", "", 0},               {"Gaslight", "Pyro", "", 0},
    {"Patch City", "Pyro", "", 0},              {"Rod's Fuel 'N Supplies", "Pyro", "", 0},
    {"Dudley & Daughters", "Pyro", "", 0},      {"Starlight Service Station", "Pyro", "", 0},
    {"Megumi Refueling", "Pyro", "", 0},        {"Endgame", "Pyro", "", 0},
    {"Rustbucket", "Pyro", "", 0},              {"Shepherd's Rest", "Pyro", "", 0},
    {"Terminus Ring", "Pyro", "Terminus Ring", 0},
    // ...and its asteroid clusters at the Lagrange points, the RABs and the
    // RMBs, which the tables have under one heading: one entry for them all,
    // for picking by hand. The log names them otherwise - "PYR2 L4",
    // "Asteroid Cluster" - see below.
    {"Asteroid clusters", "Pyro", "Pyro Deep Space Asteroids", 0},
    // Nyx
    {"Levski", "Nyx", "", 1},                   {"Delamar", "Nyx", "", 1},
    {"QV Breaker Station", "Nyx", "", 0},       {"Glaciem Ring", "Nyx", "Glaciem Ring", 0},
    {"Keeger Belt", "Nyx", "Keeger Belt", 0},
    // Nyx I (5.0): rocks of its own, with signatures of their own
    // (PLACE_SIGNATURES), which the ore tables do not list
    {"Nyx I", "Nyx", "Nyx I", 1},
    // ...and its first Lagrange point (5.0), where People's Service Station
    // Delta stands (MOVED) beside an asteroid cluster and a gas cloud; no
    // ore table lists it, and 5.0's data gives Nyx asteroid fields only in
    // the Glaciem Ring and the Keeger Belt (hpp_nyx_glaciemring,
    // hpp_nyx_keegerbelt)
    {"Nyx I L1", "Nyx", "", 0},
};

// Stations that stand somewhere else from a generation of the game on.
// People's Service Station Delta (Nyx_SocialStation_002, star map record
// asteroidclusterbase_nyx_social_keeger_002, container rs_asmbl_keeger_02)
// stood in the Keeger Belt with Alpha (001), Theta (003) and Lambda (004):
// in 4.10.3 all four segments keeger_segment_social_00N of nyxsystem.socpak
// lie 48.0 Gm from Nyx. 5.0 (PTU 13215521) took Delta's segment out of the
// tree and put the same station at the new Lagrange point Nyx I L1
// (lagrangepoints/nyx1_l1.socpak), 7.49 Gm out and 28,400 km from Nyx I;
// the other three stand in the belt as before.
struct Moved { const char* station; const char* code; const char* marker; int from; const char* place; };
const Moved MOVED[] = {
    {"People's Service Station Delta", "AsteroidClusterBase_Nyx_Social_Keeger_002", "rs_asmbl_keeger_02", 5, "Nyx I L1"},
};

// The station a name of it stands for (its own name, its terminals' code or
// its quantum marker), where `generation` has it moved - or nullptr
const Moved* moved(std::string_view name, int generation) {
    for (const Moved& m : MOVED) {
        if (generation >= m.from && (TextTools::sameAscii(name, m.station) || TextTools::sameAscii(name, m.code) ||
                                     TextTools::sameAscii(name, m.marker))) {
            return &m;
        }
    }
    return nullptr;
}

// The Keeger Belt's People's Service Stations by their terminals' code: the
// star map's asteroidclusterbase_nyx_social_keeger_00N, named
// @Nyx_SocialStation_00N (global.ini of 4.10.3 and 5.0)
struct CodedStation { const char* code; const char* station; };
const CodedStation CODED_STATIONS[] = {
    {"AsteroidClusterBase_Nyx_Social_Keeger_001", "People's Service Station Alpha"},
    {"AsteroidClusterBase_Nyx_Social_Keeger_002", "People's Service Station Delta"},
    {"AsteroidClusterBase_Nyx_Social_Keeger_003", "People's Service Station Theta"},
    {"AsteroidClusterBase_Nyx_Social_Keeger_004", "People's Service Station Lambda"},
};

// The tables' note on a Lagrange group lists its points - "HUR-L1,
// HUR-L4" - and `key` ("HUR-L1") is one of them
bool listsPoint(const std::string& note, const std::string& key) {
    size_t at = 0;
    while ((at = note.find(key, at)) != std::string::npos) {
        const size_t end = at + key.size();
        const bool starts = at == 0 || note[at - 1] == ',' || note[at - 1] == ' ';
        if (starts && (end == note.size() || note[end] == ',' || note[end] == ' ')) return true;
        at = end;
    }
    return false;
}

// Stanton's planets I to IV by the codes its Lagrange points go by
constexpr const char* STANTON_PLANETS[] = {"HUR", "CRU", "ARC", "MIC"};

// "HUR-L1", "hur l1", "HUR-L1 Green Glade Station" -> "HUR-L1", the point
// the way the tables' notes spell it; "" for none. `pyroToo` takes Pyro's
// points as well ("PYR2 L4" -> "PYR2-L4")
std::string lagrangeKey(std::string_view name, bool pyroToo) {
    static const std::regex stanton(R"(^(HUR|CRU|ARC|MIC)[- ]?L([1-5])\b)", std::regex::icase);
    static const std::regex withPyro(R"(^(HUR|CRU|ARC|MIC|PYR[1-6])[- ]?L([1-5])\b)", std::regex::icase);
    std::cmatch m;
    const std::string text(name);
    if (!std::regex_search(text.c_str(), m, pyroToo ? withPyro : stanton)) return "";
    std::string key = m[1].str();
    for (char& c : key) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return key + "-L" + m[2].str();
}

// The first Lagrange group of the ore tables, among the rows `taken`
// accepts, whose note lists `key` ("HUR-L1, HUR-L4") - or nullptr
const OreLocation* lagrangeGroup(const std::string& key, bool (*taken)(const OreLocation&)) {
    for (const auto& row : ORE_LOCATIONS) {
        if (std::strcmp(row.kind, "lagrange") == 0 && taken(row) && listsPoint(row.note, key)) return &row;
    }
    return nullptr;
}

// "HUR-L1", "HUR L1", "HUR-L1 Green Glade Station" -> the ore tables'
// Lagrange group, read off their own notes ("HUR-L1, HUR-L4" under
// "Lagrange A"), so the data stays the one authority
GamePlace lagrange(std::string_view name) {
    const std::string key = lagrangeKey(name, false);
    if (key.empty()) return {};
    GamePlace place{key, "Stanton", "", 0};
    const OreLocation* group =
        lagrangeGroup(key, [](const OreLocation& row) { return std::strcmp(row.system, "Stanton") == 0; });
    if (group) place.oreLocation = group->location;
    return place;
}

// Pyro's Lagrange points hold asteroid clusters, and the ore tables put
// every Pyro cluster, RAB and RMB under one heading
const char* const PYRO_CLUSTERS = "Pyro Deep Space Asteroids";

// Pyro's rest stops by the point they stand at, as UEX lists them ("Monox
// Lagrange Point 4" is Checkmate, Ruin Station orbits Terminus)
struct PyroStop { int planet; const char* point; const char* name; };
const PyroStop PYRO_STOPS[] = {{2, "L4", "Checkmate"},          {3, "L1", "Starlight Service Station"},
                               {3, "L3", "Patch City"},         {3, "LEO", "Orbituary"},
                               {5, "L2", "Gaslight"},           {5, "L4", "Rod's Fuel 'N Supplies"},
                               {5, "L5", "Rat's Nest"},         {6, "L3", "Endgame"},
                               {6, "L4", "Dudley & Daughters"}, {6, "L5", "Megumi Refueling"},
                               {6, "LEO", "Ruin Station"}};

std::string systemOfAbbreviation(std::string_view s) {
    if (TextTools::sameAscii(s, "stan") || TextTools::sameAscii(s, "stanton")) return "Stanton";
    if (TextTools::sameAscii(s, "pyro")) return "Pyro";
    if (TextTools::sameAscii(s, "nyx")) return "Nyx";
    if (TextTools::sameAscii(s, "castra")) return "Castra";
    if (TextTools::sameAscii(s, "magnus")) return "Magnus";
    if (TextTools::sameAscii(s, "terra")) return "Terra";
    return "";
}

// Where a jump point leads. The two between Stanton and Nyx kept the names
// of an older plan: the one in Stanton is named for Magnus, the one in Nyx
// for Castra (rs_ext_stan-magnus_jp1, rs_ext_nyx-castra_jp1, and the
// gateways' codes RR_JP_StantonMagnus, RR_JP_NyxCastra). The game's files
// put the Nyx Gateway (Stanton_Nyx_JPStation) at the first and the Stanton
// Gateway (Nyx_Stanton_JPStation) at the second (4.10.2), and neither
// Magnus nor Castra can be reached: each leads to the other of the two.
std::string leadsTo(const std::string& from, const std::string& named) {
    if (TextTools::sameAscii(from, "Stanton") && TextTools::sameAscii(named, "Magnus")) return "Nyx";
    if (TextTools::sameAscii(from, "Nyx") && TextTools::sameAscii(named, "Castra")) return "Stanton";
    return named;
}

// "rs_ext_nyx-pyro_jp1" / "LOC_rs_ext_stan-magnus_jp1" -> (from, to)
bool jumpPoint(std::string_view name, std::string* from, std::string* to) {
    static const std::regex form(R"(rs_ext_([a-z]+)-([a-z]+)_jp)", std::regex::icase);
    std::cmatch m;
    const std::string text(name);
    if (!std::regex_search(text.c_str(), m, form)) return false;
    const std::string a = systemOfAbbreviation(m[1].str()), b = systemOfAbbreviation(m[2].str());
    if (a.empty() || b.empty()) return false;
    if (from) *from = a;
    if (to) *to = leadsTo(a, b);
    return true;
}

}  // namespace

const std::vector<GamePlace>& minablePlaces() {
    static const std::vector<GamePlace> LIST = [] {
        std::vector<GamePlace> out;
        for (const Named& n : NAMED) {
            if (!n.ore || !*n.ore) continue;
            out.push_back({n.name, n.system, n.ore, n.surface});
        }
        // ...and Stanton's Lagrange points, each with its group of the
        // tables (HUR-L3 is Lagrange E), so one can be picked by hand
        for (const char* planet : STANTON_PLANETS) {
            for (int point = 1; point <= 5; point++) {
                const GamePlace place = lagrange(std::string(planet) + "-L" + std::to_string(point));
                if (place.known() && !place.oreLocation.empty()) out.push_back(place);
            }
        }
        return out;
    }();
    return LIST;
}

std::string oreLocationOf(std::string_view placeName) {
    for (const auto& n : NAMED) {
        if (TextTools::sameAscii(placeName, n.name)) return n.ore;
    }
    return "";
}

GamePlace placeByLogName(std::string_view logName, std::string_view systemHint) {
    const std::string name = TextTools::trimmed(logName);
    if (name.empty() || name == "<= UNINITIALIZED =>") return {};
    // The system itself, out in space: no place
    for (const char* sys : {"Stanton", "Pyro", "Nyx"}) {
        if (TextTools::sameAscii(name, sys) || TextTools::sameAscii(name, std::string(sys) + " System")) return {};
    }
    for (const auto& n : NAMED) {
        if (TextTools::sameAscii(name, n.name)) return {n.name, n.system, n.ore, n.surface};
    }
    if (GamePlace lg = lagrange(name); lg.known()) return lg;
    // "PYR2 L4", "PYR2-L4": a Pyro Lagrange point
    {
        static const std::regex form(R"(^PYR([1-6])[- ]?L([1-5])\b)", std::regex::icase);
        std::cmatch m;
        if (std::regex_search(name.c_str(), m, form)) {
            return {"PYR" + m[1].str() + " L" + m[2].str(), "Pyro", PYRO_CLUSTERS, 0};
        }
    }
    // Remote asteroid / mining bases: "RAB-CHARLIE", "RMB-..."
    if (startsWith(name, "RAB-") || startsWith(name, "RMB-")) return {name, "Pyro", PYRO_CLUSTERS, 0};
    if (startsWith(name, "People's Service Station")) return {name, "Nyx", "", 0};
    if (TextTools::sameAscii(name, "Asteroid Cluster")) {
        // One in every system; only Pyro's share one table
        const std::string sys = TextTools::trimmed(systemHint);
        return {name, sys, TextTools::sameAscii(sys, "Pyro") ? PYRO_CLUSTERS : "", 0};
    }
    // "Stanton Gateway" stands in Pyro AND in Nyx: named for where it leads
    if (name.size() > 8 && TextTools::sameAscii(name.substr(name.size() - 8), " Gateway")) return {name, "", "", 0};
    // "Stanton-Pyro Jump Point", "Nyx - Castra Jump Point": the near side
    {
        static const std::regex form(R"(^([A-Za-z]+)\s*-\s*([A-Za-z]+) Jump Point)", std::regex::icase);
        std::cmatch m;
        if (std::regex_search(name.c_str(), m, form)) {
            return {name, systemOfAbbreviation(m[1].str()), "", 0};
        }
    }
    // Known by the ore tables under this very name?
    for (const auto& row : ORE_LOCATIONS) {
        if (TextTools::sameAscii(name, row.location)) {
            const bool body = std::strcmp(row.kind, "planet") == 0 || std::strcmp(row.kind, "moon") == 0 ||
                              std::strcmp(row.kind, "cave") == 0;
            return {row.location, row.system, row.location, body ? 1 : 0};
        }
    }
    // A name the app has never heard of: shown as it is, system unknown
    return {name, "", "", -1};
}

// A terminal opened - "<RequestLocationInventory> Player[...] requested
// inventory for Location[RR_JP_StantonPyro]" - and the place it stands in.
// The codes seen in game logs: the cities as system, body and name
// (Nyx_Levski, Stanton1_Lorville), Grim HEX, the planets' stations in low
// orbit (RR_HUR_LEO), the rest stops at Lagrange points (RR_HUR_L1,
// RR_P2_L4), the gateways (RR_JP_StantonPyro: in Stanton, to Pyro) - and
// outposts, which say nothing here. Pyro's rest stops by PYRO_STOPS.
GamePlace placeByLocationCode(std::string_view code, std::string_view systemHint, int generation) {
    const std::string name = TextTools::trimmed(code);
    if (name.empty() || TextTools::sameAscii(name, "INVALID_LOCATION_ID")) return {};
    std::cmatch m;
    {
        static const std::regex form(R"(^RR_JP_([A-Z][a-z]+)([A-Z][a-z]+)$)");
        if (std::regex_match(name.c_str(), m, form)) {
            const std::string from = systemOfAbbreviation(m[1].str()), to = systemOfAbbreviation(m[2].str());
            if (from.empty() || to.empty()) return {};
            return {leadsTo(from, to) + " Gateway", from, "", 0};
        }
    }
    {
        static const std::regex form(R"(^RR_(HUR|CRU|ARC|MIC)_(LEO|L([1-5]))$)", std::regex::icase);
        if (std::regex_match(name.c_str(), m, form)) {
            std::string planet = m[1].str();
            for (char& c : planet) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (m[3].matched) return placeByLogName(planet + "-L" + m[3].str(), systemHint);
            static const std::pair<const char*, const char*> LOW_ORBIT[] = {{"HUR", "Everus Harbor"},
                                                                            {"CRU", "Seraphim Station"},
                                                                            {"ARC", "Baijini Point"},
                                                                            {"MIC", "Port Tressler"}};
            for (const auto& [at, station] : LOW_ORBIT) {
                if (planet == at) return placeByLogName(station, systemHint);
            }
            return {};
        }
    }
    {
        static const std::regex form(R"(^RR_P([1-6])_(LEO|L([1-5]))$)", std::regex::icase);
        if (std::regex_match(name.c_str(), m, form)) {
            const int planet = m[1].str()[0] - '0';
            for (const PyroStop& s : PYRO_STOPS) {
                if (s.planet == planet && TextTools::sameAscii(m[2].str(), s.point)) {
                    const GamePlace known = placeByLogName(s.name, systemHint);
                    return {known.known() ? known.name : std::string(s.name), "Pyro", known.oreLocation,
                            known.surface < 0 ? 0 : known.surface};
                }
            }
            // a point no station of UEX's is known at: the point itself
            if (m[3].matched) return placeByLogName("PYR" + m[1].str() + " L" + m[3].str(), systemHint);
            return {};
        }
    }
    {
        static const std::regex form(R"(^(?:Stanton|Pyro|Nyx)[0-9]*[a-z]?_(.+)$)", std::regex::icase);
        if (std::regex_match(name.c_str(), m, form)) {
            const std::string rest = m[1].str();
            static const std::pair<const char*, const char*> CITIES[] = {{"Levski", "Levski"},
                                                                         {"Lorville", "Lorville"},
                                                                         {"Area18", "Area18"},
                                                                         {"Orison", "Orison"},
                                                                         {"NewBabbage", "New Babbage"}};
            for (const auto& [code, city] : CITIES) {
                if (TextTools::sameAscii(rest, code)) return placeByLogName(city, systemHint);
            }
            return {};
        }
    }
    if (startsWith(name, "GrimHEX")) return placeByDestination(name, systemHint, generation);
    // The Keeger Belt's asteroid bases, the People's Service Stations (see
    // AROUND): Star Citizen 5.0 (build 13215521) logged a player in and
    // respawned him at People's Service Station Theta, whose terminals wrote
    // AsteroidClusterBase_Nyx_Social_Keeger_003. The number is the station's
    // (the star map's asteroidclusterbase_nyx_social_keeger_003 is Theta), and
    // the belt is where it stands - but for a station that stands elsewhere in
    // the log's game: Delta's code names Nyx I L1 from 5.0 on (MOVED).
    if (const Moved* moving = moved(name, generation)) return placeByLogName(moving->place, systemHint);
    {
        std::string lower = name;
        for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (startsWith(lower, "asteroidclusterbase_") && lower.find("keeger") != std::string::npos) {
            return placeByLogName("Keeger Belt", systemHint);
        }
    }
    return {};
}

std::string stationByLocationCode(std::string_view code) {
    const std::string name = TextTools::trimmed(code);
    for (const CodedStation& s : CODED_STATIONS) {
        if (TextTools::sameAscii(name, s.code)) return s.station;
    }
    return "";
}

GamePlace placeByDestination(std::string_view internalName, std::string_view systemHint, int generation) {
    const std::string name = TextTools::trimmed(internalName);
    if (name.empty()) return {};
    std::cmatch m;
    // pyro2, pyro5c: Pyro's bodies by number and moon letter
    {
        static const std::regex form(R"(^pyro([1-6])([a-f]?)$)", std::regex::icase);
        if (std::regex_match(name.c_str(), m, form)) {
            const int planet = m[1].str()[0] - '0';
            const std::string moon = m[2].str();
            if (planet == 5 && !moon.empty()) {
                static const char* const MOONS[] = {"Ignis", "Vatra", "Adir", "Fairo", "Fuego", "Vuur"};
                return placeByLogName(MOONS[std::tolower(static_cast<unsigned char>(moon[0])) - 'a'], systemHint);
            }
            static const char* const PLANETS[] = {"Pyro I", "Monox", "Bloom", "Pyro IV", "Pyro V", "Terminus"};
            return placeByLogName(PLANETS[planet - 1], systemHint);
        }
    }
    // nyx1: Nyx I, as the physics statistics name its terrain (5.0 PTU:
    // "planet cells: 70 ... name: nyx1"); Nyx II and III have none yet
    if (TextTools::sameAscii(name, "nyx1")) return placeByLogName("Nyx I", systemHint);
    // OOC_Stanton2_L2: a Lagrange point itself, out by its asteroids rather
    // than at its station; LOC_RR_S1_L2: the rest stop at Stanton planet 1's
    // Lagrange point 2
    {
        static const std::regex form(R"(^(?:OOC_Stanton_?|LOC_RR_S)([1-4])_L([1-5])$)", std::regex::icase);
        if (std::regex_match(name.c_str(), m, form)) {
            return placeByLogName(std::string(STANTON_PLANETS[m[1].str()[0] - '1']) + "-L" + m[2].str(), systemHint);
        }
    }
    // OOC_Stanton_2b_Daymar, OOC_Stanton_4_Microtech: the name is at the end
    {
        static const std::regex form(R"(^OOC_Stanton_?[1-4][a-d]?_([A-Za-z]+)$)", std::regex::icase);
        if (std::regex_match(name.c_str(), m, form)) return placeByLogName(m[1].str(), systemHint);
    }
    // rs_ext_pyro3_leo, rs_ext_cru-leo1: the station in a planet's low orbit
    // - Orbituary, Ruin Station, Seraphim Station - and no Lagrange point: in
    // the logs every arrival at one opens that station's own terminals next
    // (RR_P3_LEO, RR_P6_LEO, RR_CRU_LEO).
    {
        static const std::regex pyro(R"(^rs_ext_pyro([1-6])_leo$)", std::regex::icase);
        if (std::regex_match(name.c_str(), m, pyro)) return placeByLocationCode("RR_P" + m[1].str() + "_LEO", systemHint, generation);
        static const std::regex stanton(R"(^rs_ext_(hur|cru|arc|mic)-leo[0-9]*$)", std::regex::icase);
        if (std::regex_match(name.c_str(), m, stanton)) return placeByLocationCode("RR_" + m[1].str() + "_LEO", systemHint, generation);
    }
    // rs_ext_pyro2_l4, P2_L1: Pyro's Lagrange points
    {
        static const std::regex form(R"(^(?:rs_ext_pyro|P)([1-6])_l([1-5])$)", std::regex::icase);
        if (std::regex_match(name.c_str(), m, form)) {
            return placeByLogName("PYR" + m[1].str() + " L" + m[2].str(), systemHint);
        }
    }
    // rs_ext_arc-l001: ARC-L2's station, not ARC-L1's. Its container
    // (stanton3_l2) holds it under that name, made of rs_ext_arc-l2.socpak,
    // and in the logs every arrival there opens RR_ARC_L2's terminals and
    // sets off again from "ARC-L2 Lively Pathway Station". The other
    // stations go by LOC_RR_S<planet>_L<n>.
    {
        static const std::regex arcL2(R"(^rs_ext_arc-l001$)", std::regex::icase);
        if (std::regex_match(name.c_str(), m, arcL2)) return placeByLogName("ARC-L2", systemHint);
    }
    // rs_ext_hur-l1 and the like: a station by its container's own name
    {
        static const std::regex form(R"(^rs_ext_(hur|cru|arc|mic)-l0*([1-5])$)", std::regex::icase);
        if (std::regex_match(name.c_str(), m, form)) {
            return placeByLogName(m[1].str() + "-L" + m[2].str(), systemHint);
        }
    }
    // Jump points: the near side, named the way the game names it. A gateway
    // is called after where it LEADS, so the one serving the Pyro jump out of
    // Nyx is "Pyro Gateway" - which is exactly how it reads in the log. The
    // system shown in front of it says which side it is; a wording such as
    // "jump to Pyro" would read as an instruction rather than a place.
    {
        std::string from, to;
        if (jumpPoint(name, &from, &to)) return {to + " Gateway", from, "", 0};
    }
    if (startsWith(name, "levski")) return placeByLogName("Levski", systemHint);
    if (startsWith(name, "GrimHEX")) return placeByLogName("Grim HEX", systemHint);
    if (startsWith(name, "ObjectContainer_Lorville")) return placeByLogName("Lorville", systemHint);
    if (startsWith(name, "Area18")) return placeByLogName("Area18", systemHint);
    if (startsWith(name, "Orison")) return placeByLogName("Orison", systemHint);
    if (startsWith(name, "NewBabbage")) return placeByLogName("New Babbage", systemHint);
    const std::string lower = [&] {
        std::string l = name;
        for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return l;
    }();
    // Delta's quantum marker, rs_asmbl_keeger_02, at Nyx I L1 from 5.0 on
    // (MOVED); the other Keeger markers are the belt's
    if (const Moved* moving = moved(name, generation)) return placeByLogName(moving->place, systemHint);
    if (lower.find("keeger") != std::string::npos) return placeByLogName("Keeger Belt", systemHint);
    if (lower.find("glaciem") != std::string::npos) return placeByLogName("Glaciem Ring", systemHint);
    if (lower.find("pyro") != std::string::npos &&
        (lower.find("cluster") != std::string::npos || lower.find("ab_mine") != std::string::npos ||
         lower.find("encounter") != std::string::npos || lower.find("regiona") != std::string::npos ||
         lower.find("regionb") != std::string::npos)) {
        return {"Asteroid Cluster", "Pyro", PYRO_CLUSTERS, 0};
    }
    // Stanton's mining bases are the Aaron Halo's (ore tables: "all Mining
    // Base locations"); its dynamic clusters could be anywhere
    if (lower.find("miningbase_stanton") != std::string::npos || startsWith(lower, "ab_mine_stanton")) {
        return placeByLogName("Aaron Halo", systemHint);
    }
    if (lower.find("cluster") != std::string::npos) {
        return {"Asteroid Cluster", TextTools::trimmed(systemHint), "", 0};
    }
    // ObjectContainer_RestStop (which one?), mission beacons, nav points,
    // party markers: nothing to say
    return {};
}

std::string jumpDestination(std::string_view internalName) {
    std::string to;
    return jumpPoint(TextTools::trimmed(internalName), nullptr, &to) ? to : "";
}

bool contradictsHandPlace(std::string_view handPlace, std::string_view namedPlace, std::string_view namedSystem) {
    const GamePlace hand = placeByLogName(handPlace, "");
    if (!hand.known() || hand.system.empty()) return false;
    const std::string named = TextTools::trimmed(namedPlace);
    if (!named.empty()) return !TextTools::sameAscii(named, hand.name);
    const std::string system = TextTools::trimmed(namedSystem);
    if (system.empty()) return false;
    return !TextTools::sameAscii(system, hand.system);
}

namespace {

// The place as GameState holds it, as the tables would know it: a no-break
// space after the name goes ("Magda\xC2\xA0" starts 132 routes in the
// logs, a Magda the header then does not know), and so does the engine's
// old spelling of Arial ("OOC_Stanton_1a_Ariel": 41 terrain lines and 4
// quantum targets in the logs, never another)
std::string plainName(std::string_view s) {
    static constexpr std::string_view NO_BREAK = "\xC2\xA0";
    for (bool more = true; more;) {
        more = false;
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
        while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
        if (s.size() >= 2 && s.substr(0, 2) == NO_BREAK) {
            s.remove_prefix(2);
            more = true;
        }
        if (s.size() >= 2 && s.substr(s.size() - 2) == NO_BREAK) {
            s.remove_suffix(2);
            more = true;
        }
    }
    if (TextTools::sameAscii(s, "Ariel")) return "Arial";
    return std::string(s);
}

// Stations and cities by what lies around them, where every rock in reach
// belongs to one place of the tables. Any other station says nothing about
// a rock.
struct Around { const char* station; const char* place; };
const Around AROUND[] = {
    // Levski is itself a segment of the Glaciem Ring, 15.00 Gm out: the
    // ring's players leave it into the ring with no other place line
    {"Levski", "Glaciem Ring"},
    // Grim HEX stands in Yela's belt
    {"Grim HEX", "Yela Asteroid Belt"},
    // the People's Service Stations stand in the Keeger Belt (quantum
    // markers rs_asmbl_keeger_0N, terminals AsteroidClusterBase_Nyx_Social_Keeger_N)
    // - Delta only until 4.10 (MOVED)
    {"People's Service Station Alpha", "Keeger Belt"},
    {"People's Service Station Delta", "Keeger Belt"},
    {"People's Service Station Lambda", "Keeger Belt"},
    {"People's Service Station Theta", "Keeger Belt"},
    // the two cities on a body the tables have ore for: its ground
    {"Lorville", "Hurston"},
    {"New Babbage", "microTech"},
};

// What lies around `name` in the log's game, where AROUND says: a station
// that moved stands elsewhere from its generation on
const char* aroundOf(const std::string& name, int generation) {
    if (const Moved* moving = moved(name, generation)) return moving->place;
    for (const Around& around : AROUND) {
        if (TextTools::sameAscii(name, around.station)) return around.place;
    }
    return nullptr;
}

// "HUR-L1", "HUR L1", "HUR-L1 Green Glade Station", "PYR2 L4": a Lagrange
// point, and `group` the row of the tables whose note lists it - or
// nullptr, as for every point of Pyro's, which the tables do not list
bool lagrangePoint(std::string_view name, const OreLocation** group) {
    const std::string key = lagrangeKey(name, true);
    if (key.empty()) return false;
    *group = lagrangeGroup(key, [](const OreLocation& row) { return row.family == MiningFamily::Ship; });
    return true;
}

// What a place's name alone says a rock is at: what lies around a station,
// a Lagrange point's group, a body, belt or ring ships mine at, spelled
// the way the header spells it ("Pyro - Monox" for Pyro II (Monox)) - and
// "" for anything else; `generation` the log's game (see MOVED)
std::string tablePlace(const std::string& name, int generation) {
    if (name.empty()) return "";
    if (const char* place = aroundOf(name, generation)) return tablePlace(place, generation);
    // a Pyro rest stop stands at its Lagrange point; one in low orbit at none
    std::string point = name;
    for (const PyroStop& stop : PYRO_STOPS) {
        if (!TextTools::sameAscii(name, stop.name)) continue;
        if (std::strcmp(stop.point, "LEO") == 0) return "";
        point = "PYR" + std::to_string(stop.planet) + " " + stop.point;
    }
    const OreLocation* group = nullptr;
    if (lagrangePoint(point, &group)) return group ? std::string(group->system) + " - " + group->location : "";
    // NAMED by the header's name, where the tables' location under it has
    // ship rocks (Grim HEX, the one station there with a location, is
    // AROUND's)
    for (const Named& n : NAMED) {
        if (!TextTools::sameAscii(name, n.name)) continue;
        for (const auto& row : ORE_LOCATIONS) {
            if (row.family == MiningFamily::Ship && *n.ore && std::strcmp(row.location, n.ore) == 0) {
                return std::string(n.system) + " - " + n.name;
            }
        }
        return "";
    }
    return "";
}

}  // namespace

std::string rockPlace(const RockPlaceState& state) {
    // Under way, or arrived where the log has no name: the place it named
    // last is behind the ship
    if (state.travelling || state.unnamed) return "";
    const std::string name = plainName(state.place);
    // Yela's belt lies in the moon's own container, and a route from
    // either starts at "Yela". Only the statistics tell them apart: the
    // moon's terrain loaded, or none anywhere in a whole round of them
    // (at Grim HEX they list OOC_Stanton_2c_Yela with 0 cells).
    if (TextTools::sameAscii(name, "Yela")) {
        if (state.terrain == RockPlaceState::Terrain::Loaded) return tablePlace("Yela", state.generation);
        if (state.terrain == RockPlaceState::Terrain::None) return tablePlace("Yela Asteroid Belt", state.generation);
        return "";
    }
    return tablePlace(name, state.generation);
}

std::string rockPlaceByHand(std::string_view handPlace) {
    // (a place picked by hand is one of minablePlaces(): no station)
    return tablePlace(plainName(handPlace), 0);
}

std::string oreLocationAround(std::string_view placeName, int generation) {
    const char* place = aroundOf(plainName(placeName), generation);
    return place ? oreLocationOf(place) : "";
}

}  // namespace SCMiner
