// Keys held down in another program when Bedrock gets the keys. The game's F, held for its pointer while the
// overlay's strip is clicked, goes on coming to whichever window has the keys now - as repeats, its press having been
// the game's. In Bedrock they were its own F, the Ore Finder's key (his report, 20 Dec 2026). A key is Bedrock's from
// a press Bedrock saw.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <bitset>

namespace SCMiner {

class HeldKeys {
public:
    // Whether a message of the window's loop is Bedrock's: everything but a key's repeat where Bedrock did not see the
    // key pressed (a key message's lParam says, in its bit 30, that the key was down already)
    bool ours(UINT message, WPARAM key, LPARAM flags);
    // The keys gone to another program, or come from one: what was held before is not counted
    void forget() { pressed_.reset(); }

private:
    std::bitset<256> pressed_;   // pressed in Bedrock and not let go
};

}  // namespace SCMiner
