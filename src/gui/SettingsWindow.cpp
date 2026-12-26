// The Settings window: the colour sets and their roles, the sliders, the
// overlay and main window samples, and the window's messages.
#include "Cockpit.h"
#include "Lang.h"
#include "WindowSize.h"

namespace SCMiner {

namespace K = cockpit;

#define TIMER_SETTINGS_PULSE 13 // the settings' preview, blinking as the overlay does

namespace {

// The pages' panels in px at 100 %, from the approved sheet (dichte\mockup_settings_cockpit.py): one line per setting
constexpr float SETTING_ROW = 40.0f;      // ROW
constexpr float PANEL_FOOT = 4.0f;        // FOOT - under a panel's last row
constexpr float PANEL_GAP = 16.0f;        // GAP - between panels
constexpr float SETTINGS_COLUMN = 488.0f; // COL_W - General's and Star Citizen's two columns
constexpr float SECOND_LINE = 28.0f;      // a row's second line with a control (the own sound)
constexpr float NOTE_LINE = 20.0f;        // a line of small words under a row
constexpr float HINT_WIDE = 320.0f;       // the card behind an info mark, at its widest
constexpr float HINT_LINE = 16.0f;

// A panel with its head: what it holds starts at the head's content
K::Head settingsPanel(Gdiplus::Graphics& g, float s, const Gdiplus::RectF& r, const K::Sign& icon,
                      const std::wstring& title, const K::HeadParts& parts = {}) {
    K::panel(g, s, r.X, r.Y, r.Width, r.Height);
    return K::panelHead(g, s, r.X, r.Y, r.Width, icon, title, parts);
}

Gdiplus::Color colourOf(Colours::Rgb c, int alpha = 255) {
    return Gdiplus::Color((BYTE)alpha, (BYTE)Colours::redOf(c), (BYTE)Colours::greenOf(c), (BYTE)Colours::blueOf(c));
}

COLORREF colourRef(const Gdiplus::Color& c) { return RGB(c.GetR(), c.GetG(), c.GetB()); }

// Everything above, from a scheme of the player's. The surfaces are
// Bedrock's own steps up from whatever the background is, and the quieter
// inks lie as far from the background towards the text as Bedrock's own do
// - so Bedrock's scheme gives back every figure above to the last unit.
void paintWith(const Colours::Scheme& s) {
    using namespace Colours;
    const Rgb bg = s[Background], text = s[Text];
    const auto stepped = [](Rgb c, int dr, int dg, int db, int alpha = 255) {
        return Gdiplus::Color((BYTE)alpha, (BYTE)std::clamp(redOf(c) + dr, 0, 255),
                              (BYTE)std::clamp(greenOf(c) + dg, 0, 255), (BYTE)std::clamp(blueOf(c) + db, 0, 255));
    };
    COL_BG = colourOf(bg);
    COL_RAIL = stepped(bg, -4, -4, -5);
    COL_CARD = stepped(bg, 9, 10, 11);
    COL_CARD_HI = stepped(bg, 19, 21, 24);
    COL_BORDER = stepped(bg, 29, 31, 35);
    COL_HOVER = stepped(bg, 31, 34, 39);
    COL_GLASS = stepped(bg, 23, 26, 31, 172);
    COL_GLASS_PANE = stepped(bg, 23, 26, 31, 196);
    COL_FROST_TINT = stepped(bg, -9, -9, -10, 70);
    COL_TEXT = colourOf(text);
    COL_TEXT_DIM = colourOf(dimInk(s));
    COL_TEXT_FAINT = colourOf(faintInk(s));
    COL_ACCENT = colourOf(s[Highlight]);
    COL_ACCENT_HI = stepped(s[Highlight], 12, 18, 28);
    // Words on the accent's face: a deep shade of it, the way Bedrock's
    // amber has its own near-black brown - and on an accent too dark for
    // that, the text's own colour
    if (luminance(s[Highlight]) >= 0.18) {
        COL_ACCENT_INK = Gdiplus::Color((BYTE)(redOf(s[Highlight]) * 28 / 238), (BYTE)(greenOf(s[Highlight]) * 20 / 178),
                                        (BYTE)(blueOf(s[Highlight]) * 6 / 70));
    } else {
        COL_ACCENT_INK = colourOf(text);
    }
    COL_GREEN = colourOf(s[Good]);
    COL_YELLOW = colourOf(s[Caution]);
    COL_ORANGE = colourOf(halfway(s[Caution], s[Bad]));
    COL_RED = colourOf(s[Bad]);
    COL_WANTED = colourOf(s[LookedFor]);
    COL_LEGENDARY = colourOf(s[Legendary]);
    COL_EPIC = colourOf(s[Epic]);
    COL_RARE = colourOf(s[Rare]);
    COL_UNCOMMON = colourOf(s[Uncommon]);
    COL_COMMON = colourOf(s[Common]);
    CR_BG = colourRef(COL_BG);
    CR_EDIT_BG = colourRef(COL_CARD_HI);
    CR_NOTE_BG = colourRef(stepped(bg, 2, 2, 2));
    CR_EDIT_TEXT = colourRef(COL_TEXT);
}

}  // namespace

void gui_detail::paintColours(const Colours::Scheme& scheme) { paintWith(scheme); }

// ---------------------------------------------------------------------------
// Settings, behind the gear in the header: the colours every window and the
// overlay are painted in, and how the overlay sits over the game. Bedrock's
// own colours, a set made for each kind of colour blindness, or the
// player's own - any colour of any set taken and moved on three sliders.
// Beside them the overlay over a piece of game and the main window's
// pieces, as they will look, and as someone with each kind of colour
// blindness sees them. Everything applies at once, to every window open.
// ---------------------------------------------------------------------------

namespace {

const wchar_t* const COLOUR_NAMES[Colours::ROLE_COUNT] = {
    TR_NOOP(L"Legendary"), TR_NOOP(L"Epic"), TR_NOOP(L"Rare"), TR_NOOP(L"Uncommon"), TR_NOOP(L"Common"),
    TR_NOOP(L"Highlight"), TR_NOOP(L"Good"), TR_NOOP(L"Caution"), TR_NOOP(L"Bad"), TR_NOOP(L"Target ores"),
    TR_NOOP(L"Background"), TR_NOOP(L"Text"),
};
// What each one paints, under its name while it is on the sliders
const wchar_t* const COLOUR_USES[Colours::ROLE_COUNT] = {
    TR_NOOP(L"Rarity, and rock part quality 900 and above"),
    TR_NOOP(L"Rarity, and rock part quality 800 to 899"),
    TR_NOOP(L"Rarity, and rock part quality 700 to 799"),
    TR_NOOP(L"Rarity, and rock part quality 600 to 699"),
    TR_NOOP(L"Rarity, and rock part quality below 600"),
    TR_NOOP(L"Key figures, selections, main buttons"),
    TR_NOOP(L"Breakable, best match, complete"),
    TR_NOOP(L"Only with help, slow, nearly full."),
    TR_NOOP(L"Cannot break, errors"),
    TR_NOOP(L"Target ores, blinking, and the live indicator"),
    TR_NOOP(L"All windows and the overlay. Kept dark for readability"),
    TR_NOOP(L"Text and figures. Kept light enough to read on the background"),
};
const wchar_t* const SET_NAMES[(int)Colours::Set::COUNT] = {
    L"Bedrock", TR_NOOP(L"Protanopia"), TR_NOOP(L"Deuteranopia"), TR_NOOP(L"Tritanopia"), TR_NOOP(L"Own"),
};
const wchar_t* const SET_USES[(int)Colours::Set::COUNT] = {
    TR_NOOP(L"Bedrock's default colours."),
    TR_NOOP(L"Red-weak vision: red appears darker and close to green. No colour "
    L"pair relies on red against green, and reds are lighter."),
    TR_NOOP(L"Green-weak vision, the most common type: red and green look alike. No colour pair relies on telling them apart."),
    TR_NOOP(L"Blue-weak vision: blue looks like green, and yellow like pink. No colour pair relies on telling those apart."),
    TR_NOOP(L"Your own colours. They are kept when another set is selected."),
};
const wchar_t* const VISION_NAMES[(int)Colours::Vision::COUNT] = {
    TR_NOOP(L"Normal vision"), TR_NOOP(L"Protanopia"), TR_NOOP(L"Deuteranopia"), TR_NOOP(L"Tritanopia"),
};
// ...and in a sentence
const wchar_t* const VISION_WORDS[(int)Colours::Vision::COUNT] = {
    L"", TR_NOOP(L"protanopia"), TR_NOOP(L"deuteranopia"), TR_NOOP(L"tritanopia"),
};
// Under this (CIEDE2000) two small coloured words are hard to tell apart
// at a glance - the preview says so beneath it
constexpr double LOOK_ALIKE = 10.0;

// The Game Telemetry box: what was asked for while it waits to be written,
// else ticked where every channel whose game has the option has it on
bool telemetryTicked(const std::vector<GameTelemetry::Channel>& channels, int wanted) {
    if (wanted >= 0) return wanted == 1;
    bool any = false;
    for (const GameTelemetry::Channel& c : channels) {
        if (!c.hasOption) continue;
        if (!c.on) return false;
        any = true;
    }
    return any;
}

// How far the lightness slider goes for a colour: the background only
// through the dark, the words only through the light
void lightnessRange(int role, double& lo, double& hi) {
    lo = 0.0;
    hi = 1.0;
    if (role == Colours::Background) hi = 0.24;
    if (role == Colours::Text) lo = 0.55;
}

// The corners outside a rounded rectangle painted over: a picture laid in
// a rectangle gets the rounded corners every card has
void cornersOff(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Color& colour) {
    const float d = 2 * radius;
    Gdiplus::SolidBrush brush(colour);
    const struct { float x, y, cornerX, cornerY, start; } corners[4] = {
        {r.X, r.Y, r.X, r.Y, 180.0f},
        {r.GetRight() - d, r.Y, r.GetRight(), r.Y, 270.0f},
        {r.GetRight() - d, r.GetBottom() - d, r.GetRight(), r.GetBottom(), 0.0f},
        {r.X, r.GetBottom() - d, r.X, r.GetBottom(), 90.0f},
    };
    for (const auto& c : corners) {
        // the arc's ends, and the corner between them
        const float a0 = c.start * 3.14159265f / 180.0f, a1 = (c.start + 90.0f) * 3.14159265f / 180.0f;
        const float cx = c.x + radius, cy = c.y + radius;
        Gdiplus::GraphicsPath path;
        path.AddLine(cx + radius * std::cos(a1), cy + radius * std::sin(a1), c.cornerX, c.cornerY);
        path.AddLine(c.cornerX, c.cornerY, cx + radius * std::cos(a0), cy + radius * std::sin(a0));
        path.AddArc(c.x, c.y, d, d, c.start, 90.0f);
        path.CloseFigure();
        g.FillPath(&brush, &path);
    }
}

}  // namespace

void MinerGUI::loadColours() {
    colours_ = Colours::defaults();
    // The screenshot run paints Bedrock's own, whatever lies in its folder
    if (!headless_) {
        std::ifstream in(AppPaths::file(COLOURS_FILE), std::ios::binary);
        if (in.is_open()) {
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            colours_ = Colours::read(text);
        }
    }
    paintWith(Colours::active(colours_));
}

void MinerGUI::saveColours() const {
    if (headless_) return;
    const std::string file = AppPaths::file(COLOURS_FILE);
    // Bedrock's own and nothing of the player's to keep: no file at all, as
    // on a new install
    if (colours_.set == Colours::Set::Bedrock && !colours_.ownKept) {
        std::error_code gone;
        std::filesystem::remove(std::filesystem::path(file), gone);
        return;
    }
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (out.is_open()) out << Colours::write(colours_);
}

void MinerGUI::applyColours() {
    paintWith(Colours::active(colours_));
    // What Windows paints itself with them: the edit boxes, and the note's
    // page and its words
    if (editBrush_) DeleteObject(editBrush_);
    editBrush_ = CreateSolidBrush(CR_EDIT_BG);
    if (notesEdit_) {
        SendMessageW(notesEdit_, EM_SETBKGNDCOLOR, 0, (LPARAM)CR_NOTE_BG);
        styleNoteLinks();
    }
    for (FrostCache* cache : {&frostMain_, &frostCraft_, &frostGrind_, &frostRef_}) cache->clear();
    // ...and every window drawn again, buttons and all
    for (HWND w : {hwnd_, planner_, crafting_, grind_, refinery_, notes_, news_, shot_, notesSuggest_, settings_}) {
        if (w) RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
}

// One colour changed by hand. It goes into the player's own set, which
// starts as the set in use; back to Bedrock's own in every colour, it is
// Bedrock's set again and nothing is kept.
void MinerGUI::setColour(int role, Colours::Rgb colour) {
    if (role < 0 || role >= Colours::ROLE_COUNT) return;
    const Colours::Scheme now = Colours::active(colours_);
    const Colours::Scheme next = Colours::withColour(now, (Colours::Role)role, colour);
    if (next == now) return;
    colours_.own = next;
    colours_.ownKept = true;
    colours_.set = Colours::Set::Own;
    if (next == Colours::preset(Colours::Set::Bedrock)) {
        colours_.set = Colours::Set::Bedrock;
        colours_.ownKept = false;
    }
    applyColours();
}

void MinerGUI::chooseColourSet(int set) {
    if (set < 0 || set >= (int)Colours::Set::COUNT) return;
    if (set == (int)Colours::Set::Own && !colours_.ownKept) return;
    endSettingsTyping(false);
    colours_.set = (Colours::Set)set;
    settingsHsl_ = Colours::toHsl(Colours::active(colours_)[settingsRole_]);
    applyColours();
    saveColours();
}

void MinerGUI::setLanguages(const std::vector<std::string>& codes, const std::string& chosen,
                            const std::vector<std::wstring>& by) {
    languagesOffered_ = codes;
    languagesBy_ = by;
    languagesBy_.resize(codes.size());
    languagesOnServer_.clear();
    languageLoading_.clear();
    languageFailedLine_.clear();
    // (a language whose file is gone is English, as it is at the start)
    const bool offered = std::find(codes.begin(), codes.end(), chosen) != codes.end();
    languageChosen_ = languageAtStart_ = offered ? chosen : std::string();
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

std::wstring MinerGUI::languageFileLine(const std::string& date, bool newerTaken) {
    const std::wstring day(date.begin(), date.begin() + (std::min)(date.size(), size_t{10}));
    if (day.empty()) return newerTaken ? tr(L"Newer language file from the next start") : L"";
    if (newerTaken) return fill(tr(L"Language file of {0}  \u00B7  newer one from the next start"), {day});
    return fill(tr(L"Language file of {0}"), {day});
}

// Among the codes offered, in their order (Lang::available sorts them)
void MinerGUI::offerLanguage(const std::string& code, const std::wstring& by) {
    const auto at = std::lower_bound(languagesOffered_.begin(), languagesOffered_.end(), code);
    const size_t index = static_cast<size_t>(at - languagesOffered_.begin());
    if (at != languagesOffered_.end() && *at == code) {
        languagesBy_[index] = by;
        return;
    }
    languagesOffered_.insert(at, code);
    languagesBy_.insert(languagesBy_.begin() + index, by);
}

void MinerGUI::setServerLanguages(const std::vector<std::string>& listed) {
    // the last list's out again: what stays is what there are files for
    for (size_t i = languagesOffered_.size(); i-- > 0;) {
        if (!languageOnServer(languagesOffered_[i])) continue;
        languagesOffered_.erase(languagesOffered_.begin() + i);
        languagesBy_.erase(languagesBy_.begin() + i);
    }
    languagesOnServer_ = Lang::notAmong(listed, languagesOffered_);
    for (const std::string& code : languagesOnServer_) offerLanguage(code, std::wstring());
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

bool MinerGUI::languageOnServer(const std::string& code) const {
    return std::find(languagesOnServer_.begin(), languagesOnServer_.end(), code) != languagesOnServer_.end();
}

void MinerGUI::languageArrived(const std::string& code, const std::wstring& by, bool chosen) {
    languagesOnServer_.erase(std::remove(languagesOnServer_.begin(), languagesOnServer_.end(), code),
                             languagesOnServer_.end());
    offerLanguage(code, by);
    if (languageLoading_ == code) languageLoading_.clear();
    if (chosen) languageChosen_ = code;
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

void MinerGUI::languageFailed(const std::string& code, LangFeed::Taken why) {
    if (languageLoading_ != code) return;
    languageLoading_.clear();
    const wchar_t* line = why == LangFeed::Taken::Refused      ? tr(L"{0}: the downloaded file did not pass the check")
                          : why == LangFeed::Taken::NotWritten ? tr(L"{0} could not be saved")
                                                               : tr(L"{0} could not be downloaded");
    languageFailedLine_ = fill(line, {Lang::nameOf(code)});
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

void MinerGUI::languageClicked(int index) {
    // (-1 English; the app keeps the choice for the next start)
    const std::string code =
        index >= 0 && index < (int)languagesOffered_.size() ? languagesOffered_[index] : std::string();
    languageFailedLine_.clear();
    if (languageOnServer(code)) {
        languageLoading_ = code;
    } else {
        languageLoading_.clear();
        languageChosen_ = code;
    }
    if (onLanguage_) onLanguage_(code);
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

std::wstring MinerGUI::languageChipName(const std::string& code) const {
    const std::wstring name = Lang::nameOf(code.empty() ? "en" : code);
    if (code.empty() || code != languageLoading_) return name;
    return fill(tr(L"{0}  \u00B7  loading\u2026"), {name});
}

void MinerGUI::settingsRoleChosen(int role) {
    if (role < 0 || role >= Colours::ROLE_COUNT) return;
    endSettingsTyping(false);
    settingsRole_ = role;
    settingsHsl_ = Colours::toHsl(Colours::active(colours_)[role]);
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

// A slider moved to a point on its track
void MinerGUI::slideSettings(int slider, float x, const Gdiplus::RectF& track) {
    const double t = std::clamp((double)(x - track.X) / (std::max)(1.0, (double)track.Width), 0.0, 1.0);
    if (slider <= SLIDE_LIGHTNESS) {
        Colours::Hsl hsl = settingsHsl_;
        double lo, hi;
        lightnessRange(settingsRole_, lo, hi);
        if (slider == SLIDE_HUE) hsl.h = t * 360.0;
        else if (slider == SLIDE_SATURATION) hsl.s = t;
        else hsl.l = lo + t * (hi - lo);
        settingsHsl_ = hsl;
        const Colours::Rgb wanted = Colours::fromHsl(hsl);
        setColour(settingsRole_, wanted);
        // Kept readable, the colour is not quite the one asked for: the
        // sliders then show what it is, the hue as it was moved
        const Colours::Rgb now = Colours::active(colours_)[settingsRole_];
        if (now != wanted) {
            const Colours::Hsl kept = Colours::toHsl(now);
            settingsHsl_.s = kept.s;
            settingsHsl_.l = kept.l;
        }
    } else if (slider == SLIDE_OPACITY) {
        setOverlayOpacity((int)std::lround(OVERLAY_OPACITY_MIN + t * (100 - OVERLAY_OPACITY_MIN)), false);
    } else if (slider == SLIDE_TEXT) {
        // in steps of 5 %, so a figure in it is one somebody would pick
        const double v = OVERLAY_TEXT_MIN + t * (OVERLAY_TEXT_MAX - OVERLAY_TEXT_MIN);
        setOverlayText((float)(std::round(v * 20.0) / 20.0), false);
    } else if (slider == SLIDE_SIZE) {
        const double v = OVERLAY_ZOOM_MIN + t * (OVERLAY_ZOOM_MAX - OVERLAY_ZOOM_MIN);
        setOverlayZoom((float)(std::round(v * 20.0) / 20.0), false);
    } else if (slider == SLIDE_WINDOW) {
        // shown on the slider while it moves, taken when it is let go
        windowSizeDragged_ = WindowSize::atSlider(t);
    }
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

// The wheel over a slider: a small step a notch
void MinerGUI::stepSettingsSlider(int slider, int notches) {
    if (notches == 0) return;
    if (slider <= SLIDE_LIGHTNESS) {
        Colours::Hsl hsl = settingsHsl_;
        double lo, hi;
        lightnessRange(settingsRole_, lo, hi);
        if (slider == SLIDE_HUE) hsl.h = std::fmod(hsl.h + 2.0 * notches + 360.0, 360.0);
        else if (slider == SLIDE_SATURATION) hsl.s = std::clamp(hsl.s + 0.01 * notches, 0.0, 1.0);
        else hsl.l = std::clamp(hsl.l + 0.01 * notches, lo, hi);
        settingsHsl_ = hsl;
        setColour(settingsRole_, Colours::fromHsl(hsl));
        saveColours();
    } else if (slider == SLIDE_OPACITY) {
        setOverlayOpacity(overlayOpacity_ + notches);
    } else if (slider == SLIDE_TEXT) {
        setOverlayText(overlayText_ + 0.05f * notches);
    } else if (slider == SLIDE_SIZE) {
        setOverlayZoom(overlayZoom_ + 0.05f * notches);
    } else if (slider == SLIDE_WINDOW) {
        // a notch of Ctrl + and Ctrl - for each of the wheel's
        for (int n = 0; n < (notches < 0 ? -notches : notches); n++) stepUiScale(notches > 0 ? 1 : -1);
    }
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

// The hex field let go of: with Enter what was typed is the colour, when it
// is one; anything else leaves the colour as it was
void MinerGUI::endSettingsTyping(bool apply) {
    if (!settingsTyping_) return;
    settingsTyping_ = false;
    Colours::Rgb typed = 0;
    if (apply && Colours::parseHex(settingsHex_, typed)) {
        setColour(settingsRole_, typed);
        settingsHsl_ = Colours::toHsl(Colours::active(colours_)[settingsRole_]);
        saveColours();
    }
    settingsHex_.clear();
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

bool MinerGUI::createSettings() {
    if (settings_) return true;
    // no taller than the screen the main window is on (ToolWindows.cpp)
    const SIZE size = toolWindowSize(TOOL_STYLE, SETTINGS_WIDTH, SETTINGS_HEIGHT, 0, workAreaOf(hwnd_));
    settings_ = CreateWindowExW(0, L"BedrockSettings", tr(L"Bedrock \u00B7 Settings"), TOOL_STYLE, CW_USEDEFAULT,
                                CW_USEDEFAULT, size.cx, size.cy, hwnd_, nullptr, hInstance_, nullptr);
    if (!settings_) {
        std::cerr << "[GUI] settings window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(settings_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    addToolPage(settings_, SETTINGS_WIDTH, SETTINGS_HEIGHT);
    return true;
}

// Beside the main window where the screen has room - right, else left - so
// the window being recoloured stays in view
void MinerGUI::placeSettings() {
    if (headless_) {
        SetWindowPos(settings_, HWND_BOTTOM, -32000, -30000, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        return;
    }
    RECT main{};
    GetWindowRect(hwnd_, &main);
    MONITORINFO mi = {sizeof(mi)};
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi)) return;
    const SIZE size = fittedToolSize(settings_, mi.rcWork);
    const int w = size.cx, h = size.cy;
    int x = main.right + scale(8);
    if (x + w > mi.rcWork.right) x = main.left - w - scale(8);
    if (x < mi.rcWork.left) x = (int)mi.rcWork.right - w;
    x = (std::max)((int)mi.rcWork.left, x);
    int y = main.top;
    if (y + h > mi.rcWork.bottom) y = (int)mi.rcWork.bottom - h;
    y = (std::max)((int)mi.rcWork.top, y);
    SetWindowPos(settings_, nullptr, x, y, w, h, SWP_NOZORDER);
}

void MinerGUI::toggleSettings() {
    if (!settings_ && !createSettings()) return;
    settingsVisible_ = !settingsVisible_;
    railRepaint();   // the rail shows it open or shut
    if (settingsVisible_) {
        settingsRoleChosen(settingsRole_);
        // the PC's address afresh: a laptop may be on another network now
        if (phone_ && phone_->running()) phoneLan_ = PhoneServer::lanAddress();
        phoneCopied_ = false;
        // ...and no word left of a sound file refused the last time they were open
        targetSoundFault_ = 0;
        placeSettings();
        ShowWindow(settings_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
        if (!headless_) {
            SetForegroundWindow(settings_);
            SetTimer(settings_, TIMER_SETTINGS_PULSE, 600, nullptr);
        }
        InvalidateRect(settings_, nullptr, TRUE);
    } else {
        endSettingsTyping(false);
        endPassphraseTyping(true);
        if (settingsDrag_ >= 0) {
            settingsDrag_ = -1;
            windowSizeDragged_ = 0;   // (a size still being dragged is not taken)
            ReleaseCapture();
        }
        KillTimer(settings_, TIMER_SETTINGS_PULSE);
        ShowWindow(settings_, SW_HIDE);
    }
    if (btnSettings_) InvalidateRect(btnSettings_, nullptr, FALSE);   // the gear, amber while they are open
}

void MinerGUI::openSettingsForShot() {
    if (!settingsVisible_) toggleSettings();
    settingsPulse_ = true;   // the blink held on, so a picture shows it
}

void MinerGUI::settingsForShot(int set, int role, int vision) {
    if (set >= 0 && set < (int)Colours::Set::COUNT) {
        colours_.set = (Colours::Set)set;
        applyColours();
    }
    settingsRoleChosen(role);
    settingsVision_ = std::clamp(vision, 0, (int)Colours::Vision::COUNT - 1);
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

void MinerGUI::settingsColourForShot(int role, uint32_t rgb) {
    setColour(role, (Colours::Rgb)rgb);
    settingsRoleChosen(role);
}

void MinerGUI::hideSettingsForShot() {
    if (settingsVisible_) toggleSettings();
    colours_ = Colours::defaults();
    settingsVision_ = 0;
    applyColours();
}

void MinerGUI::settingsPageForShot(int page) {
    settingsPage_ = std::clamp(page, 0, (int)PAGE_COUNT - 1);
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

void MinerGUI::windowSizeDragForShot(int percent) {
    settingsDrag_ = percent > 0 ? SLIDE_WINDOW : -1;
    windowSizeDragged_ = percent > 0 ? std::clamp(percent, WindowSize::MIN, WindowSize::MAX) : 0;
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

void MinerGUI::setLauncherStart(bool on, bool available, const std::string& note) {
    launcherStartOn_ = on;
    launcherStartAvailable_ = available;
    launcherStartNote_ = note;
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
    if (news_ && newsVisible_) InvalidateRect(news_, nullptr, FALSE);   // (the tour's second page)
}

void MinerGUI::setGameTelemetry(std::vector<GameTelemetry::Channel> channels, bool looked, int wanted,
                                bool gameRunning, const std::string& note) {
    telemetryChannels_ = std::move(channels);
    telemetryKnown_ = looked;
    telemetryWanted_ = wanted;
    telemetryGameRunning_ = gameRunning;
    telemetryNote_ = note;
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
    if (news_ && newsVisible_) InvalidateRect(news_, nullptr, FALSE);   // (the tour's first page)
}

void MinerGUI::setGameTelemetryRefused(const std::string& channel, int port) {
    telemetryRefusedChannel_ = channel;
    telemetryRefusedPort_ = port;
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
    if (news_ && newsVisible_) InvalidateRect(news_, nullptr, FALSE);
}

void MinerGUI::paintSettingsTo(HDC hdc) {
    if (settings_) paintSettings(hdc);
}

// The overlay as it shows a rock, with made-up figures that bring every
// colour of it out: an ore looked for on its beat, a quality in each
// rarity's colour, the verdict. Drawn as drawCompactRock draws, at the
// overlay's text size; returns how tall that makes it.
float MinerGUI::drawOverlaySample(Gdiplus::Graphics& g, float width) {
    Gdiplus::Font massFont(&numeralFamily(), textFont(26), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font lineFont(&textFamily(), textFont(11), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font infoFont(&textFamily(), textFont(10), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font labelFont(&textFamily(), textFont(10), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font unitFont(&textFamily(), textFont(7.5f), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), fontPixelsAtZoom(scaleF(12), overlayDrawZoom()), Gdiplus::FontStyleRegular,
                             Gdiplus::UnitPixel);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT), textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    const auto widthOf = [&](const std::wstring& text, const Gdiplus::Font& font) {
        Gdiplus::RectF w;
        g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &w);
        return w.Width;
    };
    const float M = scaleF(10);
    const float rowW = width - 2 * M;

    // LIVE and FULL in the corner, as the overlay's own buttons draw
    // themselves (paintOwnerButton), and the live dot
    const Gdiplus::RectF full(width - scaleF(8) - scaleF(46), scaleF(8), scaleF(46), scaleF(24));
    const Gdiplus::RectF live(full.X - scaleF(4) - scaleF(58), scaleF(8), scaleF(58), scaleF(24));
    drawButton(g, full, tr(L"Full"), buttonFont, ButtonKind::Secondary, false, scaleF(R_CONTROL));
    fillRoundRect(g, live, scaleF(R_CONTROL), tint(COL_GREEN, 34));
    strokeRoundRect(g, live, scaleF(R_CONTROL), tint(COL_GREEN, 170));
    {
        Gdiplus::SolidBrush ink(COL_GREEN);
        g.DrawString(tr(L"Live on"), -1, &buttonFont, live, &centred, &ink);
        Gdiplus::SolidBrush dot(settingsPulse_ ? COL_WANTED : tint(COL_WANTED, 110));
        g.FillEllipse(&dot, scaleF(5), scaleF(5), scaleF(5), scaleF(5));
    }
    const float buttonsLeft = live.X - scaleF(10);

    // the mass, big, and the ore after it
    const std::wstring mass = L"22,593";
    g.DrawString(mass.c_str(), -1, &massFont, Gdiplus::PointF(M + scaleF(4), scaleF(4)), &accentBrush);
    float x = M + scaleF(4) + widthOf(mass, massFont);
    g.DrawString(tr(L"kg"), -1, &infoFont, Gdiplus::RectF(x, scaleF(4) + textF(11), (std::max)(0.0f, buttonsLeft - x), textF(16)),
                 &oneLine, &faintBrush);
    x += widthOf(tr(L"kg"), infoFont);
    g.DrawString(tr(L" \u00B7  QUANTAINIUM (RAW)"), -1, &infoFont,
                 Gdiplus::RectF(x, scaleF(4) + textF(11), (std::max)(0.0f, buttonsLeft - x), textF(16)), &oneLine, &dimBrush);

    float y = scaleF(4) + textF(36);
    const float step = textF(17);
    // the figures: a faint name, a bright value
    {
        float fx = M;
        const auto put = [&](const std::wstring& text, const Gdiplus::Font& font, Gdiplus::Brush& brush) {
            if (fx >= M + rowW) return;
            g.DrawString(text.c_str(), -1, &font, Gdiplus::RectF(fx, y, M + rowW - fx, step + scaleF(2)), &oneLine, &brush);
            fx += widthOf(text, font) + scaleF(1);
        };
        put(tr(L"RES"), labelFont, faintBrush);
        put(L"18 %", infoFont, textBrush);
        fx += scaleF(10);
        put(tr(L"INST"), labelFont, faintBrush);
        put(L"2.40", infoFont, textBrush);
        fx += scaleF(10);
        put(L"41.20", infoFont, textBrush);
        put(tr(L"SCU"), labelFont, faintBrush);
        y += step;
    }
    // the ores, one to a row: the name, then each part - its quality in its
    // rarity's colour, and what it comes to, bold and white
    struct Part { int quality; const wchar_t* scu; };
    struct Row { const wchar_t* ore; bool wanted; std::vector<Part> parts; };
    const Row rows[3] = {
        {L"QUANTAINIUM", true, {{912, L"1.20"}}},
        {L"LARANITE", false, {{845, L"0.88"}, {731, L"2.10"}}},
        {L"COPPER", false, {{652, L"3.32"}, {537, L"19.29"}}},
    };
    const float numberAsc = fontAscent(labelFont), unitAsc = fontAscent(unitFont);
    float nameW = 0;
    for (const Row& r : rows) nameW = (std::max)(nameW, widthOf(r.ore, labelFont));
    nameW += scaleF(8);
    for (const Row& r : rows) {
        g.DrawString(r.ore, -1, &labelFont, Gdiplus::RectF(M, y, nameW, step + scaleF(2)), &oneLine,
                     r.wanted ? &accentBrush : &faintBrush);
        float px = M + nameW;
        for (const Part& p : r.parts) {
            const std::wstring quality = std::to_wstring(p.quality);
            const float qualityW = widthOf(quality, infoFont), numberW = widthOf(p.scu, labelFont);
            const float figureW = numberW + widthOf(tr(L"SCU"), unitFont) - scaleF(2);
            const float wide = qualityW + scaleF(4) + figureW;
            if (px + wide > M + rowW) break;
            if (r.wanted) {
                // the beat behind a part looked for, as drawWantedBeat has it
                const Gdiplus::RectF behind(px - scaleF(2), y, wide + scaleF(4), textF(14));
                if (settingsPulse_) fillRoundRect(g, behind, scaleF(3), tint(COL_WANTED, 58));
                strokeRoundRect(g, behind, scaleF(3), settingsPulse_ ? COL_WANTED : tint(COL_WANTED, 170),
                                settingsPulse_ ? scaleF(1.4f) : 1.0f);
            }
            Gdiplus::SolidBrush tone(getRarityColor(qualityRarity(p.quality)));
            g.DrawString(quality.c_str(), -1, &infoFont, Gdiplus::RectF(px, y, qualityW + scaleF(2), step + scaleF(2)),
                         &oneLine, &tone);
            const float nx = px + qualityW + scaleF(4);
            g.DrawString(p.scu, -1, &labelFont, Gdiplus::RectF(nx, y, numberW + scaleF(2), step + scaleF(2)), &oneLine,
                         &textBrush);
            g.DrawString(tr(L"SCU"), -1, &unitFont,
                         Gdiplus::RectF(nx + numberW - scaleF(2), y + numberAsc - unitAsc, widthOf(tr(L"SCU"), unitFont) + scaleF(2),
                                        step + scaleF(2)),
                         &oneLine, &dimBrush);
            px += wide + scaleF(12);
        }
        y += step;
    }
    // the verdict
    Gdiplus::SolidBrush goodBrush(COL_GREEN);
    const auto line = [&](const wchar_t* text, const Gdiplus::Font& font, Gdiplus::Brush& brush) {
        g.DrawString(text, -1, &font, Gdiplus::RectF(M, y, rowW, step + scaleF(2)), &oneLine, &brush);
        y += step;
    };
    line(tr(L"CAPABLE SOLO  \u00B7  RIGHT Helix II"), lineFont, goodBrush);
    line(tr(L"57\u201365 % laser power will hold charge steady"), infoFont, textBrush);
    line(tr(L"Without Surge approximately 92 %  \u00B7  Also capable - LEFT at 98 %"), infoFont, faintBrush);
    // ...and the ship on the last line, the switch for the rows beside it
    y += scaleF(8);
    const Gdiplus::RectF rowsButton(width - M - scaleF(46), y - scaleF(4), scaleF(46), scaleF(22));
    drawButton(g, rowsButton, tr(L"Rows"), buttonFont, ButtonKind::Secondary, false, scaleF(R_CONTROL));
    {
        const float right = rowsButton.X - scaleF(4);
        float sx = M;
        g.DrawString(tr(L"SHIP"), -1, &labelFont, Gdiplus::RectF(sx, y, right - sx, textF(14)), &oneLine, &faintBrush);
        sx += widthOf(tr(L"SHIP"), labelFont) + scaleF(2);
        g.DrawString(tr(L"Argo MOLE"), -1, &infoFont, Gdiplus::RectF(sx, y, (std::max)(0.0f, right - sx), textF(14)), &oneLine,
                     &dimBrush);
        sx += widthOf(tr(L"Argo MOLE"), infoFont);
        g.DrawString(tr(L"\u00B7  Helix I, Hofstede-S2, Helix II"), -1, &infoFont,
                     Gdiplus::RectF(sx, y, (std::max)(0.0f, right - sx), textF(14)), &oneLine, &faintBrush);
    }
    y += (std::max)(textF(14), scaleF(18)) + scaleF(6);
    // its edge, a hairline of light as the overlay has
    Gdiplus::Pen rim(COL_GLASS_RIM, 1.0f);
    g.DrawRectangle(&rim, 0.5f, 0.5f, width - 1.0f, y - 1.0f);
    return y;
}

// The main window's pieces that carry the colours: three matches for a
// signature - the best, one looked for, an ordinary one - the rarities, a
// part's quality in each band, and the three kinds of verdict. As
// drawResults draws them.
void MinerGUI::drawMainSample(Gdiplus::Graphics& g, float x0, float y0, float width) {
    Gdiplus::Font headerFont(&textFamily(), fontPixels(scaleF(10)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font nameFont(&markFamily(), fontPixels(scaleF(14)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font infoFont(&textFamily(), fontPixels(scaleF(10)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font pctFont(&numeralFamily(), fontPixels(scaleF(15)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font badgeFont(&textFamily(), fontPixels(scaleF(8)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font wordFont(&textFamily(), fontPixels(scaleF(11)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font qualityFont(&numeralFamily(), fontPixels(scaleF(13)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font verdictFont(&textFamily(), fontPixels(scaleF(11)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    const auto widthOf = [&](const std::wstring& text, const Gdiplus::Font& font) {
        Gdiplus::RectF w;
        g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &w);
        return w.Width;
    };
    float y = y0;
    g.DrawString(tr(L"PROBABLE MATCHES"), -1, &headerFont, Gdiplus::PointF(x0, y + scaleF(2)), &faintBrush);
    y += scaleF(26);

    // A signature of 7,110: three of the rare ores come near it
    const float rowH = scaleF(44), radius = scaleF(R_CONTROL);
    struct Match { const char* ore; const wchar_t* label; const wchar_t* info; float pct; };
    const Match matches[3] = {
        {"Taranite", L"Taranite  \u00D72", tr(L"7,110  \u00B7  exact"), 46.0f},
        {"Beryl", L"Beryl  \u00D72", L"7,080  \u00B7  \u039430", 31.0f},
        {"Borase", L"Borase  \u00D72", L"7,140  \u00B7  \u039430", 23.0f},
    };
    const Gdiplus::Color rarity = getRarityColor(Rarity::Rare);
    for (int i = 0; i < 3; i++) {
        const Match& m = matches[i];
        const bool best = i == 0, wanted = i == 1;
        const Gdiplus::RectF row(x0, y, width, rowH);
        if (best) {
            // the answer's glow: rings of its green, each fainter
            for (int ring = 3; ring >= 1; ring--) {
                const float grow = scaleF(1.5f) * (float)ring;
                fillRoundRect(g, Gdiplus::RectF(row.X - grow, row.Y - grow, row.Width + 2 * grow, row.Height + 2 * grow),
                              radius + grow, tint(COL_GREEN, 10));
            }
        }
        fillRoundRect(g, row, radius, COL_CARD);
        const Gdiplus::Color chip = getMineralColor(m.ore);
        {
            // the probability, a wash from the left
            const Gdiplus::RectF wash(x0, y, (std::max)(width * m.pct / 100.0f, scaleF(12)), rowH);
            Gdiplus::LinearGradientBrush grad(Gdiplus::RectF(wash.X - 1, wash.Y, wash.Width + 3, wash.Height),
                                              best ? tint(COL_GREEN, 78) : tint(chip, 52),
                                              best ? tint(COL_GREEN, 14) : tint(chip, 8),
                                              Gdiplus::LinearGradientModeHorizontal);
            Gdiplus::GraphicsPath path;
            addRoundRect(path, wash, radius);
            g.FillPath(&grad, &path);
        }
        if (wanted && settingsPulse_) fillRoundRect(g, row, radius, tint(COL_WANTED, 58));
        if (wanted) {
            strokeRoundRect(g, row, radius, settingsPulse_ ? COL_WANTED : tint(COL_WANTED, 170),
                            settingsPulse_ ? scaleF(1.6f) : 1.0f);
        } else if (best) {
            strokeRoundRect(g, row, radius, tint(COL_GREEN, 200));
        }
        Gdiplus::SolidBrush chipBrush((wanted && settingsPulse_) ? COL_WANTED : chip);
        g.FillEllipse(&chipBrush, x0 + scaleF(12), y + rowH / 2 - scaleF(5), scaleF(10), scaleF(10));
        g.DrawString(m.label, -1, &nameFont, Gdiplus::PointF(x0 + scaleF(30), y + scaleF(5)), &textBrush);
        if (wanted) {
            const float markX = x0 + scaleF(30) + widthOf(m.label, nameFont) + scaleF(6);
            const Gdiplus::RectF mark(markX, y + scaleF(8), widthOf(tr(L"TARGET"), badgeFont) + scaleF(10), scaleF(13));
            fillRoundRect(g, mark, mark.Height / 2, COL_WANTED);
            Gdiplus::SolidBrush ink(inkOn(COL_WANTED));
            g.DrawString(tr(L"TARGET"), -1, &badgeFont, mark, &centred, &ink);
        }
        // the second line: the value, how near, and the rarity in its colour
        g.DrawString(m.info, -1, &infoFont, Gdiplus::PointF(x0 + scaleF(30), y + scaleF(24)), &dimBrush);
        {
            Gdiplus::SolidBrush rarityBrush(rarity);
            const std::wstring words = L"  \u00B7  " + shownW(rarityName(Rarity::Rare));
            g.DrawString(words.c_str(), -1, &infoFont,
                         Gdiplus::PointF(x0 + scaleF(30) + widthOf(m.info, infoFont) - scaleF(4), y + scaleF(24)),
                         &rarityBrush);
        }
        wchar_t pct[16];
        std::swprintf(pct, 16, L"%.1f %%", m.pct);
        Gdiplus::SolidBrush pctBrush(best ? COL_GREEN : COL_TEXT);
        g.DrawString(pct, -1, &pctFont, Gdiplus::RectF(x0, y + scaleF(11), width - scaleF(14), scaleF(20)), &rightAlign,
                     &pctBrush);
        if (best) {
            // the rarity riding on the best match's top edge
            std::wstring word = shownW(rarityName(Rarity::Rare));
            std::transform(word.begin(), word.end(), word.begin(), ::towupper);
            const float bw = widthOf(word, badgeFont) + scaleF(14);
            const Gdiplus::RectF badge(x0 + width - scaleF(14) - bw, y - scaleF(7), bw, scaleF(14));
            fillRoundRect(g, badge, scaleF(7), COL_BG);
            fillRoundRect(g, badge, scaleF(7), tint(rarity, 34));
            strokeRoundRect(g, badge, scaleF(7), tint(rarity, 190));
            Gdiplus::SolidBrush badgeBrush(rarity);
            g.DrawString(word.c_str(), -1, &badgeFont, badge, &centred, &badgeBrush);
        }
        y += rowH + scaleF(6);
    }

    // the rarities, and a part's quality in each band - the 1000 blinking,
    // as it does in the rock's view
    y += scaleF(4);
    {
        float x = x0;
        g.DrawString(tr(L"RARITY"), -1, &headerFont, Gdiplus::PointF(x, y + scaleF(2)), &faintBrush);
        x += scaleF(70);
        const Rarity order[5] = {Rarity::Legendary, Rarity::Epic, Rarity::Rare, Rarity::Uncommon, Rarity::Common};
        for (Rarity r : order) {
            const std::wstring word = shownW(rarityName(r));
            Gdiplus::SolidBrush brush(getRarityColor(r));
            g.DrawString(word.c_str(), -1, &wordFont, Gdiplus::PointF(x, y), &brush);
            x += widthOf(word, wordFont) + scaleF(12);
        }
        y += scaleF(22);
        x = x0;
        g.DrawString(tr(L"QUALITY"), -1, &headerFont, Gdiplus::PointF(x, y + scaleF(3)), &faintBrush);
        x += scaleF(70);
        for (int q : {1000, 912, 845, 731, 652, 537}) {
            Gdiplus::Color c = getRarityColor(qualityRarity(q));
            if (q >= QUALITY_BAND_EDGES[7] && !settingsPulse_) c = tint(c, 90);
            Gdiplus::SolidBrush brush(c);
            const std::wstring figure = std::to_wstring(q);
            g.DrawString(figure.c_str(), -1, &qualityFont, Gdiplus::PointF(x, y), &brush);
            x += widthOf(figure, qualityFont) + scaleF(14);
        }
        y += scaleF(26);
    }

    // the verdicts, one of each kind
    g.DrawString(tr(L"BREAK ANALYSIS"), -1, &headerFont, Gdiplus::PointF(x0, y), &faintBrush);
    y += scaleF(17);
    const struct { const wchar_t* words; Gdiplus::Color colour; } verdicts[3] = {
        {tr(L"CAPABLE SOLO"), COL_GREEN},
        {tr(L"2 LASERS REQUIRED"), COL_YELLOW},
        {tr(L"LASER CANNOT BREAK DEPOSIT"), COL_RED},
    };
    for (const auto& v : verdicts) {
        Gdiplus::SolidBrush brush(v.colour);
        g.DrawString(v.words, -1, &verdictFont, Gdiplus::PointF(x0, y), &brush);
        y += scaleF(17);
    }
}

// The preview: a piece of game with the overlay over it at its opacity,
// text size and size, and the main window's pieces under that - all of it
// seen as someone with the colour blindness picked above it sees it
void MinerGUI::drawSettingsPreview(Gdiplus::Graphics& g, const Gdiplus::RectF& box) {
    const int w = (int)std::lround(box.Width), h = (int)std::lround(box.Height);
    if (w <= 0 || h <= 0) return;
    // What it is made from: the colours, how it is seen, the overlay's
    // three, the beat, and its size. The same, and the one made last stands.
    std::string key;
    {
        const Colours::Scheme scheme = Colours::active(colours_);
        for (int r = 0; r < Colours::ROLE_COUNT; r++) key += Colours::hex(scheme[r]);
        char tail[96];
        std::snprintf(tail, sizeof(tail), "|%d|%d|%.3f|%.3f|%d|%dx%d|%d", settingsVision_, overlayOpacity_,
                      overlayText_, overlayZoom_, settingsPulse_ ? 1 : 0, w, h, scale(1000));
        key += tail;
    }
    if (settingsPreview_ && key == settingsPreviewKey_) {
        const Gdiplus::InterpolationMode was = g.GetInterpolationMode();
        g.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
        g.DrawImage(settingsPreview_.get(), Gdiplus::RectF(box.X, box.Y, (float)w, (float)h));
        g.SetInterpolationMode(was);
        return;
    }
    settingsPreview_ = std::make_unique<Gdiplus::Bitmap>(w, h, PixelFormat32bppPARGB);
    settingsPreviewKey_ = key;
    Gdiplus::Bitmap& picture = *settingsPreview_;
    {
        Gdiplus::Graphics p(&picture);
        prepareGraphics(p);
        Gdiplus::SolidBrush bg(COL_BG);
        p.FillRectangle(&bg, 0.0f, 0.0f, (float)w, (float)h);

        // the game: a sky going down into a sunlit ground, light enough that
        // what shows through the overlay is seen
        const float sceneH = scaleF(250);
        const Gdiplus::RectF scene(0.0f, 0.0f, (float)w, sceneH);
        const float horizon = sceneH * 0.46f;
        {
            Gdiplus::LinearGradientBrush sky(Gdiplus::RectF(0.0f, -1.0f, (float)w, horizon + 3.0f), Gdiplus::Color(10, 16, 30),
                                             Gdiplus::Color(70, 88, 120), Gdiplus::LinearGradientModeVertical);
            p.FillRectangle(&sky, 0.0f, 0.0f, (float)w, horizon + 1.0f);
            Gdiplus::LinearGradientBrush ground(Gdiplus::RectF(0.0f, horizon - 1.0f, (float)w, sceneH - horizon + 2.0f),
                                                Gdiplus::Color(214, 160, 104), Gdiplus::Color(86, 58, 40),
                                                Gdiplus::LinearGradientModeVertical);
            p.FillRectangle(&ground, 0.0f, horizon, (float)w, sceneH - horizon);
            // a sun low over the horizon, and the glare round it
            for (int k = 6; k >= 1; k--) {
                Gdiplus::SolidBrush glare(Gdiplus::Color((BYTE)(18 + 10 * (6 - k)), 255, 236, 200));
                const float r = scaleF(10.0f + 9.0f * k);
                p.FillEllipse(&glare, (float)w * 0.82f - r, horizon - scaleF(8) - r, 2 * r, 2 * r);
            }
        }

        // The overlay at its true size - grown or shrunk as its grip does,
        // its text as big as it is set - drawn into a picture of its own and
        // laid over the game at its opacity, as Windows lays it. Too big for
        // the piece of game, it runs off its edge, as it would off a screen.
        {
            const float zoom = overlayZoom_;
            const float ow = scaleF(OVERLAY_WIDTH), shownW = ow * zoom;
            const float pad = scaleF(14);
            const float ox = (shownW + 2 * pad <= (float)w) ? std::round(((float)w - shownW) / 2) : pad;
            const int bw = (int)std::ceil((std::min)(shownW, (float)w - ox));
            const int bh = (int)std::ceil(sceneH - pad);
            Gdiplus::Bitmap overlay(bw, bh, PixelFormat32bppPARGB);
            float used = 0;
            {
                Gdiplus::Graphics o(&overlay);
                prepareGraphics(o);
                Gdiplus::SolidBrush obg(COL_BG);
                o.FillRectangle(&obg, 0.0f, 0.0f, (float)bw, (float)bh);
                o.ScaleTransform(zoom, zoom);
                used = drawOverlaySample(o, ow) * zoom;
            }
            const int usedH = std::clamp((int)std::ceil(used), 1, bh);
            Gdiplus::Rect all(0, 0, bw, usedH);
            Gdiplus::BitmapData data;
            if (overlay.LockBits(&all, Gdiplus::ImageLockModeRead | Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB,
                                 &data) == Gdiplus::Ok) {
                // premultiplied: all four channels go down together
                const int keep = overlayAlpha();
                for (int yy = 0; yy < usedH; yy++) {
                    uint8_t* px = static_cast<uint8_t*>(data.Scan0) + (ptrdiff_t)yy * data.Stride;
                    for (int xx = 0; xx < bw * 4; xx++) px[xx] = (uint8_t)((px[xx] * keep + 127) / 255);
                }
                overlay.UnlockBits(&data);
            }
            const Gdiplus::InterpolationMode was = p.GetInterpolationMode();
            p.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
            p.DrawImage(&overlay, Gdiplus::RectF(ox, pad, (float)bw, (float)usedH), 0.0f, 0.0f, (float)bw, (float)usedH,
                        Gdiplus::UnitPixel);
            p.SetInterpolationMode(was);
        }
        cornersOff(p, scene, scaleF(R_CARD), COL_BG);

        // ...and under it, the main window's pieces
        drawMainSample(p, scaleF(8), sceneH + scaleF(14), (float)w - scaleF(16));
    }
    // ...seen as someone with the colour blindness picked sees it
    if (settingsVision_ > 0 && settingsVision_ < (int)Colours::Vision::COUNT) {
        Gdiplus::Rect all(0, 0, w, h);
        Gdiplus::BitmapData data;
        if (picture.LockBits(&all, Gdiplus::ImageLockModeRead | Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB,
                             &data) == Gdiplus::Ok) {
            for (int yy = 0; yy < h; yy++) {
                Colours::seenWith(static_cast<uint8_t*>(data.Scan0) + (ptrdiff_t)yy * data.Stride, (size_t)w,
                                  (Colours::Vision)settingsVision_);
            }
            picture.UnlockBits(&data);
        }
    }
    const Gdiplus::InterpolationMode was = g.GetInterpolationMode();
    g.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
    g.DrawImage(&picture, Gdiplus::RectF(box.X, box.Y, (float)w, (float)h));
    g.SetInterpolationMode(was);
}

MinerGUI::UrlOpener& MinerGUI::urlOpener() {
    static UrlOpener open = [](HWND owner, const wchar_t* url) {
        ShellExecuteW(owner, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
    };
    return open;
}

MinerGUI::LanguageCard MinerGUI::languageCard(float left, float top, float width, float unit,
                                              const std::vector<float>& chipWidths, int lines, float linkWidth) {
    LanguageCard laid;
    // the chips go on in a new line where the card is full
    float cx = left + K::PANEL_PAD * unit, cy = top + (K::HEAD_H + 9.0f) * unit;
    for (const float w : chipWidths) {
        if (cx + w > left + width - K::PANEL_PAD * unit && cx > left + K::PANEL_PAD * unit) {
            cx = left + K::PANEL_PAD * unit;
            cy += (K::CONTROL_H + 6.0f) * unit;
        }
        laid.chips.push_back(Gdiplus::RectF(cx, cy, w, K::CONTROL_H * unit));
        cx += w + 6 * unit;
    }
    laid.linesTop = cy + (K::CONTROL_H + 8.0f) * unit;
    // the line to translate Bedrock under the faint ones, 20 apart; its
    // words 16 high, the room to click 4 either side and 3 above
    const float linkTop = laid.linesTop + 20 * unit * (float)lines;
    laid.translate = Gdiplus::RectF(left + 12 * unit, linkTop - 3 * unit, linkWidth + 8 * unit, 22 * unit);
    laid.height = linkTop + 26 * unit - top;
    return laid;
}

std::vector<MinerGUI::SettingsHit> MinerGUI::LanguageCard::hits() const {
    std::vector<SettingsHit> out;
    for (size_t i = 0; i < chips.size(); i++) out.push_back({chips[i], 21, (int)i - 1});
    out.push_back({translate, 22, 0});
    return out;
}

bool MinerGUI::openFromSettings(HWND owner, const SettingsHit& hit) {
    if (hit.kind != 22) return false;
    urlOpener()(owner, TRANSLATE_URL);
    return true;
}

// Settings > Overlay's box for the label under the game's signal marker
// (Windows; Linux for a game read through X11, or through the portal with
// its monitor or its full-screen window shared): drafts, the owner sees them
// before a release
const wchar_t* const MinerGUI::MARKER_LABEL_TICK = L"Ore under the signal marker";
const wchar_t* const MinerGUI::MARKER_LABEL_LINE = L"In the game while scanning. Target ores blink red for 10 s";
#ifndef _WIN32
// ...the line while the game is read through the screen-cast portal without
// a place on the root for its picture - a window shared that no screen has
// the size of, or several and none the primary (a DRAFT)
const wchar_t* const MinerGUI::MARKER_LABEL_LINE_PORTAL =
    L"Needs the game full screen on the main screen, or its screen shared";
#endif

void MinerGUI::markerLabelClicked(const SettingsHit& hit, bool ticked, const MarkerLabelCallback& tell) {
    if (hit.kind == HIT_MARKER_LABEL && tell) tell(!ticked);
}

void MinerGUI::gameTextBoxClicked(GameTextBox box, bool& contractsOn, bool& namesOn,
                                  const GameTextsCallback& contracts, const GameTextsCallback& names) {
    bool& on = box == GameTextBox::Contracts ? contractsOn : namesOn;
    on = !on;
    const GameTextsCallback& tell = box == GameTextBox::Contracts ? contracts : names;
    if (tell) tell(on);
}

float MinerGUI::settingsPanelHeight(float unit, float body) {
    return (K::HEAD_H + 1.0f + body + PANEL_FOOT) * unit;
}

// An info mark already drawn: a place under the pointer that shows its words (drawSettingsHint), before the row's
// hit so a click on it changes nothing
void MinerGUI::settingsInfo(const Gdiplus::RectF& mark, const std::wstring& words) {
    Gdiplus::RectF place = mark;
    place.Inflate(scaleF(4), scaleF(4));
    settingsHits_.push_back({place, HIT_INFO, 0});
    if (isHot(hoverSettings_, place)) {
        settingsHint_ = words;
        settingsHintMark_ = place;
    }
}

// One setting's line across a panel: its words, the info mark where there is something behind it, and its switch
// at the right (none without `on`). The whole line takes the click, unless it cannot be changed.
void MinerGUI::drawSettingRow(Gdiplus::Graphics& g, const Gdiplus::RectF& row, const wchar_t* words,
                              std::optional<bool> on, int kind, const std::wstring& hint, bool enabled) {
    const float px = scaleF(1.0f), mid = row.Y + row.Height / 2;
    const float left = row.X + K::PANEL_PAD * px;
    const float room = row.Width - 2 * K::PANEL_PAD * px - scaleF(on ? 64.0f : 0.0f) - scaleF(hint.empty() ? 0.0f : 20.0f);
    const std::wstring shown = K::cut(g, px, words, K::Style::Strong, room);
    const float end = K::text(g, px, left, mid + scaleF(4.5f), shown, K::Style::Strong,
                              enabled ? COL_TEXT : COL_TEXT_FAINT);
    if (!hint.empty()) {
        const Gdiplus::PointF at(end + scaleF(14), mid);
        const bool hot = isHot(hoverSettings_, Gdiplus::RectF(at.X - scaleF(10), at.Y - scaleF(10), scaleF(20), scaleF(20)));
        settingsInfo(K::infoMark(g, px, at.X, at.Y, hot ? COL_ACCENT : COL_TEXT_FAINT), hint);
    }
    if (!on) return;
    K::toggle(g, px, row.GetRight() - K::PANEL_PAD * px, mid, *on, {.off = !enabled, .hover = isHot(hoverSettings_, row)});
    if (enabled) settingsHits_.push_back({row, kind, 0});
}

// The words behind the info mark under the pointer, on a card below it (above where there is no room), over all else
void MinerGUI::drawSettingsHint(Gdiplus::Graphics& g, float pageW, float pageH) {
    if (settingsHint_.empty()) return;
    const float px = scaleF(1.0f), pad = scaleF(12);
    const Gdiplus::Font font = K::font(K::Style::Small, px);
    std::vector<std::wstring> lines;
    for (size_t from = 0; from <= settingsHint_.size();) {
        const size_t to = (std::min)(settingsHint_.find(L'\n', from), settingsHint_.size());
        const Fitted fit = fitLines(g, settingsHint_.substr(from, to - from), font, scaleF(HINT_WIDE) - 2 * pad);
        for (const std::wstring& line : fittedRows(fit)) lines.push_back(line);
        from = to + 1;
    }
    float wide = 0;
    for (const std::wstring& line : lines) wide = (std::max)(wide, K::textWidth(g, px, line, K::Style::Small));
    const float w = wide + 2 * pad, h = scaleF(HINT_LINE) * (float)lines.size() + scaleF(14);
    const float x = std::clamp(settingsHintMark_.X - pad, pad, (std::max)(pad, pageW - w - pad));
    float y = settingsHintMark_.GetBottom() + scaleF(4);
    if (y + h > pageH - scaleF(4)) y = settingsHintMark_.Y - scaleF(4) - h;
    K::panel(g, px, x, y, w, h, COL_CARD_HI, K::boxInk());
    for (size_t i = 0; i < lines.size(); i++) {
        K::text(g, px, x + pad, y + scaleF(18) + scaleF(HINT_LINE) * (float)i, lines[i], K::Style::Small);
    }
}

// Settings > General's HELP panel, `card` its place: Bedrock explained, and Open at its right (HIT_EXPLAINED)
void MinerGUI::explainedRow(Gdiplus::Graphics& g, const Gdiplus::RectF& card) {
    const float px = scaleF(1.0f);
    settingsPanel(g, px, card, K::Icon::Help, tr(L"HELP"));
    const wchar_t* open = tr(L"Open");
    const HelpCard laid = helpCard(card, px, K::buttonWidth(g, px, open));
    drawSettingRow(g, laid.row, tr(L"Bedrock explained"), std::nullopt, 0,
                   tr(L"The overlay, its icons and the game\u2019s language file"));
    const Gdiplus::RectF button = K::button(g, px, laid.open.GetRight(), laid.open.Y + laid.open.Height / 2, open,
                                            {.w = laid.open.Width, .hover = hoverSettings_});
    settingsHits_.push_back({button, HIT_EXPLAINED, 0});
}

MinerGUI::HelpCard MinerGUI::helpCard(const Gdiplus::RectF& card, float unit, float openW) {
    HelpCard laid;
    laid.row = Gdiplus::RectF(card.X, card.Y + (K::HEAD_H + 1.0f) * unit, card.Width, SETTING_ROW * unit);
    laid.open = Gdiplus::RectF(laid.row.GetRight() - K::PANEL_PAD * unit - openW,
                               laid.row.Y + (SETTING_ROW - K::CONTROL_H) / 2 * unit, openW, K::CONTROL_H * unit);
    return laid;
}

// START: Bedrock opened with the RSI Launcher, and why Windows did not take it
float MinerGUI::drawStartPanel(Gdiplus::Graphics& g, float x, float y) {
    const float px = scaleF(1.0f), w = scaleF(SETTINGS_COLUMN);
    const float note = launcherStartNote_.empty() ? 0.0f : NOTE_LINE;
    const Gdiplus::RectF card(x, y, w, settingsPanelHeight(px, SETTING_ROW + note));
    const K::Head head = settingsPanel(g, px, card, K::Icon::Power, tr(L"START"));
    drawSettingRow(g, Gdiplus::RectF(x, head.content, w, scaleF(SETTING_ROW)), tr(L"Start Bedrock with the RSI Launcher"),
                   launcherStartOn_, 11,
                   tr(L"From Windows start, Bedrock waits without a window and opens with the launcher"));
    if (!launcherStartNote_.empty()) {
        K::text(g, px, x + scaleF(16), head.content + scaleF(SETTING_ROW + 12),
                K::cut(g, px, shownW(launcherStartNote_), K::Style::Small, w - scaleF(32)), K::Style::Small, COL_RED);
    }
    return card.GetBottom();
}

// SHARING: the two switches, those this build has a service for
float MinerGUI::drawSharingPanel(Gdiplus::Graphics& g, float x, float y) {
    const float px = scaleF(1.0f), w = scaleF(SETTINGS_COLUMN), row = scaleF(SETTING_ROW);
    const int rows = (rockShareAvailable_ ? 1 : 0) + (refineryShareAvailable_ ? 1 : 0);
    const Gdiplus::RectF card(x, y, w, settingsPanelHeight(px, rows * SETTING_ROW));
    float top = settingsPanel(g, px, card, K::Icon::Share, tr(L"SHARING")).content;
    if (rockShareAvailable_) {
        drawSettingRow(g, Gdiplus::RectF(x, top, w, row), tr(L"Share rock scans"), rockShareOn_, 9);
        top += row;
        if (refineryShareAvailable_) K::rowRule(g, px, x, top, w);
    }
    if (refineryShareAvailable_) {
        drawSettingRow(g, Gdiplus::RectF(x, top, w, row), tr(L"Share refinery workloads"), refineryShareOn_, 12);
    }
    return card.GetBottom();
}

// LANGUAGE: the languages there are files for and the server's, English first, each in its own words; the chips go
// on in a new line where the panel is full
float MinerGUI::drawLanguagePanel(Gdiplus::Graphics& g, float x, float y) {
    const float px = scaleF(1.0f), w = scaleF(SETTINGS_COLUMN);
    std::vector<std::string> codes{std::string()};
    codes.insert(codes.end(), languagesOffered_.begin(), languagesOffered_.end());
    std::vector<float> chipWidths;
    for (const std::string& code : codes) chipWidths.push_back(K::buttonWidth(g, px, languageChipName(code)));
    const bool later = languageChosen_ != languageAtStart_;
    // a line for each language whose file names its translator
    std::vector<std::wstring> lines;
    for (size_t i = 0; i < languagesOffered_.size(); i++) {
        if (!languagesBy_[i].empty()) {
            lines.push_back(fill(tr(L"{0} \u2013 translation by {1}"),
                                 {Lang::nameOf(languagesOffered_[i]), languagesBy_[i]}));
        }
    }
    // the file of the language in use (a new choice has its own line), and what did not come from the server
    if (later) lines.push_back(tr(L"Takes effect the next time Bedrock starts"));
    else if (!languageAtStart_.empty() && !languageFileLine_.empty()) lines.push_back(languageFileLine_);
    if (!languageFailedLine_.empty()) lines.push_back(languageFailedLine_);
    // ...and last the way to a language Bedrock does not have yet
    const std::wstring translate = tr(L"Translate Bedrock into your language");
    const float translateW = (std::min)(K::textWidth(g, px, translate, K::Style::Small), w - scaleF(32));
    const LanguageCard laid = languageCard(x, y, w, px, chipWidths, (int)lines.size(), translateW);
    settingsPanel(g, px, Gdiplus::RectF(x, y, w, laid.height), K::Icon::Chat, tr(L"LANGUAGE"));
    for (size_t i = 0; i < codes.size(); i++) {
        const Gdiplus::RectF& chip = laid.chips[i];
        K::button(g, px, chip.GetRight(), chip.Y + chip.Height / 2, languageChipName(codes[i]),
                  {.w = chip.Width, .on = codes[i] == languageChosen_, .hover = hoverSettings_});
    }
    for (const SettingsHit& hit : laid.hits()) settingsHits_.push_back(hit);
    float base = laid.linesTop + scaleF(11);
    for (const std::wstring& line : lines) {
        K::text(g, px, x + scaleF(16), base, K::cut(g, px, line, K::Style::Small, w - scaleF(32)), K::Style::Small,
                COL_TEXT_FAINT);
        base += scaleF(NOTE_LINE);
    }
    // faint like the lines above, underlined as a link is; lit under the pointer
    const Gdiplus::RectF& link = laid.translate;
    const bool hot = isHot(hoverSettings_, link);
    if (hot) fillRoundRect(g, link, scaleF(R_CONTROL), COL_HOVER);
    const float tx = link.X + scaleF(4), ly = link.Y + scaleF(3);
    K::text(g, px, tx, ly + scaleF(11), K::cut(g, px, translate, K::Style::Small, w - scaleF(32)), K::Style::Small,
            hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
    Gdiplus::SolidBrush rule(tint(hot ? COL_TEXT_DIM : COL_TEXT_FAINT, 120));
    g.FillRectangle(&rule, tx, ly + scaleF(14), translateW, scaleF(1));
    return y + laid.height;
}

// What takes a slider's click and wheel: its track and a little round it, so the knob at either end is easy to catch
// (the click takes the 8 px off again)
void MinerGUI::settingsSliderHit(const Gdiplus::RectF& track, float mid, int which) {
    settingsHits_.push_back({Gdiplus::RectF(track.X - scaleF(8), mid - scaleF(12), track.Width + scaleF(16), scaleF(24)),
                             4, which});
}

// WINDOW SIZE: what Ctrl + and Ctrl - set; a size the slider is dragged to is taken when it is let go - the
// Settings are one of the windows it sizes, and would move under the pointer
float MinerGUI::drawWindowSizePanel(Gdiplus::Graphics& g, float x, float y) {
    const float px = scaleF(1.0f), w = scaleF(SETTINGS_COLUMN);
    const Gdiplus::RectF card(x, y, w, settingsPanelHeight(px, SETTING_ROW));
    const K::Head head = settingsPanel(g, px, card, K::Icon::Resize, tr(L"WINDOW SIZE"),
                                       {.info = true, .hover = hoverSettings_});
    settingsInfo(head.info, tr(L"Ctrl + and Ctrl - in the main window"));
    const float mid = head.content + scaleF(SETTING_ROW) / 2;
    const int shown = windowSizeDragged_ > 0 ? windowSizeDragged_ : uiScale_;
    K::keyValue(g, px, x + scaleF(16), mid + scaleF(8.5f), std::to_wstring(shown), L"%");
    // Default at the right, its room kept while it is not shown, so the track stays where it is
    const wchar_t* words = tr(L"Default");
    const float right = x + w - scaleF(16), from = x + scaleF(16 + 84);
    const float to = right - K::buttonWidth(g, px, words) - scaleF(20);
    const K::SliderPlaces places = K::slider(g, px, from, mid, to - from, WindowSize::onSlider(shown),
                                             {.held = settingsDrag_ == SLIDE_WINDOW, .hover = hoverSettings_});
    settingsSliderHit(places.track, mid, SLIDE_WINDOW);
    if (shown != defaultUiScale()) {
        settingsHits_.push_back({K::button(g, px, right, mid, words, {.hover = hoverSettings_}), 13, 0});
    }
    return card.GetBottom();
}

// SCAN: a sound when a match is a target ore, and the sound itself - the ping, or a file of one's own
float MinerGUI::drawScanPanel(Gdiplus::Graphics& g, float x, float y) {
    const float px = scaleF(1.0f), w = scaleF(SETTINGS_COLUMN);
    const bool second = !targetSoundName_.empty() || targetSoundFault_ != 0;
    const Gdiplus::RectF card(x, y, w, settingsPanelHeight(px, SETTING_ROW + (second ? SECOND_LINE : 0.0f)));
    const K::Head head = settingsPanel(g, px, card, K::Icon::Target, tr(L"SCAN"));
    const Gdiplus::RectF row(x, head.content, w, scaleF(SETTING_ROW));
    drawTargetSoundRow(g, row, row.GetRight() - scaleF(16 + 34 + 16));   // before the row: its buttons first
    drawSettingRow(g, row, tr(L"Play a sound for target ores"), targetPingOn_, 18);
    return card.GetBottom();
}

// General's two columns; gives back how far down they reach
float MinerGUI::drawGeneralPage(Gdiplus::Graphics& g, float x, float top) {
    const float px = scaleF(1.0f), gap = scaleF(PANEL_GAP);
    float left = top;
    if (launcherStartAvailable_) left = drawStartPanel(g, x, left) + gap;
    if (rockShareAvailable_ || refineryShareAvailable_) left = drawSharingPanel(g, x, left) + gap;
    if (!languagesOffered_.empty()) left = drawLanguagePanel(g, x, left) + gap;
    const float x2 = x + scaleF(SETTINGS_COLUMN) + gap;
    float right = drawWindowSizePanel(g, x2, top) + gap;
    right = drawScanPanel(g, x2, right) + gap;
    const Gdiplus::RectF help(x2, right, scaleF(SETTINGS_COLUMN), settingsPanelHeight(px, SETTING_ROW));
    explainedRow(g, help);
    return (std::max)(left - gap, help.GetBottom());
}

bool MinerGUI::clickExplainedOpenForShot() {
    for (const SettingsHit& hit : settingsHits_) {
        if (hit.kind != HIT_EXPLAINED || !settings_) continue;
        const int x = (int)std::lround(hit.rect.X + hit.rect.Width / 2);
        const int y = (int)std::lround(hit.rect.Y + hit.rect.Height / 2);
        SendMessageW(settings_, WM_LBUTTONDOWN, 0, MAKELPARAM(x, y));
        SendMessageW(settings_, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
        return true;
    }
    return false;
}

// As paintSettings lays the OVERLAY card out: 440 wide, a box row 12 in from
// each side, and in the row tickRow's box 12 in and 13 wide, the words 10
// after it and 10 short of the row's end
float MinerGUI::overlayTickWordsRoom(float unit) {
    return unit * (440 - 2 * 12) - unit * (12 + 13 + 10) - unit * 10;
}

void MinerGUI::paintSettings(HDC hdc) {
    const PageView paged = pageView(settings_);
    const int cw = paged.width, ch = paged.pageH;
    if (cw <= 0 || ch <= 0) return;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        Gdiplus::SolidBrush bgBrush(COL_BG);
        g.FillRectangle(&bgBrush, 0.0f, 0.0f, (float)cw, (float)ch);
        settingsHits_.clear();
        settingsHint_.clear();
        float reaches = 0;   // how far down the page's panels go (leastPageHeight)

        Gdiplus::Font markFont(&markFamily(), fontPixels(scaleF(21)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font subFont(&textFamily(), fontPixels(scaleF(9)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font smallFont(&textFamily(), fontPixels(scaleF(10)), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font chipFont(&markFamily(), fontPixels(scaleF(12)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font visionFont(&markFamily(), fontPixels(scaleF(11)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font rowFont(&textFamily(), fontPixels(scaleF(12)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font hexFont(&numeralFamily(), fontPixels(scaleF(11)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font nameFont(&markFamily(), fontPixels(scaleF(14)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font noteFont(&textFamily(), fontPixels(scaleF(10)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font labelFont(&textFamily(), fontPixels(scaleF(11)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font valueFont(&numeralFamily(), fontPixels(scaleF(12)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT),
            accentBrush(COL_ACCENT);
        Gdiplus::StringFormat rightAlign;
        rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
        Gdiplus::StringFormat centred;
        centred.SetAlignment(Gdiplus::StringAlignmentCenter);
        centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        const auto widthOf = [&](const std::wstring& text, const Gdiplus::Font& font) {
            Gdiplus::RectF w;
            g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &w);
            return w.Width;
        };
        const Colours::Scheme scheme = Colours::active(colours_);
        const float M = (float)scale(MARGIN);

        // the heading, as the Ore Finder has one
        g.FillRectangle(&accentBrush, M, (float)scale(18), scaleF(8), scaleF(8));
        g.DrawString(tr(L"Settings"), -1, &markFont, Gdiplus::PointF(M + scaleF(14), (float)scale(8)), &textBrush);
        g.DrawString(tr(L"Changes apply immediately"), -1, &subFont, Gdiplus::PointF(M + scaleF(15), (float)scale(36)),
                     &dimBrush);
        Gdiplus::StringFormat leftMid;
        leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

        // ---- the pages, down the left: one at a time beside them ----
        static const wchar_t* const PAGE_NAMES[PAGE_COUNT] = {TR_NOOP(L"General"), TR_NOOP(L"Colours"), TR_NOOP(L"Overlay"), TR_NOOP(L"Phone or tablet"),
                                                              TR_NOOP(L"Star Citizen")};
        const float navW = scaleF(166);
        {
            Gdiplus::Font navFont(&markFamily(), fontPixels(scaleF(13)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            for (int p = 0; p < PAGE_COUNT; p++) {
                const Gdiplus::RectF item(M, scaleF(62) + p * scaleF(38), navW, scaleF(34));
                const bool chosen = p == settingsPage_, hot = !chosen && isHot(hoverSettings_, item);
                if (chosen) fillRoundRect(g, item, scaleF(R_CONTROL), COL_CARD_HI);
                else if (hot) fillRoundRect(g, item, scaleF(R_CONTROL), COL_HOVER);
                Gdiplus::SolidBrush ink(chosen ? COL_ACCENT : hot ? COL_TEXT : COL_TEXT_DIM);
                g.DrawString(tr(PAGE_NAMES[p]), -1, &navFont,
                             Gdiplus::RectF(item.X + scaleF(14), item.Y, item.Width - scaleF(14), item.Height), &leftMid,
                             &ink);
                settingsHits_.push_back({item, 10, p});
            }
        }
        g.DrawString(tr(L"Esc to close"), -1, &subFont, Gdiplus::PointF(M + scaleF(14), (float)ch - scaleF(22)), &faintBrush);

        // the page: a card on the left, and on the Colours and Overlay pages
        // the preview beside it
        const float leftX = M + navW + scaleF(30), leftW = scaleF(440);
        const float rightX = leftX + leftW + scaleF(20), rightW = (float)cw - M - rightX;
        const float top = scaleF(60);
        const auto card = [&](const Gdiplus::RectF& r) {
            fillRoundRect(g, r, scaleF(R_CARD), COL_CARD);
            cardLight(g, r, scaleF(R_CARD), scaleF(44));
            cardEdge(g, r, scaleF(R_CARD));
        };
        const float ix = leftX + scaleF(16), iw = leftW - scaleF(32);

        // A slider: its name, the track - a strip of what it would make, in
        // slices - the knob, and the figure. `paint` gives the colour along
        // the track; without it the track is plain and filled to the knob.
        // sliderIn lays one into any width (WINDOW SIZE's, without a name);
        // slider into the left cards' at the name column of the overlay's.
        const auto sliderIn = [&](float x0, float w0, float labelW, int which, const wchar_t* label, float sy, double at,
                                  const std::wstring& value, const std::function<Gdiplus::Color(double)>& paint,
                                  const Gdiplus::Color& knob) {
            const float valueW = scaleF(52);
            if (label && *label) g.DrawString(label, -1, &labelFont, Gdiplus::PointF(x0, sy + scaleF(3)), &dimBrush);
            const Gdiplus::RectF track(x0 + labelW, sy + scaleF(7), w0 - labelW - valueW, scaleF(8));
            const float r = track.Height / 2;
            const float knobX = track.X + (float)std::clamp(at, 0.0, 1.0) * track.Width;
            // a pill drawn slice by slice, each as tall as the pill is there
            for (float sx = 0; sx < track.Width; sx += 1.0f) {
                const float edge = (std::min)(sx + 0.5f, track.Width - sx - 0.5f);
                const float half = edge >= r ? r : std::sqrt((std::max)(0.0f, r * r - (r - edge) * (r - edge)));
                Gdiplus::Color c;
                if (paint) c = paint((sx + 0.5) / track.Width);
                else c = (track.X + sx <= knobX) ? tint(COL_ACCENT, 210) : COL_CARD_HI;
                Gdiplus::SolidBrush slice(c);
                g.FillRectangle(&slice, track.X + sx, track.Y + r - half, 1.0f, 2 * half);
            }
            strokeRoundRect(g, track, r, tint(COL_TEXT, 26));
            const Gdiplus::RectF grab(track.X - scaleF(8), sy, track.Width + scaleF(16), scaleF(24));
            const bool hot = settingsDrag_ == which || isHot(hoverSettings_, grab);
            const float kr = scaleF(hot ? 8.0f : 7.0f);
            Gdiplus::SolidBrush shade(COL_BG);
            g.FillEllipse(&shade, knobX - kr - scaleF(1.5f), track.Y + r - kr - scaleF(1.5f), 2 * kr + scaleF(3),
                          2 * kr + scaleF(3));
            Gdiplus::SolidBrush fill(knob);
            g.FillEllipse(&fill, knobX - kr, track.Y + r - kr, 2 * kr, 2 * kr);
            Gdiplus::Pen ring(COL_TEXT, scaleF(1.6f));
            g.DrawEllipse(&ring, knobX - kr, track.Y + r - kr, 2 * kr, 2 * kr);
            g.DrawString(value.c_str(), -1, &valueFont, Gdiplus::RectF(x0, sy + scaleF(2), w0, scaleF(18)), &rightAlign,
                         &textBrush);
            // what takes the click: the track and a little round it, so the
            // knob at either end is easy to catch
            settingsHits_.push_back({grab, 4, which});
        };
        const auto slider = [&](int which, const wchar_t* label, float sy, double at, const std::wstring& value,
                                const std::function<Gdiplus::Color(double)>& paint, const Gdiplus::Color& knob) {
            sliderIn(ix, iw, scaleF(80), which, label, sy, at, value, paint, knob);
        };

        // A box to tick in a row of its own: its words, and under them a line
        // that says more where there is one. Faint where it cannot be ticked.
        Gdiplus::Font rowTitleFont(&markFamily(), fontPixels(scaleF(13)), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::StringFormat oneLine;
        oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        const auto tickRow = [&](const Gdiplus::RectF& row, bool on, const wchar_t* title, const std::wstring& line,
                                 int kind, bool enabled) {
            const bool hot = enabled && isHot(hoverSettings_, row);
            fillRoundRect(g, row, scaleF(R_CONTROL), hot ? COL_HOVER : COL_CARD_HI);
            const float boxS = scaleF(13);
            const Gdiplus::RectF box(row.X + scaleF(12), row.Y + std::round((row.Height - boxS) / 2.0f), boxS, boxS);
            if (on) {
                fillRoundRect(g, box, scaleF(3), enabled ? COL_ACCENT : tint(COL_ACCENT, 90));
                Gdiplus::Pen mark(COL_ACCENT_INK, scaleF(1.9f));
                mark.SetStartCap(Gdiplus::LineCapRound);
                mark.SetEndCap(Gdiplus::LineCapRound);
                const Gdiplus::PointF stroke[3] = {{box.X + scaleF(3), box.Y + scaleF(6.8f)},
                                                   {box.X + scaleF(5.5f), box.Y + scaleF(9.2f)},
                                                   {box.X + scaleF(10), box.Y + scaleF(4.2f)}};
                g.DrawLines(&mark, stroke, 3);
            } else {
                strokeRoundRect(g, box, scaleF(3), !enabled ? COL_TEXT_FAINT : hot ? COL_TEXT : COL_TEXT_DIM);
            }
            Gdiplus::SolidBrush ink(enabled ? COL_TEXT : COL_TEXT_FAINT);
            const float tx = box.GetRight() + scaleF(10), tw = row.GetRight() - tx - scaleF(10);
            if (line.empty()) {
                g.DrawString(title, -1, &rowTitleFont, Gdiplus::RectF(tx, row.Y, tw, row.Height), &leftMid, &ink);
            } else {
                g.DrawString(title, -1, &rowTitleFont, Gdiplus::RectF(tx, row.Y + scaleF(6), tw, scaleF(18)), &oneLine,
                             &ink);
                g.DrawString(line.c_str(), -1, &labelFont, Gdiplus::RectF(tx, row.Y + scaleF(25), tw, scaleF(16)),
                             &oneLine, &dimBrush);
            }
            if (enabled) settingsHits_.push_back({row, kind, 0});
        };
        // A card's name at its top left, and a word on it at the right
        const auto cardHead = [&](float x, float y, float w, const wchar_t* name, const wchar_t* hint) {
            g.DrawString(name, -1, &smallFont, Gdiplus::PointF(x + scaleF(16), y + scaleF(14)), &faintBrush);
            if (hint && *hint) {
                g.DrawString(hint, -1, &subFont, Gdiplus::RectF(x + scaleF(16), y + scaleF(15), w - scaleF(32), scaleF(14)),
                             &rightAlign, &faintBrush);
            }
        };
        // the General and Star Citizen pages: two columns of cards
        const float colW = scaleF(488), colGap = scaleF(16);
        const float col2X = leftX + colW + colGap;

        if (settingsPage_ == PAGE_GENERAL) reaches = drawGeneralPage(g, leftX, top);

        // ---- Star Citizen: what Bedrock may change in the game's files ----
        if (settingsPage_ == PAGE_GAME) {
            // Game Telemetry, ticked for every channel whose game has it - and
            // under the channels a passphrase of the player's own for it
            {
                bool any = false;
                for (const GameTelemetry::Channel& c : telemetryChannels_) any = any || c.hasOption;
                const int lines = telemetryKnown_ && !telemetryChannels_.empty() ? (int)telemetryChannels_.size() : 1;
                const float ly = top + scaleF(38) + scaleF(46) + scaleF(10);
                const float passY = ly + lines * scaleF(22) + (telemetryNote_.empty() ? 0.0f : scaleF(22));
                card(Gdiplus::RectF(leftX, top, colW, passY + scaleF(64) - top));
                cardHead(leftX, top, colW, tr(L"GAME TELEMETRY"), tr(L"Changed while Star Citizen is closed"));
                tickRow(Gdiplus::RectF(leftX + scaleF(12), top + scaleF(38), colW - scaleF(24), scaleF(46)),
                        telemetryTicked(telemetryChannels_, telemetryWanted_), tr(L"Game Telemetry"),
                        tr(L"Live game data for apps on this PC: ship, seat, health, aUEC"), 14, any);
                // the states after the widest channel's name
                std::vector<std::wstring> names;
                for (const GameTelemetry::Channel& c : telemetryChannels_) names.push_back(toW(c.name));
                const float valueX = leftX + scaleF(16) + valueColumn(g, names, smallFont, scaleF(54), scaleF(12)),
                            valueW = leftX + colW - scaleF(16) - valueX;
                if (!telemetryKnown_ || telemetryChannels_.empty()) {
                    const wchar_t* words = !telemetryKnown_ ? tr(L"Looking at the game\u2026") : tr(L"No Star Citizen found");
                    g.DrawString(words, -1, &rowFont, Gdiplus::PointF(leftX + scaleF(16), ly), &dimBrush);
                }
                for (size_t i = 0; telemetryKnown_ && i < telemetryChannels_.size(); i++) {
                    const GameTelemetry::Channel& c = telemetryChannels_[i];
                    const float cy = ly + (float)i * scaleF(22);
                    g.DrawString(toW(c.name).c_str(), -1, &smallFont, Gdiplus::PointF(leftX + scaleF(16), cy + scaleF(3)),
                                 &faintBrush);
                    const bool waits = telemetryWanted_ >= 0 && c.hasOption && c.on != (telemetryWanted_ == 1);
                    std::wstring first, rest, turnedDown;
                    Gdiplus::Color firstInk = COL_TEXT_DIM, restInk = COL_TEXT;
                    if (!c.hasOption) {
                        first = tr(L"Not in this game version");
                    } else if (waits) {
                        first = !telemetryGameRunning_       ? tr(L"Writing\u2026")
                                : telemetryWanted_ == 1 ? tr(L"Turns on when Star Citizen closes")
                                                        : tr(L"Turns off when Star Citizen closes");
                        firstInk = COL_YELLOW;
                    } else if (c.on && telemetryRefusedPort_ > 0 && c.name == telemetryRefusedChannel_) {
                        // on, and the running game's server did not start
                        first = tr(L"On");
                        firstInk = COL_GREEN;
                        rest = tr(L"  \u00B7  Port ") + std::to_wstring(telemetryRefusedPort_) + tr(L" blocked, nothing comes in");
                        restInk = COL_RED;
                    } else if (c.on) {
                        first = tr(L"On");
                        firstInk = COL_GREEN;
                        rest = c.external ? tr(L"  \u00B7  Other PCs too") : tr(L"  \u00B7  Local only");
                        // ...and the running game turned Bedrock's call down
                        if (c.name == telemetryTurnedDownChannel_) turnedDown = tr(L"  \u00B7  Passphrase refused");
                    } else {
                        first = tr(L"Off");
                    }
                    Gdiplus::SolidBrush firstBrush(firstInk);
                    g.DrawString(first.c_str(), -1, &rowFont, Gdiplus::RectF(valueX, cy, valueW, scaleF(18)), &oneLine,
                                 &firstBrush);
                    if (!rest.empty()) {
                        Gdiplus::SolidBrush restBrush(restInk);
                        g.DrawString(rest.c_str(), -1, &rowFont,
                                     Gdiplus::RectF(valueX + widthOf(first, rowFont), cy, valueW, scaleF(18)), &oneLine,
                                     &restBrush);
                    }
                    if (!turnedDown.empty()) {
                        Gdiplus::SolidBrush red(COL_RED);
                        g.DrawString(turnedDown.c_str(), -1, &rowFont,
                                     Gdiplus::RectF(valueX + widthOf(first, rowFont) + widthOf(rest, rowFont), cy,
                                                    valueW, scaleF(18)),
                                     &oneLine, &red);
                    }
                }
                if (!telemetryNote_.empty()) {
                    Gdiplus::SolidBrush red(COL_RED);
                    g.DrawString((tr(L"Not changed - ") + shownW(telemetryNote_)).c_str(), -1, &noteFont,
                                 Gdiplus::RectF(leftX + scaleF(16), ly + lines * scaleF(22) + scaleF(4), colW - scaleF(32),
                                                scaleF(16)),
                                 &oneLine, &red);
                }
                drawPassphraseField(g, leftX + scaleF(12), passY, colW - scaleF(24));
            }
            // the game's texts: the boxes of the Blueprints window
            {
                const bool said = (gameTextsOn_ || gameNamesOn_) && !gameTextsNote_.empty();
                const float h = scaleF(38) + 2 * scaleF(40) + scaleF(8) + (said ? scaleF(20) : 0.0f);
                card(Gdiplus::RectF(col2X, top, colW, h));
                cardHead(col2X, top, colW, tr(L"GAME TEXTS"), nullptr);
                tickRow(Gdiplus::RectF(col2X + scaleF(12), top + scaleF(38), colW - scaleF(24), scaleF(34)), gameTextsOn_,
                        tr(L"Show blueprints in the game's contracts"), std::wstring(), 15, true);
                tickRow(Gdiplus::RectF(col2X + scaleF(12), top + scaleF(78), colW - scaleF(24), scaleF(34)), gameNamesOn_,
                        tr(L"Show class and grade in component names"), std::wstring(), 16, true);
                if (said) {
                    g.DrawString(shownW(gameTextsNote_).c_str(), -1, &noteFont,
                                 Gdiplus::RectF(col2X + scaleF(16), top + scaleF(118), colW - scaleF(32), scaleF(16)),
                                 &oneLine, &faintBrush);
                }
            }
        }

        // ---- the colours ----
        if (settingsPage_ == PAGE_COLOURS) {
            card(Gdiplus::RectF(leftX, top, leftW, scaleF(468)));
            float y = top + scaleF(12);
            g.DrawString(tr(L"COLOURS"), -1, &smallFont, Gdiplus::PointF(ix, y), &faintBrush);
            g.DrawString(tr(L"For colour blindness or personal preference"), -1, &subFont, Gdiplus::RectF(ix, y + scaleF(1), iw, scaleF(14)),
                         &rightAlign, &faintBrush);
            y += scaleF(22);
            // the sets, a button each; Own once there is something of one's own
            {
                float x = ix;
                const int inUse = (int)colours_.set;
                for (int s = 0; s < (int)Colours::Set::COUNT; s++) {
                    if (s == (int)Colours::Set::Own && !colours_.ownKept) continue;
                    const Gdiplus::RectF chip(x, y, widthOf(tr(SET_NAMES[s]), chipFont) + scaleF(18), scaleF(26));
                    drawButton(g, chip, tr(SET_NAMES[s]), chipFont, s == inUse ? ButtonKind::Selected : ButtonKind::Secondary,
                               isHot(hoverSettings_, chip), scaleF(R_CONTROL));
                    settingsHits_.push_back({chip, 0, s});
                    x += chip.Width + scaleF(6);
                }
                y += scaleF(34);
                g.DrawString(tr(SET_USES[inUse]), -1, &noteFont, Gdiplus::RectF(ix, y, iw, scaleF(30)), nullptr, &dimBrush);
                y += scaleF(36);
            }
            // every colour: its swatch, its name written in it, and its figure -
            // the rarities beside what things mean, the window's two under them
            {
                const float colW = iw / 2.0f;
                const auto colourRow = [&](int role, float rx, float ry, float rw) {
                    const Gdiplus::RectF row(rx - scaleF(6), ry, rw - scaleF(6), scaleF(24));
                    if (role == settingsRole_) selectionFrame(g, row, scaleF(R_CONTROL));
                    else if (isHot(hoverSettings_, row)) fillRoundRect(g, row, scaleF(R_CONTROL), COL_HOVER);
                    const Gdiplus::Color c = colourOf(scheme[role]);
                    const Gdiplus::RectF swatch(rx, ry + scaleF(5), scaleF(14), scaleF(14));
                    fillRoundRect(g, swatch, scaleF(3), c);
                    strokeRoundRect(g, swatch, scaleF(3), tint(COL_TEXT, 46));
                    // (the background's name cannot be written in the background)
                    Gdiplus::SolidBrush nameBrush(role == Colours::Background ? COL_TEXT : c);
                    g.DrawString(tr(COLOUR_NAMES[role]), -1, &rowFont, Gdiplus::PointF(rx + scaleF(22), ry + scaleF(3)), &nameBrush);
                    g.DrawString(toW(Colours::hex(scheme[role])).c_str(), -1, &hexFont,
                                 Gdiplus::RectF(rx, ry + scaleF(5), rw - scaleF(14), scaleF(16)), &rightAlign, &faintBrush);
                    settingsHits_.push_back({row, 1, role});
                };
                g.DrawString(tr(L"RARITY"), -1, &smallFont, Gdiplus::PointF(ix, y), &faintBrush);
                g.DrawString(tr(L"MEANING"), -1, &smallFont, Gdiplus::PointF(ix + colW, y), &faintBrush);
                y += scaleF(18);
                for (int i = 0; i < 5; i++) {
                    colourRow(Colours::Legendary + i, ix, y + i * scaleF(26), colW);
                    colourRow(Colours::Highlight + i, ix + colW, y + i * scaleF(26), colW);
                }
                y += 5 * scaleF(26) + scaleF(6);
                g.DrawString(tr(L"WINDOW"), -1, &smallFont, Gdiplus::PointF(ix, y), &faintBrush);
                y += scaleF(18);
                colourRow(Colours::Background, ix, y, colW);
                colourRow(Colours::Text, ix + colW, y, colW);
                y += scaleF(32);
            }
            hairline(g, ix, y, ix + iw);
            y += scaleF(12);
            // the one on the sliders: a big swatch, its name, its figure to type
            // over, and the way back to Bedrock's own
            {
                const int role = settingsRole_;
                const Gdiplus::Color c = colourOf(scheme[role]);
                const Gdiplus::RectF swatch(ix, y, scaleF(28), scaleF(28));
                fillRoundRect(g, swatch, scaleF(R_CONTROL), c);
                strokeRoundRect(g, swatch, scaleF(R_CONTROL), tint(COL_TEXT, 46));
                Gdiplus::SolidBrush nameBrush(role == Colours::Background ? COL_TEXT : c);
                g.DrawString(tr(COLOUR_NAMES[role]), -1, &nameFont, Gdiplus::PointF(ix + scaleF(38), y + scaleF(4)), &nameBrush);

                const Gdiplus::RectF field(ix + iw - scaleF(84), y + scaleF(2), scaleF(84), scaleF(24));
                fillRoundRect(g, field, scaleF(R_CONTROL),
                              settingsTyping_ || !isHot(hoverSettings_, field) ? COL_CARD_HI : COL_HOVER);
                if (settingsTyping_) selectionFrame(g, field, scaleF(R_CONTROL));
                const std::wstring shown = settingsTyping_ ? L"#" + toW(settingsHex_) + L"\u2009|"
                                                           : toW(Colours::hex(scheme[role]));
                g.DrawString(shown.c_str(), -1, &valueFont, field, &centred, settingsTyping_ ? &accentBrush : &textBrush);
                settingsHits_.push_back({field, 2, role});

                const Colours::Rgb own = Colours::preset(Colours::Set::Bedrock)[role];
                if (scheme[role] != own) {
                    const std::wstring words = tr(L"Bedrock's colour");
                    const float bw = widthOf(words, chipFont) + scaleF(18);
                    const Gdiplus::RectF back(field.X - scaleF(8) - bw, field.Y, bw, field.Height);
                    drawButton(g, back, words.c_str(), chipFont, ButtonKind::Ghost, isHot(hoverSettings_, back),
                               scaleF(R_CONTROL));
                    // ...with Bedrock's own colour beside its words, so it says
                    // what it goes back to
                    Gdiplus::SolidBrush ownDot(colourOf(own));
                    g.FillEllipse(&ownDot, back.X - scaleF(10), back.Y + back.Height / 2 - scaleF(4), scaleF(8), scaleF(8));
                    settingsHits_.push_back({back, 3, role});
                }
                y += scaleF(34);
                g.DrawString(tr(COLOUR_USES[role]), -1, &noteFont, Gdiplus::RectF(ix, y, iw, scaleF(16)), nullptr, &dimBrush);
                y += scaleF(24);

                const Colours::Hsl hsl = settingsHsl_;
                double lo, hi;
                lightnessRange(role, lo, hi);
                // the hue's strip in full colour whatever the colour is now - a
                // grey's would be grey from end to end
                const double showS = (std::max)(hsl.s, 0.5), showL = std::clamp(hsl.l, 0.3, 0.75);
                wchar_t figure[32];
                std::swprintf(figure, 32, L"%d\u00B0", (int)std::lround(hsl.h) % 360);
                slider(SLIDE_HUE, tr(L"Hue"), y, hsl.h / 360.0, figure,
                       [&](double t) { return colourOf(Colours::fromHsl({t * 360.0, showS, showL})); }, c);
                y += scaleF(28);
                std::swprintf(figure, 32, L"%d %%", (int)std::lround(hsl.s * 100));
                slider(SLIDE_SATURATION, tr(L"Saturation"), y, hsl.s, figure,
                       [&](double t) { return colourOf(Colours::fromHsl({hsl.h, t, std::clamp(hsl.l, 0.2, 0.8)})); }, c);
                y += scaleF(28);
                std::swprintf(figure, 32, L"%d %%", (int)std::lround(hsl.l * 100));
                slider(SLIDE_LIGHTNESS, tr(L"Lightness"), y, (hsl.l - lo) / (std::max)(1e-6, hi - lo), figure,
                       [&](double t) { return colourOf(Colours::fromHsl({hsl.h, hsl.s, lo + t * (hi - lo)})); }, c);
            }

        }

        // ---- the overlay ----
        if (settingsPage_ == PAGE_OVERLAY) {
            const float otop = top;
#ifdef _WIN32
            const float cardH = scaleF(290);   // the boxes for captures, the marker label and clicks (Windows)
#else
            const float cardH = scaleF(238);   // the boxes for the marker label and clicks (Linux has no capture rule)
#endif
            card(Gdiplus::RectF(leftX, otop, leftW, cardH));
            float oy = otop + scaleF(12);
            g.DrawString(tr(L"OVERLAY"), -1, &smallFont, Gdiplus::PointF(ix, oy), &faintBrush);
            g.DrawString(tr(L"On the overlay: drag its corner, or use Ctrl + and Ctrl -"), -1, &subFont,
                         Gdiplus::RectF(ix, oy + scaleF(1), iw, scaleF(14)), &rightAlign, &faintBrush);
            oy += scaleF(24);
            wchar_t figure[32];
            std::swprintf(figure, 32, L"%d %%", overlayOpacity_);
            slider(SLIDE_OPACITY, tr(L"Opacity"), oy,
                   (overlayOpacity_ - OVERLAY_OPACITY_MIN) / (double)(100 - OVERLAY_OPACITY_MIN), figure, nullptr, COL_TEXT);
            oy += scaleF(28);
            std::swprintf(figure, 32, L"%d %%", (int)std::lround(overlayText_ * 100));
            slider(SLIDE_TEXT, tr(L"Text size"), oy, (overlayText_ - OVERLAY_TEXT_MIN) / (OVERLAY_TEXT_MAX - OVERLAY_TEXT_MIN),
                   figure, nullptr, COL_TEXT);
            oy += scaleF(28);
            std::swprintf(figure, 32, L"%d %%", (int)std::lround(overlayZoom_ * 100));
            slider(SLIDE_SIZE, tr(L"Size"), oy, (overlayZoom_ - OVERLAY_ZOOM_MIN) / (OVERLAY_ZOOM_MAX - OVERLAY_ZOOM_MIN), figure,
                   nullptr, COL_TEXT);
#ifdef _WIN32
            oy += scaleF(34);
            tickRow(Gdiplus::RectF(leftX + scaleF(12), oy, leftW - scaleF(24), scaleF(46)), overlayInCaptures_,
                    tr(L"Show in screen captures"), tr(L"OBS and Discord see it too; Bedrock can't read the game under it"), 17,
                    true);
            // ...and the label under the game's signal marker, a Windows one too
            oy += scaleF(52);
            tickRow(Gdiplus::RectF(leftX + scaleF(12), oy, leftW - scaleF(24), scaleF(46)), markerLabelTickOn_,
                    MARKER_LABEL_TICK, MARKER_LABEL_LINE, HIT_MARKER_LABEL, true);
            // ...and whether clicks go through it to the game while that is in front (updateClickThrough): drafts
            oy += scaleF(52);
            tickRow(Gdiplus::RectF(leftX + scaleF(12), oy, leftW - scaleF(24), scaleF(46)), overlayClicksThrough_,
                    tr(L"Clicks go through to the game"),
                    tr(L"While the game is in front. Off: the overlay's buttons work without Alt-Tab"),
                    HIT_CLICKS_THROUGH, true);
#else
            // ...on Linux the label's box alone, where the label can be: a
            // game read through X11 (MarkerLabelX11.h) - its line says when not
            oy += scaleF(34);
            tickRow(Gdiplus::RectF(leftX + scaleF(12), oy, leftW - scaleF(24), scaleF(46)), markerLabelTickOn_,
                    MARKER_LABEL_TICK, markerLabelPortal_ ? MARKER_LABEL_LINE_PORTAL : MARKER_LABEL_LINE,
                    HIT_MARKER_LABEL, true);
            // ...and the clicks through it, as on Windows (the shim's empty input shape)
            oy += scaleF(52);
            tickRow(Gdiplus::RectF(leftX + scaleF(12), oy, leftW - scaleF(24), scaleF(46)), overlayClicksThrough_,
                    tr(L"Clicks go through to the game"),
                    tr(L"While the game is in front. Off: the overlay's buttons work without Alt-Tab"),
                    HIT_CLICKS_THROUGH, true);
#endif
        }

        // ---- the phone or tablet ----
        if (settingsPage_ == PAGE_PHONE) {
            const float phoneX = leftX;
            const float pw = scaleF(PHONE_COLUMN);
            const float pbottom = top + scaleF(468) + scaleF(12) + scaleF(128);
            card(Gdiplus::RectF(phoneX, top, pw, pbottom - top));
            const float qx = phoneX + scaleF(16), qw = pw - scaleF(32);
            float py = top + scaleF(12);
            g.DrawString(tr(L"PHONE OR TABLET"), -1, &smallFont, Gdiplus::PointF(qx, py), &faintBrush);
            py += scaleF(22);
            // off, to look at, to use as well - picked as the colour sets are
            const int mode = phoneOn_ ? (phoneControl_ ? 2 : 1) : 0;
            {
                static const wchar_t* const MODES[3] = {TR_NOOP(L"Off"), TR_NOOP(L"View"), TR_NOOP(L"Control")};
                float x = qx;
                for (int v = 0; v < 3; v++) {
                    const Gdiplus::RectF chip(x, py, widthOf(tr(MODES[v]), chipFont) + scaleF(24), scaleF(26));
                    drawButton(g, chip, tr(MODES[v]), chipFont, v == mode ? ButtonKind::Selected : ButtonKind::Secondary,
                               isHot(hoverSettings_, chip), scaleF(R_CONTROL));
                    settingsHits_.push_back({chip, 6, v});
                    x += chip.Width + scaleF(6);
                }
            }
            py += scaleF(36);
            const wchar_t* modeWords[3] = {
                tr(L"The overlay or the full window in the browser of a phone "
                L"or tablet on your network. No installation required."),
                tr(L"The overlay or the full window in the browser of a phone or tablet "
                L"on your network. No installation required, view only."),
                tr(L"The overlay or the full window in the browser of a phone or tablet on "
                L"your network. No installation required, a tap works like a click.")};
            g.DrawString(modeWords[mode], -1, &noteFont, Gdiplus::RectF(qx, py, qw, scaleF(44)), nullptr, &dimBrush);
            py += scaleF(52);

            const std::string address = phoneAddress();
            if (phoneOn_ && !address.empty()) {
                // The code for the address: whole pixels to a module, so its
                // edges come out sharp, dark on light with a margin of light
                // round it, which a camera needs to find it
                if (address != phoneQrOf_) {
                    phoneQr_ = PhoneServer::qrCode(address, phoneQrSize_);
                    phoneQrOf_ = address;
                }
                const int quiet = 3;
                const int modules = phoneQrSize_ + 2 * quiet;
                const int m = (std::max)(1, (int)std::floor(qw / (float)modules));
                const float side = (float)(m * modules);
                const float x0 = std::round(phoneX + (pw - side) / 2), y0 = std::round(py);
                drawQrCode(g, phoneQr_, phoneQrSize_, x0, y0, m, quiet, scaleF(R_CONTROL));
                py += side + scaleF(10);
                g.DrawString(tr(L"Scan with the phone's camera. The phone must be on the same network as this PC."), -1,
                             &noteFont, Gdiplus::RectF(qx, py, qw, scaleF(30)), nullptr, &dimBrush);
                py += scaleF(34);
                g.DrawString(toW(address).c_str(), -1, &hexFont, Gdiplus::RectF(qx, py, qw, scaleF(32)), nullptr,
                             &textBrush);
                py += scaleF(36);
                // the address to send on, and a new one that shuts out
                // every device that has the old
                {
                    const wchar_t* copyWords = phoneCopied_ ? tr(L"Copied") : tr(L"Copy address");
                    const Gdiplus::RectF copy(qx, py, widthOf(copyWords, chipFont) + scaleF(18), scaleF(24));
                    drawButton(g, copy, copyWords, chipFont, ButtonKind::Secondary, isHot(hoverSettings_, copy),
                               scaleF(R_CONTROL));
                    settingsHits_.push_back({copy, 7, 0});
                    const wchar_t* newWords = tr(L"New address");
                    const Gdiplus::RectF fresh(copy.X + copy.Width + scaleF(6), py,
                                               widthOf(newWords, chipFont) + scaleF(18), scaleF(24));
                    drawButton(g, fresh, newWords, chipFont, ButtonKind::Ghost, isHot(hoverSettings_, fresh),
                               scaleF(R_CONTROL));
                    settingsHits_.push_back({fresh, 8, 0});
                }
                py += scaleF(34);
                const int watching = phone_ ? phone_->watching() : 0;
                std::wstring who = watching == 0   ? tr(L"No devices connected")
                                   : watching == 1 ? tr(L"1 device connected")
                                                   : std::to_wstring(watching) + tr(L" devices connected");
                Gdiplus::SolidBrush whoBrush(watching > 0 ? COL_GREEN : COL_TEXT_FAINT);
                g.DrawString(who.c_str(), -1, &labelFont, Gdiplus::PointF(qx, py), &whoBrush);
                if (phoneControl_) {
                    py += scaleF(24);
                    g.DrawString(tr(L"Long press is a right click."), -1,
                                 &noteFont, Gdiplus::RectF(qx, py, qw, scaleF(30)), nullptr, &dimBrush);
                }
            } else if (phoneOn_) {
                // on, and no address to give: why not
                const std::wstring why = !phoneError_.empty()
                    ? tr(L"Could not start: ") + shownW(phoneError_) + L""
                    : tr(L"No network address reachable from a phone");
                Gdiplus::SolidBrush whyBrush(!phoneError_.empty() ? COL_RED : COL_YELLOW);
                g.DrawString(why.c_str(), -1, &noteFont, Gdiplus::RectF(qx, py, qw, scaleF(60)), nullptr, &whyBrush);
            } else {
                // off: where the code will be
                const Gdiplus::RectF where(qx, py, qw, qw);
                strokeRoundRect(g, where, scaleF(R_CONTROL), COL_BORDER);
                g.DrawString(tr(L"When switched on, the code to scan\nwith the phone appears here."), -1, &noteFont, where, &centred,
                             &faintBrush);
            }
#ifdef _WIN32
            const std::wstring firewall =
                tr(L"If Windows asks whether Bedrock may use the network, allow it for private networks.");
#else
            const std::wstring firewall = tr(L"A firewall on this PC must allow incoming connections on port ") +
                                          std::to_wstring(phone_ && phone_->running() ? phone_->port() : phonePort_) +
                                          L".";
#endif
            g.DrawString(firewall.c_str(), -1, &subFont, Gdiplus::RectF(qx, pbottom - scaleF(40), qw, scaleF(30)), nullptr,
                         &faintBrush);
        }

        // ---- the preview, and how it is seen ----
        if (settingsPage_ == PAGE_COLOURS || settingsPage_ == PAGE_OVERLAY) {
            g.DrawString(tr(L"PREVIEW"), -1, &smallFont, Gdiplus::PointF(rightX, top + scaleF(4)), &faintBrush);
            float x = rightX + rightW;
            for (int v = (int)Colours::Vision::COUNT - 1; v >= 0; v--) {
                const float vw = widthOf(tr(VISION_NAMES[v]), visionFont) + scaleF(14);
                x -= vw;
                const Gdiplus::RectF chip(x, top, vw, scaleF(22));
                drawButton(g, chip, tr(VISION_NAMES[v]), visionFont, v == settingsVision_ ? ButtonKind::Selected : ButtonKind::Ghost,
                           isHot(hoverSettings_, chip), scaleF(R_CONTROL));
                settingsHits_.push_back({chip, 5, v});
                x -= scaleF(4);
            }
            g.DrawString(tr(L"Seen with"), -1, &subFont, Gdiplus::RectF(rightX, top + scaleF(5), x - rightX - scaleF(4), scaleF(14)),
                         &rightAlign, &faintBrush);
            const float py = top + scaleF(32);
            drawSettingsPreview(g, Gdiplus::RectF(std::round(rightX), std::round(py), std::round(rightW),
                                                  std::round((float)ch - scaleF(34) - py)));

            // ...and under it, what of the colours does not come across - two
            // that have to be told apart looking almost alike, or one that
            // means something reading as plain text - seen with what is
            // picked above
            Colours::Role a = Colours::Legendary, b = Colours::Legendary, plain = Colours::Legendary;
            const Colours::Vision vision = (Colours::Vision)settingsVision_;
            const double alike = Colours::worstDifference(scheme, vision, &a, &b);
            const double flat = Colours::plainestDifference(scheme, vision, &plain);
            if ((std::min)(alike, flat) < LOOK_ALIKE) {
                std::wstring words;
                if (settingsVision_ > 0) words = tr(L"With ") + std::wstring(tr(VISION_WORDS[settingsVision_])) + L", ";
                if (alike <= flat) {
                    words += std::wstring(tr(COLOUR_NAMES[a])) + tr(L" and ") + tr(COLOUR_NAMES[b]) + tr(L" look almost identical.");
                } else {
                    words += std::wstring(tr(COLOUR_NAMES[plain])) + tr(L" looks almost like plain text.");
                }
                if (settingsVision_ > 0 && (int)colours_.set != settingsVision_) {
                    words += tr(L" The ") + std::wstring(tr(SET_NAMES[settingsVision_])) + tr(L" set is designed for this.");
                }
                Gdiplus::SolidBrush cautionBrush(COL_YELLOW);
                g.DrawString(words.c_str(), -1, &noteFont,
                             Gdiplus::RectF(rightX, (float)ch - scaleF(30), rightW, scaleF(28)), nullptr, &cautionBrush);
            }
        }
        drawSettingsHint(g, (float)cw, (float)ch);
        // a page that holds more than the window shows grows and scrolls: painted once more at its height
        const int needs = reaches > 0 ? (int)std::ceil(reaches + scaleF(PANEL_GAP)) : 0;
        if (needs != settingsPageNeeds_) {
            settingsPageNeeds_ = needs;
            InvalidateRect(settings_, nullptr, FALSE);
        }
    }
    showPage(hdc, memDC, paged);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

LRESULT CALLBACK MinerGUI::SettingsProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->toolMessage(hwnd, uMsg, wParam, lParam, &MinerGUI::handleSettingsMessage);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

LRESULT MinerGUI::handleSettingsMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    // A slider let go of, or taken away mid-drag (Alt+Tab): what it is set
    // to is written, once
    const auto letGo = [&]() {
        const int was = settingsDrag_;
        settingsDrag_ = -1;
        if (was <= SLIDE_LIGHTNESS) {
            saveColours();
        } else if (was == SLIDE_WINDOW) {
            // the size it was dragged to, now for every window (the app
            // keeps it: uiScaleCallback_)
            const int size = windowSizeDragged_;
            windowSizeDragged_ = 0;
            if (size > 0) setUiScale(size);
        } else if (!headless_) {
            saveWindowPlace();
        }
        InvalidateRect(hwnd, nullptr, FALSE);
    };
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintSettings(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE:
            if (settingsDrag_ >= 0) {
                slideSettings(settingsDrag_, (float)(short)LOWORD(lParam), settingsDragTrack_);
                return 0;
            }
            trackHover(hwnd, hoverSettings_, lParam);
            return 0;
        case WM_MOUSELEAVE:
            clearHover(hwnd, hoverSettings_);
            return 0;
        case WM_LBUTTONDOWN: {
            const float px = (float)(short)LOWORD(lParam), py = (float)(short)HIWORD(lParam);
            for (const SettingsHit& hit : settingsHits_) {
                if (!hit.rect.Contains(px, py)) continue;
                // a click anywhere but in the hex field lets go of what was typed
                if (hit.kind != 2) endSettingsTyping(false);
                // ...and anywhere but in the passphrase's field keeps what was typed there
                if (hit.kind != HIT_PASSPHRASE) endPassphraseTyping(true);
                switch (hit.kind) {
                    case 0:
                        chooseColourSet(hit.value);
                        break;
                    case 1:
                        settingsRoleChosen(hit.value);
                        break;
                    case 2:
                        if (!settingsTyping_) {
                            settingsTyping_ = true;
                            settingsHex_.clear();
                        }
                        SetFocus(hwnd);
                        break;
                    case 3:
                        setColour(settingsRole_, Colours::preset(Colours::Set::Bedrock)[settingsRole_]);
                        settingsHsl_ = Colours::toHsl(Colours::active(colours_)[settingsRole_]);
                        saveColours();
                        break;
                    case 4: {
                        // the track itself, without the room round it for the knob
                        const float inset = scaleF(8);
                        settingsDrag_ = hit.value;
                        settingsDragTrack_ = Gdiplus::RectF(hit.rect.X + inset, hit.rect.Y, hit.rect.Width - 2 * inset,
                                                            hit.rect.Height);
                        SetCapture(hwnd);
                        slideSettings(hit.value, px, settingsDragTrack_);
                        break;
                    }
                    case 5:
                        settingsVision_ = hit.value;
                        break;
                    case 6:
                        setPhoneMode(hit.value);
                        break;
                    case 7: {
                        const std::string address = phoneAddress();
                        if (!address.empty()) phoneCopied_ = putOnClipboard(hwnd, toW(address));
                        break;
                    }
                    case 8:
                        newPhoneToken();
                        break;
                    case 9:
                        rockShareOn_ = !rockShareOn_;
                        if (onRockShare_) onRockShare_(rockShareOn_);
                        break;
                    case 10:
                        settingsPage_ = hit.value;
                        break;
                    case 11:
                        // (the app says how it went: setLauncherStart)
                        if (onLauncherStart_) onLauncherStart_(!launcherStartOn_);
                        break;
                    case 12:
                        refineryShareOn_ = !refineryShareOn_;
                        if (onRefineryShare_) onRefineryShare_(refineryShareOn_);
                        if (refinery_) InvalidateRect(refinery_, nullptr, FALSE);
                        break;
                    case 13:
                        // WINDOW SIZE's Default (the Settings measured again
                        // with the rest: resizeForScale)
                        setUiScale(defaultUiScale());
                        break;
                    case 22:
                        openFromSettings(hwnd, hit);
                        break;
                    case 21:
                        languageClicked(hit.value);
                        break;
                    case 14:
                        if (onGameTelemetry_) onGameTelemetry_(!telemetryTicked(telemetryChannels_, telemetryWanted_));
                        break;
                    case 15:
                        gameTextBoxClicked(GameTextBox::Contracts, gameTextsOn_, gameNamesOn_, onGameTexts_,
                                           onGameNames_);
                        if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
                        break;
                    case 16:
                        gameTextBoxClicked(GameTextBox::Names, gameTextsOn_, gameNamesOn_, onGameTexts_, onGameNames_);
                        if (crafting_) InvalidateRect(crafting_, nullptr, TRUE);
                        break;
                    case 17:
                        setOverlayInCaptures(!overlayInCaptures_);
                        break;
                    case 18:
                        // (the app plays it once as it goes on: setTargetPing)
                        if (onTargetPing_) onTargetPing_(!targetPingOn_);
                        break;
                    case 19:
                        pickTargetSound();
                        break;
                    case 20:
                        if (onTargetSoundDefault_) onTargetSoundDefault_();
                        break;
                    case HIT_MARKER_LABEL:
                        markerLabelClicked(hit, markerLabelTickOn_, onMarkerLabel_);
                        break;
                    case HIT_CLICKS_THROUGH:
                        setOverlayClicksThrough(!overlayClicksThrough_);
                        break;
                    case HIT_EXPLAINED:
                        showExplained();
                        break;
                    case HIT_PASSPHRASE:
                        passphraseClick(hwnd, px);
                        break;
                    case HIT_INFO:
                        break;
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            endSettingsTyping(false);
            endPassphraseTyping(true);
            return 0;
        }
        case WM_LBUTTONUP:
            if (settingsDrag_ >= 0) {
                ReleaseCapture();   // (WM_CAPTURECHANGED comes before this returns)
                if (settingsDrag_ >= 0) letGo();
            }
            return 0;
        case WM_CAPTURECHANGED:
            if (settingsDrag_ >= 0) letGo();
            return 0;
        case WM_MOUSEWHEEL: {
            POINT at = {(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)};
            ScreenToClient(hwnd, &at);
            const int notches = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
            for (const SettingsHit& hit : settingsHits_) {
                if (hit.kind == 4 && hit.rect.Contains((float)at.x, (float)at.y)) {
                    stepSettingsSlider(hit.value, notches);
                    return 0;
                }
            }
            scrollPage(hwnd, GET_WHEEL_DELTA_WPARAM(wParam));   // off a slider: the page
            return 0;
        }
        case WM_CHAR: {
            // the passphrase's field takes what is typed, Ctrl+V's character
            // included (its paste is a key: passphraseKey)
            if (passphraseTyping_) {
                passphraseChar(hwnd, wParam);
                return 0;
            }
            wchar_t c = (wchar_t)wParam;
            if (c == 0x16) {
                // Ctrl+V: a colour's figure off the clipboard, for the colour
                // on the sliders - typing in the field or not
                Colours::Rgb pasted = 0;
                if (Colours::parseHex(clipboardText(hwnd), pasted)) {
                    settingsTyping_ = false;
                    settingsHex_.clear();
                    setColour(settingsRole_, pasted);
                    settingsHsl_ = Colours::toHsl(Colours::active(colours_)[settingsRole_]);
                    saveColours();
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            if (!settingsTyping_) break;
            if (c == VK_BACK) {
                if (!settingsHex_.empty()) settingsHex_.pop_back();
            } else {
                if (c >= L'a' && c <= L'f') c = (wchar_t)(c - L'a' + L'A');
                const bool digit = (c >= L'0' && c <= L'9') || (c >= L'A' && c <= L'F');
                if (!digit || settingsHex_.size() >= 6) return 0;
                settingsHex_ += (char)c;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_KEYDOWN:
            if (passphraseTyping_ && passphraseKey(hwnd, wParam)) return 0;
            if (settingsTyping_) {
                if (wParam == VK_RETURN) endSettingsTyping(true);
                else if (wParam == VK_ESCAPE) endSettingsTyping(false);
                return 0;
            }
            if (wParam == VK_ESCAPE) {
                toggleSettings();
                return 0;
            }
            break;
        case WM_TIMER:
            if (wParam == TIMER_SETTINGS_PULSE) {
                settingsPulse_ = !settingsPulse_;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wParam == TIMER_PASSPHRASE_CARET) {
                passphraseCaretOn_ = !passphraseCaretOn_;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_CLOSE:
            if (settingsVisible_) toggleSettings();
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

}  // namespace SCMiner
