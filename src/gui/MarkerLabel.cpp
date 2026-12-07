// The marker label's pure part (MarkerLabel.h): its words, its rim, its place,
// whether it is up, and one step of following the marker.
#include "MarkerLabel.h"

#include "GuiInternal.h"   // groupNameW: the name as the overlay's row writes it

#include <algorithm>
#include <cmath>
#include <opencv2/imgproc.hpp>

namespace SCMiner {
namespace MarkerLabel {

std::optional<Words> wordsFor(const std::vector<AnalysisResult>& results, bool outOfPlace) {
    if (results.empty()) return std::nullopt;
    const AnalysisResult& first = results.front();
    // "NO EXACT MATCH - NEAREST VALUES SHOWN" over the rows: no label
    if (!(first.difference < 1.0)) return std::nullopt;
    // the first row greyed out as not of this place (drawCompact's `dimmed`)
    if (!first.inSelectedSystem && !outOfPlace) return std::nullopt;
    Words words;
    words.text = groupNameW(first.name);
    if (first.clusterSize > 1) words.text += L" \u00D7" + std::to_wstring(first.clusterSize);
    words.mineral = first.name;
    return words;
}

bool rimOn(bool wanted, double secondsShown, bool pulseOn) {
    return wanted && pulseOn && secondsShown >= 0.0 && secondsShown < WANTED_SECONDS;
}

cv::Rect placeFor(const cv::Rect& marker, const cv::Size& label, const cv::Rect& viewport) {
    const int gap = static_cast<int>(std::lround(label.height / 4.0));
    cv::Rect at(marker.x + marker.width / 2 - label.width / 2, marker.y + marker.height + gap, label.width,
                label.height);
    if (viewport.width <= 0 || viewport.height <= 0) return at;
    // the bottom edge would cut it: above the marker instead
    if (at.y + at.height > viewport.y + viewport.height) at.y = marker.y - gap - label.height;
    // ...and inside at the sides and the top, where it fits at all
    at.x = (std::max)(viewport.x, (std::min)(at.x, viewport.x + viewport.width - label.width));
    at.y = (std::max)(viewport.y, (std::min)(at.y, viewport.y + viewport.height - label.height));
    return at;
}

bool shown(const Conditions& c) {
    return c.settingOn && c.live && !c.rockInView && c.gameInFront && c.sighted && c.sinceSeen <= LOST_AFTER_S;
}

cv::Rect searchBox(const cv::Rect& last, bool widened, const cv::Rect& bounds) {
    const int reach =
        static_cast<int>(std::lround((std::max)(8, last.height) * (widened ? REACH_WIDE : REACH)));
    cv::Rect box(last.x - reach, last.y - reach, last.width + 2 * reach, last.height + 2 * reach);
    if (bounds.width > 0 && bounds.height > 0) box &= bounds;
    return box;
}

Step followStep(const cv::Mat& box, const cv::Point& boxOrigin, const cv::Mat& plate, const cv::Rect& last) {
    Step step;
    step.place = last;
    if (box.empty() || plate.empty() || box.type() != plate.type() || box.cols < plate.cols ||
        box.rows < plate.rows) {
        return step;
    }
    cv::Mat corr;
    cv::matchTemplate(box, plate, corr, cv::TM_CCOEFF_NORMED);
    double best = 0.0;
    cv::Point at;
    cv::minMaxLoc(corr, nullptr, &best, nullptr, &at);
    step.score = best;
    if (!(best >= MIN_SCORE)) return step;   // (a flat box answers NaN)
    step.found = true;
    cv::Point chosen = at;
    // Within a pixel of the last place and no clearly better there: the last
    // place stays. A marker standing still between two pixels scores the two
    // alike, and taking the better of the moment makes the label shiver.
    const cv::Point lastAt(last.x - boxOrigin.x, last.y - boxOrigin.y);
    if (std::abs(at.x - lastAt.x) <= 1 && std::abs(at.y - lastAt.y) <= 1 && lastAt.x >= 0 && lastAt.y >= 0 &&
        lastAt.x < corr.cols && lastAt.y < corr.rows) {
        const double there = corr.at<float>(lastAt.y, lastAt.x);
        if (best - there < HOLD_MARGIN) {
            step.held = at != lastAt;
            chosen = lastAt;
        }
    }
    step.place = cv::Rect(chosen.x + boxOrigin.x, chosen.y + boxOrigin.y, plate.cols, plate.rows);
    return step;
}

void Follower::sighted(const cv::Rect& plate, double now) {
    up_ = true;
    widened_ = true;
    plate_ = plate;
    seenAt_ = now;
}

void Follower::renewed(const std::optional<cv::Rect>& plate) {
    if (!up_) return;
    if (plate) plate_ = *plate;
    widened_ = true;
}

std::optional<cv::Rect> Follower::searchNow(double now, const cv::Rect& viewport) {
    if (!up_) return std::nullopt;
    if (now - seenAt_ > LOST_AFTER_S) {
        // half a second unseen: down, and nothing more until the next reading
        up_ = false;
        return std::nullopt;
    }
    return searchBox(plate_, widened_, viewport);
}

void Follower::stepped(const Step& step, double now) {
    if (!up_) return;
    if (step.found) {
        plate_ = step.place;
        seenAt_ = now;
        widened_ = false;
    } else {
        widened_ = true;   // the next search looks three times as far
    }
}

std::optional<cv::Rect> renewIn(const cv::Mat& crop, const cv::Mat& picture) {
    if (crop.empty() || picture.empty() || crop.type() != picture.type() || crop.cols < picture.cols ||
        crop.rows < picture.rows) {
        return std::nullopt;
    }
    cv::Mat corr;
    cv::matchTemplate(crop, picture, corr, cv::TM_CCOEFF_NORMED);
    double best = 0.0;
    cv::Point at;
    cv::minMaxLoc(corr, nullptr, &best, nullptr, &at);
    if (!(best >= MIN_SCORE)) return std::nullopt;
    return cv::Rect(at, picture.size());
}

}  // namespace MarkerLabel
}  // namespace SCMiner
