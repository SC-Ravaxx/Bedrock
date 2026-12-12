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
    const int gap = static_cast<int>(std::lround(label.height / 2.0));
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

cv::Rect inkBox(const cv::Mat& plate, const cv::Rect& digits) {
    const cv::Rect all(0, 0, plate.cols, plate.rows);
    if (plate.empty() || plate.channels() < 3 || plate.rows < 8 || plate.cols < 8) return all;
    std::vector<cv::Mat> planes;
    cv::split(plate, planes);
    const cv::Mat ink = planes[2] >= INK_RED;
    cv::Mat labels, stats, centroids;
    const int count = cv::connectedComponentsWithStats(ink, labels, stats, centroids, 8);
    // the reader centres its plate on the marker: the pin and the figures
    // cross its middle; what touches the picture's edge is the scene
    const int bandTop = plate.rows * 3 / 10, bandBottom = plate.rows * 7 / 10;
    // ...and, the figures' row known, only what stands on it
    const bool onRow = digits.area() > 0;
    const int rowTop = digits.y - digits.height / 2, rowBottom = digits.y + digits.height + digits.height / 2;
    const int rowLeft = digits.x - static_cast<int>(std::lround(digits.height * PIN_ROOM));
    const int rowRight = digits.x + digits.width + digits.height / 2;
    cv::Rect box;
    for (int i = 1; i < count; i++) {
        const cv::Rect part(stats.at<int>(i, cv::CC_STAT_LEFT), stats.at<int>(i, cv::CC_STAT_TOP),
                            stats.at<int>(i, cv::CC_STAT_WIDTH), stats.at<int>(i, cv::CC_STAT_HEIGHT));
        if (stats.at<int>(i, cv::CC_STAT_AREA) < 3) continue;   // a speck
        if (part.y >= bandBottom || part.y + part.height <= bandTop) continue;
        if (onRow) {
            const int middle = part.y + part.height / 2;
            if (middle < rowTop || middle > rowBottom || part.x + part.width <= rowLeft || part.x >= rowRight) continue;
        }
        if (part.x == 0 || part.y == 0 || part.x + part.width == plate.cols || part.y + part.height == plate.rows) {
            continue;
        }
        box = box.area() > 0 ? (box | part) : part;
    }
    return box.area() > 0 ? box : all;
}

cv::Rect inkAbout(const cv::Mat& crop, const cv::Rect& plate, const cv::Rect& digits) {
    const cv::Rect all(0, 0, crop.cols, crop.rows);
    const cv::Rect inCrop = plate & all;
    if (crop.empty() || inCrop.area() <= 0) return cv::Rect(0, 0, plate.width, plate.height);
    const cv::Rect old = inkBox(crop(inCrop)) + inCrop.tl() - plate.tl();
    if (digits.area() <= 0) return old;
    const int h = plate.height;
    const cv::Rect about = cv::Rect(plate.x - h, plate.y - h / 2, plate.width + 2 * h, plate.height + h) & all;
    const cv::Rect found = inkBox(crop(about), digits - about.tl());
    // nothing on the row (inkBox hands back the whole picture then): as before
    if (found == cv::Rect(0, 0, about.width, about.height)) return old;
    // ...and the row itself: where the reader read the figures, they are -
    // also where their ink ran into something brighter and was left out with
    // it (a recording of 17 Nov, 15:53:30: the HUD's big "88" across
    // "17,080" - the ink found was the pin and "17,", the label 15 px left)
    return ((found + about.tl()) | (digits & all)) - plate.tl();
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

namespace {

// The bright strokes thinner than STROKE_PX: the whiteness (the least of
// blue, green and red) less its grey opening
cv::Mat strokesOf(const cv::Mat& bgr) {
    std::vector<cv::Mat> planes;
    cv::split(bgr, planes);
    cv::Mat least, strokes;
    cv::min(planes[0], planes[1], least);
    cv::min(least, planes[2], least);
    cv::morphologyEx(least, strokes, cv::MORPH_TOPHAT,
                     cv::getStructuringElement(cv::MORPH_RECT, cv::Size(STROKE_PX, STROKE_PX)));
    return strokes;
}

// The plate's strokes matched over the box's: `corr`, `best` and `at` taken
// over when they reach MIN_SCORE
bool strokesMatch(const cv::Mat& box, const cv::Mat& plate, cv::Mat& corr, double& best, cv::Point& at) {
    cv::Mat strokeCorr;
    cv::matchTemplate(strokesOf(box), strokesOf(plate), strokeCorr, cv::TM_CCOEFF_NORMED);
    double strokeBest = 0.0;
    cv::Point strokeAt;
    cv::minMaxLoc(strokeCorr, nullptr, &strokeBest, nullptr, &strokeAt);
    if (!(strokeBest >= MIN_SCORE)) return false;
    corr = strokeCorr;
    best = strokeBest;
    at = strokeAt;
    return true;
}

}  // namespace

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
    // (a flat box answers NaN); under MIN_SCORE the strokes alone (see the header)
    if (!(best >= MIN_SCORE) && !strokesMatch(box, plate, corr, best, at)) return step;
    step.score = best;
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

void Pictures::begin(const cv::Mat& plate) {
    first_ = plate.clone();
    now_ = first_;
}

std::optional<cv::Rect> Pictures::renew(const cv::Mat& crop) {
    const auto at = renewIn(crop, first_);
    if (at) now_ = crop(*at).clone();
    return at;
}

bool Diary::due(const std::string& kind) const {
    return lines_ < DIARY_LINES && kind != last_;
}

std::optional<std::string> Diary::note(const std::string& kind, const std::string& detail) {
    if (!due(kind)) return std::nullopt;
    last_ = kind;
    if (++lines_ == DIARY_LINES) return "(" + std::to_string(DIARY_LINES) + " lines - no more this session)";
    return detail.empty() ? kind : kind + " - " + detail;
}

std::optional<std::string> Diary::extra(const std::string& line) {
    if (lines_ >= DIARY_LINES) return std::nullopt;
    if (++lines_ == DIARY_LINES) return "(" + std::to_string(DIARY_LINES) + " lines - no more this session)";
    return line;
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

namespace {

// The worst of `sighted`'s row-high pieces (half overlapping), each matched
// within `slack` px of its place in `seen` (TM_CCOEFF_NORMED)
double worstPiece(const cv::Mat& seen, const cv::Mat& sighted, int slack) {
    const int piece = (std::min)(sighted.cols, (std::max)(6, sighted.rows));
    double worst = 1.0;
    for (int x = 0; x + piece <= sighted.cols; x += (std::max)(1, piece / 2)) {
        cv::Mat corr;
        cv::matchTemplate(seen(cv::Rect(x, 0, piece + 2 * slack, seen.rows)),
                          sighted(cv::Rect(x, 0, piece, sighted.rows)), corr, cv::TM_CCOEFF_NORMED);
        double best = 0.0;
        cv::minMaxLoc(corr, nullptr, &best);
        if (std::isfinite(best)) worst = (std::min)(worst, best);
    }
    return worst;
}

}  // namespace

double figuresMatch(const cv::Mat& view, const cv::Point& at, const cv::Mat& picture, const cv::Rect& row) {
    constexpr int slack = 2;
    const cv::Rect inPicture = row & cv::Rect(0, 0, picture.cols, picture.rows);
    if (view.empty() || picture.empty() || view.type() != picture.type() || view.channels() != 3 ||
        inPicture.width < 6 || inPicture.height < 6) {
        return 1.0;
    }
    const cv::Rect there(at.x + inPicture.x - slack, at.y + inPicture.y - slack, inPicture.width + 2 * slack,
                         inPicture.height + 2 * slack);
    if ((there & cv::Rect(0, 0, view.cols, view.rows)) != there) return 1.0;
    auto whiteness = [](const cv::Mat& bgr) {
        std::vector<cv::Mat> planes;
        cv::split(bgr, planes);
        cv::Mat least;
        cv::min(planes[0], planes[1], least);
        cv::min(least, planes[2], least);
        return least;
    };
    const cv::Mat seen = whiteness(view(there)), sighted = whiteness(picture(inPicture));
    // row-high pieces, half overlapping, each within the slack: the worst - in
    // whiteness or in the strokes, the better of the two (see the header)
    const double white = worstPiece(seen, sighted, slack);
    return (std::max)(white, worstPiece(strokesOf(view(there)), strokesOf(picture(inPicture)), slack));
}

void Figures::begin(bool doubted) {
    matches_.clear();
    lastFound_ = false;
    run_ = 0;
    misses_ = 0;
    doubted_ = doubted;
}

double Figures::levelBefore(int n) const {
    const int before = static_cast<int>(matches_.size()) - n;
    if (before < 3) return -1.0;
    std::vector<double> level(matches_.begin() + (std::max)(0, before - FIGURES_RECENT), matches_.begin() + before);
    std::sort(level.begin(), level.end());
    const size_t mid = level.size() / 2;
    return level.size() % 2 ? level[mid] : (level[mid - 1] + level[mid]) / 2.0;
}

bool Figures::found(double match) {
    const bool first = matches_.empty();
    const bool afterMisses = !first && misses_ >= FIGURES_MISSES;
    const bool doubted = doubted_ && first;
    matches_.push_back(match);
    if (matches_.size() > static_cast<size_t>(FIGURES_RECENT + 3)) matches_.erase(matches_.begin());
    run_ = lastFound_ ? run_ + 1 : 1;
    lastFound_ = true;
    misses_ = 0;
    doubted_ = false;
    const size_t n = matches_.size();
    // one step: the plate found again after misses, or the first step of a doubted sighting
    if ((afterMisses || doubted) && match < FIGURES_GONE) return true;
    if (run_ >= 2) {
        const double before = matches_[n - 2];
        if (match < FIGURES_GONE && before < FIGURES_GONE) return true;
        if (match < FIGURES_DROP && before < FIGURES_DROP) {
            const double level = levelBefore(2);
            if (level >= 0.0 && level - (match + before) / 2.0 >= FIGURES_FALL) return true;
        }
    }
    if (run_ >= 3) {
        const double third = matches_[n - 3], before = matches_[n - 2];
        if (third < FIGURES_DROP && before < FIGURES_DROP && match < FIGURES_DROP) {
            const double level = levelBefore(3);
            if (level >= 0.0 && level - (third + before + match) / 3.0 >= FIGURES_FALL_THREE) return true;
        }
    }
    return false;
}

bool Figures::missed() {
    const bool changed = lastFound_ && !matches_.empty() && matches_.back() < FIGURES_LOST;
    lastFound_ = false;
    run_ = 0;
    misses_++;
    return changed;
}

}  // namespace MarkerLabel
}  // namespace SCMiner
