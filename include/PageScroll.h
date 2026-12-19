#pragma once
// A tool window shorter than the page it draws - Blueprints, Ore Finder,
// Refinery, Missions, Settings, the news window on a screen with less room
// than the page wants: the page scrolls inside the window, under a bar along
// its right edge. Pure figures in pixels, so the self-test checks the same
// arithmetic the windows use (MinerGUI::toolMessage, src/gui/ToolWindows.cpp).

#include <algorithm>
#include <cmath>

namespace SCMiner {
namespace PageScroll {

// The outer height a tool window opens at: its whole page, or the height the
// player dragged it to when that is less, and never taller than the work area
// of its screen (workH 0: unknown, left alone)
inline int openHeight(int pageOuterH, int chosenH, int workH) {
    const int want = chosenH > 0 ? (std::min)(pageOuterH, chosenH) : pageOuterH;
    return (workH > 0 && want > workH) ? workH : want;
}

// How far the page reaches past the window's bottom edge: 0 when it fits
inline int maxTop(int pageH, int viewH) { return (std::max)(0, pageH - viewH); }

// A top that keeps the window full of page
inline int clampTop(int top, int pageH, int viewH) { return std::clamp(top, 0, maxTop(pageH, viewH)); }

// The bar's thumb on a track of trackH pixels: as long as the share of the
// page in view (never under minThumb) and as far along as the page is
// scrolled. Fitting pages get the whole track.
struct Thumb {
    int y = 0;   // from the track's top
    int h = 0;
};
inline Thumb thumbOf(int trackH, int pageH, int viewH, int top, int minThumb) {
    const int most = maxTop(pageH, viewH);
    if (most <= 0 || trackH <= 0) return {0, (std::max)(0, trackH)};
    const int h = std::clamp((int)((long long)trackH * viewH / pageH), (std::min)(minThumb, trackH), trackH);
    return {(int)((long long)(trackH - h) * clampTop(top, pageH, viewH) / most), h};
}

// The top that puts the thumb's upper edge at thumbY on the track: the
// thumb dragged
inline int topForThumb(int thumbY, int trackH, int thumbH, int pageH, int viewH) {
    const int room = trackH - thumbH;
    if (room <= 0) return 0;
    const double along = (double)std::clamp(thumbY, 0, room) / room;
    return clampTop((int)std::lround(along * maxTop(pageH, viewH)), pageH, viewH);
}

// A click on the track beside the thumb: a window's height less `overlap`,
// towards the click, so the line that was at the edge stays in view
inline int stepTowards(int top, bool down, int pageH, int viewH, int overlap) {
    const int step = (std::max)(1, viewH - overlap);
    return clampTop(down ? top + step : top - step, pageH, viewH);
}

}  // namespace PageScroll
}  // namespace SCMiner
