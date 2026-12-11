// The signature on show and its marker (ShownSignature.h).
#include "ShownSignature.h"

#include "MarkerLabel.h"

namespace SCMiner {
namespace ShownSignature {

bool stays(const Evidence& e) {
    if (!e.live || !e.read) return true;
    if (e.lostSinceRead) return false;
    return e.followed || e.sinceRead <= MarkerLabel::LOST_AFTER_S;
}

const char* why(const Evidence& e) {
    if (stays(e)) return "";
    return e.lostSinceRead ? "the marker label's follower lost its marker"
                           : "no follower on its marker, and not read again in time";
}

}  // namespace ShownSignature
}  // namespace SCMiner
