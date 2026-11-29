#pragma once
// What the app does with the FABRICATION KIOSK (FabricatorKiosk.h reads the
// picture): when it looks, whether a look reads the tooltip, which blueprint
// a reading marks owned, what a visit to the kiosk counts and the words the
// main window's foot says of it. No window and no screen here -
// Application::lookForFabricator takes the pictures and marks in the library.

#include "FabricatorKiosk.h"

#include <chrono>
#include <set>
#include <string>

namespace SCMiner {

class TextLineReader;

class FabricatorWatch {
public:
    using Clock = std::chrono::steady_clock;
    // A look once a second while no list is up: the list looked for and
    // nothing more...
    static constexpr int LOOK_MS = 1000;
    // ...and one after the other while it is up with the Owned filter on, a
    // tooltip read each time (150-300 ms of the some 350 a look takes)
    static constexpr int READ_GAP_MS = 300;
    // The list not seen for this long: the player has left the kiosk (a look
    // or two may miss it while he is there)
    static constexpr int UP_MS = 4000;
    // ...and the visit's count stays on the foot this long after. A list seen
    // again before that is the same visit, its count going on.
    static constexpr int RESULT_MS = 10000;

    // Whether to take a look now: none while one is being read (`busy`), and
    // the last one LOOK_MS ago - READ_GAP_MS while the list is up with the
    // Owned filter on
    bool lookNow(Clock::time_point now, bool busy) const;
    void looked(Clock::time_point now) { lastLook_ = now; }
    // Where the list's bar stood while it is up, to look there first; empty
    // for anywhere
    cv::Rect lastBar(Clock::time_point now) const;

    // The tooltip is read only where the list is up with the Owned filter on:
    // then every tile on it is a blueprint the game says is owned
    static bool readsTooltip(const KioskList& list);
    // The blueprint a reading marks owned: a sure name off a tooltip read so;
    // -1 for none. A likely name is never marked.
    static int toMark(const KioskReading& reading);
    // The look the app takes, off the window's thread: the list (where it
    // stood last first, `lastBar`), and the tooltip at the pointer only
    // where readsTooltip says so and the pointer is on the picture
    static KioskReading look(const cv::Mat& bgr, const cv::Point& pointer, TextLineReader& reader,
                             const cv::Rect& lastBar);

    // A reading come back: the visit begins or goes on. The blueprint to mark,
    // -1 for none.
    int take(const KioskReading& reading, Clock::time_point now);
    // ...and what marking it did: `fresh` where the library had it as not owned
    void marked(int blueprint, bool fresh);
    int readCount() const { return static_cast<int>(read_.size()); }     // this visit's blueprints read sure
    int freshCount() const { return static_cast<int>(fresh_.size()); }   // ...the new ones among them
    // The foot's words now (fabricatorFootWords); "" for none
    std::wstring footWords(Clock::time_point now) const;

private:
    Clock::time_point lastLook_{};
    Clock::time_point seen_{};             // the list last found
    bool everSeen_ = false;
    cv::Rect bar_;                         // ...its bar there
    KioskFilter owned_ = KioskFilter::Unknown;   // the visit's filter, as last known
    std::set<int> read_, fresh_;
};

// The foot's words for the kiosk: at it (`atKiosk`), what it reads and what
// the visit marked so far - blueprints read sure (`seen`), the new ones among
// them (`marked`) -, the filter where nothing is read for it; after it, the
// visit's count. "" where there is nothing to say.
std::wstring fabricatorFootWords(bool atKiosk, KioskFilter owned, int seen, int marked);

// The pointer in the game's picture: a point of the virtual screen, as
// GetCursorPos gives it, less the top left of the game's viewport there (the
// picture's place on the screen, ScreenCapture::gameViewport). False where it
// lies outside the picture.
bool pointerInPicture(int screenX, int screenY, const cv::Rect& viewport, const cv::Size& picture, cv::Point& at);

}  // namespace SCMiner
