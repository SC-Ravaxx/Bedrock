// The pace of the signature scan and of the rock panel search, by where the player is (ScanPace.h)
#include "ScanPace.h"

#include <algorithm>

#include "LoadoutReader.h"
#include "TelemetryFeed.h"

namespace SCMiner {

namespace {

// A quiet minute: nothing read for that long and the covered game slows to a scan in two seconds, a ship without a
// laser to one a second; a reading brings the pace back at once (logScan: every result but no-read)
constexpr double QUIET_S = 60.0;
// The game behind another window: nothing on screen to read, and once quiet no flash to catch either
constexpr int COVERED_WAIT_MS = 1000;
constexpr int COVERED_QUIET_WAIT_MS = 2000;
// On foot (Game Telemetry): no ship's scan to read but a hand tool's - a look a second
constexpr int ON_FOOT_WAIT_MS = 1000;
// A ship without a mining laser, quiet: his sessions of 20 and 21 Dec 2026 (no mining ship) read nothing in 59,806 of
// 59,810 scans (4 held back), a scan 120-195 ms (median). A scan a second, as on foot: while the game is in view no
// slower, so a signature that flashes up is still caught. The scans' wall time of the 20 Dec session 30.1 % -> 16.1 %
// (two seconds: 13.6 %)
constexpr int NO_LASER_WAIT_MS = 1000;
// Game Telemetry names the seat's mode, and not the scanning mode - the only one whose HUD shows signatures (his word,
// 25 Dec 2026). A look every five seconds stays, in case a seat shows them in another mode after all.
constexpr int OTHER_MODE_WAIT_MS = 5000;

// In a ship or vehicle without a mining laser, not walking, and nothing read for a quiet minute
bool restsInShip(const PaceScene& scene) {
    return shipWithoutLaser(scene.ship) && !scene.onFoot && scene.quietS > QUIET_S;
}

// Game Telemetry names the seat's operator mode (0: it does not)
bool modeNamed(const PaceScene& scene) { return scene.mode != 0; }

}  // namespace

// panelsWanted takes no ship named for one that may mine
bool shipWithoutLaser(const std::string& ship) { return !panelsWanted(ship, true); }

int signatureWaitMs(int baseMs, const PaceScene& scene) {
    int ms = baseMs;
    if (!scene.watching) ms = (std::max)(ms, scene.quietS > QUIET_S ? COVERED_QUIET_WAIT_MS : COVERED_WAIT_MS);
    if (scene.onFoot) ms = (std::max)(ms, ON_FOOT_WAIT_MS);
    if (restsInShip(scene)) ms = (std::max)(ms, NO_LASER_WAIT_MS);
    if (modeNamed(scene) && scene.mode != Telemetry::MODE_SCANNING) ms = (std::max)(ms, OTHER_MODE_WAIT_MS);
    return ms;
}

// The rock panel stands in the mining mode only (his word, 25 Dec 2026). A turret's mode counts as one until a MOLE
// turret's mode has been seen in the game: its operator mines there.
bool panelSearchLooks(const PaceScene& scene) {
    if (modeNamed(scene)) return scene.mode == Telemetry::MODE_MINING || scene.mode == Telemetry::MODE_TURRET;
    return !restsInShip(scene);
}

}  // namespace SCMiner
