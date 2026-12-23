#pragma once
// The Missions window's Database: every contract the game offers
// (REP_CONTRACTS and MISSION_FACTS in CraftingData.h; the ones switched off
// are in there for the logs from before alone), one entry per mission - a
// title as one outfit offers it, whatever rank, region or variant it comes
// in. The Grind Planner lists only what pays out a blueprint; a
// player looking up a contract seen on the board ("Eradicate UEE Threat")
// finds it here either way.
#include <optional>
#include <string>
#include <vector>

namespace SCMiner {

struct RepContract;

struct MissionEntry {
    std::string title;           // as REP_CONTRACTS spells it, slots and all
    std::string contractor;      // who offers it; "" when the files do not say
    std::vector<int> contracts;  // its REP_CONTRACTS rows, lowest rank first
    std::string type;            // the contract manager's tab, its first contract's
    int legal = 0;               // 1 every contract lawful, 2 every one unlawful, 3 both
    unsigned systems = 0;        // 1 Stanton, 2 Pyro, 4 Nyx; 0 the files do not say
    std::string where;           // the systems by name, "Stanton, Pyro"; "" unsaid
    std::string regions;         // Pyro's regions by their planets, "Bloom, Terminus", when it runs in no other part
    int lowest = -1;             // the contract asking for the lowest rank (a REP_CONTRACTS row)
    // What one run adds on the ladder its rank is on (else on the first it
    // awards): the least and the most of its contracts, and that ladder
    long long gainLow = 0, gainHigh = 0;
    int gainLadder = -1;         // REP_LADDERS, -1 it awards nothing
    // ...and on the ladders after it ("50 Affinity"): ladder, least, most
    struct Other {
        int ladder;
        long long low, high;
    };
    std::vector<Other> others;
    int recipes = 0;             // blueprints it can pay out (CRAFT_POOL_ITEMS of its pools)
    int craftSource = -1;        // a CRAFT_SOURCES row of it, -1 when it pays out none
};

namespace MissionBook {

// Every mission, by title (A to Z, letters only), then outfit
const std::vector<MissionEntry>& all();

struct Filter {
    std::string query;                       // words, each in title, outfit, tab or place; case does not matter
    unsigned systems = 7;                    // 1 Stanton, 2 Pyro, 4 Nyx; a mission the files place nowhere passes any
    std::vector<std::string> contractors;    // empty: any
    std::string type;                        // empty: any
    int legal = 0;                           // 0 any, 1 lawful ones (Verified), 2 unlawful ones (Unverified)
};
// all()'s entries the filter keeps, as indices into it, in its order
std::vector<int> pick(const Filter& filter);

// The title as the window shows it: the game's slots in a word of their own
// - "[TARGETNAME]" as "[target]", "[LOCATION|ADDRESS]" as "[location]"
std::string shownTitle(const std::string& title);

// The rank a contract asks for, by the game's name ("Head Contractor"); "" none
std::string rankName(int contract);

// The contracts of the handler `contract` is offered by, lowest rank first, one
// per title and rank: the career a player climbs with that outfit
std::vector<int> career(int contract);

// What blocks the player once a run of a mission is over. Its contracts can
// differ - Ling Cargo Relocation comes back after 15 minutes at the guild's
// board, after 30 in the mobiGlas - and the window has one card for them: the
// least and the most of their minutes, once only where every one of them is
struct Span {
    int low = 0, high = 0;
};
struct Terms {
    Span cooldown;           // minutes after completing it
    Span abandon;            // minutes after abandoning it
    bool onceOnly = false;
};
Terms termsOf(const MissionEntry& mission);

// A contract the player finished at `finished`, looked at `now` (UTC seconds):
// the seconds its own cooldown still blocks it for them. It is told of from
// the finish to a minute past the block's end; nothing where it blocks nobody
// or has been free for longer
std::optional<long long> blockLeft(const RepContract& contract, long long finished, long long now);

// The outfits, tabs and the like of all(), each once, most missions first
std::vector<std::string> contractors();
std::vector<std::string> types();

}  // namespace MissionBook
}  // namespace SCMiner
