// The pace of the live scan's rounds and which of its looks a round takes, by where the player is (ScanPace.h)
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

// In a ship or vehicle without a mining laser, not walking, and nothing read for a quiet minute
bool restsInShip(const PaceScene& scene) {
    return shipWithoutLaser(scene.ship) && !scene.onFoot && scene.quietS > QUIET_S;
}

// Game Telemetry names the seat's operator mode (0: it does not)
bool modeNamed(const PaceScene& scene) { return scene.mode != 0; }

}  // namespace

// panelsWanted takes no ship named for one that may mine
bool shipWithoutLaser(const std::string& ship) { return !panelsWanted(ship, true); }

// The mode decides which looks a round takes, not its wait: the round carries the rock's look too, and in the mining
// mode that look keeps its own pace (700 ms with a panel up, lookForRock)
int roundWaitMs(int baseMs, const PaceScene& scene) {
    int ms = baseMs;
    if (!scene.watching) ms = (std::max)(ms, scene.quietS > QUIET_S ? COVERED_QUIET_WAIT_MS : COVERED_WAIT_MS);
    if (scene.onFoot) ms = (std::max)(ms, ON_FOOT_WAIT_MS);
    if (restsInShip(scene)) ms = (std::max)(ms, NO_LASER_WAIT_MS);
    return ms;
}

// Signatures stand on the HUD in the scanning mode, and only there are they wanted (his word, 25 Dec 2026: a reader
// looks only when its readings are asked for). His recording of that day, a Prospector in Nyx: 30 signatures read in
// 118 s of the scanning mode, none in 95 s of the mining mode, where 308 looks cost 23 s of processor time.
// The main menu and a loading screen show no HUD at all (his word, the same day); there the two readers had looked
// 531 times in 146 s for 32 s of processor time.
bool signatureScanLooks(const PaceScene& scene) {
    return !scene.menu && (!modeNamed(scene) || scene.mode == Telemetry::MODE_SCANNING);
}

// The rock panel stands in the mining mode (his word, 25 Dec 2026; the same recording: 41 readings in the mining
// mode, no panel in the scanning mode). A MOLE's turret only ever mines, whatever mode it names (his word, 25 Dec
// 2026): there the search always looks.
bool panelSearchLooks(const PaceScene& scene) {
    if (scene.menu) return false;
    if (scene.turret >= 0) return true;
    if (modeNamed(scene)) return scene.mode == Telemetry::MODE_MINING;
    return !restsInShip(scene);
}

}  // namespace SCMiner
