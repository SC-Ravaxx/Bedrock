// When the signature scan and the rock panel search look, by where the player is. In a ship or vehicle without a
// mining laser both rest after a minute with nothing read. Where Game Telemetry names the seat's operator mode, each
// looks only where its readings are wanted: the signature scan in the scanning mode, the panel search in the mining
// mode - and in a MOLE's turret always; in the game's main menu and loading screens neither.
// Application::effectiveIntervalMs, the live loop and lookForRock ask it.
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
    int turret = -1;       // Game Telemetry: the MOLE's turret sat in (0 left, 1 front, 2 right); -1 none
    bool menu = false;     // Game Telemetry: the game's main menu or a loading screen, no HUD on screen
};

// A ship or vehicle named that carries no mining laser (panelsWanted's list): no rock panel comes up in it
bool shipWithoutLaser(const std::string& ship);

// The wait before the live scan's next round - the rock panel's look, then the signature scan -, never shorter than
// the player's own interval (baseMs)
int roundWaitMs(int baseMs, const PaceScene& scene);

// Whether a round of the live scan scans for signatures: not in the main menu or a loading screen; where Game
// Telemetry names the seat's mode, in the scanning mode only
bool signatureScanLooks(const PaceScene& scene);

// Whether the rock panel search looks while no panel is up: not in the main menu or a loading screen; in a MOLE's
// turret always; where Game Telemetry names the seat's mode, in the mining mode only; else not in a ship without a
// laser after a quiet minute
bool panelSearchLooks(const PaceScene& scene);

}  // namespace SCMiner
