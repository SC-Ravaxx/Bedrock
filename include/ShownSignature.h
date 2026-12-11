// Whether the signature on show stays: the overlay's figure, the Scan page's
// card (and the phone's page with it) and the session recording's
// signature_shown. A stale value is a wrong value: on 11 Dec a 20,124 read off a
// marker that was no rock's stood on show for 12 minutes after the marker label
// under it had gone with its marker. So the value goes with its marker, as that
// label does (MarkerLabel.h, LOST_AFTER_S):
//  - the label's follower follows the marker: it stays while followed, and goes
//    the moment the follower loses the marker (unseen for LOST_AFTER_S);
//  - no follower on it - the label switched off in Settings, no words for the
//    value, the game not in front, a rock's panel up, a game read through the
//    screen-cast portal: it goes once the scan loop has not read it for
//    NO_FOLLOWER_HOLD_S;
//  - live off (single scans) and a value typed in stay: nothing looks at a
//    marker for them.
// A new reading shows it again. The rule alone, the same on both platforms, for
// the self-test; Application::tendShownSignature applies it each round.
#pragma once

namespace SCMiner {
namespace ShownSignature {

// Without a follower only the scan loop's reads say the marker is there, and a
// marker in view is not read on every scan: in scan_log.csv (whole seconds,
// 11 Dec) two reads of one value lay 2 s or more apart in 76 of 655 gaps, 4 s or
// more in 30 - the label's LOST_AFTER_S would blank the value between reads
constexpr double NO_FOLLOWER_HOLD_S = 3.0;

struct Evidence {
    bool live = false;            // the scan loop runs (live mode)
    bool read = false;            // read off the screen, not typed in
    double sinceRead = 0.0;       // seconds since the scan loop last read it
    bool followed = false;        // the marker label's follower follows its marker now
    bool lostSinceRead = false;   // ...or lost it (unseen for LOST_AFTER_S) after the last read
};
bool stays(const Evidence& e);
// Why it goes, for the console; empty while it stays
const char* why(const Evidence& e);

}  // namespace ShownSignature
}  // namespace SCMiner
