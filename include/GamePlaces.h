#pragma once
// Places by the names the log gives them, the ore tables' location under
// each, and the place a rock scan is sent with.
#include <string>
#include <string_view>
#include <vector>

namespace SCMiner {

// A place the game log can name, and what it means for the app: the system
// it lies in and which location of the ore tables (MiningLocations.h)
// applies there. Both may be empty - a gateway station is named for the
// system it leads TO and stands in one of two others, and a landing zone
// has no ore under it.
struct GamePlace {
    std::string name;         // as shown to the player: "Monox", "Levski", "HUR-L1"
    std::string system;       // "Stanton", "Pyro", "Nyx" - "" when the name does not say
    std::string oreLocation;  // a `location` of ORE_LOCATIONS, "" when none applies
    int surface = -1;         // 1 on a planet or moon (a city counts), 0 in space, -1 unknown
    bool known() const { return !name.empty(); }
};

// The start location of a route line ("Projected Start Location is X for
// route to ..."): a planet, a moon, a station, a landing zone, a Lagrange
// point - or the system itself, out in space, which comes back with an
// empty name. `systemHint` is the last system known, for the names that
// need one ("Asteroid Cluster" stands in every system).
GamePlace placeByLogName(std::string_view logName, std::string_view systemHint);

// A quantum destination as the log spells it internally: "pyro2",
// "OOC_Stanton_2b_Daymar", "levski_all-001", "LOC_RR_S1_L2",
// "rs_ext_nyx-pyro_jp1". Unknown names come back empty.
// `generation`: the game that wrote the log (GameState::generation(); 4 for
// 4.10, 5 for 5.0, 0 unknown, read as 4.10) - a station may stand somewhere
// else in another (People's Service Station Delta: see MOVED).
GamePlace placeByDestination(std::string_view internalName, std::string_view systemHint, int generation = 0);

// Where a terminal was opened, as the game's inventory request names it:
// "Nyx_Levski", "Stanton1_Lorville", "RR_JP_StantonPyro" (a gateway: the
// system it stands in, then where it leads), "RR_HUR_LEO", "RR_HUR_L1",
// "RR_P2_L4". Codes for places the app has no name for - outposts and the
// like - come back empty. `generation` as for placeByDestination.
GamePlace placeByLocationCode(std::string_view code, std::string_view systemHint, int generation = 0);

// The station a terminal's code names where the place above is wider than
// it: "AsteroidClusterBase_Nyx_Social_Keeger_003" is People's Service Station
// Theta, which placeByLocationCode gives as the Keeger Belt around it. UEX
// knows its terminals by the station. "" for any other code.
std::string stationByLocationCode(std::string_view code);

// For a jump point destination ("rs_ext_nyx-pyro_jp1"): the system on the
// far side ("Pyro"); "" for anything that is not a jump point.
std::string jumpDestination(std::string_view internalName);

// "Monox" -> "Pyro II (Monox)" etc.: the ore tables' own spelling of a
// place, or "" when the tables know no such place
std::string oreLocationOf(std::string_view placeName);

// Every place that changes what the ore tables say - the bodies, the belts,
// the rings, and Stanton's twenty Lagrange points - for a player who wants
// to set the place by hand because the log has not caught up. Landing zones
// and stations with nothing to mine are left out: picking one of those would
// say nothing the system does not already say. Pyro's Lagrange points stand
// in it as one, "Asteroid clusters": the tables put all of Pyro's clusters
// under one heading, and every point would say the same.
const std::vector<GamePlace>& minablePlaces();

// Whether what the log last named contradicts a place set by hand:
// `namedPlace` a place the tables know, or "" when the log named only a
// system, and `namedSystem` that system. Lyria in Stanton against a
// hand-set Wala says the ship has moved on; "" in Pyro against Wala says
// so too; "" in Stanton says nothing, and neither does a hand place the
// tables cannot put in a system.
bool contradictsHandPlace(std::string_view handPlace, std::string_view namedPlace, std::string_view namedSystem);

// What the log has said about where the ship is, as far as the place a
// rock is sent with goes. GameState keeps it (GameState::rockPlace).
struct RockPlaceState {
    std::string place;          // GameState::place(): "Levski", "HUR-L1", "Yela"; "" in open space
    bool travelling = false;    // a quantum target picked, and neither its arrival nor a place line since
    bool unnamed = false;       // arrived where the app has no name - a nav point, a beacon, a party
                                // member, a terminal of an unknown code, a fresh spawn - and no
                                // place line since
    // The ten-minute physics statistics since the place line: the terrain
    // of the place's own body loaded, or a whole round of them with no
    // terrain loaded anywhere, or neither yet
    enum class Terrain { Unknown, Loaded, None };
    Terrain terrain = Terrain::Unknown;
    int generation = 0;         // the game that wrote the log (GameState::generation())
};

// The place a rock scan is sent with, for checking the ore tables:
// "<System> - <Name>" only for a place of theirs where ships mine - a
// body, belt or ring as the header spells it ("Pyro - Monox"), a Lagrange
// point's group ("Stanton - Lagrange A"), what lies around a station
// ("Nyx - Glaciem Ring" at Levski) - and "" wherever the log cannot say:
// under way, after arriving somewhere without a name, at other stations
// and cities, gateways, "Asteroid Cluster", in open space, with a system
// alone or a name the app does not know. Never taken from the rock's ore:
// the rocks check the tables, and a place read off the ore would check
// the tables against themselves.
std::string rockPlace(const RockPlaceState& state);
// ...and for a place set by hand: sent when it is such a place, else ""
std::string rockPlaceByHand(std::string_view handPlace);
// The ore tables' location around a station or city that stands in one -
// "Glaciem Ring" for Levski, the place rockPlace sends a rock found from
// there with - or "" for any other place; `generation` as for
// placeByDestination
std::string oreLocationAround(std::string_view placeName, int generation = 0);

}  // namespace SCMiner
