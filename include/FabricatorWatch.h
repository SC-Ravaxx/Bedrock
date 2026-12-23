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
#include <vector>

namespace SCMiner {

class TextLineReader;

// What the main window's foot shows of the kiosk: its line, and the
// blueprints read last on this visit, which it grows up by
struct FabricatorFoot {
    struct Read {
        int blueprint = -1;   // row of CRAFT_BLUEPRINTS
        bool fresh = false;   // the library had it as not owned
        bool operator==(const Read&) const = default;
    };
    std::wstring words;       // fabricatorFootWords; "" for nothing to show
    std::vector<Read> last;   // the latest first, each once
    bool operator==(const FabricatorFoot&) const = default;
};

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
    // The blueprints the foot lists: his whole library would fill the window
    static constexpr size_t FOOT_READS = 10;

    // Whether to take a look now: none while one is being read (`busy`), and
    // the last one LOOK_MS ago - READ_GAP_MS while the list is up with the
    // Owned filter on
    bool lookNow(Clock::time_point now, bool busy) const;
    void looked(Clock::time_point now) { lastLook_ = now; }
    // Whether the screen may be looked at for the kiosk: the game on it, no
    // scan and no rock's panel in the last 30 s (the scan has the screen to
    // itself). A seat is no bar: the game counts the player in his ship's
    // seat while he is in its crew channel, and aboard the Ironclad
    // Assault, the Carrack and the Clipper the kiosk stands in the ship.
    static bool mayLook(bool gameOnScreen, bool seated, bool scanning, bool rockPanelLately);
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
    // stood last first, `lastBar`), and where readsTooltip says so the
    // tooltip - at the pointer, or where it gives none or is off the picture
    // (-1,-1), the one beside the list (readTooltipBesideList)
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
    // ...and with them the FOOT_READS blueprints read last
    FabricatorFoot foot(Clock::time_point now) const;
    // The console's line for a look that read for the tooltip
    // (fabricatorConsoleWords), once: "" where the look before said the same
    // of the same tooltip found the same way, the places aside
    std::string consoleLine(const KioskReading& reading, int marked, bool fresh);

private:
    Clock::time_point lastLook_{};
    Clock::time_point seen_{};             // the list last found
    bool everSeen_ = false;
    cv::Rect bar_;                         // ...its bar there
    KioskFilter owned_ = KioskFilter::Unknown;   // the visit's filter, as last known
    std::vector<int> read_;                // the visit's blueprints read sure, the latest last, each once
    std::set<int> fresh_;
    std::string said_;                     // the gist of the console's last line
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

// Whether Windows' pointer follows the arrow the game draws at the kiosk is
// not known: the console says for each tooltip read where the pointer was
// and where the box was found, and a snapshot's note where GetCursorPos had
// the pointer. The console's line for a look that read for the tooltip -
// what it named and what came of it (`marked`: the blueprint marked, -1 for
// none; `fresh`: new to the library), then the places:
//   "S-38 Pistol: owned, seen at the kiosk - pointer 1593,750, tooltip at 1614,767"
//   "S-38 Pistol: owned already - pointer 2560,720, no tooltip there; found beside the list at 1614,767"
//   "P4-AR Rifle: not sure, not marked - no pointer; tooltip found beside the list at 1660,991"
//   "no tooltip - pointer 2560,720"
std::string fabricatorConsoleWords(const KioskReading& reading, int marked, bool fresh);
// The snapshot note's line: GetCursorPos's point on the screen and in the
// picture taken at `picture` (virtual screen coordinates) -
//   "pointer (GetCursorPos): 1786,953 on the screen, 1786,953 in the picture"
//   "pointer (GetCursorPos): 2600,-500 on the screen, off the picture"
//   "pointer (GetCursorPos): not known"
std::string snapshotPointerWords(bool known, int screenX, int screenY, const cv::Rect& picture);

}  // namespace SCMiner
