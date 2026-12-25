// The Cockpit look's kit: one drawing function for each element of it, shared by every window but the scan
// information and the overlay. Internal to src/gui/ (and the dev pictures: src/dev/ShotsCockpit.cpp draws each
// element once).
//
// Every function takes the Graphics and the window's scale `s` (scaleF(1.0f)) first. Places and rectangles are in
// the window's pixels, already scaled, as a window has them; a size with a default - an icon's, a button's height -
// is in px at 100 % and is scaled here.
#pragma once

#include "GuiInternal.h"

#include <string>
#include <vector>

namespace SCMiner {
namespace cockpit {

// ---- icons ------------------------------------------------------------------------------------------------------
enum class Icon {
    None,
    Bag, Calendar, Cart, Changes, Chart, Chat, Check, Clock, Coin, Cube, Document, Earned, Filter, Flask, Folder,
    Help, Hourglass, Image, Laser, Layers, Link, Lock, Minus, Move, Pencil, Person, Pin, Plus, Power, Pulse, Rank,
    Resize, Rock, Search, Share, Shield, Ship, Sort, Spent, Tag, Target, Terminal, Terrain, Trash,
    Discord,   // Discord's own mark, filled
};
constexpr int ICON_COUNT = (int)Icon::Discord - 1;   // the drawn ones, between None and Discord
constexpr float ICON_GRID = 16.0f;   // kit: icon - the grid they are drawn on
constexpr float ICON_SIZE = 14.0f;   // kit: icon - their size in a line of text, a button, a panel's head
constexpr float ICON_PEN = 1.5f;     // kit: icon - their line, at any size

const char* iconName(Icon which);   // as the kit names it: "bag"

// The icon in the box of `size` px whose top left corner is x, y
void icon(Gdiplus::Graphics& g, float s, Icon which, float x, float y, const Gdiplus::Color& colour = COL_TEXT_DIM,
          float size = ICON_SIZE);
// ...one of a window's own that the kit has not (yet), from SVG path data on the same grid of 16, by the same rules
void pathIcon(Gdiplus::Graphics& g, float s, const char* path, float x, float y,
              const Gdiplus::Color& colour = COL_TEXT_DIM, float size = ICON_SIZE);

const Gdiplus::Color DISCORD_BLUE(255, 88, 101, 242);   // Discord's own, only for its mark

// Discord's mark `size` of the window's pixels square from (x, y), in `ink` - the eyes left open, so whatever is
// under it shows through them
void discordMark(Gdiplus::Graphics& g, float x, float y, float size, const Gdiplus::Color& ink = DISCORD_BLUE);

// An outline as figures of lines and Bezier curves, what an icon's data is read into
struct Outline {
    struct Step {
        bool curve;                  // a curve over a and b; else a line
        Gdiplus::PointF a, b, to;
    };
    struct Figure {
        Gdiplus::PointF from;
        std::vector<Step> steps;
        bool closed;
    };
    std::vector<Figure> figures;
};
// SVG path data (M L H V C S Q T A Z, absolute and relative) added to `out`; false where it is not that
bool readSvgPath(const char* data, Outline& out);
bool readIcon(Icon which, Outline& out);   // ...an icon's, on its grid

}  // namespace cockpit
}  // namespace SCMiner
