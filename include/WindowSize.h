#pragma once
// The size of Bedrock's windows, as Settings > General > WINDOW SIZE and Ctrl +
// / Ctrl - in the main window set it (MinerGUI::setUiScale): the notches the
// keys step through, and where a figure sits on the Settings' slider - a
// figure between two notches is the slider's, in steps of STEP.

#include <algorithm>
#include <cmath>
#include <iterator>

namespace SCMiner {
namespace WindowSize {

constexpr int MIN = 80, MAX = 250;
constexpr int STEP = 5;   // the slider's steps, so a figure on it is one somebody would pick
// The sizes people actually want, rather than one percent at a time
constexpr int NOTCHES[] = {80, 90, 100, 110, 125, 150, 175, 200, 225, 250};

// The next notch up (direction > 0) or down from `percent`, also from a
// figure between two: 115 goes up to 125 and down to 110. Past either end it
// stays at the end.
inline int nextNotch(int percent, int direction) {
    if (direction > 0) {
        for (int notch : NOTCHES) {
            if (notch > percent) return notch;
        }
        return NOTCHES[std::size(NOTCHES) - 1];
    }
    if (direction < 0) {
        for (int i = (int)std::size(NOTCHES) - 1; i >= 0; i--) {
            if (NOTCHES[i] < percent) return NOTCHES[i];
        }
        return NOTCHES[0];
    }
    return percent;
}

// The size Bedrock starts at on a screen `height` pixels tall, before anyone
// sets one. A screen Windows scales already (more than 96 DPI) gets 100; an
// unscaled one more as it is taller.
inline int defaultFor(unsigned dpi, int height) {
    if (dpi > 96) return 100;
    if (height >= 2000) return 150;   // 4K and taller
    if (height >= 1300) return 125;   // 1440p, ultrawides included
    return 100;
}

// The figure at a point of the slider: 0 its left end, 1 its right
inline int atSlider(double t) {
    const double along = std::clamp(t, 0.0, 1.0) * (MAX - MIN) / STEP;
    return MIN + (int)std::lround(along) * STEP;
}

// Where a figure sits on the slider
inline double onSlider(int percent) {
    return (double)(std::clamp(percent, MIN, MAX) - MIN) / (MAX - MIN);
}

}  // namespace WindowSize
}  // namespace SCMiner
