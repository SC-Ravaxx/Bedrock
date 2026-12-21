// The marker label's part of the app (MarkerLabel.h; MarkerLabelWindow.h on
// Windows, MarkerLabelX11.h on Linux): a reading the scan accepted puts the
// label up under the marker; each round of the main loop says whether it may
// stay up and lights its red rim on the overlay's beat for the first ten
// seconds. On Linux for a game read through X11, and for one on the Wayland
// desktop itself whose monitor, or whose window in full screen, is shared
// through the portal.
#include "AppInternal.h"

#include "MarkerLabel.h"
#include "ShownSignature.h"
#ifdef _WIN32
#include "MarkerLabelWindow.h"
#else
#include "MarkerLabelX11.h"

#include <QGuiApplication>
#include <QScreen>
#endif

namespace SCMiner {

namespace {

// What keeps the label from being allowed, for the dev build's diary
#ifndef _WIN32
// Whether the label has somewhere to stand: the game's X11 window, or a
// place on the root for the portal's picture (MarkerLabelX11.h)
bool labelCanStand() {
    return ScreenCapture::x11GameWindow() != 0 || ScreenCapture::portalPlace().has_value();
}
#endif

const char* markerLabelWhyNot(bool on, bool live, bool rockInView) {
    if (!on) return "the setting is off";
    if (!live) return "live is off";
    if (rockInView) return "a rock's panel is up";
#ifndef _WIN32
    if (!labelCanStand()) {
        return "neither an X11 game window nor a place on the root for the portal's picture (session.txt's marker "
               "label line says why): no label there";
    }
#endif
    return nullptr;
}

unsigned dpiOfGame() {
#ifdef _WIN32
    const HWND game = ScreenCapture::gameWindow();
    const UINT dpi = game ? GetDpiForWindow(game) : 0;
    return dpi ? dpi : 96;
#else
    // the game window's own pixels: the label at the overlay's 100 %
    return 96;
#endif
}

}  // namespace

bool Application::markerLabelAllowed() const {
    return markerLabelOn_ && liveModeActive_ && gui_ && !gui_->rockInView()
#ifndef _WIN32
           // a game on the Wayland desktop itself: only where its picture has a place (MarkerLabelX11.h)
           && labelCanStand()
#endif
        ;
}

void Application::paintMarkerLabel(bool rim, unsigned dpi) {
    if (!markerLabel_ || !gui_ || !markerLabelWords_) return;
    MarkerLabel::Picture picture = gui_->paintMarkerLabel(*markerLabelWords_, rim, dpi);
    markerLabel_->setPicture(picture.width, picture.height, std::move(picture.pixels));
    markerLabelRim_ = rim;
    markerLabelDpi_ = dpi;
}

void Application::markerLabelSighted(int value, const cv::Rect& takenFrom, const cv::Mat& crop,
                                     const cv::Rect& plateInCrop, const cv::Rect& digitsInCrop) {
    if (!markerLabelOn_ || !gui_ || crop.empty()) return;
#ifndef _WIN32
    // a game read through the portal without a place for its picture gets none (MarkerLabelX11.h)
    if (!labelCanStand()) return;
#endif
    // the plate the reading found, not the crop round it: the crop's size
    // changes from look to look by 40 px and more
    const cv::Rect plate = plateInCrop & cv::Rect(0, 0, crop.cols, crop.rows);
    if (plate.width < 12 || plate.height < 6) return;
    const cv::Rect onScreen(takenFrom.x + plate.x, takenFrom.y + plate.y, plate.width, plate.height);
    // ...and not on what the scan has just found to be the cockpit's own
    if (blacklistLeft_ > 0 && (onScreen & blacklistRect_).area() > 0) return;
    if (!markerLabel_) {
#ifdef _WIN32
        markerLabel_ = std::make_unique<MarkerLabelWindow>(
            [this](const cv::Rect& box, std::uint64_t* frame, std::chrono::microseconds tick) {
                return screenCapture_.grabBox(box, frame, tick);
            },
            [] { return ScreenCapture::gameWindow(); });
#else
        // its own connection to the X server; the game's window as the scan
        // found it last (or, without one, the portal's place); steps at the
        // display's rate
        const QScreen* screen = QGuiApplication::primaryScreen();
        markerLabel_ = std::make_unique<MarkerLabelWindow>([] { return ScreenCapture::x11GameWindow(); },
                                                           screen ? screen->refreshRate() : 60.0);
#endif
    }
    const auto words = gui_->markerLabelWords();
    if (!words) {
        // no exact match here, a row out of place: no label
        markerLabelWords_.reset();
        markerLabel_->allow(false, 0, "no words - the first match is not exact, or not of this place");
        return;
    }
    const bool sameSighting = markerLabel_->upSince().has_value() && value == markerLabelValue_;
    const bool wanted = gui_->markerLabelWanted();
    const unsigned dpi = dpiOfGame();
    double shownFor = 0.0;
    if (sameSighting) {
        shownFor = std::chrono::duration<double>(std::chrono::steady_clock::now() - *markerLabel_->upSince()).count();
    }
    const bool rim = MarkerLabel::rimOn(wanted, shownFor, gui_->pulseOn());
    if (!markerLabelWords_ || markerLabelWords_->text != words->text || markerLabelWords_->mineral != words->mineral ||
        wanted != markerLabelWanted_ || rim != markerLabelRim_ || dpi != markerLabelDpi_ || !sameSighting) {
        markerLabelWords_ = words;
        markerLabelWanted_ = wanted;
        paintMarkerLabel(rim, dpi);
    }
    markerLabelValue_ = value;
    // the figures' row on the screen, where the reader gave one
    const cv::Rect digits = digitsInCrop.area() > 0 ? digitsInCrop + takenFrom.tl() : cv::Rect();
    markerLabel_->sighted(value, onScreen, crop, takenFrom.tl(), app_detail::pictureFor(signatureRegion_), digits);
    markerLabel_->allow(markerLabelAllowed(), gui_->signatureOnShow(), markerLabelWhyNot(markerLabelOn_,
                        liveModeActive_, gui_->rockInView()));
}

void Application::tendMarkerLabel() {
#ifndef _WIN32
    // Settings' line under its box: no label while the game is read through
    // the portal without a place on the root for its picture
    if (gui_) gui_->setMarkerLabelPortal(ScreenCapture::portalWay() && !ScreenCapture::portalPlace());
    // ...and session.txt again when where it stands changes: written at the
    // first scan, it says nothing yet of a picture the portal shares later
    static std::string placeSaid;
    const std::string place = ScreenCapture::portalWay() ? ScreenCapture::portalPlaceNote() : placeSaid;
    if (place != placeSaid) {
        placeSaid = place;
        writeSessionInfo();
    }
#endif
    tendShownSignature();
    if (!markerLabel_ || !gui_) return;
    markerLabel_->allow(markerLabelAllowed(), gui_->signatureOnShow(),
                        markerLabelWhyNot(markerLabelOn_, liveModeActive_, gui_->rockInView()));
    markerLabel_->keepOutOfCaptures(
        MinerGUI::keptOutOfCaptures(true, liveModeActive_, gui_->overlayInCapturesOn()));
    // the rim on the overlay's beat, for the first ten seconds it is up
    const auto since = markerLabel_->upSince();
    const double shownFor =
        since ? std::chrono::duration<double>(std::chrono::steady_clock::now() - *since).count() : 0.0;
    const bool rim = since.has_value() && MarkerLabel::rimOn(markerLabelWanted_, shownFor, gui_->pulseOn());
    if (since && rim != markerLabelRim_) paintMarkerLabel(rim, markerLabelDpi_ ? markerLabelDpi_ : dpiOfGame());
}

void Application::tendShownSignature() {
    if (!gui_) return;
    const int shown = gui_->signatureOnShow();
    if (shown <= 0) return;
    ShownSignature::Evidence e;
    e.live = liveModeActive_;
    e.read = signatureReadAt_.has_value();
    if (signatureReadAt_) {
        e.sinceRead = std::chrono::duration<double>(std::chrono::steady_clock::now() - *signatureReadAt_).count();
    }
    if (markerLabel_) {
        const MarkerLabelWindow::Following f = markerLabel_->following();
        e.followed = f.value == shown;
        e.lostSinceRead = f.lost == shown && signatureReadAt_ && f.lostAt > *signatureReadAt_;
    }
    if (ShownSignature::stays(e)) return;
    // gone with its marker: the overlay and the Scan page's card show their
    // empty state, the recording 0, and the next reading shows it again
    std::cout << "\n[signature " << shown << " taken off: " << ShownSignature::why(e) << "]" << std::flush;
    if (lastRecognizedSignature_ == shown) lastRecognizedSignature_ = 0;
    signatureReadAt_.reset();
    gui_->updateResults(0, {}, -1.0, false);
}

}  // namespace SCMiner
