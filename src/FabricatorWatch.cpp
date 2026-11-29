// What the app does with the fabrication kiosk - see FabricatorWatch.h. The
// picture is read by FabricatorKiosk.cpp; the screen, the pointer and the
// library are Application's (src/app/FabricatorService.cpp).
#include "FabricatorWatch.h"

#include "CraftingData.h"

namespace SCMiner {

namespace {

std::chrono::milliseconds ms(int n) { return std::chrono::milliseconds(n); }

}  // namespace

bool FabricatorWatch::lookNow(Clock::time_point now, bool busy) const {
    if (busy) return false;
    // one after the other only where a look reads the tooltip
    const bool reading = everSeen_ && owned_ == KioskFilter::On && now - seen_ <= ms(UP_MS);
    return now - lastLook_ >= ms(reading ? READ_GAP_MS : LOOK_MS);
}

cv::Rect FabricatorWatch::lastBar(Clock::time_point now) const {
    // only while the list is up: a list gone would cost the look near its
    // last place on top of the one over the whole picture
    if (!everSeen_ || now - seen_ > ms(UP_MS)) return cv::Rect();
    return bar_;
}

bool FabricatorWatch::readsTooltip(const KioskList& list) {
    return list.found && list.owned == KioskFilter::On;
}

int FabricatorWatch::toMark(const KioskReading& reading) {
    if (!readsTooltip(reading.list)) return -1;
    const KioskTooltip& tip = reading.tooltip;
    if (!tip.found || tip.certainty != KioskCertainty::Sure) return -1;
    if (tip.blueprint < 0 || tip.blueprint >= CRAFT_BLUEPRINT_COUNT) return -1;
    return tip.blueprint;
}

KioskReading FabricatorWatch::look(const cv::Mat& bgr, const cv::Point& pointer, TextLineReader& reader,
                                   const cv::Rect& lastBar) {
    KioskReading reading;
    const auto started = Clock::now();
    reading.list = readKioskList(bgr, reader, lastBar);
    const bool onPicture = pointer.x >= 0 && pointer.y >= 0 && pointer.x < bgr.cols && pointer.y < bgr.rows;
    if (readsTooltip(reading.list) && onPicture) {
        reading.tooltip = readKioskTooltip(bgr, pointer, reader);
        fitTooltipToList(reading.tooltip, reading.list);
    } else {
        reading.tooltip.why = !reading.list.found                  ? "no list"
                              : reading.list.owned != KioskFilter::On ? "the Owned filter is not on"
                                                                      : "the pointer is off the picture";
    }
    reading.ms = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
    return reading;
}

int FabricatorWatch::take(const KioskReading& reading, Clock::time_point now) {
    if (!reading.list.found) return -1;
    // a list seen once the last visit's words have gone from the foot: a
    // visit of its own
    if (!everSeen_ || now - seen_ > ms(UP_MS + RESULT_MS)) {
        read_.clear();
        fresh_.clear();
        owned_ = KioskFilter::Unknown;
    }
    everSeen_ = true;
    seen_ = now;
    bar_ = reading.list.bar;
    if (reading.list.owned != KioskFilter::Unknown) owned_ = reading.list.owned;
    const int blueprint = toMark(reading);
    if (blueprint >= 0) read_.insert(blueprint);
    return blueprint;
}

void FabricatorWatch::marked(int blueprint, bool fresh) {
    if (fresh && blueprint >= 0) fresh_.insert(blueprint);
}

std::wstring FabricatorWatch::footWords(Clock::time_point now) const {
    if (!everSeen_) return std::wstring();
    const auto since = now - seen_;
    if (since <= ms(UP_MS)) return fabricatorFootWords(true, owned_, readCount(), freshCount());
    if (since <= ms(UP_MS + RESULT_MS)) return fabricatorFootWords(false, owned_, readCount(), freshCount());
    return std::wstring();
}

std::wstring fabricatorFootWords(bool atKiosk, KioskFilter owned, int seen, int marked) {
    const std::wstring dot = L"  \u00B7  ";
    std::wstring count;
    if (marked > 0) {
        count = std::to_wstring(marked) + (marked == 1 ? L" new blueprint marked" : L" new blueprints marked");
    } else if (seen > 0) {
        count = std::to_wstring(seen) + (seen == 1 ? L" blueprint read, none new" : L" blueprints read, none new");
    }
    if (!atKiosk) return count.empty() ? std::wstring() : L"Fabricator read" + dot + count;
    const std::wstring lead = L"Reading the fabricator";
    // nothing is read with the filter off: the list shows every blueprint then
    if (owned == KioskFilter::Off) {
        return lead + (count.empty() ? std::wstring() : dot + count) + dot + L"Turn on the Owned filter";
    }
    if (!count.empty()) return lead + dot + count;
    return owned == KioskFilter::On ? lead + dot + L"Point at each blueprint" : lead;
}

bool pointerInPicture(int screenX, int screenY, const cv::Rect& viewport, const cv::Size& picture, cv::Point& at) {
    at = cv::Point(screenX - viewport.x, screenY - viewport.y);
    return at.x >= 0 && at.y >= 0 && at.x < picture.width && at.y < picture.height;
}

}  // namespace SCMiner
