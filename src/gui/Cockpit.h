// The Cockpit look's kit: one drawing function for each element of it, shared by every window but the scan
// information and the overlay. Internal to src/gui/ (and the dev pictures: src/dev/ShotsCockpit.cpp draws each
// element once).
//
// Every function takes the Graphics and the window's scale `s` (scaleF(1.0f)) first. Places and widths are in the
// window's pixels, already scaled, as a window has them; what stands with a default - an icon's size, a button's
// height - is in px at 100 % and is scaled here. `base` is a text's baseline, `mid` a control's middle, `xr` the
// right edge a control ends at. A control gives back the pixels it covers, for the hits.
#pragma once

#include "GuiInternal.h"

#include <optional>
#include <string>
#include <vector>

namespace SCMiner {
namespace cockpit {

// ---- what a layout is made of, in px at 100 % --------------------------------------------------------------------
constexpr float PANEL_CUT = 10.0f;      // kit: CUT - a panel's cut corners, top left and bottom right
constexpr float PANEL_PAD = 16.0f;      // kit: PAD - inside a panel, left and right
constexpr float HEAD_H = 32.0f;         // kit: HEAD_H - a panel's head band; a rule of one pixel closes it
constexpr float LABEL_ROW = 22.0f;      // kit: LABEL_ROW - the column labels' row above a list's first
constexpr float CONTROL_H = 24.0f;      // kit: button - every control's height
constexpr float TALL_CONTROL = 32.0f;   // kit: button - from this height on a button's word is a size up
constexpr float KEY_LINE = 55.0f;       // kit: key_value - the baseline of a panel's first line of key values, from
                                        // its top: their figures 5 px under the head's rule

// ---- colours -----------------------------------------------------------------------------------------------------
// The tones of the kit the colour scheme has no role for, made of the ones it has
Gdiplus::Color panelFace();    // kit: PANEL - a panel's ground, halfway from a card to a raised field
Gdiplus::Color lineInk();      // kit: LINE - a panel's outline and the rules in it
Gdiplus::Color boxInk();       // kit: BOX_LINE - an empty checkbox's edge
Gdiplus::Color chosenFace();   // kit: AMBER_TINT - a chosen segment, a button that is on
Gdiplus::Color yoursFace();    // kit: GREEN_TINT - a row that is the player's own

// ---- the pointer -------------------------------------------------------------------------------------------------
// What lights a control up: the pointer's place as the window keeps it (hoverMain_), or a yes or no where more than
// the control itself does - a row that ticks its box
class Hover {
public:
    Hover(bool lit = false) : lit_(lit) {}
    Hover(const POINT& at) : at_(at) {}
    bool over(const Gdiplus::RectF& r) const { return lit_ || (at_.x >= 0 && r.Contains((float)at_.x, (float)at_.y)); }

private:
    POINT at_ = {-1, -1};
    bool lit_ = false;
};

// ---- text --------------------------------------------------------------------------------------------------------
enum class Style {
    Strong,   // Segoe UI Semibold 13: a name in a row
    Body,     // Segoe UI 12: a chosen or typed value
    Button,   // Segoe UI Semibold 12
    Small,    // Segoe UI 11: facts beside icons, words in a chip
    Label,    // Segoe UI bold 10, tracked, capitals: a group's or a column's label
    Count,    // Bahnschrift SemiBold 11: a count beside a label, a number in a chip
    Value,    // Bahnschrift SemiBold 13: a number in a row, a value at a head's right
    Number,   // Bahnschrift bold 15
    Key,      // Bahnschrift SemiBold 24: the one value a panel is about
    Hero,     // Bahnschrift SemiBold 40: a page's one big figure
    Unit,     // Bahnschrift 11, tracked, capitals: a key value's unit
    Head,     // Bahnschrift SemiBold 12, tracked, capitals: a panel's title
    Light,    // Bahnschrift SemiBold 11, tracked, capitals: a state's word
    Ring,     // Bahnschrift SemiBold 14: inside a ring
};
constexpr int STYLE_COUNT = (int)Style::Ring + 1;

enum class Align { Left, Centre, Right };   // which part of the words, or of a control, x is

Gdiplus::Font font(Style style, float s);
// Capitals as the kit has them, of a text already in its language: "aUEC" stays "aUEC". What the kit draws in
// capitals itself - heads, labels, units, lights - it puts through this; text() draws what it is given.
std::wstring caps(std::wstring words);
// How wide the words are: their letters' advances, as the approved drawings count them. What is drawn ends within 2 px
// of it in most sizes, 4 % off at the most (GDI+ sets letters on whole pixels; its own measure is 3 % more)
float textWidth(Gdiplus::Graphics& g, float s, const std::wstring& words, Style style);
// The words, or as much of them as `room` holds with an ellipsis
std::wstring cut(Gdiplus::Graphics& g, float s, const std::wstring& words, Style style, float room);
// Draws the words on one line. Gives back the edge what comes next goes by: the right one, for Align::Right the left
float text(Gdiplus::Graphics& g, float s, float x, float base, const std::wstring& words, Style style,
           const Gdiplus::Color& colour = COL_TEXT, Align align = Align::Left);

// ---- icons -------------------------------------------------------------------------------------------------------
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

// What stands as an icon: one of the kit's, or a window's own that the kit has not (yet) - its SVG path data
// (M L H V C S Q T A Z), drawn on the same grid by the same rules
struct Sign {
    Sign(Icon icon = Icon::None) : which(icon) {}
    Sign(const char* data) : path(data) {}
    Icon which = Icon::None;
    const char* path = nullptr;
    explicit operator bool() const { return which != Icon::None || path; }
};

// The icon in the box of `size` px whose top left corner is x, y
void icon(Gdiplus::Graphics& g, float s, const Sign& sign, float x, float y,
          const Gdiplus::Color& colour = COL_TEXT_DIM, float size = ICON_SIZE);

const Gdiplus::Color DISCORD_BLUE(255, 88, 101, 242);   // Discord's own, only for its mark

// Discord's mark `size` of the window's pixels square from (x, y), in `ink` - the eyes left open, so whatever is
// under it shows through them
void discordMark(Gdiplus::Graphics& g, float x, float y, float size, const Gdiplus::Color& ink = DISCORD_BLUE);

const char* iconName(Icon which);   // as the kit names it: "bag"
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
bool readSvgPath(const char* data, Outline& out);   // added to `out`; false where the data is none
bool readIcon(Icon which, Outline& out);

// ---- panels ------------------------------------------------------------------------------------------------------
// kit: panel - a flat ground with a 1 px outline, two of its corners cut
void panel(Gdiplus::Graphics& g, float s, float x, float y, float w, float h, const Gdiplus::Color& face = panelFace(),
           const Gdiplus::Color& line = lineInk());
// ...its shape alone, for a veil over it
void addPanelShape(Gdiplus::GraphicsPath& path, float s, float x, float y, float w, float h);

enum class Fold { None, Open, Closed };
struct HeadParts {
    std::wstring sub = {};                        // a second word after the title, faint
    std::wstring right = {};                      // a value at the right ...
    Style rightStyle = Style::Value;
    Gdiplus::Color rightColour = COL_TEXT;
    std::wstring light = {};                      // ... or a state's light
    Gdiplus::Color lightColour = COL_GREEN;
    bool keepCase = false;                        // the title is a name somebody gave: as typed, no capitals
    bool info = false;                            // an info mark after the words
    Fold fold = Fold::None;                       // the panel folds: a chevron at the right
    bool rule = true;                             // the line under the band
    Hover hover = {};                             // lights the info mark
};
struct Head {
    float content = 0;        // the top of what the panel holds
    Gdiplus::RectF band;      // the whole band, the click on a head that folds
    Gdiplus::RectF room;      // free between the words and what stands at the right: for a control of the window's
    Gdiplus::RectF info;      // the info mark (0 wide without one)
};
// kit: panel_head - the band at a panel's top: its icon in the accent, its title in capitals, what stands at the
// right. Words too long for the band are cut before it; the second word goes first.
Head panelHead(Gdiplus::Graphics& g, float s, float x, float y, float w, const Sign& sign, const std::wstring& title,
               const HeadParts& parts = {});

struct TabPlaces {
    float content = 0;                    // the top of what the panel holds
    std::vector<Gdiplus::RectF> tabs;
};
// kit: head_tabs - a panel's head band split into equal tabs, the shown one underlined
TabPlaces headTabs(Gdiplus::Graphics& g, float s, float x, float y, float w, const std::vector<std::wstring>& words,
                   int active, const Hover& hover = {});

// ---- lists -------------------------------------------------------------------------------------------------------
struct Column {
    float x = 0;
    std::wstring word = {};
    Align align = Align::Left;
};
// kit: column_labels - the row of them above a list's first row, from y; gives back the first row's top
float columnLabels(Gdiplus::Graphics& g, float s, float y, const std::vector<Column>& columns);
// kit: row_rule - the line between two rows, across a panel from x, w wide
void rowRule(Gdiplus::Graphics& g, float s, float x, float y, float w);
enum class RowKind { Selected, Hovered, Yours };   // raised and marked, raised, tinted and marked in green
// kit: row_selected - a row's ground, across a panel from x, w wide
void rowGround(Gdiplus::Graphics& g, float s, float x, float y, float w, float h, RowKind kind = RowKind::Selected);
// kit: group_label - a group's word and how many are in it (-1: not said); gives back the right edge
float groupLabel(Gdiplus::Graphics& g, float s, float x, float base, const std::wstring& word, int count = -1);

// ---- figures and states ------------------------------------------------------------------------------------------
// kit: key_value - the value and its unit on one baseline; gives back the edge, as text() does
float keyValue(Gdiplus::Graphics& g, float s, float x, float base, const std::wstring& value,
               const std::wstring& unit = {}, const Gdiplus::Color& colour = COL_ACCENT, Align align = Align::Left,
               Style style = Style::Key);
float keyValueWidth(Gdiplus::Graphics& g, float s, const std::wstring& value, const std::wstring& unit = {},
                    Style style = Style::Key);

struct Bar {
    Gdiplus::Color colour = COL_ACCENT;
    float h = 4.0f;          // 8 for a slider or a range
    int parts = 10;
    float gap = 2.0f;
    bool partial = false;    // a share or a price in its range: the last part lit in part; else a part lights when
                             // it is over
};
// kit: seg_bar - how far something is, `share` 0 to 1, where start and end are known; not under about 60 px wide
void segBar(Gdiplus::Graphics& g, float s, float x, float y, float w, double share, const Bar& look = {});
// kit: range_bar - a span within its whole
void rangeBar(Gdiplus::Graphics& g, float s, float x, float y, float w, double from, double to, double whole = 100.0,
              const Bar& look = {});

struct Ring {
    Gdiplus::Color colour = COL_ACCENT;
    float r = 18.0f;
    float pen = 4.0f;
    std::optional<Gdiplus::Color> inside = std::nullopt;   // the word's colour, where it is not the ring's
};
// kit: ring - a share round from the top, a word or value of three letters at most inside
void ring(Gdiplus::Graphics& g, float s, float cx, float cy, double share, const std::wstring& inside = {},
          const Ring& look = {});

// kit: state_light - a state's word and its dot; at a row's right, or from its left. Gives back the edge, as text()
float stateLight(Gdiplus::Graphics& g, float s, float x, float base, const std::wstring& word,
                 const Gdiplus::Color& colour, Align align = Align::Right);
float stateLightWidth(Gdiplus::Graphics& g, float s, const std::wstring& word);

struct Chip {
    Gdiplus::Color colour = COL_TEXT_DIM;
    Style style = Style::Small;             // Count for a number
    Gdiplus::Color back = COL_CARD_HI;
    Sign icon = {};                         // before the word
    Align align = Align::Left;
    Hover hover = {};                       // one that can be clicked lights up
};
// kit: chip - a fact in a small pill
Gdiplus::RectF chip(Gdiplus::Graphics& g, float s, float x, float base, const std::wstring& words,
                    const Chip& how = {});
float chipWidth(Gdiplus::Graphics& g, float s, const std::wstring& words, const Chip& how = {});

// kit: icon_value - a fact with its icon, 16 px to the next; gives back the right edge. `iconColour`: null as the words
float iconValue(Gdiplus::Graphics& g, float s, float x, float base, const Sign& sign, const std::wstring& words,
                const Gdiplus::Color& colour = COL_TEXT_DIM, Style style = Style::Small,
                const Gdiplus::Color* iconColour = nullptr);
float iconValueWidth(Gdiplus::Graphics& g, float s, const std::wstring& words, Style style = Style::Small);

enum class Direction { Down, Up, Right, Left };   // a list opens, folds back; more behind it, a closed fold; back
// kit: chevron - its middle at x, y
void chevron(Gdiplus::Graphics& g, float s, float x, float y, Direction to = Direction::Down,
             const Gdiplus::Color& colour = COL_TEXT_DIM);
// kit: info_mark - an explanation is behind it; the accent under the pointer. Gives back its square
Gdiplus::RectF infoMark(Gdiplus::Graphics& g, float s, float cx, float cy,
                        const Gdiplus::Color& colour = COL_TEXT_FAINT);

// ---- controls ----------------------------------------------------------------------------------------------------
// The baseline of a control's word, `mid` its middle and `h` its height at 100 %: its capitals in the middle. Words
// beside controls on a row's middle stand on it too, so the row has one baseline
float wordBase(float mid, float s, float h = CONTROL_H);

struct Button {
    float w = 0;                               // as wide as this, in the window's pixels (0: as its word asks)
    float h = CONTROL_H;                       // a page's own choice keeps its height
    Sign icon = {};                            // before the word
    std::optional<bool> check = std::nullopt;  // a checkbox before the word, ticked or not
    bool on = false;                           // what it opens is open, what it picks is picked
    int count = -1;                            // on, with this number after the word
    bool off = false;                          // nothing to do yet
    Hover hover = {};
};
// kit: button - ending at xr
Gdiplus::RectF button(Gdiplus::Graphics& g, float s, float xr, float mid, const std::wstring& word,
                      const Button& how = {});
float buttonWidth(Gdiplus::Graphics& g, float s, const std::wstring& word, const Button& how = {});
// kit: primary_button - a window's one main action, at most one in a window (of Button: w, h, off, hover)
Gdiplus::RectF primaryButton(Gdiplus::Graphics& g, float s, float xr, float mid, const std::wstring& word,
                             const Button& how = {});

struct IconButton {
    bool menu = false;    // it opens a list: a chevron after the icon
    bool on = false;      // what it opens is open
    bool off = false;
    Hover hover = {};
};
// kit: icon_button - ending at xr, 28 px wide, 40 with a menu
Gdiplus::RectF iconButton(Gdiplus::Graphics& g, float s, float xr, float mid, const Sign& sign,
                          const IconButton& how = {});

struct Segments {
    std::vector<int> on = {0};    // the chosen one, or several
    int chevronAt = -1;           // this one opens a list ...
    bool open = false;            // ... which shows
    Align align = Align::Left;    // Right: ends at x
    Hover hover = {};
};
struct SegmentPlaces {
    Gdiplus::RectF box;
    std::vector<Gdiplus::RectF> segments;   // each as high as the box
};
// kit: segmented - one choice out of a few
SegmentPlaces segmented(Gdiplus::Graphics& g, float s, float x, float mid, const std::vector<std::wstring>& words,
                        const Segments& how = {});
float segmentedWidth(Gdiplus::Graphics& g, float s, const std::vector<std::wstring>& words, int chevronAt = -1);

struct Dropdown {
    float w = 0;           // in the window's pixels (0: as its word asks)
    bool empty = false;    // the word asks for a choice, none is made
    bool open = false;     // its list shows
    bool off = false;
    Hover hover = {};
};
// kit: dropdown - the choice made out of many, from x
Gdiplus::RectF dropdown(Gdiplus::Graphics& g, float s, float x, float mid, const std::wstring& word,
                        const Dropdown& how = {});
float dropdownWidth(Gdiplus::Graphics& g, float s, const std::wstring& word);

struct Setting {
    bool off = false;    // it cannot be changed now
    Hover hover = {};
};
// kit: switch - a setting on or off, ending at xr
Gdiplus::RectF toggle(Gdiplus::Graphics& g, float s, float xr, float mid, bool on, const Setting& how = {});
// kit: checkbox - one of the items of a list, its top left corner at x, y
Gdiplus::RectF checkbox(Gdiplus::Graphics& g, float s, float x, float y, bool on,
                        const Gdiplus::Color& colour = COL_ACCENT, const Setting& how = {});

struct StepperPlaces {
    Gdiplus::RectF box, less, more;
    Gdiplus::RectF value;    // between the two buttons
};
// kit: stepper - an amount in a list's row between its two buttons, 88 px wide ending at xr
StepperPlaces stepper(Gdiplus::Graphics& g, float s, float xr, float mid, const std::wstring& value,
                      const std::wstring& unit = {}, const Hover& hover = {});

enum class FieldState { Plain, Good, Warn, Bad };   // an outline in the state's colour
struct Field {
    float h = CONTROL_H;
    FieldState state = FieldState::Plain;
    bool figure = false;                  // a number: at the right, in Bahnschrift
    std::wstring hint = {};               // what the empty field says
    bool focus = false;                   // typed in: outlined, with its caret ...
    size_t caret = std::wstring::npos;    // ... before this letter of the value (npos: after the last)
    size_t markFrom = 0, markTo = 0;      // the letters marked in it
    Sign icon = {};
    Hover hover = {};
};
struct FieldPlaces {
    Gdiplus::RectF box;
    Gdiplus::RectF words;    // the room of its words; they start at its left edge (font: Style::Body)
};
// kit: field - a typed or read value, its top left corner at x, y
FieldPlaces field(Gdiplus::Graphics& g, float s, float x, float y, float w, const std::wstring& value,
                  const Field& how = {});
// kit: search_field - with the magnifier
FieldPlaces searchField(Gdiplus::Graphics& g, float s, float x, float y, float w, const std::wstring& value,
                        Field how = {});

struct Slider {
    bool held = false;    // being dragged
    bool off = false;
    Hover hover = {};
};
struct SliderPlaces {
    Gdiplus::RectF track;    // as wide as the range, as high as the knob
    Gdiplus::RectF knob;
};
// kit: slider - `share` 0 to 1 of a range w wide from x
SliderPlaces slider(Gdiplus::Graphics& g, float s, float x, float mid, float w, double share, const Slider& how = {});

}  // namespace cockpit
}  // namespace SCMiner
