#pragma once
// The ships and vehicles as UEX lists them (its vehicles list): what each
// carries - the SCU of its hold and the box sizes its grid takes -, for the
// plugins that plan cargo (bedrock.uex.vehicles). Not here: prices
// (UexPrices.h).
#include <string>
#include <vector>

namespace SCMiner {

struct UexVehicle {
    std::string name;        // "Freelancer MAX"
    std::string fullName;    // "MISC Freelancer MAX", as the game's texts name it mostly
    int scu = 0;             // its hold; 0 where it carries no cargo
    std::vector<int> boxes;  // the box sizes its grid takes, SCU; empty where UEX does not say
    std::string uuid;        // the game's record of it, where UEX has it (CargoGridData.h has it too)
    int id = 0;              // UEX's own, as its price lists name a vehicle (id_vehicle)
};

// UEX's answer read: {"status":"ok","data":[...]}; false and `why` where it
// is none, empty where it lists no vehicle
bool readUexVehicles(const std::string& json, std::vector<UexVehicle>& out, std::string& why);

}  // namespace SCMiner
