#pragma once
// How the window sets its type: the sizes fonts are made at (TypeSize,
// fontPixels) and the settings a picture is drawn with (prepareGraphics).
// The window, the typed fields' measuring (TypedLine.h) and the self-test
// share them.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <gdiplus.h>
#include <cmath>
#include <string>
#include <vector>

namespace SCMiner {

// A size of type in unscaled pixels (GuiInternal.h, Type): MinerGUI::scaleF
// makes a font's size of it, through fontPixels. A step off the scale stays
// one: scaleF(Type::BODY + 1).
struct TypeSize {
    float px;
    friend constexpr TypeSize operator+(TypeSize size, float more) { return {size.px + more}; }
};

// A font's size in pixels as it goes to GDI+: on Windows never exactly half a
// pixel past a whole one. At such a size GDI+ sets a letter of a line a pixel
// off, in bold most ("M ESSAGE", a label at 125 %: 12.5 px); a thousandth of a
// pixel less sets it right, at the same size and width. A size of its own
// goes as fontPixels(scaleF(n)).
inline float fontPixels(float px) {
#ifdef _WIN32
    if (std::fabs(px - std::floor(px) - 0.5f) < 0.0005f) return px - 0.001f;
#endif
    return px;
}

namespace gui_detail {

// Every picture of the window is drawn so: shapes anti-aliased, text in
// ClearType on the pixel grid, pixel centres at the half
void prepareGraphics(Gdiplus::Graphics& g);

// Rows of a name and its value (the channels' states of Game Telemetry): how
// far after the names' left edge the values begin - `gap` past the widest
// name, measured in `font` as it is drawn, and never before `least`. A long
// name (TECH-PREVIEW) moves the values over instead of running into them
float valueColumn(Gdiplus::Graphics& g, const std::vector<std::wstring>& names, const Gdiplus::Font& font, float least,
                  float gap);

}  // namespace gui_detail

}  // namespace SCMiner
