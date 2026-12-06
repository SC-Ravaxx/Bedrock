#pragma once
// What a ship's hold really takes: its cargo grids (CargoGridData.h, out of
// the game files) packed with the box sizes a terminal sells - layer by
// layer, the tall boxes (8 to 32 SCU) in lanes two wide and two high, the
// flat ones (1, 2, 4) in what is left -, and of that as much as is wanted,
// in as few boxes as can be. Not here: which ship the player has (the
// plugin's), the prices (UexPrices.h).
#include <map>
#include <string>
#include <vector>

namespace SCMiner {
struct UexVehicle;
namespace CargoPack {

// A grid inside, in SCU: w across, l along, h up; the biggest box it takes,
// whichever way the box lies, its sides smallest first
struct Grid {
    int w = 0, l = 0, h = 0;
    int small = 0, mid = 0, big = 0;
    std::string place;   // where it sits in the ship: "rear", "mid_left"
};

struct Load {
    int scu = 0;                // what goes in
    int capacity = 0;           // ...and the most the grids take in those boxes
    std::map<int, int> boxes;   // size -> how many
    // ...grid by grid, in the order given: what goes into each
    struct Part {
        int scu = 0, capacity = 0;
        std::map<int, int> boxes;
    };
    std::vector<Part> grids;
};

// The most of `want` SCU (want < 0: all they take) the grids take in boxes
// of `sizes` (1, 2, 4, 8, 16, 24, 32; others are no box), in the fewest boxes
Load fit(const std::vector<Grid>& grids, const std::vector<int>& sizes, int want = -1);

// A ship's grids: by its class ("MISC_Freelancer_MAX", Game Telemetry's),
// its record's UUID, its name as the game says it, or UEX's name for it
// (`vehicles`: UEX's list, whose UUIDs lead to it). Empty where not known;
// `name` then the game's name of it. A ship that takes other modules (the
// Galaxy, the Retaliator) has them fitted by `module`, one of `modules`;
// "" or one it does not take: its default loadout's (the Galaxy's Stock
// Module, 64 SCU - with its Cargo Module 792). `modules`, where asked: the
// sets it takes, its default first; none where it takes no others. Its
// grids may be none with a default that carries no cargo (the Retaliator's
// Unladen modules) - `modules` then still names the others
std::vector<Grid> gridsOf(const std::string& ship, const std::vector<UexVehicle>* vehicles = nullptr,
                          std::string* name = nullptr, const std::string& module = "",
                          std::vector<std::string>* modules = nullptr);

}  // namespace CargoPack
}  // namespace SCMiner
