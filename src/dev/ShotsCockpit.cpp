// Pictures of the Cockpit kit (src/gui/Cockpit.h): every element once, laid out as the approved drawing of the kit has
// them, and the controls in their states. The kit's functions draw them, at 100 % and at 125 %.
#if defined(BEDROCK_DEV_TOOLS) || !defined(_WIN32)

#include "../gui/Cockpit.h"
#include "ShotRun.h"

#include <opencv2/imgproc.hpp>

#include <functional>

namespace SCMiner::dev_detail {

namespace {

namespace K = cockpit;
using K::Align;
using K::Icon;
using K::Style;

constexpr int SHEET_W = 1288, SHEET_H = 1130;    // the approved picture's size, ...
constexpr float GROUND_X = 24, GROUND_Y = 96;    // ...where the window's ground starts in it, ...
constexpr float GROUND_W = 1240, GROUND_H = 1010;
constexpr float CELL_W = 600;                    // ...and its two columns of cells
constexpr int STATES_W = 1000, STATES_H = 660;

// Places a sheet's elements: x and y in px at 100 %, from the corner of the window's ground
struct Sheet {
    Gdiplus::Graphics& g;
    float s;
    float x(float v) const { return (GROUND_X + v) * s; }
    float y(float v) const { return (GROUND_Y + v) * s; }
    void word(float at, float base, const wchar_t* words, Style style = Style::Small,
              const Gdiplus::Color& colour = COL_TEXT_FAINT, Align align = Align::Left) const {
        K::text(g, s, x(at), y(base), words, style, colour, align);
    }
    void start(const wchar_t* title, const wchar_t* below, float w, float h) const {
        g.Clear(COL_HOVER);
        Gdiplus::SolidBrush ground(COL_BG);
        g.FillRectangle(&ground, Gdiplus::RectF(x(0), y(0), w * s, h * s));
        word(0, -56, title, Style::Key, COL_TEXT);
        word(0, -30, below, Style::Body, COL_TEXT_DIM);
    }
};

// ---- the left column: panels, lists, figures
void drawPanels(const Sheet& at, float x, float t) {
    const float s = at.s;
    K::panel(at.g, s, at.x(x), at.y(t), 180 * s, 50 * s);
    at.word(x + 16, t + 30, L"panel");
    K::panel(at.g, s, at.x(x + 196), at.y(t), 376 * s, 50 * s);
    K::panelHead(at.g, s, at.x(x + 196), at.y(t), 376 * s, Icon::Pin, L"Levski", {.sub = L"Work order 2", .light = L"Complete"});
    at.word(x + 212, t + 46, L"panel_head");
}
void drawHeads(const Sheet& at, float x, float t) {
    const struct { Icon icon; const wchar_t* title; K::HeadParts parts; } heads[] = {
        {Icon::Check, L"Result", {.right = L"+4.12 %", .rule = false}},
        {Icon::Laser, L"Size 2", {.sub = L"UEX", .info = true, .rule = false}},
        {Icon::Person, L"NovaDrift",
         {.right = L"4 min ago", .rightStyle = Style::Count, .rightColour = COL_TEXT_DIM, .keepCase = true, .rule = false}},
        {Icon::Folder, L"Routes",
         {.right = L"2", .rightColour = COL_TEXT_DIM, .keepCase = true, .fold = K::Fold::Open, .rule = false}},
    };
    for (size_t i = 0; i < std::size(heads); i++) {
        const float left = at.x(x + (float)(i % 2) * 286), top = at.y(t + (float)(i / 2) * 40);
        K::panel(at.g, at.s, left, top, 270 * at.s, 33 * at.s);
        K::panelHead(at.g, at.s, left, top, 270 * at.s, heads[i].icon, heads[i].title, heads[i].parts);
    }
}
void drawTabs(const Sheet& at, float x, float t) {
    K::panel(at.g, at.s, at.x(x), at.y(t), 270 * at.s, 33 * at.s);
    K::headTabs(at.g, at.s, at.x(x), at.y(t), 270 * at.s, {L"By ore", L"By place"}, 0);
}
void drawList(const Sheet& at, float x, float t) {
    const float s = at.s, left = at.x(x), wide = 572 * s;
    K::panel(at.g, s, left, at.y(t), wide, 118 * s);
    K::columnLabels(at.g, s, at.y(t + 4), {{at.x(x + 16), L"Material"}, {at.x(x + 420), L"Power", Align::Right},
                                           {at.x(x + 556), L"aUEC", Align::Right}});
    const wchar_t* const rows[][3] = {{L"row_rule", L"4930", L"108,000"}, {L"row_selected", L"4350", L"94,000"},
                                      {L"row_selected(colour=GREEN)", L"4060", L"21,613"}};
    for (int i = 0; i < 3; i++) {
        const float top = t + 26 + 30 * (float)i;
        if (i > 0) K::rowGround(at.g, s, left, at.y(top), wide, 29 * s, i == 1 ? K::RowKind::Selected : K::RowKind::Yours);
        K::rowRule(at.g, s, left, at.y(top), wide);
        at.word(x + 16, top + 19, rows[i][0], Style::Strong, COL_TEXT);
        at.word(x + 420, top + 19, rows[i][1], Style::Count, COL_TEXT_DIM, Align::Right);
        at.word(x + 556, top + 19, rows[i][2], Style::Value, COL_TEXT, Align::Right);
    }
}
void drawGroups(const Sheet& at, float x, float t) {
    K::groupLabel(at.g, at.s, at.x(x), at.y(t + 12), L"Running", 2);
    K::stateLight(at.g, at.s, at.x(x + 130), at.y(t + 12), L"Ready", COL_GREEN, Align::Left);
    K::stateLight(at.g, at.s, at.x(x + 320), at.y(t + 12), L"Running", COL_ACCENT);
    K::stateLight(at.g, at.s, at.x(x + 440), at.y(t + 12), L"Unverified", COL_RED);
}
void drawValues(const Sheet& at, float x, float t) {
    const float base = at.y(t + 40);
    K::keyValue(at.g, at.s, at.x(x), base, L"986,062", L"aUEC", COL_ACCENT, Align::Left, Style::Hero);
    K::keyValue(at.g, at.s, at.x(x + 210), base, L"7", L"min");
    K::keyValue(at.g, at.s, at.x(x + 290), base, L"1.14", L"SCU", COL_TEXT);
    K::keyValue(at.g, at.s, at.x(x + 540), base, L"~1,990", L"", COL_ACCENT, Align::Right);
}
void drawBars(const Sheet& at, float x, float t) {
    const float s = at.s, left = at.x(x), wide = 250 * s;
    K::segBar(at.g, s, left, at.y(t + 4), wide, 0.45);
    at.word(x + 262, t + 10, L"seg_bar");
    K::segBar(at.g, s, left, at.y(t + 20), wide, 0.667, {.h = 8, .partial = true});
    at.word(x + 262, t + 28, L"seg_bar(h=8, partial=True)");
    K::rangeBar(at.g, s, left, at.y(t + 38), wide, 28.3, 78.3, 100.0, {.h = 8, .gap = 1});
    at.word(x + 262, t + 46, L"range_bar(lo=28.3, hi=78.3)");
    K::ring(at.g, s, at.x(x + 520), at.y(t + 24), 0.695, L"D");
}
void drawFacts(const Sheet& at, float x, float t) {
    const float s = at.s, base = at.y(t + 14);
    float next = K::iconValue(at.g, s, at.x(x), base, Icon::Flask, L"Pyrometric Chromalysis");
    next = K::iconValue(at.g, s, next + 16 * s, base, Icon::Coin, L"194 aUEC");
    K::iconValue(at.g, s, next + 16 * s, base, Icon::Clock, L"17:26");
    next = K::chip(at.g, s, at.x(x + 360), base, L"#help").GetRight();
    next = K::chip(at.g, s, next + 8 * s, base, L"Q 874", {.colour = COL_EPIC, .style = Style::Count}).GetRight();
    K::chip(at.g, s, next + 8 * s, base, L"Blueprint", {.icon = Icon::Document});
}
void drawCut(const Sheet& at, float x, float t) {
    Gdiplus::SolidBrush ore(COL_ORANGE);
    at.g.FillEllipse(&ore, at.x(x), at.y(t + 5), 8 * at.s, 8 * at.s);
    at.word(x + 14, t + 13, L"Iron", Style::Strong, COL_TEXT);
    const std::wstring place = L"Aaron Halo, working outwards from the gap";
    at.word(x + 60, t + 13, K::cut(at.g, at.s, place, Style::Small, 150 * at.s).c_str());
}

// ---- the right column: controls and marks
void drawButtons(const Sheet& at, float x, float t) {
    const float s = at.s, upper = at.y(t + 12), lower = at.y(t + 46);
    K::button(at.g, s, at.x(x + 90), upper, L"Collected");
    K::button(at.g, s, at.x(x + 250), upper, L"Shopping list", {.icon = Icon::Cart});
    K::button(at.g, s, at.x(x + 420), upper, L"Shopping list", {.icon = Icon::Cart, .count = 6});
    K::button(at.g, s, at.x(x + 556), upper, L"Has contract", {.check = false});
    K::primaryButton(at.g, s, at.x(x + 90), lower, L"New note", {.w = 90 * s});
    K::iconButton(at.g, s, at.x(x + 130), lower, Icon::Plus);
    K::iconButton(at.g, s, at.x(x + 178), lower, Icon::Calendar, {.menu = true});
}
void drawSegments(const Sheet& at, float x, float t) {
    K::segmented(at.g, at.s, at.x(x), at.y(t + 12), {L"Any", L"Stanton", L"Pyro", L"Nyx"});
    K::segmented(at.g, at.s, at.x(x + 250), at.y(t + 12), {L"Any", L"Select faction"}, {.chevronAt = 1});
}
void drawChoices(const Sheet& at, float x, float t) {
    const float s = at.s, mid = at.y(t + 12);
    K::dropdown(at.g, s, at.x(x), mid, L"Pyrometric Chromalysis", {.w = 190 * s});
    K::dropdown(at.g, s, at.x(x + 206), mid, L"Levski");
    K::stepper(at.g, s, at.x(x + 410), mid, L"6.00", L"SCU");
    K::stepper(at.g, s, at.x(x + 530), mid, L"\u00D72");
}
void drawSettings(const Sheet& at, float x, float t) {
    const float s = at.s;
    K::toggle(at.g, s, at.x(x + 34), at.y(t + 10), true);
    K::toggle(at.g, s, at.x(x + 86), at.y(t + 10), false);
    at.word(x + 100, t + 14, L"switch: a setting");
    K::checkbox(at.g, s, at.x(x + 240), at.y(t + 4), true);
    K::checkbox(at.g, s, at.x(x + 262), at.y(t + 4), true, COL_RED);
    K::checkbox(at.g, s, at.x(x + 284), at.y(t + 4), false);
    at.word(x + 306, t + 14, L"checkbox: items in a list");
}
void drawFields(const Sheet& at, float x, float t) {
    const float s = at.s, upper = at.y(t), lower = at.y(t + 34);
    K::field(at.g, s, at.x(x), upper, 180 * s, L"Admin - Checkmate", {.state = K::FieldState::Good});
    K::field(at.g, s, at.x(x + 188), upper, 120 * s, L"MEDIUM", {.state = K::FieldState::Warn});
    K::field(at.g, s, at.x(x + 316), upper, 120 * s, L"ARG0N1", {.state = K::FieldState::Bad});
    K::field(at.g, s, at.x(x + 444), upper, 112 * s, L"2,850", {.figure = true});
    K::field(at.g, s, at.x(x), lower, 180 * s, L"", {.hint = L"Read from the game"});
    K::searchField(at.g, s, at.x(x + 188), lower, 180 * s, L"p4-ar", {.focus = true});
    K::searchField(at.g, s, at.x(x + 376), lower, 180 * s, L"", {.hint = L"Search"});
}
void drawSliders(const Sheet& at, float x, float t) {
    K::slider(at.g, at.s, at.x(x), at.y(t + 12), 300 * at.s, 0.12);
    K::slider(at.g, at.s, at.x(x + 330), at.y(t + 12), 220 * at.s, 0.7);
}
void drawMarks(const Sheet& at, float x, float t) {
    const struct { K::Direction to; const wchar_t* name; } chevrons[] = {
        {K::Direction::Down, L"down"}, {K::Direction::Up, L"up"}, {K::Direction::Right, L"right"}, {K::Direction::Left, L"left"}};
    float left = x;
    for (const auto& c : chevrons) {
        K::chevron(at.g, at.s, at.x(left + 8), at.y(t + 8), c.to);
        at.word(left + 18, t + 12, c.name);
        left += 56;
    }
    K::infoMark(at.g, at.s, at.x(x + 280), at.y(t + 8));
    at.word(x + 292, t + 12, L"info_mark");
    K::infoMark(at.g, at.s, at.x(x + 380), at.y(t + 8), COL_ACCENT);
    at.word(x + 392, t + 12, L"under the pointer");
}

void drawIcons(const Sheet& at, float top) {
    constexpr int A_ROW = 12;
    constexpr float EACH = (GROUND_W - 24) / A_ROW;
    at.word(12, top + 10, L"icon  \u00B7  44 icons, a grid of 16 px, a line of 1.5 px; at 14 px and at 28 px", Style::Count, COL_ACCENT);
    for (int i = 0; i < K::ICON_COUNT; i++) {
        const Icon which = (Icon)(i + 1);
        const float middle = 12 + EACH * ((float)(i % A_ROW) + 0.5f), y = top + 20 + 62 * (float)(i / A_ROW);
        K::icon(at.g, at.s, which, at.x(middle - 26), at.y(y + 10));
        K::icon(at.g, at.s, which, at.x(middle - 2), at.y(y + 3), COL_TEXT, 28);
        at.word(middle, y + 48, toW(K::iconName(which)).c_str(), Style::Small, COL_TEXT_FAINT, Align::Centre);
    }
}

// Every element once, where the approved picture has it, under each the name of its function
void drawKit(Gdiplus::Graphics& g, float s) {
    const Sheet at{g, s};
    at.start(L"Cockpit kit", L"Every element once, under it its function's name.", GROUND_W, GROUND_H);
    const struct { int column; float h; const wchar_t* name; void (*draw)(const Sheet&, float, float); } cells[] = {
        {0, 50, L"panel  \u00B7  panelHead(light)", drawPanels},
        {0, 74, L"panelHead(right / info / keepCase / fold)", drawHeads},
        {0, 34, L"headTabs", drawTabs},
        {0, 118, L"columnLabels  \u00B7  rowRule  \u00B7  rowGround", drawList},
        {0, 18, L"groupLabel  \u00B7  stateLight(Left / Right)", drawGroups},
        {0, 46, L"keyValue(Hero / Key, Left / Right)", drawValues},
        {0, 50, L"segBar  \u00B7  rangeBar  \u00B7  ring", drawBars},
        {0, 22, L"iconValue  \u00B7  chip(icon)", drawFacts},
        {0, 18, L"cut", drawCut},
        {1, 60, L"button(icon / count / check)  \u00B7  primaryButton  \u00B7  iconButton", drawButtons},
        {1, 26, L"segmented(on, chevronAt)", drawSegments},
        {1, 26, L"dropdown  \u00B7  stepper", drawChoices},
        {1, 22, L"toggle  \u00B7  checkbox", drawSettings},
        {1, 60, L"field(state / figure / hint)  \u00B7  searchField(focus)", drawFields},
        {1, 24, L"slider", drawSliders},
        {1, 18, L"chevron(to)  \u00B7  infoMark", drawMarks},
    };
    float tops[] = {12, 12};
    for (const auto& c : cells) {
        const float x = c.column == 0 ? 12.0f : 628.0f, top = tops[c.column];
        strokeRoundRect(g, Gdiplus::RectF(at.x(x), at.y(top), CELL_W * s, (c.h + 24) * s), 6 * s, COL_BORDER);
        c.draw(at, x + 14, top + 10);
        at.word(x + 14, top + c.h + 17, c.name, Style::Count, COL_ACCENT);
        tops[c.column] = top + c.h + 32;
    }
    drawIcons(at, (std::max)(tops[0], tops[1]) + 4);
}

// The controls in their states, and a window's own icon by its path data
void drawStates(Gdiplus::Graphics& g, float s) {
    const Sheet at{g, s};
    at.start(L"Cockpit kit, states", L"What the pointer, an open list, a setting and a field do to a control.", STATES_W - 48,
             STATES_H - 120);
    const auto x = [&](int column) { return at.x(130 + 160 * (float)column); };   // a state's left edge
    float row = 12;
    const auto line = [&](const wchar_t* name) {
        at.word(12, row + 16, name, Style::Small, COL_TEXT_DIM);
        const float mid = at.y(row + 12);
        row += 36;
        return mid;
    };
    const float labels = at.y(row - 8);
    K::columnLabels(g, s, labels, {{x(0), L"At rest"}, {x(1), L"Under the pointer"}, {x(2), L"On / open"}, {x(3), L"On, pointer"},
                                   {x(4), L"Off"}});
    row += 18;
    const float wide = 120 * s;
    float mid = line(L"button");
    const K::Button buttons[] = {{}, {.hover = true}, {.on = true}, {.on = true, .hover = true}, {.off = true}};
    for (int i = 0; i < 5; i++) K::button(g, s, x(i) + K::buttonWidth(g, s, L"Edit ship"), mid, L"Edit ship", buttons[i]);
    mid = line(L"button, tall");
    for (int i = 0; i < 5; i++) {
        K::Button how = buttons[i];
        how.w = wide;
        how.h = 34;
        how.icon = i % 2 ? Icon::Discord : Icon::Trash;
        K::button(g, s, x(i) + wide, mid, L"Restore", how);
    }
    mid = line(L"primaryButton");
    for (int i : {0, 1, 4}) K::primaryButton(g, s, x(i) + wide, mid, L"New note", buttons[i]);
    mid = line(L"iconButton");
    const K::IconButton menus[] = {{.menu = true}, {.menu = true, .hover = true}, {.menu = true, .on = true},
                                   {.menu = true, .on = true, .hover = true}, {.menu = true, .off = true}};
    for (int i = 0; i < 5; i++) K::iconButton(g, s, x(i) + 40 * s, mid, Icon::Calendar, menus[i]);
    mid = line(L"segmented");
    const std::vector<std::wstring> words = {L"Any", L"Pyro", L"More"};
    const float second = K::segmentedWidth(g, s, {L"Any"}) + 8 * s;   // into the second segment
    const auto pointer = [&](int column, float in) { return POINT{(LONG)(x(column) + in), (LONG)mid}; };
    K::segmented(g, s, x(0), mid, words, {.chevronAt = 2});
    K::segmented(g, s, x(1), mid, words, {.chevronAt = 2, .hover = pointer(1, second)});
    K::segmented(g, s, x(2), mid, words, {.on = {1, 2}, .chevronAt = 2, .open = true});
    K::segmented(g, s, x(3), mid, words, {.on = {1}, .chevronAt = 2, .open = true, .hover = pointer(3, second)});
    mid = line(L"dropdown");
    const K::Dropdown lists[] = {{.w = wide}, {.w = wide, .hover = true}, {.w = wide, .open = true}, {.w = wide, .empty = true},
                                 {.w = wide, .off = true}};
    for (int i = 0; i < 5; i++) K::dropdown(g, s, x(i), mid, i == 3 ? L"Select ship" : L"Pyrometric Chromalysis", lists[i]);
    mid = line(L"toggle, checkbox");
    for (int i = 0; i < 5; i++) {
        const K::Setting how = {.off = i == 4, .hover = i == 1 || i == 3};
        const bool on = i == 2 || i == 3;
        K::toggle(g, s, x(i) + 34 * s, mid, on, how);
        K::checkbox(g, s, x(i) + 50 * s, mid - 6 * s, on, COL_ACCENT, how);
        if (i == 4) {   // (what is off can be on as well)
            K::toggle(g, s, x(i) + 104 * s, mid, true, how);
            K::checkbox(g, s, x(i) + 112 * s, mid - 6 * s, true, COL_ACCENT, how);
        }
    }
    mid = line(L"field, searchField");
    const float top = mid - 12 * s;
    K::field(g, s, x(0), top, wide, L"Levski");
    K::field(g, s, x(1), top, wide, L"MEDIUM", {.state = K::FieldState::Warn, .hover = true});
    K::field(g, s, x(2), top, wide, L"Aaron Halo", {.focus = true, .caret = 5});
    K::searchField(g, s, x(3), top, wide, L"p4-ar rifle", {.focus = true, .markFrom = 0, .markTo = 5});
    K::field(g, s, x(4), top, wide, L"Aaron Halo, working outwards");
    mid = line(L"slider");
    const K::Slider sliders[] = {{}, {.hover = true}, {.held = true}, {}, {.off = true}};
    for (int i : {0, 1, 2, 4}) K::slider(g, s, x(i), mid, wide, 0.4, sliders[i]);
    mid = line(L"stepper, infoMark");
    K::stepper(g, s, x(0) + 88 * s, mid, L"6.00", L"SCU");
    K::stepper(g, s, x(1) + 88 * s, mid, L"6.00", L"SCU", pointer(1, 80 * s));
    K::infoMark(g, s, x(2) + 6 * s, mid);
    K::infoMark(g, s, x(3) + 6 * s, mid, COL_ACCENT);
    mid = line(L"chip, own icon");
    K::chip(g, s, x(0), mid + 4 * s, L"Blueprint", {.icon = Icon::Document});
    K::chip(g, s, x(1), mid + 4 * s, L"Blueprint", {.icon = Icon::Document, .hover = true});
    K::chip(g, s, x(2) + wide, mid + 4 * s, L"Q 874", {.colour = COL_EPIC, .style = Style::Count, .align = Align::Right});
    K::iconValue(g, s, x(3), mid + 4 * s, "M2 3.4h12v9.2H2ZM2 6.4h12", L"a window's own", COL_TEXT_DIM, Style::Small, &COL_ACCENT);
    K::keyValue(g, s, x(4) + wide / 2, mid + 8 * s, L"1.14", L"SCU", COL_ACCENT, Align::Centre);
    // ---- heads whose words do not fit, tabs, rows
    row += 4;
    const float left = at.x(12), head = at.y(row);
    K::panel(g, s, left, head, 300 * s, 65 * s);
    K::panelHead(g, s, left, head, 300 * s, Icon::Discord, L"Refinery deck of the whole station",
                 {.sub = L"Work order 2", .light = L"Unverified", .lightColour = COL_RED, .info = true, .hover = true});
    K::rowGround(g, s, left, head + 33 * s, 300 * s, 31 * s, K::RowKind::Hovered);
    K::panel(g, s, left + 316 * s, head, 300 * s, 65 * s, K::panelFace(), COL_ACCENT);
    K::panelHead(g, s, left + 316 * s, head, 300 * s, Icon::Pin, L"Levski",
                 {.sub = L"Work order 2 of the week", .right = L"2 h 14 min", .fold = K::Fold::Closed});
    const float third = left + 632 * s;
    K::panel(g, s, third, head, 296 * s, 65 * s);
    K::headTabs(g, s, third, head, 296 * s, {L"By ore", L"By place", L"By everything else"}, 1,
                POINT{(LONG)(third + 20 * s), (LONG)(head + 10 * s)});
}

}  // namespace

void ShotRun::shootCockpit() {
    const auto picture = [this](int w, int h, float s, void (*draw)(Gdiplus::Graphics&, float), const char* name) {
        Gdiplus::Bitmap bitmap((INT)std::lround((float)w * s), (INT)std::lround((float)h * s), PixelFormat32bppPARGB);
        {
            Gdiplus::Graphics g(&bitmap);
            prepareGraphics(g);
            draw(g, s);
        }
        Gdiplus::BitmapData data = {};
        const Gdiplus::Rect all(0, 0, (INT)bitmap.GetWidth(), (INT)bitmap.GetHeight());
        const bool ok = bitmap.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) == Gdiplus::Ok;
        if (!ok) return;
        cv::Mat bgr;
        cv::cvtColor(cv::Mat((int)data.Height, (int)data.Width, CV_8UC4, data.Scan0, (size_t)data.Stride), bgr,
                     cv::COLOR_BGRA2BGR);
        bitmap.UnlockBits(&data);
        save(bgr, name, true);
    };
    picture(SHEET_W, SHEET_H, 1.0f, drawKit, "cockpit_kit.png");
    picture(SHEET_W, SHEET_H, 1.25f, drawKit, "cockpit_kit_125.png");
    picture(STATES_W, STATES_H, 1.0f, drawStates, "cockpit_kit_states.png");
    picture(STATES_W, STATES_H, 1.25f, drawStates, "cockpit_kit_states_125.png");
}

}  // namespace SCMiner::dev_detail

#endif  // BEDROCK_DEV_TOOLS || !_WIN32
