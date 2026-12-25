// When the signature scan and the rock panel search look, by where the player is. In a ship or vehicle without a
// mining laser both rest after a minute with nothing read. Where Game Telemetry names the seat's operator mode, the
// signature scan keeps its pace in the scanning mode only and the panel search looks in the mining mode only.
// Application::effectiveIntervalMs and lookForRock ask it.
#pragma once

#include <string>

namespace SCMiner {

// Where the player is at a scan, as the app knows it
struct PaceScene {
    std::string ship;      // the ship sat in or last boarded (Game Telemetry, else the log); empty: none named yet
    bool onFoot = false;   // Game Telemetry: walking or floating
    bool watching = true;  // the game in view: no other window lies over it
    double quietS = 0.0;   // seconds since a scan last read anything (every result but no-read)
    int mode = 0;          // Game Telemetry: the seat's operator mode (Telemetry::MODE_*); 0 none named
};

// A ship or vehicle named that carries no mining laser (panelsWanted's list): no rock panel comes up in it
bool shipWithoutLaser(const std::string& ship);

// The wait before the next signature scan, never shorter than the player's own interval (baseMs)
int signatureWaitMs(int baseMs, const PaceScene& scene);

// Whether the rock panel search looks while no panel is up: not in a ship without a laser after a quiet minute; where
// Game Telemetry names the seat's mode, in the mining mode (or a turret's) only
bool panelSearchLooks(const PaceScene& scene);

}  // namespace SCMiner
