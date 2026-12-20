#pragma once
// Dev builds on Windows: a log of the Windows pointer while Star Citizen runs - whether it shows and in what
// shape, where it is, whether something holds it (ClipCursor), which window is in front, and what of Bedrock's
// overlay lies under it. The measurement behind the overlay strip's clicks (20 Dec 2026): does the game show the
// pointer when it gives the mouse free (mobiGlas, interaction, terminals), and does the hidden one wander onto the
// overlay while the player looks around? The app writes the lines to debug/cursor_log.csv.
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace SCMiner {
namespace CursorLog {

// One look at the pointer
struct Look {
    int flags = 0;          // GetCursorInfo's: 0 hidden, 1 showing, 2 suppressed (touch or pen)
    int shape = 0;          // 0 no picture, 1 arrow, 2 I-beam, 3 hand, 4 another of Windows' own, 5 a program's own
    int x = 0, y = 0;       // screen pixels
    int front = 0;          // the window in front: 0 another program's, 1 Star Citizen's, 2 Bedrock's
    std::string clip;       // the rectangle the pointer is held to ("left top right bottom"), "" where it is free
    bool overlay = false;   // Bedrock shows its overlay
    int over = 0;           // 0 none of it under the pointer, 1 the overlay, 2 its strip
    bool through = false;   // the overlay lets clicks through to the game (WS_EX_TRANSPARENT)
    int buttons = 0;        // over the overlay: 1 left, 2 right, 3 both held down
    int seat = 0;           // Game Telemetry: 0 not known, 1 on foot, 2 a pilot's seat, 3 another seat

    bool shows() const { return (flags & 1) != 0 && shape != 0; }
};

// What of the overlay a point is on: its card `overlay`, or the strip's window `strip`, which stands over the card
// where the two meet (empty where it is not up); the right and bottom edges outside. 0 none, 1 the card, 2 the strip.
struct Area {
    int left = 0, top = 0, right = 0, bottom = 0;
};
int overOf(int x, int y, const Area& overlay, const Area& strip);

constexpr long long LOOK_MS = 50;      // 20 looks a second
constexpr long long MOVE_MS = 200;     // a pointer that shows or lies over the overlay: a line for its moves this often
constexpr long long HIDDEN_MS = 1000;  // ...a hidden one anywhere else
constexpr long long BEAT_MS = 10000;   // a line at least this often while the game runs
constexpr int MOVE_PX = 3;             // a move shorter than this is none

// Why `now` gets a line `sinceMs` after the line for `last`: something but the place changed, the place moved (as
// often as the rules above let it), or nothing for BEAT_MS
enum class Why { None, Changed, Moved, Beat };
Why whyALine(const Look& last, const Look& now, long long sinceMs);

extern const char* const HEADER;
// The CSV line for a look at `time`, with the word for why it was written
std::string lineOf(const std::string& time, const Look& look, const char* why);

// What the logger asks the app for, on its own thread
struct Hooks {
    std::function<bool()> gameRunning;              // Star Citizen runs
    std::function<std::string()> now;               // the time a line carries
    std::function<bool(const std::string&)> write;  // lines for the file, each ending in "\n"; false: not written
};

// The looks, on a thread of their own while the game runs. The window's thread says what the overlay is and where
// the player sits; the logger asks Windows for the rest.
class Logger {
public:
    ~Logger();
    // `window` Bedrock's main window (the overlay when it is up)
    void start(void* window, Hooks hooks);
    void stop();
    bool running() const { return thread_.joinable(); }
    void setOverlay(bool on, void* strip);   // `strip` the window of the overlay's strip
    void setSeat(int seat);
    // A line at the next look with `word` for its why, from the window's thread: what the windows key did (another
    // program holds it, a press brought Bedrock in front or was refused) - where the player says it does nothing - and
    // a press on the overlay's strip
    void note(const std::string& word);

private:
    void run();
    bool pause(long long ms);   // false: stopping
    Look take();
    void flush();
    std::vector<std::string> takeNotes();

    void* window_ = nullptr;
    Hooks hooks_;
    std::string lines_;            // taken, not yet written (the thread's alone, as are the two below)
    unsigned long frontPid_ = 0;   // the process of the window in front at the last look, and what it is
    int frontKind_ = 0;
    std::thread thread_;
    std::atomic<bool> stopping_{false};
    std::mutex mutex_;
    std::condition_variable wake_;
    std::vector<std::string> notes_;   // noted, not yet written (mutex_)
    std::atomic<bool> overlayOn_{false};
    std::atomic<void*> strip_{nullptr};
    std::atomic<int> seat_{0};
};

}  // namespace CursorLog
}  // namespace SCMiner
