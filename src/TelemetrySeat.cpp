// Where Game Telemetry puts the player, as the scan wants it (TelemetrySeat.h).
// The MOLE's turrets by their seats' names, as the game sent them in 5.0
// PTU: ARGO_MOLE_Turret_Front_<id>, _Left_, _Right_; its pilot's
// ARGO_MOLE_SCItem_Seat_<id>.
#include "TelemetrySeat.h"

namespace SCMiner {
namespace Telemetry {

Seat seatOf(const Frame& frame, bool connected) {
    Seat out;
    if (!connected || !frame.actor || frame.locomotion == 0) return out;
    out.known = true;
    out.mode = frame.operatorMode;
    out.onFoot = frame.locomotion != 3;
    if (out.onFoot) return out;
    out.ship = frame.vehicleClass;
    out.pilot = frame.role == 1;
    if (frame.vehicleClass.rfind("ARGO_MOLE", 0) == 0) {
        if (frame.seat.find("_Turret_Left") != std::string::npos) out.turret = 0;
        else if (frame.seat.find("_Turret_Front") != std::string::npos) out.turret = 1;
        else if (frame.seat.find("_Turret_Right") != std::string::npos) out.turret = 2;
    }
    return out;
}

}  // namespace Telemetry
}  // namespace SCMiner
