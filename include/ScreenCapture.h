#pragma once

#define NOMINMAX
#include <chrono>
#include <cstdint>
#include <functional>
#include <opencv2/opencv.hpp>
#ifdef _WIN32
#include <Windows.h>
#else
#include "Win32Shim.h"   // HWND, for gameWindow(): a name Application.cpp calls
#endif
#include <optional>
#ifndef _WIN32
#include <filesystem>
#include <functional>
#endif
#include "MiningData.h"
#include "GlyphReader.h"
#ifdef _WIN32
#include "DxgiCapture.h"
#endif

namespace SCMiner {

class ScreenCapture {
public:
    ScreenCapture();
    ~ScreenCapture();

    // Captures the entire (virtual) screen. On Linux: the game's window, in
    // its own coordinates - see LinuxCapture.h for why that is the picture -
    // or, for a game X11 cannot see, the window the desktop's screen-cast
    // portal shares (PortalCapture.h)
    cv::Mat captureScreen();

    // Captures a specific region (in the same coordinates captureScreen
    // uses). `light` false: not for rawStats (DxgiCapture::grab)
    cv::Mat captureRegion(const CaptureRegion& region, bool light = true);

    // Extracts the number area from the image (for the signature values)
    cv::Mat extractNumberRegion(const cv::Mat& image);

    // Builds OCR-ready binary images from several contrast channels
    // (grayscale, warm, cold, green) so digit color and background color do
    // not matter - ship UIs and backdrops vary. Channels that do not contain
    // a digit-like line are omitted; the result may be empty.
    std::vector<cv::Mat> preprocessCandidates(const cv::Mat& image);

    // Locates signature labels (the warm rounded panel carrying the pin icon
    // and the value) anywhere inside the given image. Needed for head
    // tracking: the marker is anchored to the rock in 3D, so it slides across
    // the screen whenever the view moves and a fixed crop misses it.
    // Returns rects in image coordinates, most label-like first.
    std::vector<cv::Rect> locateSignatureLabels(const cv::Mat& image, int maxResults = 6);

    // The digit row inside one of the rects the last locateSignatureLabels
    // returned (same coordinates), for the reader's row hint - or nothing
    // for a rect it did not hand out.
    std::optional<cv::Rect> rowOf(const cv::Rect& label) const;
    // ...and what the locator's probe made of it, for the reader to go on
    // from (GlyphReader::read), handed over once; null where the reader has
    // to look for itself
    std::shared_ptr<const ProbedCrop> takeProbed(const cv::Rect& label);

    // The game's drawing surface, in virtual-screen coordinates. Everything
    // worth looking at lives inside it, so the search is pinned to this rather
    // than to a monitor: it cannot then reach the desktop, the taskbar or a
    // window in front of the game, and it stays correct when the game is moved
    // or run windowed. Empty when Star Citizen is not running. On Linux the
    // picture IS the window, so this is (0, 0, width, height).
    static std::optional<cv::Rect> gameViewport();
    // Blacks out, in a picture of the screen region `area`, every part one
    // of `covers` (screen rectangles) lies over. For Bedrock's own windows:
    // on Windows the picture is the desktop as it is shown, so the overlay
    // laid over the game is in it and would be read as a signature of its
    // own making. Public for the self-test.
    static void maskCovered(cv::Mat& picture, const cv::Rect& area, const std::vector<cv::Rect>& covers);
    // What of `rect` the rectangle `over` leaves showing, in up to four
    // pieces: a window of Bedrock's under the game's is in the picture only
    // where the game's window is not. Public for the self-test.
    static std::vector<cv::Rect> uncovered(const cv::Rect& rect, const cv::Rect& over);
    // Whether captureRegion blacks Bedrock's own windows out (on unless a
    // dev check wants the picture as the screen gives it)
    static inline bool maskOwnWindows = true;
#ifdef _WIN32
    // A small box of the screen for the marker label's follower thread, off
    // the scan's own duplication (one per output and process) and with its
    // tone curve: taken without waiting for a frame and without blacking
    // anything out, the capture's lock never held while the GPU copies it
    // (DxgiCapture::copyBox). `frame` says which frame it is of - the same
    // number again means nothing new. `tick`: how often the follower asks
    // (the scan's grabs take what it asked as fresh for that long and a
    // margin). Empty where duplication is not to be had.
    cv::Mat grabBox(const cv::Rect& box, std::uint64_t* frame, std::chrono::microseconds tick);
    // ...by GDI where the scan's own pictures come by GDI (no Desktop
    // Duplication: a remote session, a driver that refuses): BitBlt of the box
    // off the screen's DC, every grab a new picture. Public for the timing.
    static cv::Mat grabBoxGdi(const cv::Rect& box);
    // Whether the follower takes its box by GDI: only where duplication gave
    // none and the scan's own pictures come by GDI too - the plate's picture
    // (cut from the scan's) and the follower's boxes must come the same way:
    // on an HDR display GDI's picture is clipped where duplication's is tone
    // mapped. Public for the self-test.
    static bool followByGdi(bool duplicationGaveBox, bool scanOnGdi) { return !duplicationGaveBox && scanOnGdi; }
#endif
    // The game's window itself (class CryENGINE), or null when it is not up.
    // Null on Linux always: the game is an X11 window there, not a Win32 one,
    // and the two callers only ask whether it has the focus and where its
    // exe is.
    static HWND gameWindow();
    // Whether the game is there but minimised: windows of its class, every
    // one of them minimised. Nothing of it is on the screen then. False
    // while one is up, and where none is found at all - a patch that renames
    // the class must not stop the scan. Another class for the self-test.
    // False on Linux, where the picture is the game's window itself.
    static bool gameMinimised(const char* windowClass = "CryENGINE");
#ifdef BEDROCK_DEV_TOOLS
    // SCMINER_REPLAY=<folder>: a recording on show in place of the game
    // (Linux only for now) - the index of the frame on show, -1 when none is
    static int replayFrame();
#endif
#ifndef _WIN32
    // Lets a game outside X11's sight be read through the desktop's
    // screen-cast portal, the desktop's restore token kept in `tokenFile`.
    // Only the app itself turns it on: the self-test, the shot run and the
    // tools never make the desktop ask the player anything. `shared` is
    // called once, the first time the desktop shares the game.
    static void allowPortal(const std::filesystem::path& tokenFile, std::function<void()> shared = {});
    // The game's X11 window as the scan found it last (gameViewport), for the
    // marker label's thread (MarkerLabelX11.h) - safe from any thread; 0
    // while there is none or the game is read through the portal
    static std::uint32_t x11GameWindow();
    // ...where its process, title or class says it is the game's; 0 also for the one big window the scan guesses -
    // another program's, maybe: the overlay lets no clicks through to that (LinuxWindows::frontNow)
    static std::uint32_t x11NamedGameWindow();
    // ...and whether the screen-cast portal is the way to the game now
    static bool portalWay();
    // ...or why not (PortalCapture::why), for the session file
    static std::string portalNote();

    // Bedrock's side of the X11 desktop, for its own windows in the portal's
    // picture: a monitor's stream shows all that is on the monitor, the
    // overlay over the game and the marker label included, and the scan
    // would read their figures as the game's. Coordinates on the X11 root.
    struct Desktop {
        std::vector<cv::Rect> monitors;   // XRandR's
        std::vector<cv::Rect> ownOnTop;   // Bedrock's windows sure to be over the game
        int primary = -1;                 // which of `monitors` XRandR names the primary, -1: none
    };
    // How to look (the GUI's, which has the X11 connection); called on the
    // thread that sets it only, the scan's other threads reuse the last look
    static void setDesktop(std::function<Desktop()> look);
    // Where the portal's frame stands on the X11 root (PortalCapture::onRoot),
    // as gameViewport found it last: for the marker label over a game on
    // Wayland itself. Safe from any thread; none while the portal is not
    // the way to the game, or where the frame stands on no one monitor.
    // Bedrock's windows are blacked out of a monitor's picture only: a
    // window's has none of them (PortalCapture::carriesOwnWindows).
    struct PortalPlace {
        cv::Rect onRoot;
        cv::Size frame;
        bool blackOut = true;
    };
    static std::optional<PortalPlace> portalPlace();
    // ...in words, or why the frame has no place (PortalCapture::placeWords):
    // where the marker label stands, for the session file
    static std::string portalPlaceNote();
    // A box of the portal's newest frame for the label's follower
    // (PortalCapture::grabBox), Bedrock's own windows blacked out of a monitor's
    static cv::Mat portalBox(const cv::Rect& box, std::uint64_t* frame);
    // The portal's picture of `area` (frame coordinates) as the scan gets
    // it, every one of `ownOnTop` (on the root) blacked out where the frame
    // stands at `place` - none without one, nor where the place says the
    // picture has none of them (a window's). Public for the self-test.
    static void maskOwn(cv::Mat& picture, const cv::Rect& area, const std::optional<PortalPlace>& place,
                        const std::vector<cv::Rect>& ownOnTop);
#endif

    // Which path the last capture actually used, for diagnostics: callers
    // need to be able to say whether they are looking at an HDR desktop
    // through duplication or at GDI's clipped 8-bit version of it.
    enum class Source { None, Dxgi, DxgiHdr, Gdi, Composite, Portal };
    Source lastSource() const { return lastSource_; }
#ifdef _WIN32
    // What the last HDR capture measured, in scRGB units; empty for SDR
    std::string rawStats() const { return dxgi_.rawStats(); }
#else
    std::string rawStats() const { return {}; }   // no HDR path on Linux
#endif
    const std::string& captureNote() const { return captureNote_; }

    // Lets the caller pump its window between the locator's probe readings
    void setYield(std::function<void()> f) { yield_ = std::move(f); }

private:
#ifdef _WIN32
    // Desktop Duplication, tried before GDI. See DxgiCapture for why.
    DxgiCapture dxgi_;
#endif
    std::function<void()> yield_;
    Source lastSource_ = Source::None;
    std::string captureNote_;

#ifdef _WIN32
    // the scan's last region came by GDI (captureRegion; under the capture's
    // lock): the follower's boxes then come by GDI too (grabBox)
    bool scanOnGdi_ = false;
    std::uint64_t gdiBoxes_ = 0;   // the follower's GDI boxes so far, each a new picture
    // Windows GDI handles
    HDC hdcScreen_;
    HDC hdcMemDC_;
    HBITMAP hBitmap_;

    // Converts an HBITMAP to cv::Mat
    cv::Mat hBitmapToMat(HBITMAP hBitmap, int width, int height);
#endif

    // locateSignatureLabels on a picture already at the reader's reference
    // scale - the whole search, with every pixel bar as it was measured
    std::vector<cv::Rect> locateAtReferenceScale(const cv::Mat& image, int maxResults);
    // Every rect the last search handed out with the row it grew from and
    // what its probe made of it: at the reference scale as found, and in the
    // caller's pixels for rowOf and takeProbed
    struct Located {
        cv::Rect rect, row;
        std::shared_ptr<const ProbedCrop> probed;
    };
    std::vector<Located> referenceLabels_;
    std::vector<Located> lastLabels_;
};

} // namespace SCMiner
