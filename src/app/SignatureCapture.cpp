// The signature's capture: the aim box, the tracking search area, live mode,
// camera motion, the lock, the candidates, a single scan and the HUD scale.
#include "AppInternal.h"

namespace SCMiner {

// The aim box for a game drawn in this viewport, in the proportions of a
// 5120x1440 viewport: 352x180 with its centre at 2560,475 - centred on the
// crosshair, a third of the way down - and 250 px of search margin around
// it (400 takes in the top of a Prospector's screen and the lower canopy
// of a fighter: see g_outside). On 53 markers read in that setup, the
// centres sat at y 402-547 (mean 486) and x 2522-2565, the plates from
// 382 to 567. Everything scales with the HEIGHT: the HUD keeps its size
// relative to the vertical field of view, an ultrawide only adds width at
// the sides. And it sits wherever the viewport is, so the box lands on the
// monitor the game runs on in a multi-monitor setup.
CaptureRegion Application::defaultAimBox(const cv::Rect& viewport, int* margin) {
    const double h = viewport.height;
    CaptureRegion box;
    box.width = (std::max)(40, static_cast<int>(std::lround(h * 352.0 / 1440.0)));
    box.height = (std::max)(20, static_cast<int>(std::lround(h * 180.0 / 1440.0)));
    box.x = viewport.x + viewport.width / 2 - box.width / 2;
    box.y = viewport.y + static_cast<int>(std::lround(h * 475.0 / 1440.0)) - box.height / 2;
    box.autoDetect = true;
    if (margin) *margin = (std::max)(50, static_cast<int>(std::lround(h * 250.0 / 1440.0)));
    return box;
}

bool Application::refreshAutoAim(bool announce) {
    if (!aimAuto_) return false;
    cv::Rect viewport;
    if (auto found = ScreenCapture::gameViewport()) {
        viewport = *found;
    } else {
        // No game window yet: the primary monitor, until there is one
        viewport = cv::Rect(0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    }
    if (viewport == aimViewport_) return false;
    aimViewport_ = viewport;
    int margin = trackMargin_;
    signatureRegion_ = defaultAimBox(viewport, &margin);
    trackMargin_ = margin;
    hasLastLabel_ = false;   // the box moved, tracking starts over
    lockPatch_.release();
    if (announce) {
        std::cout << "Aim box from the " << viewport.width << "x" << viewport.height << " viewport at "
                  << viewport.x << "," << viewport.y << ": " << signatureRegion_.x << ","
                  << signatureRegion_.y << " " << signatureRegion_.width << "x" << signatureRegion_.height
                  << ", margin " << trackMargin_ << std::endl;
    }
    if (gui_) {
        gui_->setRegionValues(signatureRegion_.x, signatureRegion_.y,
                              signatureRegion_.width, signatureRegion_.height);
        gui_->setRegionAuto(true);
    }
    return true;
}

cv::Rect Application::allowedArea() const {
    // The signature always appears in one part of the HUD. The user marks that
    // part with the overlay, and this is the hard boundary drawn from it: that
    // region plus the tracking margin, and nothing else, ever.
    //
    // A search that may sweep the whole monitor locks onto anything
    // plate-shaped: the power management panel, the mining laser readout, the
    // status pills in the corner, chat. All of those produce digits, and
    // digits that resolve against the signature table get shown as a reading.
    // Bounding the search stops that at the source instead of trying to tell
    // a real reading from a false one after the fact.
    const cv::Rect aim(signatureRegion_.x, signatureRegion_.y,
                       signatureRegion_.width, signatureRegion_.height);
    cv::Rect area(aim.x - trackMargin_, aim.y - trackMargin_,
                  aim.width + 2 * trackMargin_, aim.height + 2 * trackMargin_);

    // ...and inside the game picture, never the desktop, the taskbar or a
    // window in front of it
    const POINT aimCentre{aim.x + aim.width / 2, aim.y + aim.height / 2};
    cv::Rect screen(GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                    GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN));
    if (HMONITOR monitor = MonitorFromPoint(aimCentre, MONITOR_DEFAULTTONEAREST)) {
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (GetMonitorInfo(monitor, &info)) {
            screen = cv::Rect(info.rcMonitor.left, info.rcMonitor.top,
                              info.rcMonitor.right - info.rcMonitor.left,
                              info.rcMonitor.bottom - info.rcMonitor.top);
        }
    }
    if (auto viewport = ScreenCapture::gameViewport()) {
        if (viewport->contains(cv::Point(aimCentre.x, aimCentre.y))) screen = *viewport;
    }

    area &= screen;
    return area;
}

CaptureRegion Application::trackingSearchArea() const {
    const cv::Rect aim(signatureRegion_.x, signatureRegion_.y,
                       signatureRegion_.width, signatureRegion_.height);
    const cv::Rect screen = allowedArea();

    // Lost the marker for a while? Search the whole ALLOWED AREA again - the
    // marked region and its margin, not the monitor. That is what the boundary
    // is for: re-acquiring may look anywhere the signature can legitimately
    // appear, and nowhere else.
    if (missStreak_ >= REACQUIRE_AFTER_MISSES) {
        missStreak_ = 0;
        CaptureRegion whole;
        whole.x = screen.x;
        whole.y = screen.y;
        whole.width = screen.width;
        whole.height = screen.height;
        return whole;
    }

    // Pinned to the marker while the lock holds, wide around the aim point
    // once it is gone
    cv::Rect anchor = aim;
    int margin = trackMargin_;
    if (hasLastLabel_ && (lastLabelRect_ & screen).area() > 0) {
        anchor = lastLabelRect_;
        margin = (std::max)(LOCK_MARGIN_PX, anchor.height * 3);
        // The picture was not where it was left - a head turn, most likely.
        // Look further before concluding the marker is gone.
        if (followMissed_) margin *= LOCK_WIDEN_FACTOR;
    }


    cv::Rect area(anchor.x - margin, anchor.y - margin,
                  anchor.width + 2 * margin, anchor.height + 2 * margin);
    area &= screen;

    CaptureRegion region;
    region.x = area.x;
    region.y = area.y;
    region.width = area.width;
    region.height = area.height;
    return region;
}

void Application::applyLiveMode(bool active) {
    liveModeActive_ = active;
    std::cout << "Live mode: " << (active ? "ON" : "OFF") << std::endl;
    // What the player flies may have changed while nothing was looked at: the
    // first look reads the loadout, so a ship switched while live was off is
    // picked up the first time live starts.
    if (active) loadoutLookAgain();

    // Record only while scanning, and only the area the scan looks at - five
    // one-minute clips that overwrite each other, so the last five minutes are
    // always on disk and nothing grows without bound.
    if (active && recordScans_) {
        const std::uintmax_t free = freeBytesAt(dataPath("debug/recording"));
        if (free < RECORD_MIN_FREE_BYTES) {
            std::cout << "[recorder] only " << (free >> 20)
                      << " MB free on this drive - recording stays off" << std::endl;
        } else if (!recorder_.start(dataPath("debug/recording"), 1000.0 / (std::max)(1, captureIntervalMs_),
                                    RECORD_SEGMENT_SECONDS, RECORD_SEGMENTS)) {
            std::cout << "[recorder] " << recorder_.lastError() << std::endl;
        }
    } else {
        recorder_.stop();
    }

    // Hide the overlay in live mode (it would disturb the OCR)
    if (overlayHwnd_) {
        ShowWindow(overlayHwnd_, active ? SW_HIDE : SW_SHOW);
    }

    saveRegionConfig();   // so a restart comes back in the same state
}

void Application::trackCameraMotion(const cv::Mat& view) {
    // The marker hangs on a rock in the world. When the head turns it slides
    // across the screen - and so does everything else the world contains:
    // terrain, the horizon, the other contacts, the compass ribbon. That whole
    // shift IS the camera movement, and phase correlation reads it straight
    // out of two consecutive frames without knowing what any of it depicts.
    //
    // So the box does not need to recognise the marker again to stay on it;
    // it needs to move exactly as far as the view moved. Recognition then
    // only has to succeed once.
    //
    // This works because the area is captured at a FIXED rectangle, so a
    // shift measured between two frames is a shift on screen, with no window
    // bookkeeping in between.
    // Nothing to move without a lock: the shift measured then goes nowhere,
    // and measuring it costs 36 ms a scan over the 1152 x 965 area.
    // The view kept from the last scan is let go too; the scan that finds a
    // marker starts the pair afresh, and the box it draws is fresh anyway.
    if (!hasLastLabel_) {
        previousView_.release();
        return;
    }
    cv::Mat grey;
    cv::cvtColor(view, grey, cv::COLOR_BGR2GRAY);
    grey.convertTo(grey, CV_32F, 1.0 / 255.0);

    if (previousView_.size() == grey.size() && hasLastLabel_) {
        // Measured live while the view was turning: one correlation over the
        // whole area answers with a confidence of 0.26, while single
        // horizontal bands answer with 0.57 to 0.66 - and all of them agree on
        // the shift to within half a pixel. The area contains things that do
        // NOT move with the view (the canopy frame, the ship's instruments)
        // and they drag a single whole-picture correlation towards zero.
        //
        // So each band is asked separately and the median of those that answer
        // confidently is taken. The median is the point: a band that gets
        // fooled by a static instrument cannot move the result, because the
        // bands that saw the world outvote it.
        std::vector<double> dx, dy;
        const int bandHeight = grey.rows / CAMERA_BANDS;
        for (int b = 0; bandHeight > 8 && b < CAMERA_BANDS; b++) {
            const cv::Rect strip(0, b * bandHeight, grey.cols, bandHeight);
            double response = 0.0;
            const cv::Point2d shift =
                cv::phaseCorrelate(previousView_(strip), grey(strip), cv::noArray(), &response);
            if (response < CAMERA_MIN_RESPONSE) continue;
            if (std::abs(shift.x) >= CAMERA_MAX_SHIFT_PX ||
                std::abs(shift.y) >= CAMERA_MAX_SHIFT_PX) continue;
            dx.push_back(shift.x);
            dy.push_back(shift.y);
        }

        // Too few bands agreeing means the picture changed rather than moved -
        // a menu opening, a cut, the area going dark. Then the box stays where
        // it is, which is never worse than moving it on a guess.
        if (dx.size() >= CAMERA_MIN_BANDS) {
            std::sort(dx.begin(), dx.end());
            std::sort(dy.begin(), dy.end());
            lastLabelRect_.x += static_cast<int>(std::lround(dx[dx.size() / 2]));
            lastLabelRect_.y += static_cast<int>(std::lround(dy[dy.size() / 2]));
        }
    }
    previousView_ = grey;
}

void Application::followLockedMarker(const cv::Mat& searchImage, const CaptureRegion& search) {
    followedNow_ = false;
    if (!hasLastLabel_ || lockPatch_.empty() || searchImage.empty()) return;
    if (lockPatch_.type() != searchImage.type()) return;
    if (searchImage.cols < lockPatch_.cols || searchImage.rows < lockPatch_.rows) return;
    // A full-monitor sweep is both far too big to match a template across and
    // the wrong situation for it: sweeping means the marker has been gone for
    // a while, not that it moved a little since the last scan.
    if (static_cast<long long>(searchImage.total()) > 1200000LL) return;

    // About where the lock was - the camera's shift is already in it - and
    // not over the whole area: the marker moves a few pixels between scans,
    // and a match over the whole 1152 x 965 area costs 189 ms a scan where
    // one over 420 x 340 costs 19. When the last follow missed, the whole
    // area is searched.
    cv::Rect window(0, 0, searchImage.cols, searchImage.rows);
    if (!followMissed_) {
        const cv::Rect about(lastLabelRect_.x - search.x - LOCK_FOLLOW_WINDOW, lastLabelRect_.y - search.y - LOCK_FOLLOW_WINDOW,
                             lastLabelRect_.width + 2 * LOCK_FOLLOW_WINDOW, lastLabelRect_.height + 2 * LOCK_FOLLOW_WINDOW);
        const cv::Rect clipped = about & window;
        if (clipped.width > lockPatch_.cols + 8 && clipped.height > lockPatch_.rows + 8) window = clipped;
    }
    cv::Mat corr;
    cv::matchTemplate(searchImage(window), lockPatch_, corr, cv::TM_CCOEFF_NORMED);
    double best = 0.0;
    cv::Point at;
    cv::minMaxLoc(corr, nullptr, &best, nullptr, &at);
    at += window.tl();
    if (best < LOCK_FOLLOW_NCC) {
        followMissed_ = true;   // widen the window for the next scan
        // ...and a picture found nowhere for LOCK_LOST_AFTER scans has left
        // the screen: the lock goes with it
        if (++lockLost_ >= LOCK_LOST_AFTER) {
            hasLastLabel_ = false;
            lockPatch_.release();
            lockLost_ = 0;
            lockMisses_ = 0;
            followOnly_ = 0;
            followMissed_ = false;
        }
        return;
    }

    lockLost_ = 0;
    followMissed_ = false;
    followedNow_ = true;
    lastLabelRect_ = cv::Rect(at.x + search.x, at.y + search.y,
                              lockPatch_.cols, lockPatch_.rows);

    // Finding the plate again IS the confirmation. The value it carries has
    // not changed just because this frame could not be read - the marker is
    // still there, in view, and now the frame is back on top of it. Letting
    // the lock die here throws the search back onto the dashboard every time
    // the light changes.
    lockMisses_ = 0;
    if (++followOnly_ > LOCK_FOLLOW_PATIENCE) {
        hasLastLabel_ = false;
        lockPatch_.release();
        followOnly_ = 0;
    }
}


std::vector<Application::LabelCandidate> Application::captureSignatureCandidates(int maxCandidates) {
    const cv::Rect fixedRect(signatureRegion_.x, signatureRegion_.y,
                             signatureRegion_.width, signatureRegion_.height);

    auto fixedOnly = [&]() -> std::vector<LabelCandidate> {
        lastScanTracked_ = false;
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
        const auto fixedWall = std::chrono::system_clock::now();
        const auto fixedGrab = std::chrono::steady_clock::now();
#endif
        cv::Mat image = screenCapture_.captureRegion(signatureRegion_);
        if (image.empty()) return {};
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
        if (session_.active()) aimPicture_ = session_.take("aim", image, fixedWall, fixedGrab);
#endif
        return {{image, fixedRect, cv::Rect(), image, cv::Point()}};
    };

    if (!autoTrack_) {
        return fixedOnly();
    }

    // Always the same rectangle: the whole allowed area. A window that moves
    // with the lock makes every frame incomparable with the last, and
    // comparing them is exactly how the view movement is measured below.
    const cv::Rect bounds = allowedArea();
    CaptureRegion search;
    search.x = bounds.x;
    search.y = bounds.y;
    search.width = bounds.width;
    search.height = bounds.height;
    if (search.width < 40 || search.height < 20) {
        return fixedOnly();
    }

    const auto stageClock = std::chrono::steady_clock::now();
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    const auto stageWall = std::chrono::system_clock::now();
#endif
    auto stageMs = [](std::chrono::steady_clock::time_point t) {
        return std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t).count();
    };
    cv::Mat searchImage = screenCapture_.captureRegion(search);
    g_captureMs = stageMs(stageClock);
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    // Ctrl+Alt+R: the crop as captured, before anything reads it
    if (session_.active()) aimPicture_ = session_.take("aim", searchImage, stageWall, stageClock);
#endif
    // Every frame is wider than the pipe to ffmpeg, so this waits for the
    // encoder on every scan. Worth seeing as its own number: recording is
    // a diagnosis tool, and it should be obvious what it costs to leave on.
    const auto recStart = std::chrono::steady_clock::now();
    recorder_.write(searchImage);
    g_recordMs = stageMs(recStart);
    if (captureStats_.empty()) noteCapture(searchImage);
    if (gui_ && inScan_) gui_->processMessages();   // the capture is in; let the window breathe
    if (searchImage.empty()) {
        lastScanTracked_ = false;
        hasLastLabel_ = false;
        return {};
    }

    // Before anything is located: drag the lock onto wherever the marker has
    // moved to since the last scan. Done here rather than only when the scan
    // comes up empty, because it serves three purposes at once - it keeps the
    // window travelling with the marker through unreadable frames, it gives
    // the candidate ordering below the marker's CURRENT position to measure
    // against, and it covers the case where candidates were found but none of
    // them read. A successful reading overwrites it further down anyway.
    // First how far the view turned - that applies whether or not anything is
    // recognisable this frame - then refine on the marker itself if it can be
    // found. The order matters: the picture match starts from the position the
    // camera movement already corrected.
    const auto trackStart = std::chrono::steady_clock::now();
    trackCameraMotion(searchImage);
    followLockedMarker(searchImage, search);
    g_trackMs = stageMs(trackStart);
    if (blacklistLeft_ > 0) blacklistLeft_--;

    // How much of the captured area the locator is handed - worked out after
    // the tracking, so that a lock stands where the marker is now. Everything
    // on every WIDE_SWEEP_EVERY-th scan, and whenever the follow lost the
    // marker this scan. Otherwise:
    //  - nothing read for a while and no lock: the area around the aim box -
    //    see NEAR_SWEEP_AFTER;
    //  - a marker locked and found again: the area around the aim box and
    //    around the marker. Searching the whole area here costs 115 ms of a
    //    170 ms scan for the one marker the lock already has; a new one comes
    //    up at the aim box, where the player turns to it, and one anywhere
    //    else is picked up by the next wide sweep.
    cv::Rect lookIn(0, 0, searchImage.cols, searchImage.rows);
    {
        const double quiet = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - g_lastFind).count();
        static int sweepTick = 0;
        const bool wide = (++sweepTick % WIDE_SWEEP_EVERY) == 0;
        // Not "near": <windows.h> still defines that as nothing at all
        const cv::Rect aimArea(signatureRegion_.x - search.x - NEAR_SWEEP_MARGIN,
                               signatureRegion_.y - search.y - NEAR_SWEEP_MARGIN,
                               signatureRegion_.width + 2 * NEAR_SWEEP_MARGIN,
                               signatureRegion_.height + 2 * NEAR_SWEEP_MARGIN);
        cv::Rect around;
        if (!wide && !hasLastLabel_ && quiet > NEAR_SWEEP_AFTER) {
            around = aimArea & lookIn;
        } else if (!wide && hasLastLabel_ && followedNow_) {
            const cv::Rect lockArea(lastLabelRect_.x - search.x - NEAR_SWEEP_MARGIN,
                                    lastLabelRect_.y - search.y - NEAR_SWEEP_MARGIN,
                                    lastLabelRect_.width + 2 * NEAR_SWEEP_MARGIN,
                                    lastLabelRect_.height + 2 * NEAR_SWEEP_MARGIN);
            around = (aimArea | lockArea) & lookIn;
        }
        if (around.width > 40 && around.height > 20) lookIn = around;
    }

    if (gui_ && inScan_) gui_->processMessages();   // ...and again after the tracking, before the locator
    const auto locStart = std::chrono::steady_clock::now();
    const cv::Mat lookImage = (lookIn.width == searchImage.cols && lookIn.height == searchImage.rows)
                                  ? searchImage : searchImage(lookIn);
    auto labels = screenCapture_.locateSignatureLabels(lookImage, maxCandidates);
    g_locateMs = stageMs(locStart);

    if (labels.empty()) {
        // Nothing in view right now. Keep the lock for a while: a marker
        // blinks out for a frame all the time, and letting go immediately
        // sends the search back to the wide area, where it picks up chat text.
        // Only a run of empty scans really means the marker is gone.
        lastScanTracked_ = false;
        if (hasLastLabel_ && ++lockMisses_ > LOCK_PATIENCE) {
            hasLastLabel_ = false;
            lockMisses_ = 0;
            lockPatch_.release();
        }
        cv::Rect local(signatureRegion_.x - search.x, signatureRegion_.y - search.y,
                       signatureRegion_.width, signatureRegion_.height);
        local &= cv::Rect(0, 0, searchImage.cols, searchImage.rows);
        if (local.width > 4 && local.height > 4) {
            return {{searchImage(local).clone(), fixedRect, cv::Rect(), searchImage, local.tl()}};
        }
        return fixedOnly();
    }

    // Several rocks can be marked at once, and other warm HUD elements can
    // look like markers. Order by plausibility: prefer the label the previous
    // scan used (stable readings while the view drifts), then the one closest
    // to the aim point the user configured.
    const cv::Point aim(signatureRegion_.x + signatureRegion_.width / 2 - search.x - lookIn.x,
                        signatureRegion_.y + signatureRegion_.height / 2 - search.y - lookIn.y);
    const cv::Point previous(hasLastLabel_
                                 ? lastLabelRect_.x + lastLabelRect_.width / 2 - search.x - lookIn.x
                                 : aim.x,
                             hasLastLabel_
                                 ? lastLabelRect_.y + lastLabelRect_.height / 2 - search.y - lookIn.y
                                 : aim.y);

    std::sort(labels.begin(), labels.end(),
              [&](const cv::Rect& a, const cv::Rect& b) {
                  auto cost = [&](const cv::Rect& r) {
                      const cv::Point c(r.x + r.width / 2, r.y + r.height / 2);
                      const double toAim = cv::norm(c - aim);
                      const double toPrev = hasLastLabel_ ? cv::norm(c - previous) : toAim;
                      // Weight continuity higher than the configured aim point
                      return toPrev * 0.7 + toAim * 0.3;
                  };
                  return cost(a) < cost(b);
              });

    std::vector<LabelCandidate> candidates;
    for (const auto& label : labels) {
        if (static_cast<int>(candidates.size()) >= maxCandidates) break;
        const cv::Rect onScreen(label.x + lookIn.x + search.x, label.y + lookIn.y + search.y,
                                label.width, label.height);
        // Outside the marked region it is not a signature, whatever it looks
        // like. Checked per candidate as well as per window, because the
        // window can be widened past the boundary while chasing a head turn.
        if ((onScreen & bounds).area() < onScreen.area()) continue;
        // Skip whatever the scan proved to be cockpit furniture, until the
        // ban runs out - otherwise the very next sweep locks onto it again
        if (blacklistLeft_ > 0 && (onScreen & blacklistRect_).area() > 0) continue;
        cv::Rect row;
        if (auto r = screenCapture_.rowOf(label)) {
            row = cv::Rect(r->x - label.x, r->y - label.y, r->width, r->height);
        }
        candidates.push_back({lookImage(label).clone(), onScreen, row, lookImage, label.tl()});
    }

    lastScanTracked_ = !candidates.empty();
    return candidates;
}

cv::Mat Application::captureSignatureImage(cv::Rect* outScreenRect) {
    auto candidates = captureSignatureCandidates(1);
    if (candidates.empty()) {
        return {};
    }

    if (lastScanTracked_) {
        lastLabelRect_ = candidates.front().screenRect;
        hasLastLabel_ = true;
        lockPatch_ = candidates.front().image.clone();
    }
    if (outScreenRect) *outScreenRect = candidates.front().screenRect;
    return candidates.front().image;
}

void Application::processScan() {
    std::cout << "\nScanning the screen..." << std::endl;

    cv::Rect takenFrom;
    cv::Mat signatureImage = captureSignatureImage(&takenFrom);

    if (signatureImage.empty()) {
        std::cerr << "Error: could not capture the screen!" << std::endl;
        return;
    }

    if (autoTrack_) {
        std::cout << (lastScanTracked_
                          ? "Label located at " + std::to_string(takenFrom.x) + "," +
                                std::to_string(takenFrom.y)
                          : "No label in the search area - using the fixed region")
                  << std::endl;
    }

    // Prepare for OCR
    auto candidates = screenCapture_.preprocessCandidates(signatureImage);

    // Recognize the number
    auto recognizedValue = ocrEngine_.recognizeBest(
        candidates, readingPolicy());

    if (!recognizedValue) {
        std::cout << "No number recognized. Try manual input (key 'M')." << std::endl;
        return;
    }

    int scannedValue = *recognizedValue;
    std::cout << "Recognized signature: " << scannedValue
              << " (confidence: " << ocrEngine_.getLastConfidence() << "%)" << std::endl;

    // Run the analysis
    auto results = analyzer_.analyzeSignature(scannedValue);

    // Show the results
    displayResults(results, scannedValue);

    if (resultCallback_) {
        resultCallback_(results);
    }
}

void Application::displayResults(const std::vector<AnalysisResult>& results, int scannedValue) {
    std::string report = analyzer_.generateReport(scannedValue);
    std::cout << report << std::endl;
}

void Application::displayResultsCompact(const std::vector<AnalysisResult>& results, int scannedValue) {
    if (results.empty()) return;

    // Timestamp
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    struct tm timeinfo;
    localtime_s(&timeinfo, &time_t);

    char timeStr[12];
    strftime(timeStr, sizeof(timeStr), "%H:%M:%S", &timeinfo);

    // Compact one-line output
    std::cout << "[" << timeStr << "] Signature: " << scannedValue << " -> ";

    // Top 3 results
    int count = 0;
    for (const auto& r : results) {
        if (count > 0) std::cout << " | ";
        std::cout << r.name << " x" << r.clusterSize << " "
                  << std::fixed << std::setprecision(0) << r.probability << "%";
        if (++count >= 3) break;
    }

    // Highlight a clear best match
    if (!results.empty() && results[0].probability > 50.0) {
        std::cout << " << " << results[0].name << " x" << results[0].clusterSize;
    }

    std::cout << std::endl;
}

void Application::processScanLive() {
    cv::Mat signatureImage = captureSignatureImage();

    if (signatureImage.empty()) {
        return;  // fail silently in live mode
    }

    // Prepare for OCR
    auto candidates = screenCapture_.preprocessCandidates(signatureImage);

    // Recognize the number
    auto recognizedValue = ocrEngine_.recognizeBest(
        candidates, readingPolicy());

    if (!recognizedValue) {
        return;  // nothing recognized, skip
    }

    int scannedValue = *recognizedValue;

    // Only report when the value changed
    if (scannedValue == lastRecognizedSignature_) {
        return;  // same signature, do not repeat
    }

    // New signature detected!
    lastRecognizedSignature_ = scannedValue;

    // Run the analysis
    auto results = analyzer_.analyzeSignature(scannedValue);

    // Show compact results
    displayResultsCompact(results, scannedValue);

    if (resultCallback_) {
        resultCallback_(results);
    }
}
namespace app_detail {

// The picture the game is drawn in: its window when it is running, otherwise
// the monitor under the aim box - the box was made for that monitor too
cv::Rect pictureFor(const CaptureRegion& aim) {
    if (auto viewport = ScreenCapture::gameViewport()) return *viewport;
    const POINT centre{aim.x + aim.width / 2, aim.y + aim.height / 2};
    if (HMONITOR monitor = MonitorFromPoint(centre, MONITOR_DEFAULTTONEAREST)) {
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (GetMonitorInfo(monitor, &info)) {
            return cv::Rect(info.rcMonitor.left, info.rcMonitor.top,
                            info.rcMonitor.right - info.rcMonitor.left,
                            info.rcMonitor.bottom - info.rcMonitor.top);
        }
    }
    return cv::Rect(0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
}
}  // namespace app_detail

bool Application::refreshHudScale() {
    const cv::Rect picture = pictureFor(signatureRegion_);
    double scale = picture.height > 0
        ? static_cast<double>(picture.height) / GlyphReader::REFERENCE_VIEWPORT_HEIGHT
        : 1.0;
    if (hudScalePercent_ > 0) scale = hudScalePercent_ / 100.0;   // forced by the config
    if (std::abs(scale - hudScale_) < 0.005 && std::abs(GlyphReader::hudScale() - scale) < 0.005) {
        return false;
    }
    hudScale_ = scale;
    GlyphReader::setHudScale(scale);
    // The lock patch was cut at the old scale
    hasLastLabel_ = false;
    lockPatch_.release();
    std::ostringstream line;
    line << "HUD scale " << std::fixed << std::setprecision(2) << scale << " (picture "
         << picture.width << "x" << picture.height << ", reference "
         << GlyphReader::REFERENCE_VIEWPORT_HEIGHT << " px tall)";
    std::cout << line.str() << std::endl;
    return true;
}

}  // namespace SCMiner
