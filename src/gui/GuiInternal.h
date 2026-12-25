// Internal to src/gui/: what the files of the main window share - the
// includes MinerGUI.cpp had, and the helpers more than one of its files uses
// (namespace SCMiner::gui_detail, defined in GuiInternal.cpp). Not for other code.
#pragma once

#include "Lang.h"
#include "MinerGUI.h"
#include "FieldKeys.h"
#include "EmbeddedData.h"
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include "DevSwitch.h"

#include "AppPaths.h"
#include "DataBackup.h"
#include "GameFiles.h"
#include "MiningLocations.h"
#include "OrePlaces.h"
#include "GamePlaces.h"
#include "CraftingData.h"
#include "CraftQuality.h"
#include "CraftedOnly.h"
#include "RefineryData.h"
#include "RefiningData.h"
#include "RefineryShare.h"
#include "RefineryTerminal.h"
#include "TypedLine.h"
#include "resource.h"
#include <dwmapi.h>
#include <shellapi.h>
#include <commdlg.h>
#include <shlobj.h>
#include <richedit.h>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <initializer_list>
#include <set>
#include <sstream>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <algorithm>
#include <iostream>
#include <map>
#include <memory>
#include <cstring>
#include <cwctype>
#include <cstdint>
#include <vector>

namespace SCMiner {

namespace gui_detail {

// Control IDs
#define ID_BTN_LIVEMODE    1002

#define ID_BTN_OVERLAY     1011
#define ID_BTN_PLAN        1013
#define ID_BTN_CRAFT       1015
#define ID_BTN_NOTES       1016
#define ID_BTN_KEYS        1017
#define ID_BTN_REFINERY    1019
#define ID_BTN_ABOUT       1020
#define ID_BTN_ORE_ROWS    1021
#define ID_BTN_SETTINGS    1022
#define ID_BTN_PLUGINS     1023
constexpr int ORE_ROWS_BUTTON_W = 40;   // the overlay's Rows/Line switch

#define TIMER_FIT          10   // the overlay smaller again, a while after its content got shorter

#define TIMER_REFINERY_DONE 12  // the Refinery button's count of finished work orders, kept up to time

#define TIMER_PHONE        14   // the phone's pictures, drawn again where the window changed
#define TIMER_DR_INTRO     15   // the Datarunner's introduction, moving on by itself
#define TIMER_FEEDBACK     16   // the Feedback page's caret, blinking
#define TIMER_CREWS        17   // the Community page's crews, asked for every minute
#define TIMER_CREW_CARET   18   // the post form's caret, blinking
#define TIMER_CREW_COPIED  19   // a crew's name or handle copied: "Copied" a moment, then its words again
#define TIMER_PASSPHRASE_CARET 20   // the Settings' passphrase field's caret, blinking
#define TIMER_WALLET_COPIED 21  // a Wallet share copied: "Copied" a moment, then Copy again
constexpr UINT COPIED_MS = 2000;   // how long a name, a handle or a share copied says "Copied"
#ifndef WM_APP
#define WM_APP 0x8000   // (the Linux shim has none)
#endif
#define WM_APP_FIT_OVERLAY (WM_APP + 71)

// The colours below, from a scheme: what the windows and the overlay are painted in (SettingsWindow.cpp)
void paintColours(const Colours::Scheme& scheme);
extern Gdiplus::Color COL_BG;
extern Gdiplus::Color COL_RAIL;
extern Gdiplus::Color COL_CARD;
extern Gdiplus::Color COL_CARD_HI;
extern Gdiplus::Color COL_BORDER;
extern Gdiplus::Color COL_HOVER;
extern Gdiplus::Color COL_TEXT;
extern Gdiplus::Color COL_TEXT_DIM;
extern Gdiplus::Color COL_TEXT_FAINT;
extern Gdiplus::Color COL_ACCENT;
extern Gdiplus::Color COL_ACCENT_HI;
extern Gdiplus::Color COL_GREEN;
extern Gdiplus::Color COL_RED;
extern Gdiplus::Color COL_YELLOW;
extern Gdiplus::Color COL_ORANGE;
extern Gdiplus::Color COL_ACCENT_INK;
extern Gdiplus::Color COL_WANTED;
extern Gdiplus::Color COL_LEGENDARY;
extern Gdiplus::Color COL_EPIC;
extern Gdiplus::Color COL_RARE;
extern Gdiplus::Color COL_UNCOMMON;
extern Gdiplus::Color COL_COMMON;

extern Gdiplus::Color COL_GLASS;
extern Gdiplus::Color COL_GLASS_PANE;
const Gdiplus::Color COL_GLASS_RIM(40, 255, 255, 255);
extern Gdiplus::Color COL_FROST_TINT;

// Corner radii, in unscaled pixels: a card or a sheet, a control on it
// (button, field, row), and the small things (chips, tick boxes' kin)
constexpr float R_CARD = 12.0f;
constexpr float R_CONTROL = 8.0f;

// Type sizes, in unscaled pixels: one for each part a text plays. TITLE and
// STRONG are set in markFamily (Segoe UI Semibold), LABEL in textFamily bold
// and capitals, figures in numeralFamily (Bahnschrift) at the size of the part
// they play, HERO in lightNumeralFamily. The overlay keeps its own sizes (textF).
// scaleF of one is a font's size (fontPixels, TypeSetting.h).
namespace Type {
constexpr TypeSize HERO{46.0f};    // the signature scanned, a rock's mass: the page's one big figure
constexpr TypeSize BALANCE{40.0f}; // the Wallet's balance, and the big figure of a page in the Cockpit look
constexpr TypeSize KEY{24.0f};     // the one value a panel is about (Cockpit.h), a day's change beside the balance
constexpr TypeSize TITLE{22.0f};   // a page's or a window's title
constexpr TypeSize NUMBER{15.0f};  // a figure that is the point of its row: a share, an amount, a price
constexpr TypeSize STRONG{13.0f};  // a row's title, a name
constexpr TypeSize BODY{12.0f};    // running text, fields, buttons (buttons in Semibold)
constexpr TypeSize SMALL{11.0f};   // second lines, meta, hints, footers
constexpr TypeSize LABEL{10.0f};   // a section's label: bold, capitals, dim
constexpr TypeSize MICRO{9.0f};    // badges, a chart's ticks
}  // namespace Type

extern COLORREF CR_BG;
extern COLORREF CR_EDIT_BG;
extern COLORREF CR_NOTE_BG;
extern COLORREF CR_EDIT_TEXT;

std::wstring toW(const std::string& s);
// A narrow text of the app's own, made wide for drawing and looked up in the
// language there: a note or a table's word written TR_NOOP("...") where it is
// made, which stays English for whatever compares, writes or sends it. A note
// englishNote() put together is looked up as its whole sentence and filled in;
// notes in a row with "  \u00B7  " between them each on its own.
std::wstring shownW(const std::string& english);
// An ore's name as it is, or one of the app's own words that stand among the
// ores - the ground groups ("ROC deposits", "Hand minables") and the scan's
// kinds of signature ("ROC Deposit", "FPS Minable", "Salvage") - looked up
std::wstring groupNameW(const std::string& name);

// 1,234,567: the digits grouped by three, then the sign ("-126,000")
std::wstring formatNumber(long long value);
// "300", or "100–300" where the least and the most differ
std::wstring spanText(long long low, long long high);
// How long a contract is blocked, by the least and the most of its minutes:
// "Blocked 45 min", "Blocked 2 h", "Blocked 0–7 days"
std::wstring blockedText(int low, int high);
// What is left of a block, in seconds, never said shorter than it is:
// "Available in ~45 min", "Available in ~3 h", "Available shortly"
std::wstring availableText(long long left);
// A file name offered to save under: `stem`, today's date and `ending` ("Bedrock data 2026-12-19.bedrock")
std::wstring datedFileName(const std::wstring& stem, const std::wstring& ending);
// The Wallet's aUEC: 1,234,567, a minus sign (U+2212) before a loss; signedUec puts a + before a gain
std::wstring aUec(long long v);
std::wstring signedUec(long long v);

void addRoundRect(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float radius);

const Gdiplus::FontFamily& numeralFamily();

const Gdiplus::FontFamily& textFamily();

const Gdiplus::FontFamily& markFamily();

const Gdiplus::FontFamily& lightNumeralFamily();

// The faces the four families above are taken from, the first the system has.
// For English and every language whose letters those faces hold: the lists as
// they always were. For Chinese, Japanese and Korean (by the language's code,
// "zh-CN", "zh-TW", "ja", "ko" ...) the language's own faces come first for
// words (Face::Text, Face::Mark) - Windows' and, after them, Noto's on Linux;
// figures keep Bahnschrift. Chosen once, at the first text drawn.
enum class Face { Numeral, Text, Mark, LightNumeral };
std::vector<std::wstring> facesFor(const std::string& languageCode, Face face);

// A rule in the border colour; `share` of it near the edge of a list that scrolls (edgeFade)
void hairline(Gdiplus::Graphics& g, float x1, float y, float x2, float share = 1.0f);

float fontAscent(const Gdiplus::Font& font);

void fillRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
                   const Gdiplus::Color& fill);

void strokeRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
                     const Gdiplus::Color& stroke, float width = 1.0f);

// A tick box (the Feedback page's, the SPLIT panel's): ticked, filled in `fill` with a tick `pen` wide through
// `tick`'s three points (from the box's corner); else its edge alone, faint unless `hot`
void drawTickBox(Gdiplus::Graphics& g, const Gdiplus::RectF& box, float radius, bool ticked, bool hot,
                 const Gdiplus::Color& fill, float pen, const Gdiplus::PointF (&tick)[3]);

extern bool g_cardHairline;

void cardEdge(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius);

void dropShadow(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float spread);

Gdiplus::Color tint(const Gdiplus::Color& c, int alpha);

// A scroll bar as the What's new card has it: the track only just there, the
// part in view clearly on it, brighter while held or under the pointer.
// thumbAt is measured from the track's top.
void scrollBar(Gdiplus::Graphics& g, const Gdiplus::RectF& track, float thumbAt, float thumbH, bool held = false);

// How much of a line is left to see in a list that scrolls inside a card (What's New, the keys): where there is
// more beyond an edge, a line fades over `run` as it comes up to it, measured from its outer edge, so it has gone
// before the edge could cut it. 1 all of it, 0 nothing.
float edgeFade(float top, float height, float viewTop, float viewBottom, bool moreAbove, bool moreBelow, float run);

// ...and a colour with that share of its alpha
Gdiplus::Color fadedBy(const Gdiplus::Color& c, float share);

Gdiplus::Color inkOn(const Gdiplus::Color& face);

void selectionFrame(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
                    const Gdiplus::Color& colour = COL_ACCENT);

void edgeBar(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float width,
             const Gdiplus::Color& colour);

void markedSurface(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float s,
                   const Gdiplus::Color& colour);

// Every button in the app, in one of five kinds:
//   Primary    the one thing a window is for - amber, dark words
//   Secondary  everything else - a surface and a hairline
//   Ghost      quiet: words only, a surface under the pointer
//   Selected   a toggle that is on, the chosen one of a row
//   Danger     a step that throws something away, armed
enum class ButtonKind { Primary, Secondary, Ghost, Selected, Danger };

void drawButton(Gdiplus::Graphics& g, const Gdiplus::RectF& r, const wchar_t* label,
                const Gdiplus::Font& font, ButtonKind kind, bool hot, float radius);

// A search field's caret: a thin amber line before place `at` of its words
// (wideAt; past their end, after them) as drawn in `typed` with `format`
// (typedCaretX: a space typed at the end moves it on), kept inside `typed`,
// from 5 px below the top of the field `box` to 5 px above its bottom; at the
// start while nothing is typed. `s` is the window's scale.
void drawSearchCaret(Gdiplus::Graphics& g, const std::wstring& words, const Gdiplus::Font& font,
                     const Gdiplus::RectF& typed, const Gdiplus::StringFormat& format, const Gdiplus::RectF& box,
                     float s, size_t at = std::wstring::npos);

// What is marked in a field's words, behind them: places [from, to) of
// `words` (wideAt) as drawn from `origin` in `format` (null: GDI+'s default),
// from `top` down `height`, cut at `right`
void drawTypedMark(Gdiplus::Graphics& g, const std::wstring& words, size_t from, size_t to,
                   const Gdiplus::Font& font, const Gdiplus::PointF& origin, const Gdiplus::StringFormat* format,
                   float top, float height, float right);

// A segmented control: the choices of one setting side by side on one
// raised surface (COL_CARD_HI), the picked one amber, the one under the
// pointer a step up. segmentedWidth measures a group before anything is
// drawn, so a row of groups can be laid out first; drawSegmented draws one
// and gives back where each segment went, for the hits. `pad` is the room
// either side of a segment's words on top of MeasureString's own, `s` the
// window's scale.
struct Segment {
    std::wstring text;
    bool figure = false;    // a grade's letter or a size: numeralFamily, a pixel less room
    bool on = false;        // picked
    bool open = false;      // what it opens is showing
    bool chevron = false;   // it opens a list: an arrow after the words
};

constexpr float SEGMENT_INSET = 2.0f;    // between the surface and its segments

float segmentedWidth(Gdiplus::Graphics& g, const std::vector<Segment>& segs, const Gdiplus::Font& words,
                     const Gdiplus::Font& figures, float pad, float s);

Gdiplus::Color choiceFace(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, bool on, bool hot,
                          bool open);

void drawChevron(Gdiplus::Graphics& g, float cx, float cy, float s, bool up, const Gdiplus::Color& ink);

std::vector<Gdiplus::RectF> drawSegmented(Gdiplus::Graphics& g, float x, float y, float h,
                                          const std::vector<Segment>& segs, const Gdiplus::Font& words,
                                          const Gdiplus::Font& figures, float pad, float s, const POINT& hover);

float lineWidth(Gdiplus::Graphics& g, const std::wstring& t, const Gdiplus::Font& f);

float tailOffset(Gdiplus::Graphics& g, const std::wstring& lead, const std::wstring& tail, const Gdiplus::Font& f);

// A text in lines `room` wide: on one where it fits; otherwise broken where
// its parts meet ("a  \u00B7  b", the separator left out at a break), and
// between words only inside a part wider than the room. The breaks are its
// own, at GDI+'s widths, so the Linux build breaks where Windows does; draw
// it into a box `room` wide without NoWrap and without trimming. `more` is
// how much taller than one line it gets, `width` its widest line. What lays
// rows out by it asks the same when measuring and when drawing, so the
// rows, the card ends, the hits and the scrolling agree. Used by the plugin
// pages, the rock card, the Ore Finder, the Grind Planner.
struct Fitted {
    std::wstring text;
    float more = 0;
    float width = 0;   // the widest line, as MeasureString has it (what layouts are placed by)
};

Fitted fitLines(Gdiplus::Graphics& g, const std::wstring& t, const Gdiplus::Font& f, float room,
                const std::wstring& sep = L"  \u00B7  ", bool keepMark = false);

// A line of words, its ink from `x` and its baseline on `base` (the
// Community page's words, set by baseline as its mockup has them)
void drawOnBaseline(Gdiplus::Graphics& g, const std::wstring& words, const Gdiplus::Font& font,
                    const Gdiplus::Brush& brush, float x, float base);
// ...its ink ending at `right` (GDI+ keeps as much clear after a line as
// before it), in a box from `left`
void drawOnBaselineRight(Gdiplus::Graphics& g, const std::wstring& words, const Gdiplus::Font& font,
                         const Gdiplus::Brush& brush, float left, float right, float base);
// The lines fitLines broke a text into, one by one
std::vector<std::wstring> fittedRows(const Fitted& fit);

// A field the window paints itself (TextField.h), measured: how wide a piece
// of its text is on its own (typedPieceWidth); that width as Windows lays it,
// which a field's lines are broken by (the Linux build measures at the
// font's advances, 3 % narrower - lineWidth - and its pictures are to break
// where Windows does); and how far into one of its lines the caret before
// letter `at` stands, the line drawn from `x` on (where the field's text
// starts) - not the piece before it measured on its own: GDI+ draws a line
// narrower than that, by more the more spaces it has (TypedLine.h). The
// Feedback page's fields and the post form's.
float typedWidth(Gdiplus::Graphics& g, const Gdiplus::Font& font, const std::u32string& text, size_t from, size_t to);
float typedRoom(float width);
float typedAcross(Gdiplus::Graphics& g, const Gdiplus::Font& font, const std::u32string& text, const TextLine& line,
                  size_t at, float x);

float inkMiddle(const std::wstring& t, const Gdiplus::FontFamily& family, int style, float size);

void roundPopupCorners(HWND popup);

void resample(Gdiplus::Graphics& g, Gdiplus::Bitmap* from, int fw, int fh, const Gdiplus::RectF& into,
              Gdiplus::InterpolationMode mode);

FrostCache::Slot& frostOf(FrostCache& cache, Gdiplus::Bitmap& base, int cw, int ch);

const Gdiplus::Brush* frostBrush(FrostCache::Slot& slot);

void drawOneToOne(Gdiplus::Graphics& g, Gdiplus::Bitmap& picture, int cw, int ch);

void frostBackdrop(Gdiplus::Graphics& g, Gdiplus::Bitmap& frosted, int cw, int ch);

void cardLight(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float height);

void glassPane(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float shadow,
               const Gdiplus::Brush* frosted);

void glassSheet(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float shadow);

unsigned craftSystemsOf(const CraftSource& src);
static const wchar_t* const CRAFT_SYSTEM_NAMES[] = {L"", L"Stanton", L"Pyro", L"Nyx"};

bool rawTitle(const char* title);

std::wstring contractTitle(const CraftSource& src);

std::wstring foldForSearch(const std::wstring& text);

// What is typed into a finder as the words it looks for: cut at the blanks,
// each folded like the names (foldForSearch). A word that folds to nothing,
// a lone "-", asks for nothing.
std::vector<std::wstring> searchWords(const std::wstring& typed);

// Whether a folded text holds every one of the words
bool hasEveryWord(const std::wstring& folded, const std::vector<std::wstring>& words);

// The Grind Planner's finder on one set: `rungs` are its missions (rows of
// CRAFT_SOURCES), the pool the blueprints it pays out. Every word has to be
// in a mission - its title or its outfit - or in a blueprint of the pool, so
// "foxwell cooler" keeps a Foxwell set that pays out coolers.
struct SetFind {
    bool kept = false;
    int lead = -1;                   // the first rung that holds every word the missions hold
    bool named = false;              // ...in its title: a mission asked for by name
    std::vector<std::wstring> rest;  // the words no mission holds, for the blueprints to hold
};
SetFind findInSet(const std::vector<int>& rungs, int poolFirst, int poolCount, const std::vector<std::wstring>& words);

// A contract's title as the game stores it is a template: "Disable Outlaw
// Stronghold at [LOCATION]", where the game fills the slot with an outpost
// when it offers the mission. The slots are the game's own -
// ~mission(Location) in the files, upper-cased by the generator - but read
// as a fault in a list. So each is shown as the kind of thing that goes
// there, in lower case and in the game's own brackets, so it still reads as
// a slot, not as shouting. A title that is nothing but an unresolved key
// falls back to the outfit - see rawTitle.
std::wstring fillSlots(std::wstring title);

void chevron(Gdiplus::Graphics& g, float cx, float cy, float half, float width,
             const Gdiplus::Color& colour, bool open);

void drawQrCode(Gdiplus::Graphics& g, const std::vector<bool>& modules, int size, float x, float y, int m, int quiet,
                float radius);

std::wstring partScu(float rockScu, float percent);

Rarity qualityRarity(int quality);

std::vector<const RockPartRead*> rockPartsInOrder(const RockContents& contents);

void mainscanCard(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float s);

void mainscanField(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float s, bool hot, bool open,
                          bool handSet);

void mainscanDropList(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float s, const Gdiplus::Brush* frosted);

std::string moduleShortName(const MiningModule& m);

std::wstring moduleEffect(const MiningModule& m);

std::vector<int> modulesByName();

std::wstring fitCarries(const std::vector<MiningLoadout>& heads);

std::wstring laserShortName(const MiningLaser& l);

std::wstring moduleWords(const std::vector<const MiningModule*>& modules);

std::wstring upperWords(std::wstring text);

std::wstring normaliseName(const std::wstring& s);

// A file dialog's filter: each kind's words and its pattern, between NULs,
// with the NUL at the end that closes the list
std::wstring dialogFilter(std::initializer_list<std::pair<std::wstring, std::wstring>> kinds);
std::wstring askForDataFile(HWND owner, bool saving, const std::wstring& suggested,
                            const wchar_t* filter, const wchar_t* title,
                            const wchar_t* ending);

std::wstring clockOf(long long utc, long long now);

std::wstring reportAge(long long reported, long long now);

void refplanGlassPane(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float shadow,
                             const Gdiplus::Color& body);

std::string clipboardText(HWND owner);

std::vector<std::string> gemsOf(MiningFamily family);

std::vector<std::pair<std::string, int>> gemsIn(MiningFamily family, const std::string& system);

int standingRank(const char* standing);

const std::vector<int>* blueprintsNamed(const char* name);

const std::vector<std::vector<int>>& poolGroups();

float grindAscent(Gdiplus::Graphics& g, const Gdiplus::Font& font);

// The rail's icon for `item` on a grid 20 units square from x, y, a unit `s` px, and a count's pill with its right
// edge at `right`, ringed in `ring` where it lies over an icon (WindowFrame.cpp; the overlay's strip draws them too)
void drawRailIcon(Gdiplus::Graphics& g, MinerGUI::RailItem item, float x, float y, float s, const Gdiplus::Color& ink);
void railBadge(Gdiplus::Graphics& g, float right, float top, int count, const Gdiplus::Color& face, float s,
               const Gdiplus::Color& ring = Gdiplus::Color(0, 0, 0, 0));

bool putOnClipboard(HWND owner, const std::wstring& text);

}  // namespace gui_detail

using namespace gui_detail;

}  // namespace SCMiner
