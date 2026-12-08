// What the app does with the fabrication kiosk - see FabricatorWatch.h. The
// picture is read by FabricatorKiosk.cpp; the screen, the pointer and the
// library are Application's (src/app/FabricatorService.cpp).
#include "FabricatorWatch.h"
#include "Lang.h"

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

bool FabricatorWatch::mayLook(bool gameOnScreen, bool seated, bool scanning, bool rockPanelLately) {
    // the seat asks nothing: a player in his ship's crew channel stands at
    // its kiosk as often as he sits
    static_cast<void>(seated);
    return gameOnScreen && !scanning && !rockPanelLately;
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
    if (readsTooltip(reading.list)) {
        // in the light the list's bar says the kiosk is in
        const cv::Mat seen = kioskInLight(bgr, reading.list);
        const cv::Point at = kioskPointOnView(reading.list, pointer);
        if (onPicture) reading.tooltip = readKioskTooltip(seen, at, reader, reading.list.shapes);
        // none at the pointer, or the pointer not known: the one beside the list
        readTooltipBesideList(seen, onPicture ? at : cv::Point(-1, -1), reading, reader);
        fitTooltipToList(reading.tooltip, reading.list);
    } else {
        reading.tooltip.why = !reading.list.found ? "no list" : "the Owned filter is not on";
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
        count = std::to_wstring(marked) + (marked == 1 ? tr(L" new blueprint marked") : tr(L" new blueprints marked"));
    } else if (seen > 0) {
        count = std::to_wstring(seen) + (seen == 1 ? tr(L" blueprint read, none new") : tr(L" blueprints read, none new"));
    }
    if (!atKiosk) return count.empty() ? std::wstring() : tr(L"Fabricator read") + dot + count;
    const std::wstring lead = tr(L"Reading the fabricator");
    // nothing is read with the filter off: the list shows every blueprint then
    if (owned == KioskFilter::Off) {
        return lead + (count.empty() ? std::wstring() : dot + count) + dot + tr(L"Turn on the Owned filter");
    }
    if (!count.empty()) return lead + dot + count;
    return owned == KioskFilter::On ? lead + dot + tr(L"Point at each blueprint") : lead;
}

bool pointerInPicture(int screenX, int screenY, const cv::Rect& viewport, const cv::Size& picture, cv::Point& at) {
    at = cv::Point(screenX - viewport.x, screenY - viewport.y);
    return at.x >= 0 && at.y >= 0 && at.x < picture.width && at.y < picture.height;
}

namespace {

std::string placeOf(const cv::Point& p) { return std::to_string(p.x) + "," + std::to_string(p.y); }

// What a look's tooltip named and what came of it
std::string consoleWhat(const KioskReading& reading, int marked, bool fresh) {
    const KioskTooltip& tip = reading.tooltip;
    if (marked >= 0 && marked < CRAFT_BLUEPRINT_COUNT) {
        return std::string(CRAFT_BLUEPRINTS[marked].name) + (fresh ? ": owned, seen at the kiosk" : ": owned already");
    }
    if (tip.found && tip.blueprint >= 0) return tip.name + ": not sure, not marked";
    if (tip.found) return "a tooltip, no blueprint read (" + tip.why + ")";
    if (reading.boxesBesideList > 1) {
        return "no tooltip read, " + std::to_string(reading.boxesBesideList) + " boxes beside the list like one";
    }
    return "no tooltip";
}

}  // namespace

std::string fabricatorConsoleWords(const KioskReading& reading, int marked, bool fresh) {
    const bool pointer = reading.pointer.x >= 0 && reading.pointer.y >= 0;
    const std::string at = placeOf(reading.tooltip.box.tl());
    std::string where;
    switch (reading.tooltipAt) {
        case KioskTooltipAt::Pointer:
            where = "pointer " + placeOf(reading.pointer) + ", tooltip at " + at;
            break;
        case KioskTooltipAt::BesideList:
            where = pointer ? "pointer " + placeOf(reading.pointer) + ", no tooltip there; found beside the list at " + at
                            : "no pointer; tooltip found beside the list at " + at;
            break;
        default:
            where = pointer ? "pointer " + placeOf(reading.pointer) : "no pointer";
            break;
    }
    return consoleWhat(reading, marked, fresh) + " - " + where;
}

std::string FabricatorWatch::consoleLine(const KioskReading& reading, int marked, bool fresh) {
    const bool pointer = reading.pointer.x >= 0 && reading.pointer.y >= 0;
    const std::string gist = consoleWhat(reading, marked, fresh) + "|" +
                             std::to_string(static_cast<int>(reading.tooltipAt)) + (pointer ? "|pointer" : "|none");
    if (gist == said_) return std::string();
    said_ = gist;
    return fabricatorConsoleWords(reading, marked, fresh);
}

std::string snapshotPointerWords(bool known, int screenX, int screenY, const cv::Rect& picture) {
    const std::string lead = "pointer (GetCursorPos): ";
    if (!known) return lead + "not known";
    cv::Point at;
    const bool on = pointerInPicture(screenX, screenY, picture, picture.size(), at);
    return lead + placeOf(cv::Point(screenX, screenY)) + " on the screen, " +
           (on ? placeOf(at) + " in the picture" : std::string("off the picture"));
}

}  // namespace SCMiner
