// What of a held key is Bedrock's (HeldKeys.h)
#include "HeldKeys.h"

namespace SCMiner {

namespace {

constexpr LPARAM WAS_DOWN = (LPARAM)1 << 30;   // a key message's previous state: down before this message

}  // namespace

bool HeldKeys::ours(UINT message, WPARAM key, LPARAM flags) {
    if (key >= pressed_.size()) return true;
    switch (message) {
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if ((flags & WAS_DOWN) == 0) pressed_.set(key);
            return pressed_.test(key);
        case WM_KEYUP:
        case WM_SYSKEYUP:
            pressed_.reset(key);
            return true;
        default:
            return true;
    }
}

}  // namespace SCMiner
