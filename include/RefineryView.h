// What the Refinery window works out before it draws: the order its work orders stand in, how far a running one is,
// its time left, and how many station rows its list holds.
#pragma once

#include "RefineryOrders.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace SCMiner::refineryview {

// The orders as the window lists them - the ready ones first, then the running ones, each group in the order given -
// as places in `orders`, which the hits keep naming
inline std::vector<int> ordersReadyFirst(const std::vector<RefineryOrder>& orders, long long now) {
    std::vector<int> places;
    for (const bool ready : {true, false}) {
        for (int i = 0; i < (int)orders.size(); i++) {
            if ((orders[i].due <= now) == ready) places.push_back(i);
        }
    }
    return places;
}

// How much of a running order's time is over, 0 to 1; below 0 where no start is known
inline double runningFraction(long long placed, long long due, long long now) {
    if (placed <= 0 || due <= placed) return -1.0;
    return std::clamp((double)(now - placed) / (double)(due - placed), 0.0, 1.0);
}

enum class TimeUnit { Days, Hours, Minutes };

// The time left as the card counts it down, a started minute counting: minutes under an hour and a half, hours and
// minutes under two days, then days and hours
inline std::vector<std::pair<long long, TimeUnit>> timeLeftParts(long long seconds) {
    const long long minutes = ((std::max)(0LL, seconds) + 59) / 60;
    if (minutes < 90) return {{minutes, TimeUnit::Minutes}};
    const long long hours = minutes / 60;
    if (hours < 48) return {{hours, TimeUnit::Hours}, {minutes % 60, TimeUnit::Minutes}};
    return {{hours / 24, TimeUnit::Days}, {hours % 24, TimeUnit::Hours}};
}

// Whole station rows between `rowsTop` and the page's foot, `foot` px of it kept for the line under the list
inline int stationRowsFit(float pageH, float rowsTop, float rowH, float foot) {
    return (std::max)(0, (int)((pageH - foot - rowsTop) / rowH));
}

// The right edge of the System column: `least` left of the Yield column's, further where a language's word over
// Yield is wider, so that `gap` stays between the two labels
inline float systemColumnRight(float yieldRight, float yieldLabelWidth, float least, float gap) {
    return yieldRight - (std::max)(least, yieldLabelWidth + gap);
}

}  // namespace SCMiner::refineryview
