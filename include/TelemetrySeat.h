#pragma once
// Where Game Telemetry puts the player (TelemetryFeed.h), as the scan wants
// it: in a ship's pilot seat or not, in which of a MOLE's turrets, on foot,
// and the ship. Not here: reading the stream, or what Application does with
// it (src/app/TelemetrySeatService.cpp).
#include "TelemetryFeed.h"

#include <string>

namespace SCMiner {
namespace Telemetry {

struct Seat {
    bool known = false;     // the stream is up and says where the player is
    bool pilot = false;     // in a ship's pilot seat
    bool onFoot = false;    // walking or floating, no seat
    int turret = -1;        // a MOLE's turret, as the fit counts its heads: 0 left, 1 front, 2 right
    std::string ship;       // the class of the ship sat in ("ARGO_MOLE"); "" on foot
    int mode = 0;           // the seat's operator mode (MODE_SCANNING, MODE_MINING, ...); 0 none sent
    bool menu = false;      // the game in its main menu or a loading screen: no HUD (whatever `known` says)
};

// The newest message read so; `connected` the stream's state
Seat seatOf(const Frame& frame, bool connected);

}  // namespace Telemetry
}  // namespace SCMiner
