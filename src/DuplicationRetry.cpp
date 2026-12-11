// When the Desktop Duplication is asked for again (DuplicationRetry.h).
#include "DuplicationRetry.h"

#include <algorithm>
#include <cstdio>

namespace SCMiner {

bool DuplicationRetry::mayTry(double now) const {
    return !never_ && now >= nextAt_;
}

void DuplicationRetry::failed(std::int32_t hr, double now) {
    if (hr == UNSUPPORTED) {
        never_ = true;
        return;
    }
    if (hr != REFUSED) return;
    wait_ = wait_ > 0.0 ? (std::min)(wait_ * 2.0, LONGEST_WAIT_S) : FIRST_WAIT_S;
    nextAt_ = now + wait_;
}

void DuplicationRetry::noFactory() {
    never_ = true;
}

void DuplicationRetry::succeeded() {
    wait_ = 0.0;
    nextAt_ = 0.0;
}

std::string DuplicationRetry::after() const {
    if (never_) return ", not asked again this run";
    if (wait_ <= 0.0) return {};
    char text[48];
    std::snprintf(text, sizeof(text), ", asked again in %.0f s", wait_);
    return text;
}

std::string hresultText(std::int32_t hr) {
    char text[16];
    std::snprintf(text, sizeof(text), "0x%08X", static_cast<unsigned>(static_cast<std::uint32_t>(hr)));
    return text;
}

}  // namespace SCMiner
