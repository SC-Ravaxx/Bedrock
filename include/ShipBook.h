#pragma once
// Which ship an insurance claim was for (WalletLog.h). The claim's line
// names only the ship's entitlement; the ship is known once it is
// delivered - after a claim or from a hangar alike:
//
//   <..> <Claim request sent> Sending claim request [..] to server for entitlement
//   [urn:sc:platform:entitlement:uuid:<E>]. Expedited: 0 [..]
//   <..> <Deliver request sent> Sending deliver request [..] to server for entitlement
//   [urn:sc:platform:entitlement:uuid:<E>]. [..]
//   <..> <CEntityComponentShipListProvider::SetVehicleSpawningInformations> SetVehicleSpawningInformations -
//   VehicleEntityId: [<id>], LandingArea: ..
//   ... and later, once the ship is used, its class with that id: ANVL_Hornet_F7CM_Mk2_<id>
//
// An entitlement stays the ship's: what was learned is kept (ships.txt),
// and the older logs (logbackups) are read for it once.
//
// Not here: what the claim cost, or when (WalletLog.h).
#include <atomic>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace SCMiner {

// Which ship an entitlement is: learned off the log's lines, as above
class ShipBook {
public:
    // A line of a log, in order; true where it taught an entitlement's ship
    bool line(std::string_view text);
    // A ship learned elsewhere (ships.txt, the older logs); true where new or other
    bool learn(const std::string& entitlement, const std::string& shipClass);
    // The ship's class, "ANVL_Hornet_F7CM_Mk2"; "" not known
    std::string classOf(const std::string& entitlement) const;
    const std::map<std::string, std::string>& ships() const { return ships_; }
    // The entitlement a claim's request named, while its answer is to come
    const std::string& claiming() const { return claiming_; }

private:
    struct Pending {
        std::string entitlement;
        long long ms = 0;
    };
    std::map<std::string, std::string> ships_;     // entitlement -> class
    std::vector<Pending> asked_;                   // claimed or to be delivered, not spawned yet
    std::map<std::string, std::string> spawned_;   // a spawned ship's entity id -> its entitlement, its class to come
    std::string claiming_;
};

// The entitlement in "...entitlement:uuid:<E>]"; "" none
std::string entitlementOf(std::string_view line);
// A ship's class as the game's texts name it - a few under another key -,
// else the class with spaces: "Anvil F7C-M Super Hornet Mk II"
std::string shipName(const std::string& shipClass, const std::map<std::string, std::string>& vehicleNames);
// The ships every log in `logs` delivered, read in the order given; `stop`
// set ends it early
std::vector<std::pair<std::string, std::string>> shipsIn(const std::vector<std::filesystem::path>& logs,
                                                         const std::atomic<bool>* stop = nullptr);

}  // namespace SCMiner
