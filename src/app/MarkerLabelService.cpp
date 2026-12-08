// The marker label's part of the app (MarkerLabel.h, MarkerLabelWindow.h): a
// reading the scan accepted puts the label up under the marker; each round of
// the main loop says whether it may stay up and lights its red rim on the
// overlay's beat for the first ten seconds. Windows only.
#include "AppInternal.h"

#ifdef _WIN32
#include "MarkerLabel.h"
#include "MarkerLabelWindow.h"

namespace SCMiner {

namespace {

// What keeps the label from being allowed, for the dev build's diary
const char* markerLabelWhyNot(bool on, bool live, bool rockInView) {
    if (!on) return "the setting is off";
    if (!live) return "live is off";
    if (rockInView) return "a rock's panel is up";
    return nullptr;
}

unsigned dpiOfGame() {
    const HWND game = ScreenCapture::gameWindow();
    const UINT dpi = game ? GetDpiForWindow(game) : 0;
    return dpi ? dpi : 96;
}

}  // namespace

bool Application::markerLabelAllowed() const {
    return markerLabelOn_ && liveModeActive_ && gui_ && !gui_->rockInView();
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
    // the plate the reading found, not the crop round it: the crop's size
    // changes from look to look by 40 px and more
    const cv::Rect plate = plateInCrop & cv::Rect(0, 0, crop.cols, crop.rows);
    if (plate.width < 12 || plate.height < 6) return;
    const cv::Rect onScreen(takenFrom.x + plate.x, takenFrom.y + plate.y, plate.width, plate.height);
    // ...and not on what the scan has just found to be the cockpit's own
    if (blacklistLeft_ > 0 && (onScreen & blacklistRect_).area() > 0) return;
    if (!markerLabel_) {
        markerLabel_ = std::make_unique<MarkerLabelWindow>(
            [this](const cv::Rect& box, std::uint64_t* frame, std::chrono::microseconds tick) {
                return screenCapture_.grabBox(box, frame, tick);
            },
            [] { return ScreenCapture::gameWindow(); });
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

}  // namespace SCMiner

#endif  // _WIN32
