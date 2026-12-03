#pragma once
// Sharing what refinery terminals show (server/refinery in this repository):
// a station's workload - CURRENT CAPACITY and the game's word for it - and a
// work order's quote as it was set up. The game sets a new order's cost by
// that workload, and only the terminal shows it, so with readings from many
// players everyone sees how busy each refinery is. Sent unless the player
// takes the tick off in the Refinery window, LIVE's refineries only, and
// nothing of the player goes along.

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace SCMiner {
struct RefineryPanel;
namespace RefineryShare {

struct Item {
    std::string material;    // as the refinery tables name it
    int quantity = -1;       // cSCU put in
    int quality = -1;
    int yield = -1;          // cSCU it comes out at
};

struct Reading {
    std::string station;     // as the refinery tables name it
    long long observed = 0;  // UTC seconds: when the terminal showed it
    int capacity = -1;       // per cent; -1 not read
    int workload = -1;       // 0 light .. 3 extreme; -1 not read
    // ...and a quote, where an order was set up and read whole
    std::string method;      // the game's key, "DINYX_SOLVENTATION"; "" for none
    double cost = -1;        // aUEC
    int seconds = -1;
    std::vector<Item> items;
};

// A work order's quote as it is sent, off a SETUP panel read whole (the
// caller's to check): the method by its game key, the cost, the seconds, and
// the rows that go - not inert, a material made out, a quantity, a yield read
// (0 counts). Station, moment, capacity and workload as given.
Reading readingOf(const RefineryPanel& panel, const std::string& station, long long observed, int capacity,
                  int workload);

// The report as the service takes it (server/refinery/README.md). The game's
// version as Game.log's header gives it: 41002 is 4.10.2, 0 leaves it out.
std::string body(const Reading& r, const std::string& bedrockVersion, int gameVersion, const std::string& channel);

// A station's state as the service hands it back
struct StationState {
    int capacity = -1;
    int workload = -1;
    long long observed = 0;
    int sources = 0;         // senders behind it now; 0 for an older reading
    bool confirmed = false;  // two senders agree on it now
};
// The service's /v1/refinery/stations, read; false and `why` for an answer
// that is not one
bool readStations(const std::string& json, std::map<std::string, StationState>& out, std::string& why);

// Whether a station's workload, read again, goes to the service: at once
// where its level changed or its capacity moved by CHANGE_POINTS since what
// was sent last, or where it says what the last did not; otherwise every
// RESEND_SECONDS - but never one short of what the last said (the figure or
// the level not made out), as the service shows a station's newest reading.
// A capacity ticks up and down a point at a time while orders run, and the
// service takes a station from one sender a dozen times an hour.
bool worthSending(int capacity, int workload, long long now, int lastCapacity, int lastWorkload, long long lastSent);
constexpr long long RESEND_SECONDS = 600;
constexpr int CHANGE_POINTS = 5;

// "Cheapest" in the Refinery window. The game adds no surcharge to a new
// work order at a light workload, a small one at moderate, a moderate one at
// heavy and a large one at extreme; how much is not in the game files.
//
// A station's step on that ladder: the level as read, or, where only the
// capacity was made out, the step it falls in. Of the 284 readings with
// both by 31 October 2026, 279 had light under 100 %, moderate under 200
// and heavy under 300. -1 where neither was read.
int surchargeLevel(int capacity, int workload);

// A station as "Cheapest" ranks it
struct PriceRank {
    int level = -1;            // surchargeLevel; -1 never read, ranked last
    double perScu = 0;         // aUEC per SCU refined, before the surcharge
    long long observed = 0;    // when its workload was read
};
// Whether `a` goes before `b`: the lower surcharge first; at the same step,
// with cargo the fewer aUEC per SCU refined (so the yield counts), without
// cargo the newer reading
bool cheaperFirst(const PriceRank& a, const PriceRank& b, bool cargo);

// The percent under a station's yield in the Refinery window, the figure
// players know from the refinery's table and the sites that list it: what
// the station does to a hold, against the same hold at a station that
// changes nothing - for one material its modifier, for several what it makes
// of them together. `hold` pairs a material (REFINERY_MATERIALS) with its
// SCU. Nothing where nothing in the hold comes out.
std::optional<int> holdPercent(int station, const std::vector<std::pair<int, float>>& hold, int method);

// Its colour: the span from the best of all stations for the hold to the
// worst in four equal steps, 0 green for the best, 1 yellow, 2 orange, 3 red
// for the worst. -1 where every station comes to the same.
int yieldStep(int percent, int best, int worst);

}  // namespace RefineryShare
}  // namespace SCMiner
