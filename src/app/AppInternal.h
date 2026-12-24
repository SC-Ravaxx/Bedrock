// Application's internals shared by the files of src/app/: the includes of
// the old src/Application.cpp, the scan's tuning constants and file names, and the helpers
// and globals more than one file uses (each defined once, in the file named below).
// The class itself is include/Application.h.
#pragma once

#include "Application.h"
#include "DevSwitch.h"
#include "ScanPanel.h"
#include "LoadoutReader.h"
#include "LaserRange.h"
#include "HudEvidence.h"
#include "PanelFive.h"
#include "MiningHardware.h"
#include "GamePlaces.h"
#include "GameFiles.h"
#include <cctype>

#include "AppPaths.h"
#include "CraftingData.h"
#include "DebugZip.h"
#include "Https.h"
#include "MiniJson.h"
#include "RefineryData.h"
#include "RefiningData.h"
#include "resource.h"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <chrono>
#include <thread>
#include <conio.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <opencv2/core/utility.hpp>   // cv::setNumThreads

namespace SCMiner {
namespace app_detail {

// The rolling record: five clips of a minute, overwriting each other
constexpr int RECORD_SEGMENT_SECONDS = 60;
constexpr int RECORD_SEGMENTS = 5;
// Nothing under debug/ may grow without bound - this build goes to other
// people's machines. The ring overwrites itself (~450 MB for five lossless
// minutes), the image rings are 40 and 20 deep, the scan log rotates at
// SCAN_LOG_MAX_BYTES and the rock logs at ROCK_LOG_MAX_BYTES, and the copies
// Ctrl+Alt+K makes of the ring are capped:
// the newest few stay (keeps= in region_config.txt, default 3), older ones
// go, and together they stay under keepgb= (default 2 GB). Recording and
// keeping also refuse to fill a drive.
// (the caps themselves are members - maxKeeps_ and maxKeepGb_ - so that
// region_config.txt can raise them on a machine that collects footage)
constexpr std::uintmax_t RECORD_MIN_FREE_BYTES = 1536ull * 1024 * 1024;
constexpr std::uintmax_t SCAN_LOG_MAX_BYTES = 10ull * 1024 * 1024;

// How many scans that read nothing the lock survives.
//
// The marker travels 29 px between scans on average, 130 px at worst,
// while the pinned window reaches 150 px in every direction, so it almost
// never leaves the window. A short patience is what loses it: at 12 (~4 s)
// a stretch of unreadable frames - the ship's lamp, a bright planet, a hull
// whose HUD is a colour the templates have not seen - throws the search
// back to the aim point, where it settles on the dashboard and stays.
//
// Holding longer costs nothing: the wide sweep is driven by its own counter
// and still comes every WIDE_SWEEP_EVERY-th scan, so a lock that really is
// dead does not block re-acquisition.
constexpr int LOCK_PATIENCE = 60;   // ~20 s
// How well the last picture of the marker has to match before the lock is
// moved onto it. High enough that terrain or a different HUD element does not
// pull the lock away, low enough to survive the marker changing size slightly
// as the ship closes in.
constexpr double LOCK_FOLLOW_NCC = 0.65;
constexpr int LOCK_FOLLOW_WINDOW = 150;     // px about the lock the follow searches, after the camera's shift
// Scans in a row the locked marker's picture is found nowhere in the area -
// the whole area is matched once the window about it missed - before the
// lock is let go: ~6 s at 300 ms. LOCK_PATIENCE only counts scans whose
// locator found no label at all, and in a cockpit it nearly always finds
// one, the HUD's own figures; without this cap a lock outlives its marker
// by minutes and keeps the whole-area match and locator running (354 ms a
// scan against 99 without them).
constexpr int LOCK_LOST_AFTER = 20;

// How many of the located candidates a scan actually tries.
//
// An unscanned contact carries the SAME map pin and a line of text
// ("UNKNOWN 6.2km"), and a planet ping puts a dozen of them up at once, all
// of them perfectly marker-shaped. The one rock that has actually been
// scanned - the only one carrying a number - is then just one candidate
// among many, and with three slots handed out by distance to the aim point
// it is routinely never looked at.
//
// Widening this is cheap because the template reader throws a contact out in
// microseconds: "6.2km" is three digits, a signature is four to six. Tesseract
// is the expensive part, so it stays rationed - see OCR_FALLBACK_CANDIDATES.
constexpr int SCAN_CANDIDATES = 12;
constexpr int OCR_FALLBACK_CANDIDATES = 3;
// How many of the candidates nearest the aim may be read a second time with
// the locator's row hint dropped - see GlyphReader::read. The hint is
// usually right; where it is wrong it caught the HUD line above or below
// and the row is scored across two baselines. Three, because the marker is
// what the player is pointing at and the list is sorted by that.
constexpr int SECOND_CHANCE_CANDIDATES = 3;
// The second reader's idle pace: after this many seconds without a find it
// reads on its own one row a scan at most, and none it has looked at lately
// (see the scan)
constexpr double LINE_IDLE_AFTER_S = 5.0;
constexpr int LINE_IDLE_ROWS = 1;
// ...and how long a row it looked at and found nothing in is left
// alone, and how many such rows are remembered. Resting is per ROW:
// a HUD row that stands still is read once every few seconds instead
// of never, and a row that was not there before is read at once.
constexpr double LINE_LOOK_AGAIN_S = 5.0;
constexpr size_t LINE_LOOKED_MOST = 12;

// After this long with nothing read, most scans look only at the area
// around the aim box rather than at everything the margin allows, and every
// WIDE_SWEEP_EVERY-th scan goes wide again to catch a marker off to the
// side. The capture stays the same rectangle either way - the tracking
// compares frame with frame and needs that - only the locator is handed
// less to sift.
//
// Measured under the six threads a scan may use, on the busiest frames
// there are (an ice field, 3,600 bright specks): the whole area costs
// 740 ms of processor time a sweep, the near area 155 ms. Seven near
// sweeps and one wide one, at 300 ms each, come to three quarters of a
// core.
constexpr double NEAR_SWEEP_AFTER = 15.0;   // seconds without a reading
constexpr int WIDE_SWEEP_EVERY = 8;         // ...and every eighth scan still goes wide
constexpr int NEAR_SWEEP_MARGIN = 150;      // px around the aim box

// A marker is anchored to a rock in 3D. The ship is never perfectly still -
// even parked it sways, and the HUD with it - so the plate never stops moving
// by a pixel or two. A row of digits that reads the same value at the SAME
// pixel over and over is therefore not a rock: it is part of the cockpit.
//
// This is what the ship's own status pills are - a coloured icon, white digits,
// a rounded plate, sitting in the corner forever. They pass every test the
// marker passes: the pin matches at 73 % (real markers run 52-100 %, so no
// threshold separates them), and what they read - 8390 - is an exact table
// value, 2x Tin. Standing still is the one thing they do that a rock cannot,
// and it is measurable; unchecked, the scan sits on them while the real
// marker is never looked at.
//
// Once a marker HAS been read, keeping the frame on it is worth far more than
// reading it again. The plate is the same handful of pixels from frame to
// frame, so matching the picture of it survives what the reader does not: a
// ship's lamp bleaching the plate, a different hull's HUD colour, a bright
// planet, the marker shrinking with distance. Recognition then only has to
// succeed ONCE instead of on every frame.
//
// So a successful match keeps the lock alive on its own. The cap is a
// safeguard, not a schedule: without one, a patch of terrain that happens to
// correlate would hold the lock for the rest of the session.
constexpr int LOCK_FOLLOW_PATIENCE = 200;   // ~60 s of tracking with no reading

// Reading the camera movement out of the picture. The response is phase
// correlation's own confidence that the two frames really are the same scene
// shifted; the cap rejects a jump no head turn could produce between two
// scans, which is what a scene change looks like.
// Measured against a recorded approach, comparing the shift this reports with
// how far the marker really travelled between the same two frames:
//
//     response 0.24 -> camera 14.3 px, marker 15 px
//     response 0.19 -> camera 25.3 px, marker 26 px
//     response 0.17 -> camera 33.2 px, marker 34 px
//     response 0.30 -> camera  2.1 px, marker  2 px
//
// Above about 0.15 the two agree to a pixel. Below 0.10 the answer is noise -
// jumps of several hundred pixels that no head turn produces. So the bar sits
// between them: when the view movement can be measured the box is carried by
// it, and when it cannot the box simply stays put, which is never worse.
constexpr double CAMERA_MIN_RESPONSE = 0.15;
constexpr double CAMERA_MAX_SHIFT_PX = 400.0;
// The picture is split into this many horizontal bands, and this many of them
// have to answer confidently before the box is moved. Measured on the live
// picture: with a region framed around the signature and the compass ribbon,
// four to six bands out of six answer on every single frame.
constexpr int CAMERA_BANDS = 6;
constexpr size_t CAMERA_MIN_BANDS = 3;

constexpr int STUCK_LIMIT = 40;          // ~15 s at the usual scan interval
constexpr int STUCK_DRIFT_PX = 3;        // what still counts as "the same pixel"
constexpr int BLACKLIST_SCANS = 150;     // ~1 min before it may be tried again
const char* const REGION_CONFIG_FILE = "region_config.txt";
const char* const INSTALL_ID_FILE = "install_id.txt";

// Application.cpp
std::string dataPath(const std::string& name);
void saveDebugCapture(const std::string& name, const cv::Mat& image);
// A debug CSV log: debug/<name>.csv, the header its first line must be, and
// the size past which it is started over (0: only another header does)
struct DebugCsv {
    const char* name;
    const char* header;
    std::uintmax_t maxBytes;
};
// rock_lists.csv's, rock_looks.csv's and rock_readings.csv's size
constexpr std::uintmax_t ROCK_LOG_MAX_BYTES = 20ull * 1024 * 1024;
// Opens `log` in `folder` for appending. With lookAtOld a file whose first
// line is another header, or that is past maxBytes, becomes <name>.old.csv
// first; a new file starts with the header. False where it did not open.
bool openDebugCsv(std::ofstream& out, const DebugCsv& log, bool lookAtOld = true,
                  const std::filesystem::path& folder = dataPath("debug"));
// A debug CSV log written all through a run: opened (openDebugCsv) at its
// first line, the same stream for every line after it, and shut for the rest
// of the run where it did not open
class DebugCsvStream {
public:
    explicit DebugCsvStream(const DebugCsv& log, std::filesystem::path folder = dataPath("debug"))
        : log_(log), folder_(std::move(folder)) {}
    bool open() {
        if (!tried_) {
            tried_ = true;
            open_ = openDebugCsv(out_, log_, true, folder_);
        }
        return open_;
    }
    std::ofstream& out() { return out_; }

private:
    DebugCsv log_;
    std::filesystem::path folder_;
    std::ofstream out_;
    bool tried_ = false;
    bool open_ = false;
};
// This moment in local time as `format` writes it, and its milliseconds: ".mmm"
std::string clockMillis(const char* format = "%H:%M:%S");
// A text for a quoted CSV field: '"' becomes '\'', a line end a blank, cut
// to `most` bytes
std::string csvSafe(std::string text, std::size_t most = std::string::npos);
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
extern std::string g_recResult;
extern int g_recValue;
#endif
extern Application* g_appInstance;
bool gameCovered(HWND game);

// The composition list's readings asked for one rock before the list stops
// asking every look; the loadout check waits for them too (HudLoadout.cpp)
constexpr int LIST_TRIES_RUNNING = 8;

// RockFeed.cpp
extern const DebugCsv ROCK_READINGS_LOG;

// ScanLoop.cpp
extern const DebugCsv SCAN_LOG;
// The end of a line of it: the last column, cpu_ms, and behind it the replayed
// recording's frame, which the header does not name (-1: none)
std::string scanLogEnd(double cpuMs, int replayFrame);

// ContentsJob.cpp
// (rock_lists.csv is a developer build's: a release has nothing to write)
#ifdef BEDROCK_DEV_TOOLS
void logRockList(const char* event, float jobMass, float rockMass, const RockContents* read, int tries,
                 const std::string& why);
#else
inline void logRockList(const char*, float, float, const RockContents*, int, const std::string&) {}
#endif
// Whether the list on view, read for the rock of `listMass`, stays beside
// the rock on view at `viewMass`: only for its own mass, or that mass with
// one figure misread (Application::readContentsOnHud)
bool listStaysOn(float listMass, float viewMass);
// ...and beside a mass one figure off its own only while the steadier has not
// started its sums again since the list came (`listRestarts` against
// `steadierRestarts`, FiveSteadier::restarts()): a new start and then another
// mass given is another rock; its own mass keeps the list whatever the starts
// (Application::readContentsOnHud)
bool listStaysOnRock(float listMass, float viewMass, int listRestarts, int steadierRestarts);
// Whether a look reads the list of a rock that has none on view: eight
// readings running, then one every five seconds - and the second of two
// readings (`secondOfTwo`: the last came back whole and new) at once
bool listReadNow(int tries, double secondsSinceLast, bool secondOfTwo);
// Whether a reading weighed by the look's own mass, another than the rock
// on view's (fiveListWeighedBy), is the rock on view's second reading all
// the same: its list `key` is the last whole reading `seen`, read while the
// rock of `seenFor` was on view, and the view shows that rock still, as it
// did when the reading was asked (`askedAt`) (Application::collectRockContents)
bool listIsTheViewsToo(const std::string& key, const std::string& seen, float seenFor, float askedAt, float viewMass);
// Whether a reading the view drops - weighed by the look's own mass, another
// than the rock on view's (`jobMass` against `askedAt`) - is the first of two
// for that mass: whole, and another list than the last whole reading `seen`
// (Application::collectRockContents)
bool listFirstForItsMass(bool whole, float jobMass, float askedAt, const std::string& key, const std::string& seen);
// Whether a look asks for a reading of the list at all, before the schedule
// (listReadNow): not while the list on view stands beside the rock on view's
// mass (listStaysOn, `listMass` against `viewMass`) - unless the look reads
// a mass of its own that is another rock's (`lookMass`, fiveListWeighedBy;
// 0 where it reads none): that reading is the next rock's, and the list on
// view stays (Application::readContentsOnHud)
bool listAsked(float listMass, float viewMass, float lookMass);
// Whether a whole reading is the second of two although another rock's list
// was read in between: the reading kept for its mass a few rocks back says
// the same (`keptSaysIt`, RockScans::ListReadings), and it was read for the
// mass on view (`jobMass` against `viewMass`) - never one weighed by the
// look's own mass of another rock (Application::collectRockContents)
bool listSecondByItsMass(bool keptSaysIt, float jobMass, float viewMass);
// A list as one line, ore:share:quality per line, the inert rest '-'
// (Application::takeRockContents' key)
std::string listKeyOf(const RockContents& read);
// A list the rock's looks summed give (readFiveListSum) goes on view only
// where the view has none for that rock: it never takes the place of a list
// on view (listBySum)
bool listBySum(bool listOnView, bool summedGiven);
// Which looks go into the rock's sum: a reading for the rock on view, on a
// look whose own mass read is that rock's - the looks the rock's list
// memory takes (fiveListVoices), so the sum starts anew where that does
bool listSums(bool sumOn, float jobMass, float viewMass, bool ownMassIsTheView);
// Whether a look the schedule leaves out (listReadNow) is read all the same,
// for the rock's sum alone and outside the count: the sum is on, the view
// has no list for the rock on view, and the sum takes the look (its own mass
// read is that rock's, not weighed by another rock's mass) - and not in the
// last second before the schedule's next reading (`secondsSinceLast` since
// the schedule's last) (Application::readContentsOnHud)
bool listSumAlone(bool sumOn, bool listOnView, bool ownMassIsTheView, bool weighedByAnother,
                  double secondsSinceLast);

// SignatureCapture.cpp
cv::Rect pictureFor(const CaptureRegion& aim);
// A rectangle of the screen as the capture takes it
inline CaptureRegion regionOf(const cv::Rect& r) {
    CaptureRegion region;
    region.x = r.x;
    region.y = r.y;
    region.width = r.width;
    region.height = r.height;
    return region;
}
// ...and back
inline cv::Rect rectOf(const CaptureRegion& r) {
    return cv::Rect(r.x, r.y, r.width, r.height);
}

// OverlayWindow.cpp
// The screen point a mouse message carries. Signed, as everywhere else in
// the app (GET_X_LPARAM): left of and above the primary monitor it is negative.
inline POINT screenPointOf(LPARAM lParam) {
    return POINT{(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)};
}

// ScanRecording.cpp
std::uintmax_t freeBytesAt(const std::string& dir);

// ServiceSharing.cpp
// A POST to Bedrock's services, its body JSON, off the UI thread: the answer -
// its HTTP status, 0 where it did not get there, and its body (64 KB at most)
HttpAnswer postJson(const std::string& url, std::vector<std::string> headers, const std::string& body);

// UexService.cpp
// Bedrock's UEX app token, read from beside the program
std::string uexToken();
long long secondsSinceWritten(const std::filesystem::path& file);
// `withoutToken` as uexAsk's: in, ask without the app token; out, UEX turned it away
std::string uexListCached(const std::filesystem::path& file, const char* endpoint, long long maxAge,
                          std::string& why, bool* withoutToken = nullptr);

// DatarunnerService.cpp
// A line reader of a job's own (the Datarunner's, the terminal's, the
// fabricator's), made on first use: a reader is used by one thread at a time
TextLineReader* ownReader(std::unique_ptr<TextLineReader>& reader);

// Snapshots.cpp
// A moment in local time as strftime's format writes it (LocalTime::text)
std::string timeStamp(const char* format, std::time_t when = std::time(nullptr));

}  // namespace app_detail

// seen as the anonymous namespace and the file's statics of the old src/Application.cpp were
using namespace app_detail;

}  // namespace SCMiner
