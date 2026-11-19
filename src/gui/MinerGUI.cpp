// The main window's core: making and closing it, its place and size,
// showing and hiding, the message loop and the message handler, and
// painting the page. Pages, cards and windows are in the other files of src/gui/.
#include "GuiInternal.h"

namespace SCMiner {

// Identifier for the system-wide RegisterHotKey, unrelated to the control IDs
constexpr int HOTKEY_KEEP_RECORDING = 1;
constexpr int HOTKEY_SNAPSHOT = 2;
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
constexpr int HOTKEY_SESSION_RECORDING = 3;   // Ctrl+Alt+R, dev builds
#endif

#define ID_EDIT_REGION_X   1005
#define ID_EDIT_REGION_Y   1006
#define ID_EDIT_REGION_W   1007
#define ID_EDIT_REGION_H   1008
#define ID_BTN_APPLY_REGION 1009

#define TIMER_PLAN_PULSE   11   // the Ore Finder's best-paid ore, blinking
#define TIMER_REFINERY_DONE 12  // the Refinery button's count of finished work orders, kept up to time
#define TIMER_SETTINGS_PULSE 13 // the settings' preview, blinking as the overlay does
#define TIMER_PHONE        14   // the phone's pictures, drawn again where the window changed
#define TIMER_DR_INTRO     15   // the Datarunner's introduction, moving on by itself
#define TIMER_FEEDBACK     16   // the Feedback page's caret, blinking

namespace {

Gdiplus::Color COL_ORANGE(229, 140, 89);     // between caution and bad: a refinery's heavy workload

// The rarities (getRarityColor), and a part's quality by its band
Gdiplus::Color COL_LEGENDARY(238, 178, 70);
Gdiplus::Color COL_EPIC(171, 139, 214);
Gdiplus::Color COL_RARE(106, 166, 226);
Gdiplus::Color COL_UNCOMMON(96, 202, 132);
Gdiplus::Color COL_COMMON(160, 166, 176);

COLORREF CR_BG = RGB(15, 16, 19);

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

struct CardHairline {
    bool was;
    explicit CardHairline(bool on) : was(g_cardHairline) { g_cardHairline = on; }
    ~CardHairline() { g_cardHairline = was; }
    CardHairline(const CardHairline&) = delete;
    CardHairline& operator=(const CardHairline&) = delete;
};

// A QR code to read off the screen: dark modules on a light square, a
// margin `quiet` modules wide round them, which a camera needs to find it,
// and whole pixels to a module, so the edges come out sharp. (x, y) is the
// square's top left, on whole pixels; it is (size + 2 * quiet) * m a side.
void drawQrCode(Gdiplus::Graphics& g, const std::vector<bool>& modules, int size, float x, float y, int m, int quiet,
                float radius) {
    const float side = (float)(m * (size + 2 * quiet));
    fillRoundRect(g, Gdiplus::RectF(x, y, side, side), radius, COL_TEXT);
    Gdiplus::SolidBrush dark(COL_BG);
    const Gdiplus::SmoothingMode was = g.GetSmoothingMode();
    g.SetSmoothingMode(Gdiplus::SmoothingModeNone);
    for (int r = 0; r < size; r++) {
        for (int c = 0; c < size; c++) {
            if (!modules[(size_t)r * (size_t)size + (size_t)c]) continue;
            g.FillRectangle(&dark, x + (float)((quiet + c) * m), y + (float)((quiet + r) * m), (float)m, (float)m);
        }
    }
    g.SetSmoothingMode(was);
}

// The running order whose calendar code the Refinery window unfolds: the one
// the button was clicked for (refineryOrderKey), -1 none or no longer running
int unfoldedOrder(const std::vector<RefineryOrder>& orders, const std::string& key, long long now) {
    if (key.empty()) return -1;
    for (int i = 0; i < (int)orders.size(); i++) {
        if (orders[i].due > now && refineryOrderKey(orders[i]) == key) return i;
    }
    return -1;
}

}  // namespace

MinerGUI::MinerGUI() {
    g_guiInstance = this;
}

MinerGUI::~MinerGUI() {
    if (crafting_) DestroyWindow(crafting_);
    if (hwnd_) {
        // Both, not just the one: DestroyWindow releases them anyway, but
        // a half-tidied shutdown is how the other half gets overlooked
        if (keepHotkey_) UnregisterHotKey(hwnd_, HOTKEY_KEEP_RECORDING);
        if (snapshotHotkey_) UnregisterHotKey(hwnd_, HOTKEY_SNAPSHOT);
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
        if (sessionHotkey_) UnregisterHotKey(hwnd_, HOTKEY_SESSION_RECORDING);
#endif
        DestroyWindow(hwnd_);
    }
    if (editBrush_) DeleteObject(editBrush_);
    if (notesFont_) DeleteObject(notesFont_);
    if (controlFont_) DeleteObject(controlFont_);
    // The note pictures are GDI+ bitmaps held by members, and members die
    // after this body - after the GdiplusShutdown below - so their destructors
    // would call into a GDI+ that is gone (an access violation in gdiplus.dll).
    // Released here, while GDI+ still stands.
    media_.clear();
    shotImage_.reset();
    newsShot_.reset();   // the news picture - the same
    uexBadge_.reset();   // ...and UEX's badge in the Ore Finder
    settingsPreview_.reset();   // ...and the settings' preview
    for (FrostCache* cache : {&frostMain_, &frostCraft_, &frostGrind_, &frostRef_}) cache->clear();
    Gdiplus::GdiplusShutdown(gdiplusToken_);
    g_guiInstance = nullptr;
}

bool MinerGUI::initialize(HINSTANCE hInstance) {
    hInstance_ = GetModuleHandle(nullptr);

    // Initialize GDI+
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    if (Gdiplus::GdiplusStartup(&gdiplusToken_, &gdiplusStartupInput, nullptr) != Gdiplus::Ok) {
        std::cerr << "[GUI] GDI+ initialization failed!" << std::endl;
        return false;
    }

    // The colours the player picked, before anything is made with them: the
    // window classes' brushes below take theirs from them
    loadColours();
    editBrush_ = CreateSolidBrush(CR_EDIT_BG);

    // Register the window class
    UnregisterClassW(L"SCMinerGUI", hInstance_);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance_;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(CR_BG);
    wc.lpszClassName = L"SCMinerGUI";
    // The app's own icon, from the resource: the big one for Alt-Tab and the
    // taskbar, the small one for the title bar
    wc.hIcon = static_cast<HICON>(LoadImageW(hInstance_, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON,
                                             GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    wc.hIconSm = static_cast<HICON>(LoadImageW(hInstance_, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    if (!wc.hIcon) wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);

    if (!RegisterClassExW(&wc)) {
        std::cerr << "[GUI] RegisterClassEx failed! Error: " << GetLastError() << std::endl;
        return false;
    }

    // The ore planner's own class: same look, its own procedure
    UnregisterClassW(L"SCMinerPlanner", hInstance_);
    WNDCLASSEXW pc = wc;
    pc.lpfnWndProc = PlannerProc;
    pc.lpszClassName = L"SCMinerPlanner";
    pc.hbrBackground = CreateSolidBrush(CR_BG);
    if (!RegisterClassExW(&pc)) {
        std::cerr << "[GUI] RegisterClassEx (planner) failed! Error: " << GetLastError() << std::endl;
        return false;
    }

    // ...the notebook's...
    UnregisterClassW(L"SCMinerNotes", hInstance_);
    WNDCLASSEXW nc = wc;
    nc.lpfnWndProc = NotesProc;
    nc.lpszClassName = L"SCMinerNotes";
    nc.hbrBackground = CreateSolidBrush(CR_BG);
    if (!RegisterClassExW(&nc)) {
        std::cerr << "[GUI] RegisterClassEx (notes) failed! Error: " << GetLastError() << std::endl;
        return false;
    }

    // ...the little suggestion list that drops under the caret...
    UnregisterClassW(L"BedrockSuggest", hInstance_);
    WNDCLASSEXW sc = wc;
    sc.lpfnWndProc = SuggestProc;
    sc.lpszClassName = L"BedrockSuggest";
    sc.hbrBackground = CreateSolidBrush(CR_BG);
    if (!RegisterClassExW(&sc)) {
        std::cerr << "[GUI] RegisterClassEx (suggest) failed! Error: " << GetLastError() << std::endl;
        return false;
    }

    // ...the picture window's...
    UnregisterClassW(L"BedrockShot", hInstance_);
    WNDCLASSEXW sh = wc;
    sh.lpfnWndProc = ShotProc;
    sh.lpszClassName = L"BedrockShot";
    sh.hbrBackground = CreateSolidBrush(RGB(11, 12, 14));
    if (!RegisterClassExW(&sh)) {
        std::cerr << "[GUI] RegisterClassEx (picture) failed! Error: " << GetLastError() << std::endl;
        return false;
    }

    // ...the 2.0 news window's...
    UnregisterClassW(L"BedrockNews", hInstance_);
    WNDCLASSEXW nw = wc;
    nw.lpfnWndProc = NewsProc;
    nw.lpszClassName = L"BedrockNews";
    nw.hbrBackground = CreateSolidBrush(CR_BG);
    if (!RegisterClassExW(&nw)) {
        std::cerr << "[GUI] RegisterClassEx (news) failed! Error: " << GetLastError() << std::endl;
        return false;
    }

    // ...the grind planner's...
    UnregisterClassW(L"BedrockGrind", hInstance_);
    WNDCLASSEXW gc = wc;
    gc.lpfnWndProc = GrindProc;
    gc.lpszClassName = L"BedrockGrind";
    gc.hbrBackground = CreateSolidBrush(CR_BG);
    if (!RegisterClassExW(&gc)) {
        std::cerr << "[GUI] RegisterClassEx (grind) failed! Error: " << GetLastError() << std::endl;
        return false;
    }

    // ...the refinery table's...
    UnregisterClassW(L"BedrockRefinery", hInstance_);
    WNDCLASSEXW rc2 = wc;
    rc2.lpfnWndProc = RefineryProc;
    rc2.lpszClassName = L"BedrockRefinery";
    rc2.hbrBackground = CreateSolidBrush(CR_BG);
    if (!RegisterClassExW(&rc2)) {
        std::cerr << "[GUI] RegisterClassEx (refinery) failed! Error: " << GetLastError() << std::endl;
        return false;
    }

    // ...and the blueprint window's
    UnregisterClassW(L"SCMinerCrafting", hInstance_);
    WNDCLASSEXW cc = wc;
    cc.lpfnWndProc = CraftingProc;
    cc.lpszClassName = L"SCMinerCrafting";
    cc.hbrBackground = CreateSolidBrush(CR_BG);
    if (!RegisterClassExW(&cc)) {
        std::cerr << "[GUI] RegisterClassEx (crafting) failed! Error: " << GetLastError() << std::endl;
        return false;
    }

    // ...the plugins'...
    UnregisterClassW(L"BedrockPlugins", hInstance_);
    WNDCLASSEXW plc = wc;
    plc.lpfnWndProc = PluginsProc;
    plc.lpszClassName = L"BedrockPlugins";
    plc.hbrBackground = CreateSolidBrush(CR_BG);
    if (!RegisterClassExW(&plc)) {
        std::cerr << "[GUI] RegisterClassEx (plugins) failed! Error: " << GetLastError() << std::endl;
        return false;
    }

    // ...and the settings'
    UnregisterClassW(L"BedrockSettings", hInstance_);
    WNDCLASSEXW stc = wc;
    stc.lpfnWndProc = SettingsProc;
    stc.lpszClassName = L"BedrockSettings";
    stc.hbrBackground = CreateSolidBrush(CR_BG);
    if (!RegisterClassExW(&stc)) {
        std::cerr << "[GUI] RegisterClassEx (settings) failed! Error: " << GetLastError() << std::endl;
        return false;
    }

    // Compute the initial window size for the system DPI
    // How big to draw, before anything is measured. A screen that has NOT
    // been told to scale reports 96 DPI, and then every size in this file is
    // taken literally - which on a 1440p or 4K panel is half the size it
    // should be. Windows is not wrong; it just means the app needs its own
    // opinion, which Ctrl+plus and Ctrl+minus can then argue with.
    if (GetDpiForSystem() <= 96) {
        const int height = GetSystemMetrics(SM_CYSCREEN);
        if (height >= 2000) uiScale_ = 150;        // 4K and taller
        else if (height >= 1300) uiScale_ = 125;   // 1440p, ultrawides included
    }

    dpi_ = GetDpiForSystem();
    // (the rail beside the page: the page keeps its width)
    RECT desired = {0, 0, scale(WINDOW_WIDTH + RAIL_W), scale(WINDOW_HEIGHT)};
    AdjustWindowRectExForDpi(&desired, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi_);

    hwnd_ = CreateWindowExW(
        0,
        L"SCMinerGUI",
        L"Bedrock",
        // WS_CLIPCHILDREN: the double-buffered repaint must not paint over the
        // edit boxes and buttons, or every live update makes them flicker
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT, CW_USEDEFAULT,
        desired.right - desired.left,
        desired.bottom - desired.top,
        nullptr, nullptr, hInstance_, nullptr
    );

    if (!hwnd_) {
        std::cerr << "[GUI] CreateWindowEx failed! Error: " << GetLastError() << std::endl;
        return false;
    }

    // Dark title bar (Windows 10 1809+ / Windows 11)
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(hwnd_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    if (wc.hIcon) SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(wc.hIcon));
    if (wc.hIconSm) SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(wc.hIconSm));

    // The window may have been created on a monitor with a different DPI
    UINT windowDpi = GetDpiForWindow(hwnd_);
    if (windowDpi != 0 && windowDpi != dpi_) {
        dpi_ = windowDpi;
        RECT r = {0, 0, scale(WINDOW_WIDTH + RAIL_W), scale(WINDOW_HEIGHT)};
        AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi_);
        SetWindowPos(hwnd_, nullptr, 0, 0, r.right - r.left, r.bottom - r.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    // Ctrl+Alt+K keeps the rolling recording. It has to be a SYSTEM-wide
    // hotkey: the only person who knows a reading was missed is looking at the
    // game at that moment, and by the time the app has been alt-tabbed to and
    // clicked, the ring has moved on. MOD_NOREPEAT so holding the keys does
    // not fire it over and over.
    // Ctrl+Alt+S saves the game picture with a note of the whole setup -
    // what a report of a missed reading needs. Always on, and system-wide for
    // the same reason as the key above.
    //
    // Both are registered here and again every few seconds while they are
    // missing: another program may hold a combination for a moment, and a
    // single attempt at startup turns that collision into a dead key.
    ensureHotkeys();

    createFonts();
    createControls();
    layoutControls();
    loadCart();   // what was on the shopping list when the app was last shut
    loadLookingFor();   // ...and which ores were being watched for
    loadLoadout();      // ...and what the ship was carrying
    // ...and the phone, back on if it was on - not for a picture of the
    // window, which would ask Windows for the network
    loadPhone();
    if (phoneOn_ && !headless_) startPhone();

    isOpen_ = true;
    return true;
}

void MinerGUI::show() {
    if (headless_) {
        SetWindowPos(hwnd_, HWND_BOTTOM, -32000, -32000, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        UpdateWindow(hwnd_);
        return;
    }
    // The first time only: back where it was left, if that is still a place
    int how = SW_SHOW;
    if (!placeRestored_) {
        placeRestored_ = true;
        how = restoreWindowPlace();
    }
    ShowWindow(hwnd_, how);
    UpdateWindow(hwnd_);
    SetFocus(hwnd_);
}

// Where the window was when it was closed, and back there on the next start.
//
// GetWindowPlacement and SetWindowPlacement, both ways, because the two speak
// the same coordinates - workspace, not screen - and between them they carry a
// maximised window's own size as well as the fact that it was maximised.
// Closed in the overlay, the size and place worth keeping are the full
// window's, which the overlay put aside when it took over.
void MinerGUI::saveWindowPlace() const {
    if (!hwnd_ || headless_) return;
    WINDOWPLACEMENT wp = {sizeof(wp)};
    if (!GetWindowPlacement(hwnd_, &wp)) return;
    RECT normal = wp.rcNormalPosition;
    bool maximised = wp.showCmd == SW_SHOWMAXIMIZED || (wp.flags & WPF_RESTORETOMAXIMIZED);
    if (overlayMode_) {
        // restoreRect_ came from GetWindowRect, in screen coordinates, and
        // workspace coordinates are those less where the main screen's work
        // area begins
        RECT work = {};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        normal = restoreRect_;
        OffsetRect(&normal, -work.left, -work.top);
        maximised = false;
    }
    if (normal.right - normal.left < 100 || normal.bottom - normal.top < 100) return;
    // ...and the overlay's own place, screen coordinates, where it stands
    // if it is up
    POINT overlayAt = overlayPlace_;
    bool overlayKnown = overlayPlaceKnown_;
    RECT now = {};
    if (overlayMode_ && GetWindowRect(hwnd_, &now)) {
        overlayAt = {now.left, now.top};
        overlayKnown = true;
    }
    std::ofstream out(AppPaths::file(WINDOW_FILE), std::ios::trunc);
    if (!out.is_open()) return;
    out << "# Bedrock: where the window was when it was last closed. Delete the" << std::endl;
    out << "# file and it opens where Windows puts a new window again." << std::endl;
    out << "left=" << normal.left << std::endl;
    out << "top=" << normal.top << std::endl;
    out << "right=" << normal.right << std::endl;
    out << "bottom=" << normal.bottom << std::endl;
    out << "maximised=" << (maximised ? 1 : 0) << std::endl;
    out << "rail=1" << std::endl;   // (the width is the rail's and the page's)
    if (overlayKnown) {
        out << "overlay_left=" << overlayAt.x << std::endl;
        out << "overlay_top=" << overlayAt.y << std::endl;
    }
    out << "overlay_rows=" << (overlayOreRows_ ? 1 : 0) << std::endl;
    out << "overlay_zoom=" << (int)std::lround(overlayZoom_ * 100) << std::endl;
    out << "overlay_text=" << (int)std::lround(overlayText_ * 100) << std::endl;
    out << "overlay_opacity=" << overlayOpacity_ << std::endl;
}

int MinerGUI::restoreWindowPlace() {
    std::ifstream in(AppPaths::file(WINDOW_FILE));
    if (!in.is_open()) return SW_SHOW;
    RECT normal = {0, 0, 0, 0};
    int seen = 0, overlaySeen = 0;
    bool maximised = false;
    bool rail = false;
    POINT overlayAt = {};
    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const long value = std::strtol(line.c_str() + eq + 1, nullptr, 10);
        if (key == "left") { normal.left = value; seen++; }
        else if (key == "top") { normal.top = value; seen++; }
        else if (key == "right") { normal.right = value; seen++; }
        else if (key == "bottom") { normal.bottom = value; seen++; }
        else if (key == "maximised") maximised = value != 0;
        else if (key == "rail") rail = value != 0;
        else if (key == "overlay_left") { overlayAt.x = value; overlaySeen++; }
        else if (key == "overlay_top") { overlayAt.y = value; overlaySeen++; }
        else if (key == "overlay_rows") overlayOreRows_ = value != 0;
        else if (key == "overlay_zoom") overlayZoom_ = std::clamp(value / 100.0f, OVERLAY_ZOOM_MIN, OVERLAY_ZOOM_MAX);
        else if (key == "overlay_text") overlayText_ = std::clamp(value / 100.0f, OVERLAY_TEXT_MIN, OVERLAY_TEXT_MAX);
        else if (key == "overlay_opacity") overlayOpacity_ = std::clamp((int)value, OVERLAY_OPACITY_MIN, 100);
    }
    // the overlay's place is checked against the screens when it opens
    if (overlaySeen == 2) {
        overlayPlace_ = overlayAt;
        overlayPlaceKnown_ = true;
    }
    if (seen < 4 || normal.right - normal.left < 100 || normal.bottom - normal.top < 100) {
        return SW_SHOW;
    }
    // A window kept before the rail was there: as much wider as the rail,
    // so the page keeps the width it had
    if (!rail) normal.right += scale(RAIL_W);

    // Only onto a screen that is still there. A monitor switched off, a
    // headset session over, a desk rearranged - and a window put back where it
    // was would open where nobody can reach it. What has to be on a screen is
    // the top edge, because that is what a window is dragged by.
    RECT work = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    RECT onScreen = normal;
    OffsetRect(&onScreen, work.left, work.top);
    const POINT grip = {(onScreen.left + onScreen.right) / 2, onScreen.top + 12};
    if (!MonitorFromPoint(grip, MONITOR_DEFAULTTONULL)) return SW_SHOW;

    WINDOWPLACEMENT wp = {sizeof(wp)};
    if (!GetWindowPlacement(hwnd_, &wp)) return SW_SHOW;
    wp.rcNormalPosition = normal;
    wp.showCmd = SW_HIDE;
    wp.flags = 0;
    // Twice. Landing on a screen of another DPI makes the window rescale itself
    // on arrival (WM_DPICHANGED), and the second call puts the size it was
    // closed at back on top of that.
    SetWindowPlacement(hwnd_, &wp);
    SetWindowPlacement(hwnd_, &wp);
    return maximised ? SW_SHOWMAXIMIZED : SW_SHOW;
}

void MinerGUI::hide() {
    ShowWindow(hwnd_, SW_HIDE);
}

void MinerGUI::setRefineryOrders(std::vector<RefineryOrder> orders) {
    refineryOrders_ = std::move(orders);
    if (refinery_) InvalidateRect(refinery_, nullptr, FALSE);
    keepRefineryBadge();
}

void MinerGUI::setRefineryWorkloads(std::map<std::string, RefineryWorkload> workloads) {
    refineryWorkloads_ = std::move(workloads);
    if (refinery_) InvalidateRect(refinery_, nullptr, FALSE);
}

void MinerGUI::setRefineryShare(bool on, bool available) {
    refineryShareOn_ = on;
    refineryShareAvailable_ = available;
    if (refinery_) InvalidateRect(refinery_, nullptr, FALSE);
}

bool MinerGUI::refineryShown() const {
    return refinery_ && IsWindowVisible(refinery_);
}

int MinerGUI::refineryDoneCount() const {
    const long long now = (long long)std::time(nullptr);
    int done = 0;
    for (const RefineryOrder& o : refineryOrders_) done += o.due <= now ? 1 : 0;
    return done;
}

void MinerGUI::keepRefineryBadge() {
    const int done = refineryDoneCount();
    if (done != refineryDoneShown_) {
        refineryDoneShown_ = done;
        if (btnRefinery_) InvalidateRect(btnRefinery_, nullptr, FALSE);
        railRepaint();   // ...and the rail's
    }
    if (!hwnd_) return;
    if (done < (int)refineryOrders_.size()) {
        SetTimer(hwnd_, TIMER_REFINERY_DONE, 15000, nullptr);
    } else {
        KillTimer(hwnd_, TIMER_REFINERY_DONE);
    }
}

void MinerGUI::setTrades(std::vector<Trade> trades) {
    trades_ = std::move(trades);
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
}

void MinerGUI::setUexPrices(bool enabled, std::shared_ptr<const UexPrices> prices, long long fetchedAt,
                            const std::string& note) {
    uexEnabled_ = enabled;
    uexPrices_ = std::move(prices);
    uexFetchedAt_ = fetchedAt;
    uexNote_ = note;
    keepPlanPulse();
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
}

// The red row's beat, the reader's 600 ms: only while the Ore Finder is open
// and there are prices to have picked the ore by. A picture holds it still
// (setPlanPulseForShot).
void MinerGUI::keepPlanPulse() {
    if (!planner_) return;
    if (plannerVisible_ && uexEnabled_ && uexPrices_ && !uexPrices_->empty() && !headless_) {
        SetTimer(planner_, TIMER_PLAN_PULSE, 600, nullptr);
    } else {
        KillTimer(planner_, TIMER_PLAN_PULSE);
        planPulse_ = false;
    }
}

void MinerGUI::setPlanPulseForShot(bool on) {
    planPulse_ = on;
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
}

void MinerGUI::setUexAccount(const UexAccount& account) {
    uexAccount_ = account;
    // a key kept after Paste key: the next window asks whether to report prices
    for (UexCardView* view : {&uexCard_, &uexWelcome_}) {
        if (view->step == 1 && view->keyChangesAtPaste >= 0 && account.keyChanges > view->keyChangesAtPaste &&
            !account.keyEnd.empty()) {
            view->keyChangesAtPaste = -1;
            view->step = account.on ? 1 : 3;
        }
    }
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
    if (hwnd_ && uexWelcome_.step) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::openUexCardForShot(int step) {
    uexCard_.step = step;
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
}

void MinerGUI::setUexMarket(const std::string& ore, std::shared_ptr<const std::vector<UexListing>> listings,
                            long long fetchedAt, const std::string& note) {
    MarketEntry& entry = uexMarket_[ore];
    if (listings) {
        entry.listings = std::move(listings);
        entry.fetchedAt = fetchedAt;
    }
    entry.note = note;
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
    // ...and the rock view, whose line may now have something to say
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::setUexThreads(std::shared_ptr<const UexThreads> threads) {
    uexThreads_ = std::move(threads);
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
}

void MinerGUI::openUexTabForShot(const char* ore, const char* gem) {
    if (ore) {
        plannerUex_ = true;
        plannerByPlace_ = false;
        plannerMineral_ = ore;
        plannerGem_ = gem ? gem : "";
        plannerPlace_.clear();
    } else {
        plannerUex_ = false;
    }
    if (planner_) InvalidateRect(planner_, nullptr, FALSE);
}

bool MinerGUI::trackHover(HWND hwnd, POINT& slot, LPARAM lParam) {
    const POINT at = {(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)};
    // Ask Windows to say when the mouse leaves, or the last row stays lit
    // after the pointer has gone somewhere else entirely.
    TRACKMOUSEEVENT leave = {sizeof(leave), TME_LEAVE, hwnd, 0};
    TrackMouseEvent(&leave);
    if (slot.x >= 0 && std::abs(at.y - slot.y) < 3 && std::abs(at.x - slot.x) < 6) {
        slot = at;
        return false;
    }
    slot = at;
    InvalidateRect(hwnd, nullptr, FALSE);
    return true;
}

void MinerGUI::clearHover(HWND hwnd, POINT& slot) {
    if (slot.x < 0) return;
    slot = {-1, -1};
    InvalidateRect(hwnd, nullptr, FALSE);
}

bool MinerGUI::processMessages() {
    ensureHotkeys();
    MSG msg;
    while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            isOpen_ = false;
            return false;
        }

        // The system-wide hotkey arrives as a thread message, so it is caught
        // here rather than in the window procedure
        if (msg.message == WM_HOTKEY && msg.wParam == HOTKEY_KEEP_RECORDING) {
            if (keepRecordingCallback_) keepRecordingCallback_();
            continue;
        }
        if (msg.message == WM_HOTKEY && msg.wParam == HOTKEY_SNAPSHOT) {
            if (snapshotCallback_) snapshotCallback_();
            continue;
        }
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
        if (msg.message == WM_HOTKEY && msg.wParam == HOTKEY_SESSION_RECORDING) {
            if (sessionRecordingCallback_) sessionRecordingCallback_();
            continue;
        }
#endif

        // Ctrl+V inside the notebook, when what is on the clipboard is a
        // PICTURE. Text paste is left alone - that is the rich edit control's
        // own business - but a bitmap has nowhere to go in a plain text note
        // and would otherwise be dropped silently. A clipboard holding both is
        // text: text is what was copied.
        if (msg.message == WM_KEYDOWN && msg.wParam == 'V' && notes_ &&
            (GetKeyState(VK_CONTROL) & 0x8000) &&
            (msg.hwnd == notes_ || msg.hwnd == notesEdit_) && noteIndex_ >= 0 &&
            !IsClipboardFormatAvailable(CF_UNICODETEXT) &&
            (IsClipboardFormatAvailable(CF_DIB) || IsClipboardFormatAvailable(CF_HDROP))) {
            pasteIntoOpenNote();
            continue;
        }

        // The notebook's boxes: Enter and Esc mean "done" and "drop it" to the
        // window, and a plain edit control would swallow both
        if (msg.message == WM_KEYDOWN && notesName_ && msg.hwnd == notesName_) {
            if (msg.wParam == VK_RETURN) {
                commitNaming();
                continue;
            }
            if (msg.wParam == VK_ESCAPE) {
                nameMode_ = 0;
                ShowWindow(notesName_, SW_HIDE);
                SetFocus(notes_);
                InvalidateRect(notes_, nullptr, TRUE);
                continue;
            }
        }
        // The suggestion list answers to the keyboard while it is up
        // The wheel goes to whatever holds the focus, which is the note, not
        // the list - so the list gets its turn here, while it is under the
        // pointer. Without this there is no reaching entry 23 with a mouse.
        if (msg.message == WM_MOUSEWHEEL && suggesting() && notesSuggest_) {
            RECT listRc = {};
            GetWindowRect(notesSuggest_, &listRc);
            if (PtInRect(&listRc, msg.pt)) {
                moveSuggestion(GET_WHEEL_DELTA_WPARAM(msg.wParam) > 0 ? -3 : 3, false);
                continue;
            }
        }
        if (msg.message == WM_KEYDOWN && notesEdit_ && msg.hwnd == notesEdit_ && suggesting()) {
            if (msg.wParam == VK_RETURN) {
                acceptSuggestion();
                continue;
            }
            if (msg.wParam == VK_ESCAPE) {
                hideSuggestions();
                continue;
            }
            if (msg.wParam == VK_DOWN || msg.wParam == VK_UP) {
                moveSuggestion(msg.wParam == VK_DOWN ? 1 : -1, true);
                continue;
            }
            if (msg.wParam == VK_NEXT || msg.wParam == VK_PRIOR) {
                moveSuggestion(msg.wParam == VK_NEXT ? SUGGEST_ROWS : -SUGGEST_ROWS, false);
                continue;
            }
        }
        if (msg.message == WM_KEYDOWN && notesEdit_ && msg.hwnd == notesEdit_) {
            // Ctrl+A is not built into a plain edit control
            if (msg.wParam == 'A' && (GetKeyState(VK_CONTROL) & 0x8000)) {
                SendMessageW(notesEdit_, EM_SETSEL, 0, -1);
                continue;
            }
            if (msg.wParam == VK_ESCAPE) {
                saveNote();
                SetFocus(notes_);
                continue;
            }
        }

        // The window has two fields that are painted rather than built out of
        // an edit control: the ore search, and the crafted-% box in the
        // loadout card. While either has the cursor, every key belongs to it.
        // Two things below would otherwise eat it: the shortcuts (B would open
        // the blueprints in the middle of typing "Beryl"), and IsDialogMessage,
        // which takes a bare key on a plain window for a mnemonic, answers
        // "handled", and so TranslateMessage never runs and no WM_CHAR ever
        // reaches the window at all. Giving a field the focus is not enough -
        // the key never gets as far as the focus - so every painted field has
        // to be listed here.
        //
        // Esc and Enter still arrive either way: the window procedure closes
        // the list and leaves the field on them.
        //
        // The Feedback page's two fields likewise - and while one of them
        // has the caret, a key that goes to one of the window's own buttons
        // (Live, clicked in the middle of a sentence, has the focus then) is
        // the field's as well: the caret says where the letters go, and Q is
        // not to quit the app with a message half written.
        if (feedbackTyping() && msg.hwnd != hwnd_ &&
            (msg.message == WM_KEYDOWN || msg.message == WM_KEYUP || msg.message == WM_CHAR ||
             msg.message == WM_SYSKEYDOWN)) {
            // (the header's buttons only: the tools' windows have the main
            // window for their parent too, and their keys are their own)
            for (HWND button : {btnLiveMode_, btnPlan_, btnCraft_, btnNotes_, btnKeys_, btnOverlay_, btnRefinery_,
                                btnAbout_, btnSettings_, btnPlugins_}) {
                if (!button || button != msg.hwnd) continue;
                SetFocus(hwnd_);
                msg.hwnd = hwnd_;
                break;
            }
        }
        // Edit ship's two lists likewise, while one is down: Esc closes the
        // list there, and IsDialogMessage would make it IDCANCEL, which
        // closes Bedrock.
        const bool typingHere = (lookingOpen_ || datarunnerOpen_ ||
                                 editShipTakesKeys(loadoutOpen_, craftedEditing_, nameEditing_, modulePicker_,
                                                   laserPickerOpen_) ||
                                 (pluginPageUp() && !pluginTyping_.empty()) || feedbackTyping()) &&
            msg.hwnd == hwnd_ &&
            (msg.message == WM_KEYDOWN || msg.message == WM_KEYUP ||
             msg.message == WM_CHAR || msg.message == WM_SYSKEYDOWN);

        // Window-level hotkeys (skip when typing into an edit control)

        if (!typingHere && msg.message == WM_KEYDOWN &&
            (msg.hwnd == hwnd_ || GetParent(msg.hwnd) == hwnd_)) {
            // The first start's UEX offer has the keys while it is up: Esc
            // skips it, and no other key opens anything behind it
            if (uexWelcome_.step) {
                if (msg.wParam == VK_ESCAPE) closeUexWelcome();
                continue;
            }
            wchar_t cls[16] = {};
            GetClassNameW(msg.hwnd, cls, 16);
            const bool inEdit = _wcsicmp(cls, L"Edit") == 0;
            // An amount being typed is an edit field in all but name:
            // these shortcuts run BEFORE the window sees the key, so
            // without this a stray letter opens another window in the
            // middle of entering a figure.
            const bool inAmount = (refineryTyping_ >= 0 && msg.hwnd == refinery_) ||
                                  (settingsTyping_ && msg.hwnd == settings_);

            if (!inEdit && !inAmount) {
                switch (msg.wParam) {
                    case 'L':
                        SendMessage(hwnd_, WM_COMMAND, MAKEWPARAM(ID_BTN_LIVEMODE, BN_CLICKED),
                                    (LPARAM)btnLiveMode_);
                        continue;
                    case 'O':
                        SendMessage(hwnd_, WM_COMMAND, MAKEWPARAM(ID_BTN_OVERLAY, BN_CLICKED),
                                    (LPARAM)btnOverlay_);
                        continue;
                    case VK_F1:
                        showKeys(!keysOpen_);
                        continue;
                    // ...in the overlay its text alone: its size is the
                    // grip's, so the two are each the player's to set
                    case VK_OEM_PLUS:
                    case VK_ADD:
                        if (GetKeyState(VK_CONTROL) & 0x8000) {
                            if (overlayMode_) stepOverlayText(1);
                            else stepUiScale(1);
                            continue;
                        }
                        break;
                    case VK_OEM_MINUS:
                    case VK_SUBTRACT:
                        if (GetKeyState(VK_CONTROL) & 0x8000) {
                            if (overlayMode_) stepOverlayText(-1);
                            else stepUiScale(-1);
                            continue;
                        }
                        break;
                    case '0':
                        if (GetKeyState(VK_CONTROL) & 0x8000) {
                            if (overlayMode_) setOverlayText(1.0f);
                            else setUiScale(100);
                            continue;
                        }
                        break;
                    case VK_DOWN:
                    case VK_UP:
                    case VK_NEXT:
                    case VK_PRIOR:
                    case VK_HOME:
                    case VK_END:
                        // The keys that mean the same as the wheel, while the
                        // card is up; they do their usual work otherwise
                        if (whatsNewOpen_) {
                            const float page = whatsNewView_ - scaleF(24);
                            if (msg.wParam == VK_HOME) scrollWhatsNew(-whatsNewContent_);
                            else if (msg.wParam == VK_END) scrollWhatsNew(whatsNewContent_);
                            else if (msg.wParam == VK_NEXT) scrollWhatsNew(page);
                            else if (msg.wParam == VK_PRIOR) scrollWhatsNew(-page);
                            else scrollWhatsNew(msg.wParam == VK_DOWN ? scaleF(40) : -scaleF(40));
                            continue;
                        }
                        break;
                    case VK_ESCAPE:
                        if (whatsNewOpen_) {
                            showWhatsNew(false);
                            continue;
                        }
                        if (keysOpen_) {
                            showKeys(false);
                            continue;
                        }
                        if (aboutOpen_) {
                            showAbout(false);
                            continue;
                        }
                        // Edit ship as well; a list down or a field being
                        // typed in on it takes Esc first (typingHere)
                        if (loadoutOpen_) {
                            showLoadout(false);
                            continue;
                        }
                        break;
                    case 'B':
                        toggleCrafting();
                        continue;
                    case 'G':
                        toggleGrind();
                        continue;
                    case 'N':
                        toggleNotes();
                        continue;
                    case 'F':
                        togglePlanner();
                        continue;
                    case 'R':
                        toggleRefinery();
                        continue;
                    case 'Q':
                        PostMessage(hwnd_, WM_CLOSE, 0, 0);
                        continue;
                }
            }
        }

        if (!typingHere && IsDialogMessage(hwnd_, &msg)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return isOpen_;
}

bool MinerGUI::isOpen() const {
    return isOpen_;
}

// The overlay is kept out of screen captures while the scan runs, and only
// then: with live mode off Bedrock captures nothing it could see itself in,
// and a window kept out shows in Virtual Desktop's stream as "Protected
// content blocked". What keeping it out costs the compositor has not been
// measured.
void MinerGUI::keepOutOfCaptures() {
#ifdef _WIN32
    if (hwnd_) SetWindowDisplayAffinity(hwnd_, overlayMode_ && liveModeActive_ ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE);
#endif
}

void MinerGUI::setLiveModeActive(bool active) {
    liveModeActive_ = active;
    keepOutOfCaptures();
    SetWindowTextW(btnLiveMode_, active ? L"Live on" : L"Live off");
    if (active) {
        SetTimer(hwnd_, 1, 600, nullptr);
    } else {
        KillTimer(hwnd_, 1);
        pulseOn_ = false;
    }
    InvalidateRect(hwnd_, nullptr, TRUE);
    InvalidateRect(btnLiveMode_, nullptr, TRUE);
}

void MinerGUI::setSystemChangedCallback(SystemChangedCallback callback) {
    systemChangedCallback_ = callback;
}

void MinerGUI::setLiveModeCallback(LiveModeCallback callback) {
    liveModeCallback_ = callback;
}

void MinerGUI::setManualAnalyzeCallback(ManualAnalyzeCallback callback) {
    manualAnalyzeCallback_ = callback;
}

void MinerGUI::setScanRequestedCallback(ScanRequestedCallback callback) {
    scanRequestedCallback_ = callback;
}

void MinerGUI::setTrackModeCallback(TrackModeCallback callback) {
    trackModeCallback_ = callback;
}

void MinerGUI::setTrackingStatus(bool enabled, bool locked, int x, int y) {
    const bool changed = (enabled != trackEnabled_) || (locked != trackLocked_) ||
                         (x != trackX_) || (y != trackY_);
    const bool enabledChanged = enabled != trackEnabled_;
    trackEnabled_ = enabled;
    trackLocked_ = locked;
    trackX_ = x;
    trackY_ = y;
    (void)enabledChanged;
    if (changed) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

// The classes are registered with RegisterClassExW, so the default handling
// has to be the W variant too: plain DefWindowProc without UNICODE defined is
// DefWindowProcA, which reads the wide title "S\0i\0g..." as ANSI and leaves
// only the "S" on the taskbar.
LRESULT CALLBACK MinerGUI::WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) {
        // Bind hwnd_ during CreateWindowEx (first messages arrive before it returns)
        if (!g_guiInstance->hwnd_ && hwnd) {
            g_guiInstance->hwnd_ = hwnd;
        }
        return g_guiInstance->handleMessage(hwnd, uMsg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

LRESULT MinerGUI::handleMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            onPaint(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE:
            if (moduleScrollDrag_) {
                // The thumb was taken at moduleScrollDragY_ with the list at
                // moduleScrollDragScroll_. The same travel that paints the
                // thumb carries the rows, so it stays under the pointer.
                const float py = (float)(short)HIWORD(lParam);
                const float travel = moduleScrollTrack_.Height - moduleScrollThumb_.Height;
                if (travel > 1.0f && moduleListMax_ > 0) {
                    int next = moduleScrollDragScroll_ +
                               (int)std::lround((py - moduleScrollDragY_) / travel * (float)moduleListMax_);
                    if (next < 0) next = 0;
                    if (next > moduleListMax_) next = moduleListMax_;
                    if (next != moduleListScroll_) {
                        moduleListScroll_ = next;
                        InvalidateRect(hwnd, nullptr, FALSE);
                    }
                }
                return 0;
            }
            if (gripDragging_) {
                dragOverlayGrip();
                return 0;
            }
            // the button held down in a field of the Feedback page: what
            // the pointer passes is marked
            if (fbDragging_) {
                dragFeedback(hwnd, (float)((short)LOWORD(lParam) - railWidth()), (float)(short)HIWORD(lParam));
                return 0;
            }
            trackHover(hwnd, hoverMain_, lParam);
            break;
        case WM_LBUTTONUP:
            if (moduleScrollDrag_) {
                ReleaseCapture();   // WM_CAPTURECHANGED ends the drag
                return 0;
            }
            if (gripDragging_) {
                ReleaseCapture();   // WM_CAPTURECHANGED ends the drag
                return 0;
            }
            if (fbDragging_) {
                fbDragging_ = false;
                if (GetCapture() == hwnd) ReleaseCapture();
                return 0;
            }
            break;
        case WM_CAPTURECHANGED:
            fbDragging_ = false;
            if (moduleScrollDrag_) {
                moduleScrollDrag_ = false;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            if (gripDragging_) {
                // the size it was left at, kept; the fit takes its height on
                gripDragging_ = false;
                keepOverlayPlace();
                saveWindowPlace();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            break;
        case WM_SETCURSOR:
            if (overlayMode_ && LOWORD(lParam) == HTCLIENT) {
                POINT at = {};
                GetCursorPos(&at);
                ScreenToClient(hwnd, &at);
                if (overGrip(at.x, at.y)) {
                    SetCursor(LoadCursor(nullptr, IDC_SIZENWSE));
                    return TRUE;
                }
            }
            // over a field of the Feedback page, the text's own pointer
            if (feedbackPageUp() && LOWORD(lParam) == HTCLIENT &&
                !(keysOpen_ || aboutOpen_ || backupOpen_ || whatsNewOpen_ || uexWelcome_.step)) {
                POINT at = {};
                GetCursorPos(&at);
                ScreenToClient(hwnd, &at);
                const float px = (float)(at.x - railWidth()), py = (float)at.y;
                if (fbDragging_ || fbTextRect_.Contains(px, py) || fbNameRect_.Contains(px, py)) {
                    SetCursor(LoadCursor(nullptr, IDC_IBEAM));
                    return TRUE;
                }
            }
            break;
        // The Feedback page's caret shows while the window has the keys
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            if (feedbackPage_ && !headless_) {
                fbCaretOn_ = uMsg == WM_SETFOCUS;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            break;
        case WM_MOUSELEAVE:
            clearHover(hwnd, hoverMain_);
            return 0;

        case WM_ERASEBKGND:
            return 1;   // everything is painted in onPaint (double-buffered)

        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (dis->CtlType == ODT_BUTTON) {
                drawOwnerButton(dis);
                return TRUE;
            }
            break;
        }

        // An owner-drawn button clears itself in this brush before it is
        // drawn - Windows' own is a light grey (240, 240, 240), and the
        // overlay's Rows was a light grey box in a picture of it. It clears
        // nothing now: drawOwnerButton paints all of it.
        case WM_CTLCOLORBTN:
            return (LRESULT)GetStockObject(NULL_BRUSH);

        case WM_CTLCOLOREDIT: {
            HDC hdcEdit = (HDC)wParam;
            SetTextColor(hdcEdit, CR_EDIT_TEXT);
            SetBkColor(hdcEdit, CR_EDIT_BG);
            return (LRESULT)editBrush_;
        }

        case WM_COMMAND: {
            const int wmId = LOWORD(wParam);

            if (wmId == ID_BTN_LIVEMODE) {
                liveModeActive_ = !liveModeActive_;
                setLiveModeActive(liveModeActive_);
                if (liveModeCallback_) {
                    liveModeCallback_(liveModeActive_);
                }
            }
            else if (wmId == ID_BTN_NOTES) {
                toggleNotes();
            }
            else if (wmId == ID_BTN_REFINERY) {
                toggleRefinery();
            }
            else if (wmId == ID_BTN_ABOUT) {
                aboutCopied_ = false;
                showAbout(!aboutOpen_);
            }
            else if (wmId == ID_BTN_SETTINGS) {
                toggleSettings();
            }
            else if (wmId == ID_BTN_PLUGINS) {
                togglePlugins();
            }
            else if (wmId == ID_BTN_KEYS) {
                showKeys(!keysOpen_);
            }
            else if (wmId == ID_BTN_CRAFT) {
                toggleCrafting();
            }
            else if (wmId == ID_BTN_PLAN) {
                togglePlanner();
            }
            else if (wmId == ID_BTN_OVERLAY) {
                toggleOverlayMode();
            }
            else if (wmId == ID_BTN_ORE_ROWS) {
                setOverlayOreRows(!overlayOreRows_);
            }
            else if (wmId == IDCANCEL) {
                PostMessage(hwnd, WM_CLOSE, 0, 0);
            }
            return 0;
        }

        case WM_CHAR: {
            // The Feedback page: what is typed goes into the field with the
            // caret, and nowhere else
            if (feedbackTyping()) {
                feedbackChar(hwnd, wParam);
                return 0;
            }
            // The Datarunner's card: a figure typed into a value, letters
            // narrowing a list, Esc letting go of either - or of the card
            if (datarunnerOpen_) {
                datarunnerChar((wchar_t)wParam);
                return 0;
            }
            // A plugin's page: a search or a counter being typed into
            if (pluginPageUp() && pluginChar(hwnd, (wchar_t)wParam)) return 0;
            // The loadout's title being typed over: what the player calls
            // this ship. Enter or Tab keeps it, Esc leaves the old name;
            // while the name stands marked, a letter types over it whole
            // and Backspace takes it all.
            if (loadoutOpen_ && nameEditing_) {
                const wchar_t c = (wchar_t)wParam;
                if (c == VK_BACK) {
                    if (nameSelected_) nameEntry_.clear();
                    else if (!nameEntry_.empty()) nameEntry_.pop_back();
                    nameSelected_ = false;
                } else if (c == VK_RETURN || c == VK_TAB) {
                    endNameEditing(true);
                } else if (c == VK_ESCAPE) {
                    endNameEditing(false);
                } else if (c >= L' ' && (nameSelected_ || nameEntry_.size() < 32)) {
                    if (nameSelected_) nameEntry_.clear();
                    nameSelected_ = false;
                    nameEntry_ += c;
                } else {
                    break;
                }
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // The open module field. Whatever is typed is a substring of the
            // name or of a figure, and the list below keeps the matches.
            // Esc still arrives as a key, and closes the list there.
            if (loadoutOpen_ && modulePicker_ >= 0) {
                const wchar_t c = (wchar_t)wParam;
                if (c == VK_BACK) {
                    if (!moduleFilter_.empty()) moduleFilter_.pop_back();
                } else if (c >= L' ' && moduleFilter_.size() < 32) {
                    moduleFilter_ += c;
                } else {
                    return 0;
                }
                moduleListScroll_ = 0;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // The crafted-bonus field, while it has the cursor. Digits, one
            // point, and a leading minus - a crafted head can come out worse
            // than stock, and refusing to type that would be a lie about what
            // the bench can do.
            if (loadoutOpen_ && craftedEditing_) {
                const wchar_t c = (wchar_t)wParam;
                if (c == VK_BACK) {
                    if (!craftedEntry_.empty()) craftedEntry_.pop_back();
                } else if (c == VK_RETURN || c == VK_TAB) {
                    craftedEditing_ = false;
                } else if ((c >= L'0' && c <= L'9') ||
                           (c == L'.' && craftedEntry_.find('.') == std::string::npos) ||
                           (c == L'-' && craftedEntry_.empty())) {
                    if (craftedEntry_.size() < 8) craftedEntry_ += (char)c;
                } else {
                    break;
                }
                loadout_.craftedPower = craftedEntry_.empty() ? 0.0f
                                                             : (float)std::atof(craftedEntry_.c_str());
                saveLoadout();
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            // Only while the ore list is down: typing narrows it
            if (!lookingOpen_) break;
            const wchar_t c = (wchar_t)wParam;
            if (c == VK_BACK) {
                if (!lookingSearch_.empty()) lookingSearch_.pop_back();
            } else if (c >= L' ' && lookingSearch_.size() < 24) {
                lookingSearch_ += c;
            } else {
                break;
            }
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }

        case WM_KEYDOWN:
            // The Feedback page's fields: every key is theirs while one has
            // the caret, taken or not - none is a shortcut then
            if (feedbackTyping()) {
                feedbackKey(hwnd, wParam);
                return 0;
            }
            if (loadoutOpen_ && (modulePicker_ >= 0 || laserPickerOpen_) && wParam == VK_ESCAPE) {
                if (modulePicker_ >= 0) {
                    modulePicker_ = -1;
                    moduleFilter_.clear();
                    if (moduleScrollDrag_) ReleaseCapture();
                } else laserPickerOpen_ = false;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            if (lookingOpen_ && (wParam == VK_ESCAPE || wParam == VK_RETURN)) {
                setLookingOpen(false);
                return 0;
            }
            // The title marked whole: an arrow, Home or End lets go of the
            // mark with the caret after the name, Del takes it all
            if (loadoutOpen_ && nameEditing_ && nameSelected_ &&
                (wParam == VK_LEFT || wParam == VK_RIGHT || wParam == VK_HOME || wParam == VK_END ||
                 wParam == VK_DELETE)) {
                if (wParam == VK_DELETE) nameEntry_.clear();
                nameSelected_ = false;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            if (pluginPageUp() && !(keysOpen_ || aboutOpen_ || backupOpen_ || whatsNewOpen_ || uexWelcome_.step) &&
                pluginKey(hwnd, wParam)) {
                return 0;
            }
            break;

        case WM_MOUSEWHEEL:
            // The module list, while it is down: the wheel moves its rows,
            // one a notch. Elsewhere the wheel reads the what's-new
            // card, or scrolls the Datarunner's card, a plugin's page, the
            // Gear page's list.
            if (loadoutOpen_ && modulePicker_ >= 0) {
                moduleListScroll_ -= GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
                if (moduleListScroll_ < 0) moduleListScroll_ = 0;
                if (moduleListScroll_ > moduleListMax_) moduleListScroll_ = moduleListMax_;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (whatsNewOpen_) {
                scrollWhatsNew(-GET_WHEEL_DELTA_WPARAM(wParam) / (float)WHEEL_DELTA * scaleF(56));
                return 0;
            }
            if (datarunnerOpen_) {
                // its introduction: the wheel takes over from it
                if (drIntro_) {
                    stopDatarunnerIntro();
                    drIntroScroll_ -= GET_WHEEL_DELTA_WPARAM(wParam) / (float)WHEEL_DELTA * scaleF(48);
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                drScroll_ -= GET_WHEEL_DELTA_WPARAM(wParam) / (float)WHEEL_DELTA * scaleF(48);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            // ...and on a plugin's page its pane, as in their own window
            if (pluginPageUp() && !(keysOpen_ || aboutOpen_ || backupOpen_ || uexWelcome_.step)) {
                const int notches = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
                pluginScroll_ = (std::max)(0.0f, pluginScroll_ - (float)notches * scaleF(56));
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            // ...and on the Gear page its list (held to its length as it is
            // drawn), unless a sheet or the ship's list lies over it
            if (gearPageUp() &&
                !(keysOpen_ || aboutOpen_ || backupOpen_ || uexWelcome_.step || loadoutOpen_ || shipPickerOpen_)) {
                gearScroll_ = (std::max)(0.0f, gearScroll_ - GET_WHEEL_DELTA_WPARAM(wParam) / (float)WHEEL_DELTA *
                                                                 scaleF(56));
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            // ...and on the Feedback page a message longer than its field
            if (feedbackPageUp() && !(keysOpen_ || aboutOpen_ || backupOpen_ || uexWelcome_.step)) {
                wheelFeedback(hwnd, GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA);
                return 0;
            }
            break;

        case WM_RBUTTONDOWN: {
            // The only thing the right button does anywhere in the window:
            // empty the module slot under it. The list is how a slot is
            // filled; this is how one is cleared without opening the list.
            if (!loadoutOpen_) break;
            // (left of the page the rail, which has nothing for it)
            const int rw = phoneTapping_ ? 0 : railWidth();
            if ((short)LOWORD(lParam) < rw) break;
            const float px = (float)((short)LOWORD(lParam) - rw);
            const float py = (float)(short)HIWORD(lParam);
            for (const auto& hit : loadoutHits_) {
                if (hit.kind != 9 || !hit.rect.Contains(px, py)) continue;
                setSlotModule(hit.value, nullptr);
                storeHead();
                saveLoadout();
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            break;
        }

        case WM_LBUTTONDOWN: {
            // The rail, left of the page; the page's own pieces lie the
            // rail's width further right than they are drawn (onPaint).
            // (A tap from the phone is on its picture, which has no rail.)
            if (!phoneTapping_ && railShown()) {
                const int rw = railWidth();
                const int cx = (short)LOWORD(lParam), cy = (short)HIWORD(lParam);
                if (cx < rw) {
                    for (const RailHit& hit : railHits_) {
                        if (!hit.rect.Contains((float)cx, (float)cy)) continue;
                        const RailHit picked = hit;   // (the rail is drawn anew under it)
                        railPick(picked.item, picked.id);
                        return 0;
                    }
                    // beside its items: a click beside everything on the
                    // page, which takes a card or a list away as one does
                    lParam = MAKELPARAM(-1, cy);
                } else {
                    lParam = MAKELPARAM(cx - rw, cy);
                }
            }
            // The first start's UEX offer before anything: its buttons, and a
            // click off it skips it. (A tap from the phone is on the page
            // under it: the phone's picture has the page, the offer is
            // answered at the PC, where the browser and the clipboard are.)
            if (uexWelcome_.step && !phoneTapping_) {
                const float wx = (float)(short)LOWORD(lParam);
                const float wy = (float)(short)HIWORD(lParam);
                for (const auto& hit : uexWelcome_.hits) {
                    if (!hit.rect.Contains(wx, wy)) continue;
                    pressUexCard(hit.action, uexWelcome_, hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (!uexWelcome_.rect.Contains(wx, wy)) closeUexWelcome();
                return 0;
            }
            // The Datarunner's card: what lies on top first (a dropped list);
            // a click beside a list or a figure being typed lets go of it.
            // (Not in the phone's picture, as the UEX offer above.)
            if (datarunnerOpen_ && !phoneTapping_) {
                const float wx = (float)(short)LOWORD(lParam);
                const float wy = (float)(short)HIWORD(lParam);
                for (auto it = drHits_.rbegin(); it != drHits_.rend(); ++it) {
                    if (!it->rect.Contains(wx, wy)) continue;
                    const DrHit hit = *it;
                    pressDatarunner(hit, hwnd);
                    return 0;
                }
                if (drListKind_ != 0) {
                    drListKind_ = 0;
                    drListRow_ = -1;
                    drFilter_.clear();
                } else if (drEditRow_ >= 0) {
                    commitDatarunnerEdit();
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            // First of all the cards: it puts itself up, so whatever the
            // click was aimed at, getting rid of it is what was meant.
            if (whatsNewOpen_) {
                showWhatsNew(false);
                return 0;
            }
            if (keysOpen_) {
                showKeys(false);
                return 0;
            }
            if (aboutOpen_) {
                const float ax = (float)(short)LOWORD(lParam);
                const float ay = (float)(short)HIWORD(lParam);
                // The one place in the app that opens a browser, and it
                // takes a click on the line itself to do it. (A phone's
                // picture has the card's words only: a tap closes it.)
                if (!phoneTapping_ && aboutKofiHit_.Width > 0 && aboutKofiHit_.Contains(ax, ay)) {
                    ShellExecuteW(hwnd, L"open", L"https://ko-fi.com/ravaxx", nullptr, nullptr, SW_SHOWNORMAL);
                    return 0;
                }
                // Discord has no address that can be opened, so the handle
                // goes on the clipboard instead - the card says when it did
                if (!phoneTapping_ && aboutDiscordHit_.Width > 0 && aboutDiscordHit_.Contains(ax, ay)) {
                    if (OpenClipboard(hwnd)) {
                        EmptyClipboard();
                        static const wchar_t handle[] = L".ravaxx";
                        if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sizeof(handle))) {
                            if (void* p = GlobalLock(mem)) {
                                memcpy(p, handle, sizeof(handle));
                                GlobalUnlock(mem);
                                if (SetClipboardData(CF_UNICODETEXT, mem)) aboutCopied_ = true;
                                else GlobalFree(mem);
                            } else {
                                GlobalFree(mem);
                            }
                        }
                        CloseClipboard();
                    }
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                showAbout(false);
                return 0;
            }
            // A click on a probable-match row picks the mineral whose
            // locations are shown below the details
            // (A tap from the phone on its picture of the window is the
            // window's, whatever is on screen.)
            if (overlayMode_ && !phoneTapping_) {
                // The grip in the corner: a drag there grows or shrinks it
                const int px = (short)LOWORD(lParam), py = (short)HIWORD(lParam);
                if (overGrip(px, py)) {
                    gripDragging_ = true;
                    GetCursorPos(&gripFrom_);
                    GetWindowRect(hwnd, &gripFromRect_);
                    gripFromZoom_ = overlayZoom_;
                    SetCapture(hwnd);
                    return 0;
                }
                // ...except the update chip. It is the one thing this mode
                // draws that a click is meant to reach, so it is answered
                // here, above the guard that sends the rest of the window's
                // hit tests away (see drawCompact and WM_NCHITTEST). Its
                // place is the overlay's own, at its own size.
                const float ox = px / overlayZoom_;
                const float oy = py / overlayZoom_;
                if (updateHit_.Width > 0 && updateHit_.Contains(ox, oy)) {
                    updateAsked_ = true;
                    if (updateAction_) updateAction_();
                    return 0;
                }
                break;
            }
            const float px = (float)(short)LOWORD(lParam);
            const float py = (float)(short)HIWORD(lParam);
            if (backupOpen_ && !phoneTapping_) {
                // The card takes the click, whatever lies under it. It stays
                // open after either: the dialog is where the choice is made,
                // and the card is the one place with room to say how it went.
                // (Not in the phone's picture, as the UEX offer above.)
                if (backupDoHit_.Width > 0 && backupDoHit_.Contains(px, py)) {
                    backUpData();
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (restoreDoHit_.Width > 0 && restoreDoHit_.Contains(px, py)) {
                    restoreData();
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                showBackup(false);   // anywhere else closes it
                return 0;
            }
            // A plugin's page, or the plugins': theirs, as in a window of
            // their own
            if (pluginPageUp() && !phoneTapping_) {
                pluginPress(hwnd, px, py);
                return 0;
            }
            // The Gear page: its ship card and lists, and the ship's list
            // when it is down over them. (Edit ship's sheet, over it as over
            // the scan page, takes its clicks below.)
            if (gearPageUp() && !phoneTapping_ && !loadoutOpen_) {
                pressGear(hwnd, px, py);
                return 0;
            }
            // The Feedback page: its fields and Send
            if (feedbackPageUp() && !phoneTapping_) {
                pressFeedback(hwnd, px, py, (wParam & MK_SHIFT) != 0);
                return 0;
            }
            // What lies over the page takes the click before anything under
            // it: under the frosted glass the rock's heads and gadgets and the
            // footer's Backup cannot be read, and a click meant to close a list
            // or pick from it would switch a head off instead
            const bool overPage = loadoutOpen_ || placePickerOpen_ || shipPickerOpen_ || lookingOpen_;
            if (!overPage && !phoneTapping_ && backupHit_.Width > 0 && backupHit_.Contains(px, py)) {
                showBackup(true);
                return 0;
            }
            if (loadoutOpen_) {
                // The laser list lies over the card. While it is down it takes
                // the click: a head in it is fitted, and anywhere else - the
                // field included - only puts the list away. A tap in the
                // phone's picture alike: the list drops there too.
                if (laserPickerOpen_) {
                    for (const auto& hit : loadoutHits_) {
                        if (hit.kind != 0 || !hit.rect.Contains(px, py)) continue;
                        putHeadLaser(&MINING_LASERS[hit.value]);
                        craftedEntry_.clear();
                        if (loadout_.craftedPower != 0.0f) {
                            char buf[32];
                            std::snprintf(buf, sizeof(buf), "%.2f", loadout_.craftedPower);
                            craftedEntry_ = buf;
                        }
                        storeHead();
                        saveLoadout();
                        break;
                    }
                    laserPickerOpen_ = false;
                    modulePicker_ = -1;
                    moduleFilter_.clear();
                    craftedEditing_ = false;
                    endNameEditing(true);
                    removeArmed_ = false;
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                // The module list lies over the card the same way. A row
                // fills the slot the list belongs to, the bar on its right
                // moves the rows, the field the list dropped from is where
                // the filter is typed so a click there leaves it open,
                // another slot's field moves the list there, and anywhere
                // else puts it away.
                if (modulePicker_ >= 0) {
                    auto jumpScroll = [&]() {
                        const float travel = moduleScrollTrack_.Height - moduleScrollThumb_.Height;
                        if (travel <= 1.0f || moduleListMax_ <= 0) return;
                        float frac = (py - moduleScrollTrack_.Y - moduleScrollThumb_.Height * 0.5f) / travel;
                        if (frac < 0) frac = 0;
                        if (frac > 1) frac = 1;
                        moduleListScroll_ = (int)std::lround(frac * (float)moduleListMax_);
                    };
                    for (const auto& hit : loadoutHits_) {
                        if (hit.kind != 12 || !hit.rect.Contains(px, py)) continue;
                        if (phoneTapping_) {
                            jumpScroll();
                            InvalidateRect(hwnd, nullptr, FALSE);
                            return 0;
                        }
                        moduleScrollDrag_ = true;
                        moduleScrollDragScroll_ = moduleListScroll_;
                        moduleScrollDragY_ = py;
                        SetCapture(hwnd);
                        return 0;
                    }
                    for (const auto& hit : loadoutHits_) {
                        if (hit.kind != 13 || !hit.rect.Contains(px, py)) continue;
                        jumpScroll();
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    bool picked = false;
                    bool moved = false;
                    bool kept = false;
                    for (const auto& hit : loadoutHits_) {
                        if (hit.kind != 11 || !hit.rect.Contains(px, py)) continue;
                        const MiningModule* m = hit.value >= 0 && hit.value < MINING_MODULE_COUNT
                                                    ? &MINING_MODULES[hit.value]
                                                    : nullptr;
                        setSlotModule(modulePicker_, m);
                        storeHead();
                        saveLoadout();
                        picked = true;
                        break;
                    }
                    if (!picked) {
                        for (const auto& hit : loadoutHits_) {
                            if (hit.kind != 9 || !hit.rect.Contains(px, py)) continue;
                            if (hit.value == modulePicker_) {
                                kept = true;
                                SetFocus(hwnd);
                                break;
                            }
                            modulePicker_ = hit.value;
                            moduleFilter_.clear();
                            moduleListScroll_ = 0;
                            moduleListReveal_ = true;
                            moved = true;
                            SetFocus(hwnd);
                            break;
                        }
                    }
                    if (!moved && !kept) {
                        modulePicker_ = -1;
                        moduleFilter_.clear();
                    }
                    craftedEditing_ = false;
                    endNameEditing(true);
                    removeArmed_ = false;
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                for (const auto& hit : loadoutHits_) {
                    if (!hit.rect.Contains(px, py)) continue;
                    // A title being typed is kept by a click anywhere else,
                    // and Remove asks again after one
                    if (hit.kind != 6) endNameEditing(true);
                    if (hit.kind != 7) removeArmed_ = false;
                    if (hit.kind == 6) {
                        if (phoneTapping_) return 0;
                        // a click on it starts typing with the name marked;
                        // a second one lets go of the mark
                        if (!nameEditing_) startNameEditing();
                        else nameSelected_ = false;
                        craftedEditing_ = false;
                        SetFocus(hwnd);   // the letters have to land here
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    }
                    if (hit.kind == 7) {
                        if (!removeArmed_) {
                            removeArmed_ = true;
                        } else {
                            removeArmed_ = false;
                            showLoadout(false);
                            removeFit(fit_);
                        }
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    }
                    if (hit.kind == 0) {
                        putHeadLaser(&MINING_LASERS[hit.value]);
                    } else if (hit.kind == 2) {
                        pickGadget(&MINING_GADGETS[hit.value]);
                    } else if (hit.kind == 3) {
                        if (phoneTapping_) return 0;
                        craftedEditing_ = true;
                        SetFocus(hwnd);   // the digits have to land here
                    } else if (hit.kind == 8) {
                        craftedEditing_ = false;
                        modulePicker_ = -1;
                        moduleFilter_.clear();
                        laserPickerOpen_ = true;
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    } else if (hit.kind == 9) {
                        craftedEditing_ = false;
                        laserPickerOpen_ = false;
                        modulePicker_ = hit.value;
                        moduleFilter_.clear();
                        moduleListScroll_ = 0;
                        moduleListReveal_ = true;
                        SetFocus(hwnd);   // the filter is typed into the field
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    } else if (hit.kind == 4) {
                        storeHead();
                        showLoadout(false);
                        saveLoadout();
                        return 0;
                    } else if (hit.kind == 5) {
                        useHead(hit.value);
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    }
                    storeHead();
                    if (hit.kind != 3) craftedEditing_ = false;
                    saveLoadout();
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                craftedEditing_ = false;
                endNameEditing(true);
                removeArmed_ = false;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            if (rockInView_ && !overPage) {
                for (const auto& hit : rockHeadHits_) {
                    if (!hit.rect.Contains(px, py)) continue;
                    // A switch, not a choice: the heads fire together and the
                    // figure below is their sum.
                    if ((size_t)hit.index < firing_.size()) {
                        firing_[hit.index] = firing_[hit.index] ? 0 : 1;
                    }
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                for (const auto& hit : rockGadgetHits_) {
                    if (!hit.rect.Contains(px, py)) continue;
                    // One per rock: picking another replaces it, picking the
                    // one already on takes it off.
                    pickGadget(&MINING_GADGETS[hit.index]);
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
            }
            if (placePickerOpen_) {
                for (const auto& hit : placeHits_) {
                    if (!hit.rect.Contains(px, py)) continue;
                    choosePlace(hit.name);
                    return 0;
                }
                setPlacePickerOpen(false);    // anywhere else closes it
                return 0;
            }
            if (placeField_.Width > 0 && placeField_.Contains(px, py)) {
                setPlacePickerOpen(true);
                return 0;
            }
            if (shipPickerOpen_) {
                pressShipPicker(px, py);
                return 0;
            }
            // No everRead_ guard here: the row is there from the first minute,
            // because a loadout is what the rock view runs on and has to be set
            // up before it is needed. What decides is what is on screen: a field
            // that has been laid out has a width, and the loadout button says it
            // is waiting for a ship by drawing itself in the quiet ink.
            if (shipField_.Width > 0 && shipField_.Contains(px, py)) {
                setShipPickerOpen(true);
                return 0;
            }
            if (ship_ && loadoutButton_.Width > 0 && loadoutButton_.Contains(px, py)) {
                showLoadout(true);
                return 0;
            }
            if (lookingOpen_) {
                // The panel takes the click, whatever lies under it: an ore
                // is ticked or unticked and the list stays up, because
                // picking three ores should not take three openings.
                for (const auto& hit : lookHits_) {
                    if (!hit.rect.Contains(px, py)) continue;
                    if (hit.kind == 0) toggleLookingFor(hit.name);
                    else { lookingFor_.clear(); saveLookingFor(); }
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                setLookingOpen(false);   // anywhere else closes it
                return 0;
            }
            if (lookingField_.Width > 0 && lookingField_.Contains(px, py)) {
                setLookingOpen(true);
                return 0;
            }
            // The update strip at the foot. The only click in the app
            // that reaches the network, and it takes two of them: once
            // to fetch, once to install.
            // The tip line along the foot - the app's only other way out to
            // a browser, and it takes a click on the address itself
            if (footerKofiHit_.Width > 0 && footerKofiHit_.Contains(px, py)) {
                if (!phoneTapping_) ShellExecuteW(hwnd, L"open", L"https://ko-fi.com/ravaxx", nullptr, nullptr, SW_SHOWNORMAL);
                return 0;
            }
            if (datarunnerHit_.Width > 0 && datarunnerHit_.Contains(px, py)) {
                if (phoneTapping_) return 0;
                // the picture the line is about, where it is about one
                for (size_t i = 0; i < datarunner_.shots.size(); i++) {
                    if (datarunner_.shots[i]->id == datarunnerHitShot_) drIndex_ = (int)i;
                }
                showDatarunner(true);
                return 0;
            }
            if (pluginNoteHit_.Width > 0 && pluginNoteHit_.Contains(px, py)) {
                if (phoneTapping_) return 0;
                const std::string id = pluginNoteId_;
                pluginNote_.clear();
                showPluginPage(id);   // its page, right of the rail
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (updateHit_.Width > 0 && updateHit_.Contains(px, py)) {
                if (phoneTapping_) return 0;
                updateAsked_ = true;
                if (updateAction_) updateAction_();
                return 0;
            }
            // The line the matches ruled out by the place fold into: opens
            // them under it, or folds them away again
            if (matchesFoldHit_.Width > 0 && matchesFoldHit_.Contains(px, py)) {
                matchesOpen_ = !matchesOpen_;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            for (const auto& hit : resultHits_) {
                if (hit.rect.Contains(px, py)) {
                    if (selectedMineral_ != hit.name) {
                        selectedMineral_ = hit.name;
                        InvalidateRect(hwnd, nullptr, TRUE);
                    }
                    return 0;
                }
            }
            break;
        }

        case WM_ACTIVATEAPP:
            appActive_ = wParam != 0;
            updateClickThrough();
            break;

        case WM_NCHITTEST: {
            // In overlay mode the whole client area drags the window - which
            // is also why nothing drawn in it can be pressed, the update chip
            // included. It is the one exception: over the chip the client
            // area is the client area again, so WM_LBUTTONDOWN below gets it.
            if (overlayMode_) {
                LRESULT hit = DefWindowProcW(hwnd, uMsg, wParam, lParam);
                if (hit == HTCLIENT) {
                    POINT at = {(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)};
                    ScreenToClient(hwnd, &at);   // NCHITTEST speaks in screen coordinates
                    // ...and the grip, which a drag grows or shrinks it by
                    if (overGrip(at.x, at.y)) return HTCLIENT;
                    if (updateHit_.Width > 0 &&
                        updateHit_.Contains(at.x / overlayZoom_, at.y / overlayZoom_)) {
                        return HTCLIENT;
                    }
                    return HTCAPTION;
                }
                return hit;
            }
            break;
        }

        case WM_NCLBUTTONDBLCLK:
            // Double-click on the compact overlay returns to the full window
            if (overlayMode_ && wParam == HTCAPTION) {
                toggleOverlayMode();
                return 0;
            }
            break;

        case WM_EXITSIZEMOVE:
            // the overlay dragged somewhere: that is its place from now on
            if (overlayMode_) {
                keepOverlayPlace();
                saveWindowPlace();
            }
            break;

        case WM_APP_FIT_OVERLAY:
            fitOverlay();
            return 0;

        case WM_TIMER: {
            if (wParam == TIMER_FIT) {
                KillTimer(hwnd, TIMER_FIT);
                InvalidateRect(hwnd, nullptr, FALSE);   // the paint measures, and the fit follows
                return 0;
            }
            if (wParam == TIMER_REFINERY_DONE) {
                keepRefineryBadge();
                return 0;
            }
            if (wParam == TIMER_PHONE) {
                phoneTick();
                return 0;
            }
            if (wParam == TIMER_DR_INTRO) {
                drIntroTick();
                return 0;
            }
            if (wParam == TIMER_FEEDBACK) {
                // the caret, on and off - while a field has it, the window
                // has the keys and nothing lies over the page (a sheet's
                // glass keeps the picture under it, which is not to change)
                if (!feedbackPage_) {
                    KillTimer(hwnd, TIMER_FEEDBACK);
                } else if (feedbackTyping() && GetFocus() == hwnd) {
                    fbCaretOn_ = !fbCaretOn_;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            if (wParam == 1) {
                pulseOn_ = !pulseOn_;
                // ...and for a match the shopping list wants, which blinks
                // whether or not the scan is running
                if (liveModeActive_ || anyWantedResult()) {
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }

        case WM_SIZE:
            if (hwnd_) {
                layoutControls();
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            return 0;

        case WM_GETMINMAXINFO: {
            MINMAXINFO* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            int minW = scale(overlayMode_ ? 240 : 420 + RAIL_W);
            int minH = scale(overlayMode_ ? 120 : 640);
            // The minimum is scaled with the zoom like everything else, and at
            // 175 % on a 1080p screen it comes out taller than the screen.
            // Windows will not shrink a window past its minimum, so nothing would
            // be left to drag; the minimum is fitted to the work area.
            MONITORINFO mi = {sizeof(mi)};
            if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
                minW = fitToWork(minW, (int)(mi.rcWork.right - mi.rcWork.left));
                minH = fitToWork(minH, (int)(mi.rcWork.bottom - mi.rcWork.top));
            }
            mmi->ptMinTrackSize.x = minW;
            mmi->ptMinTrackSize.y = minH;
            return 0;
        }

        case WM_DPICHANGED: {
            dpi_ = HIWORD(wParam);
            const RECT* suggested = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(hwnd, nullptr,
                         suggested->left, suggested->top,
                         suggested->right - suggested->left,
                         suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            createFonts();
            layoutControls();
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }

        case WM_CLOSE:
            saveWindowPlace();
            isOpen_ = false;
            DestroyWindow(hwnd);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

void MinerGUI::onPaint(HDC hdc) {
    RECT clientRect;
    GetClientRect(hwnd_, &clientRect);
    const int cw = clientRect.right;
    const int ch = clientRect.bottom;
    const CardHairline edges(overlayMode_);
    // What a phone was sent may be out of date now (phoneTick) - and the
    // full window's size, unscaled, is the one its picture of it has: the
    // page's, right of the rail
    if (!phoneRepainting_) phoneDirty_ = true;
    const int rw = railWidth();
    if (!overlayMode_ && cw > rw && ch > 0) {
        const int unit = (int)dpi_ * uiScale_;
        phoneWindowSize_ = {MulDiv(cw - rw, 9600, unit), MulDiv(ch, 9600, unit)};
    }

    // Double buffering
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);

    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);

        // Background
        Gdiplus::SolidBrush bgBrush(COL_BG);
        g.FillRectangle(&bgBrush, 0, 0, cw, ch);

        if (overlayMode_) {
            measureOverlay();
            // grown or shrunk by its grip (overlayZoom_): drawn at its own
            // size and scaled as a whole - the letters drawn at the size they
            // come out at, not a picture stretched
            const Gdiplus::GraphicsState plain = g.Save();
            g.ScaleTransform(overlayZoom_, overlayZoom_);
            const float lw = cw / overlayZoom_, lh = ch / overlayZoom_;
            drawCompact(g, (int)std::lround(lw), (int)std::lround(lh));
            drawOverlayGrip(g, lw, lh);
            g.Restore(plain);
        } else {
            // The rail down the left, and the page right of it drawn as it
            // always was, moved over by the rail - the pointer with it
            drawRail(g, rw, ch);
            if (cw > rw) {
                const POINT hover = hoverMain_;
                if (hover.x >= 0) hoverMain_ = hover.x >= rw ? POINT{hover.x - rw, hover.y} : POINT{-1, -1};
                const Gdiplus::GraphicsState plain = g.Save();
                g.TranslateTransform((float)rw, 0.0f);
                g.SetClip(Gdiplus::RectF(0.0f, 0.0f, (float)(cw - rw), (float)ch));
                paintWindowBody(g, cw - rw, ch);
                g.Restore(plain);
                hoverMain_ = hover;
            }
        }
    }

    BitBlt(hdc, 0, 0, cw, ch, memDC, 0, 0, SRCCOPY);

    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

void MinerGUI::paintWindowBody(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::SolidBrush bgBrush(COL_BG);
    // The window itself, and what drops down over it. Under a sheet
    // (keys, about, backup, what's new, loadout) or a dropped list
    // it is drawn into a picture first and shows through the glass
    // blurred; otherwise straight onto the window.
    auto paintBase = [&](Gdiplus::Graphics& b) {
        // a plugin's page, or the plugins': under the window's header
        // (never in a phone's picture, which is the scan's)
        if (pluginPageUp()) {
            drawHeader(b, cw, true);
            paintPluginView(b, cw, ch, true);
            return;
        }
        // ...or the Gear page, likewise (the phone's picture neither)
        if (gearPageUp()) {
            drawHeader(b, cw, true);
            drawGearPage(b, cw, ch);
            return;
        }
        // ...or the Feedback page
        if (feedbackPageUp()) {
            drawHeader(b, cw, true);
            drawFeedbackPage(b, cw, ch);
            return;
        }
        drawHeader(b, cw);
        lookHits_.clear();
        drawContextCard(b, cw);
        if (rockInView_) {
            // The scan panel is up: that is the question being asked, so
            // it is the one the window answers. It goes back on its own
            // when the panel does.
            matchesFoldHit_ = Gdiplus::RectF();
            drawRockCard(b, cw);
            int y = drawRockOutput(b, cw, scale(LY_RESULTS) + belowContext() + (int)rockStripHeight());
            drawRockAdvice(b, cw, y);
        } else {
            drawHaloRouteCard(b, cw);
            drawSignatureCard(b, cw);
            int y = drawResults(b, cw, scale(LY_RESULTS) + belowContext());
            y = drawDetailCard(b, cw, y);
            drawLocationCard(b, cw, y, ch);
        }
        drawFooter(b, cw, ch);
    };
    // The three lists that drop out of their fields: the ores, the
    // ship, the place
    auto paintLists = [&](Gdiplus::Graphics& b) {
        if (pluginPageUp() || feedbackPageUp()) return;   // (the scan page's own)
        if (lookingOpen_) drawLookingPanel(b, cw, ch);
        if (shipPickerOpen_) drawShipPicker(b, cw);
        if (placePickerOpen_) drawPlacePicker(b, cw, ch);
    };
    // Under a sheet the whole window is frosted, lists and all. A list
    // on its own frosts only what lies under it: the window is drawn
    // into a picture, put down as it is, and its blurred copy is what
    // the list's glass shows (frost_, for the length of the lists).
    // Nothing under glass lights up under the pointer - a click there
    // goes to the glass, not to what it covers - and so a pointer
    // moving over a sheet leaves the page under it as it was, and its
    // blur comes out of the cache (frostMain_).
    // The backup's card, the first start's UEX offer and the Datarunner's
    // card are answered at the PC: a phone's picture has the page under
    // them, and a tap there works on that page (WM_LBUTTONDOWN).
    const bool pcCards = !phonePainting_;
    const bool backupUp = backupOpen_ && pcCards, uexUp = uexWelcome_.step && pcCards,
               datarunnerUp = datarunnerOpen_ && pcCards;
    const bool sheet = keysOpen_ || aboutOpen_ || backupUp || whatsNewOpen_ || loadoutOpen_ || uexUp || datarunnerUp;
    const bool lists = !pluginPageUp() && !feedbackPageUp() && (lookingOpen_ || shipPickerOpen_ || placePickerOpen_);
    if (sheet || lists) {
        Gdiplus::Bitmap base(cw, ch, PixelFormat32bppPARGB);
        const POINT hover = hoverMain_;
        {
            Gdiplus::Graphics b(&base);
            prepareGraphics(b);
            b.FillRectangle(&bgBrush, 0, 0, cw, ch);
            hoverMain_ = {-1, -1};
            paintBase(b);
            if (sheet) paintLists(b);
            hoverMain_ = hover;
        }
        FrostCache::Slot& frost = frostOf(frostMain_, base, cw, ch);
        if (sheet) {
            frostBackdrop(g, *frost.blur, cw, ch);
            // The loadout leaves the header's own buttons - Live,
            // Keys, Overlay - where they are and in use, and they are
            // windows of their own that no blur reaches; the header
            // stays sharp with them rather than smeared beside them
            if (loadoutOpen_ && !(keysOpen_ || aboutOpen_ || backupUp || whatsNewOpen_)) {
                // ...the header only: above the card's top edge, and
                // not the place and ship row the header also draws
                const Gdiplus::RectF strip(0.0f, 0.0f, (float)cw, scaleF(52));
                g.FillRectangle(&bgBrush, strip);
                g.SetClip(strip);
                drawHeader(g, cw);
                g.ResetClip();
            }
        } else {
            drawOneToOne(g, base, cw, ch);
            frost_ = frostBrush(frost);
            paintLists(g);
            frost_ = nullptr;
        }
    } else {
        frostMain_.clear();   // no glass up: its blur is not kept
        paintBase(g);
    }
    // last, because it lies over the window
    if (keysOpen_) drawKeysCard(g, cw, ch);
    if (aboutOpen_) drawAboutCard(g, cw, ch);
    if (backupUp) drawBackupCard(g, cw, ch);
    if (whatsNewOpen_) drawWhatsNewCard(g, cw, ch);
    if (loadoutOpen_) drawLoadoutCard(g, cw, ch);
    if (datarunnerUp) drawDatarunnerCard(g, cw, ch);
    // (the UEX account card can be asked for from the Datarunner's
    // introduction, and lies over it then)
    if (uexUp) drawUexCard(g, cw, ch, uexWelcome_, hoverMain_);
}

void MinerGUI::setUiScale(int percent) {
    const int was = uiScale_;
    uiScale_ = std::clamp(percent, 80, 250);
    if (uiScale_ == was) return;
    createFonts();          // the control font is measured in scaled pixels too
    resizeForScale();
    if (uiScaleCallback_) uiScaleCallback_(uiScale_);
}

void MinerGUI::stepUiScale(int direction) {
    // The notches people actually want, rather than one percent at a time
    static const int notches[] = {80, 90, 100, 110, 125, 150, 175, 200, 225, 250};
    int at = 2;
    for (int i = 0; i < (int)std::size(notches); i++) {
        if (notches[i] == uiScale_) at = i;
    }
    setUiScale(notches[std::clamp(at + direction, 0, (int)std::size(notches) - 1)]);
}

void MinerGUI::resizeForScale() {
    // Every window was sized from the constants at the old zoom, so each one
    // that exists is measured again. Position is left alone: a window that
    // has been put somewhere stays there.
    auto resize = [&](HWND hwnd, int w, int h) {
        if (!hwnd) return;
        RECT want = {0, 0, scale(w), scale(h)};
        AdjustWindowRectExForDpi(&want, (DWORD)GetWindowLongPtr(hwnd, GWL_STYLE), FALSE, 0, dpi_);
        int width = want.right - want.left;
        int height = want.bottom - want.top;
        RECT now = {0, 0, 0, 0};
        GetWindowRect(hwnd, &now);
        int x = now.left, y = now.top;
        UINT flags = SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE;
        // A zoom step must not push a window off the screen: at 175 % the full
        // window asks for more height than a 1080p screen has, and the bottom edge,
        // with the border that resizes the window, lands under the taskbar.
        MONITORINFO mi = {sizeof(mi)};
        if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
            width = fitToWork(width, (int)(mi.rcWork.right - mi.rcWork.left));
            height = fitToWork(height, (int)(mi.rcWork.bottom - mi.rcWork.top));
            // ...and if it now hangs over an edge, it comes back on
            x = (std::max)((int)mi.rcWork.left, (std::min)(x, (int)mi.rcWork.right - width));
            y = (std::max)((int)mi.rcWork.top, (std::min)(y, (int)mi.rcWork.bottom - height));
            if (x != now.left || y != now.top) flags &= ~SWP_NOMOVE;
        }
        SetWindowPos(hwnd, nullptr, x, y, width, height, flags);
        InvalidateRect(hwnd, nullptr, TRUE);
    };
    // The compact view as toggleOverlayMode makes it; the full window from
    // the two constants.
    resize(hwnd_, overlayMode_ ? overlayZoomed(OVERLAY_WIDTH) : WINDOW_WIDTH + RAIL_W,
           overlayMode_ ? overlayZoomed(overlayHeight()) : WINDOW_HEIGHT);
    resize(planner_, PLANNER_WIDTH, PLANNER_HEIGHT);
    resize(crafting_, CRAFTING_WIDTH, CRAFTING_HEIGHT);
    resize(notes_, NOTES_WIDTH, NOTES_HEIGHT);
    layoutControls();
    layoutNotes();
}

std::string MinerGUI::plannerPresetKey() const {
    std::string system = currentSystem_;
    for (char& c : system) c = (char)toupper((unsigned char)c);
    return system + "|" + placeNamed(fromW(placeOre_));
}

bool MinerGUI::presetPlannerPlaces() {
    const std::string key = plannerPresetKey();
    if (key == plannerPresetFor_) return false;
    plannerPresetFor_ = key;
    const size_t bar = key.find('|');
    const std::string system = key.substr(0, bar), here = key.substr(bar + 1);
    if (!system.empty() && !placeGroups(system).empty()) plannerSystem_ = system;
    if (!here.empty()) plannerPlace_ = here;   // (settlePlannerPlace checks it is listed)
    plannerPlaceScroll_ = 0;
    plannerRevealPlace_ = true;
    return true;
}

void MinerGUI::settlePlannerPlace() {
    const std::vector<PlaceGroup> groups = placeGroups(plannerSystem_);
    const std::string here = placeNamed(fromW(placeOre_));
    for (const std::string& place : {plannerPlace_, plannerPlacePick_, here}) {
        if (place.empty() || !placeListed(groups, place)) continue;
        if (place != plannerPlace_) plannerRevealPlace_ = true;
        plannerPlace_ = plannerPlacePick_ = place;
        return;
    }
    plannerPlace_ = plannerPlacePick_ = groups.empty() ? std::string() : groups.front().places.front();
    plannerRevealPlace_ = true;
}

std::vector<OreLocation> MinerGUI::minedAt(const std::string& place) {
    std::vector<OreLocation> out;
    for (MiningFamily family : {MiningFamily::Ship, MiningFamily::ROC, MiningFamily::FPS}) {
        const std::vector<OreLocation> rows = oresAt(place, family);
        out.insert(out.end(), rows.begin(), rows.end());
    }
    return out;
}

// The places whose surface the game's files make plainly too hot or too
// cold for ordinary armor. One base temperature per body, state@temperature
// in records\roomsystem\atmospherestatetemplates\system\<sys>\<body>.xml:
// Aberdeen 523 K (250 C), Arial 498 K (225 C), Pyro I 499 K (226 C), Pyro VI
// 140 K (-133 C). TemperatureResistance of the suits: Pembroke Exploration
// Suit -75 to 225 C, Novikov Exploration Suit -225 to 75 C, ordinary armor
// about -97 to 121 C. The other bodies' figures are no answer (Daymar's says
// 160 C, players measured 108 C at most): no hint there, nor on the Terminus
// Ring, a belt. Names as the ore tables spell them, matched whole.

namespace {

struct SurfaceSuit {
    const char* place;
    bool hot;
    const wchar_t* suit;
};
const SurfaceSuit SURFACE_SUITS[] = {
    {"Aberdeen", true, L"Pembroke suit"},
    {"Arial", true, L"Pembroke suit"},
    {"Pyro I", true, L"Pembroke suit"},
    {"Pyro VI (Terminus)", false, L"Novikov suit"},
};

}  // namespace

MinerGUI::SuitWords MinerGUI::suitWordsAt(const std::string& place) {
    for (const SurfaceSuit& s : SURFACE_SUITS) {
        if (_stricmp(s.place, place.c_str()) != 0) continue;
        SuitWords words;
        words.row = std::wstring(s.hot ? L"Hot" : L"Cold") + L" - " + s.suit;
        words.state = s.hot ? L"HOT SURFACE" : L"COLD SURFACE";
        words.rest = std::wstring(L" - ") + s.suit;
        return words;
    }
    return {};
}

Gdiplus::Color MinerGUI::getMineralColor(const std::string& mineral) {
    auto it = MINERAL_COLORS.find(mineral);
    if (it != MINERAL_COLORS.end()) {
        uint32_t color = it->second;
        return Gdiplus::Color(
            (color >> 24) & 0xFF,
            (color >> 16) & 0xFF,
            (color >> 8) & 0xFF,
            color & 0xFF
        );
    }
    return Gdiplus::Color(200, 200, 200);  // default: gray
}

Gdiplus::Color MinerGUI::getRarityColor(Rarity rarity) {
    switch (rarity) {
        case Rarity::Legendary: return COL_LEGENDARY;
        case Rarity::Epic:      return COL_EPIC;
        case Rarity::Rare:      return COL_RARE;
        case Rarity::Uncommon:  return COL_UNCOMMON;
        case Rarity::Common:    return COL_COMMON;
        default:                return COL_TEXT_DIM;
    }
}

// ---------------------------------------------------------------------------
// Ore Finder: pick the ore first, then see where its rocks are. The same
// table as the "where to find" card, turned around - for choosing the belt,
// the Lagrange point or the planet before the trip.
// ---------------------------------------------------------------------------
LRESULT CALLBACK MinerGUI::PlannerProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->handlePlannerMessage(hwnd, uMsg, wParam, lParam);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

bool MinerGUI::createPlanner() {
    if (planner_) return true;
    RECT desired = {0, 0, scale(PLANNER_WIDTH), scale(PLANNER_HEIGHT)};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    AdjustWindowRectExForDpi(&desired, style, FALSE, 0, dpi_);
    // Owned by the main window: it stays in front of it and minimises with it
    planner_ = CreateWindowExW(0, L"SCMinerPlanner", L"Bedrock \u00B7 Ore Finder",
                               style, CW_USEDEFAULT, CW_USEDEFAULT,
                               desired.right - desired.left, desired.bottom - desired.top,
                               hwnd_, nullptr, hInstance_, nullptr);
    if (!planner_) {
        std::cerr << "[GUI] planner window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(planner_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    placePlanner();
    return true;
}

// Left of the main window when the screen has room there, else to its right
void MinerGUI::placePlanner() {
    if (headless_) {
        SetWindowPos(planner_, HWND_BOTTOM, -32000, -31000, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        return;
    }
    RECT main, mine;
    GetWindowRect(hwnd_, &main);
    GetWindowRect(planner_, &mine);
    const int w = mine.right - mine.left, h = mine.bottom - mine.top;
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfo(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    int x = main.left - w - scale(8);
    if (x < mi.rcWork.left) x = main.right + scale(8);
    if (x + w > mi.rcWork.right) x = (std::max)((int)mi.rcWork.left, (int)mi.rcWork.right - w);
    int y = main.top;
    if (y + h > mi.rcWork.bottom) y = (std::max)((int)mi.rcWork.top, (int)mi.rcWork.bottom - h);
    SetWindowPos(planner_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void MinerGUI::paintPlannerTo(HDC hdc) {
    if (planner_) paintPlanner(hdc);
}

void MinerGUI::togglePlanner() {
    if (!planner_ && !createPlanner()) return;
    plannerVisible_ = !plannerVisible_;
    railRepaint();   // the rail shows it open or shut
    gemMenu_.clear();   // a list of gems left open does not wait for its return
    haloMenu_ = 0;      // ...nor one of places
    if (plannerVisible_) {
        plannerScroll_ = 0;
        // the list of places on where the player is, if they have moved on
        // since it last was
        if (plannerByPlace_ && presetPlannerPlaces()) settlePlannerPlace();
        placePlanner();
        ShowWindow(planner_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
        InvalidateRect(planner_, nullptr, TRUE);
    } else {
        ShowWindow(planner_, SW_HIDE);
    }
    keepPlanPulse();
}

LRESULT MinerGUI::handlePlannerMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintPlanner(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE:
            trackHover(hwnd, hoverPlan_, lParam);
            return 0;
        case WM_MOUSELEAVE:
            clearHover(hwnd, hoverPlan_);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEWHEEL: {
            // The wheel walks the list of places (or of ores, for a place)
            // when it is longer than its card; the painting keeps it in
            // range. Not under the UEX card, nor on the market tab.
            if (uexCard_.step) return 0;
            const int notches = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
            // ...and over the list of places on the left, that one: three
            // rows a notch, as Windows scrolls a list
            POINT at = {(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)};
            ScreenToClient(hwnd, &at);
            if (plannerByPlace_ && plannerPlaceList_.Contains((float)at.x, (float)at.y)) {
                plannerPlaceScroll_ = (std::max)(0, plannerPlaceScroll_ - 3 * notches);
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (plannerUex_) return 0;
            plannerScroll_ = (std::max)(0, plannerScroll_ - notches);
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            const float px = (float)(short)LOWORD(lParam);
            const float py = (float)(short)HIWORD(lParam);
            // Report to UEX, while it is up, takes every click: its buttons,
            // and anywhere off the card closes it
            if (uexCard_.step) {
                for (const auto& hit : uexCard_.hits) {
                    if (!hit.rect.Contains(px, py)) continue;
                    pressUexCard(hit.action, uexCard_, hwnd);
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (!uexCard_.rect.Contains(px, py)) {
                    uexCard_.step = 0;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            // A family's list of gems answers next: a gem in it is picked,
            // its arrow shuts it, and a click anywhere else shuts it and goes
            // on to what lies there
            if (!gemMenu_.empty()) {
                const std::string family = gemMenu_;
                gemMenu_.clear();
                InvalidateRect(hwnd, nullptr, TRUE);
                if (gemMenuList_.Contains(px, py)) {
                    for (size_t i = gemMenuHitsFrom_; i < planHits_.size(); i++) {
                        const auto& hit = planHits_[i];
                        if (hit.kind != 14 || !hit.rect.Contains(px, py)) continue;
                        plannerMineral_ = family;
                        plannerGem_ = hit.value;
                        plannerPlace_.clear();
                        break;
                    }
                    return 0;
                }
                for (const auto& hit : planHits_) {
                    if (hit.kind == 13 && hit.value == family && hit.rect.Contains(px, py)) return 0;
                }
            }
            // ...and the Aaron Halo's list of places the same way: its field
            // shuts it
            if (haloMenu_) {
                const int menu = haloMenu_;
                haloMenu_ = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
                if (haloMenuList_.Contains(px, py)) {
                    for (size_t i = haloMenuHitsFrom_; i < planHits_.size(); i++) {
                        const auto& hit = planHits_[i];
                        if (hit.kind != 16 || !hit.rect.Contains(px, py)) continue;
                        (menu == 1 ? haloFrom_ : haloTo_) = hit.value;
                        // a place picked to go to that no route from the new
                        // start runs through the belt to is dropped
                        NavPoint a, b;
                        if (menu == 1 && !haloTo_.empty() &&
                            !(navPoint(haloFrom_, "Stanton", a) && navPoint(haloTo_, "Stanton", b) &&
                              runsThroughHalo(a, b))) {
                            haloTo_.clear();
                        }
                        break;
                    }
                    return 0;
                }
                const std::string field = menu == 1 ? "from" : "to";
                for (const auto& hit : planHits_) {
                    if (hit.kind == 15 && hit.value == field && hit.rect.Contains(px, py)) return 0;
                }
            }
            for (const auto& hit : planHits_) {
                if (!hit.rect.Contains(px, py)) continue;
                if (hit.kind == 5) {
                    uexCard_.step = 1;
                    uexCard_.keyChangesAtPaste = -1;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (hit.kind == 6) {
                    // the market is an ore's: the list of ores beside it
                    plannerUex_ = true;
                    plannerByPlace_ = false;
                    plannerPlace_.clear();
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (hit.kind == 7) {
                    // the listing's page: where writing to the player starts
                    ShellExecuteW(hwnd, L"open", toW(hit.value).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    return 0;
                }
                if (hit.kind == 8) {
                    plannerGem_ = hit.value;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (hit.kind == 9) {
                    marketByRecent_ = hit.value == "newest";
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (hit.kind == 10) {
                    // a place in the list: what else is mined there, in the
                    // system the tabs are on
                    plannerPlace_ = hit.value;
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (hit.kind == 11 || hit.kind == 12) {
                    // a gem of a place: the places of that gem, in its family
                    plannerMineral_ = hit.kind == 11 ? "ROC deposits" : "Hand minables";
                    plannerGem_ = hit.value;
                    plannerPlace_.clear();
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (hit.kind == 13) {
                    // a family's arrow: the list of its gems
                    gemMenu_ = hit.value;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (hit.kind == 15) {
                    // a field of the Aaron Halo's way in: its list of places
                    haloMenu_ = hit.value == "from" ? 1 : 2;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (hit.kind == 16) return 0;   // (a place in a list that has just shut)
                if (hit.kind == 17) {
                    // a place in the list of places: what is mined there
                    plannerPlace_ = plannerPlacePick_ = hit.value;
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (hit.kind == 18) {
                    if (hit.value == "place") {
                        // the list of places: on the player's own system and
                        // place if they have moved on since it last was, the
                        // card on its pick (again, after an ore of the card)
                        plannerUex_ = false;
                        if (!plannerByPlace_) {
                            plannerByPlace_ = true;
                            presetPlannerPlaces();
                        }
                        settlePlannerPlace();
                    } else {
                        // ...the list of ores, the card on the ore picked
                        plannerByPlace_ = false;
                        plannerPlace_.clear();
                    }
                    InvalidateRect(hwnd, nullptr, TRUE);
                    return 0;
                }
                if (hit.kind == 1) {
                    plannerUex_ = false;
                    plannerSystem_ = hit.value;
                    // The ore that was picked may not be mined here at all;
                    // leaving it selected answers with an empty column
                    if (!plannerMineral_.empty() && plannerMineral_ != "ROC deposits" &&
                        plannerMineral_ != "Hand minables" &&
                        !oreInSystem(plannerMineral_, plannerSystem_)) {
                        plannerMineral_.clear();
                    }
                    // the list of places stays, the card on a place of it
                    if (plannerByPlace_) {
                        plannerPlaceScroll_ = 0;
                        settlePlannerPlace();
                    } else {
                        plannerPlace_.clear();
                    }
                }
                else if (hit.kind == 3) {
                    // ...and the main window has to hear about it: the field
                    // up there lists what is being watched for
                    toggleLookingFor(watchName(hit.value));
                    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
                }
                else if (hit.kind == 4) {
                    // UEX's badge: their site, in the browser
                    ShellExecuteW(hwnd, L"open", toW(hit.value).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    return 0;
                }
                else {
                    // an ore or a family: its places, the card of a place left.
                    // A family's row over the places is all of its gems; the
                    // UEX tab stays on the gem it shows.
                    if (hit.kind == 2 && !plannerUex_) plannerGem_.clear();
                    plannerMineral_ = hit.value;
                    plannerPlace_.clear();
                }
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            break;
        }
        case WM_KEYDOWN:
            // Nothing in this window is typed into, so the app's keys mean
            // here what they mean in the main window
            switch (wParam) {
                case VK_ESCAPE:
                case 'F':
                    if (uexCard_.step) {
                        uexCard_.step = 0;
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    if (!gemMenu_.empty()) {
                        gemMenu_.clear();
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    if (haloMenu_) {
                        haloMenu_ = 0;
                        InvalidateRect(hwnd, nullptr, FALSE);
                        return 0;
                    }
                    togglePlanner();
                    return 0;
                case 'O':
                    toggleOverlayMode();
                    return 0;
                case 'B':
                    toggleCrafting();
                    return 0;
                case 'R':
                    toggleRefinery();
                    return 0;
                case 'N':
                    toggleNotes();
                    return 0;
                case VK_F1:
                    showKeys(!keysOpen_);
                    if (hwnd_) SetForegroundWindow(hwnd_);
                    return 0;
                default:
                    break;
            }
            break;
        case WM_TIMER:
            if (wParam == TIMER_PLAN_PULSE) {
                planPulse_ = !planPulse_;
                // the row alone: nothing else in the window moves
                if (planBlinkRow_.Width > 0) {
                    RECT row = {(LONG)planBlinkRow_.X - 3, (LONG)planBlinkRow_.Y - 3,
                                (LONG)(planBlinkRow_.X + planBlinkRow_.Width) + 3,
                                (LONG)(planBlinkRow_.Y + planBlinkRow_.Height) + 3};
                    InvalidateRect(hwnd, &row, FALSE);
                }
                return 0;
            }
            break;
        case WM_CLOSE:
            plannerVisible_ = false;
            railRepaint();
            ShowWindow(hwnd, SW_HIDE);
            keepPlanPulse();
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

// "17:42" for a time of today, "5 Oct, 17:42" for one before - on the
// player's own clock
static std::wstring clockOf(long long utc, long long now) {
    static const wchar_t* const MONTHS[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                            L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    const std::time_t then = (std::time_t)utc, today = (std::time_t)now;
    std::tm at{}, day{};
    if (localtime_s(&at, &then) != 0 || localtime_s(&day, &today) != 0) return L"";
    wchar_t text[48];
    if (at.tm_year == day.tm_year && at.tm_yday == day.tm_yday) {
        std::swprintf(text, 48, L"%02d:%02d", at.tm_hour, at.tm_min);
    } else {
        std::swprintf(text, 48, L"%d %ls, %02d:%02d", at.tm_mday,
                      MONTHS[(at.tm_mon < 0 || at.tm_mon > 11) ? 0 : at.tm_mon], at.tm_hour, at.tm_min);
    }
    return text;
}

// How long ago a price was reported: "3 h ago", "1 day ago", "12 days ago"
static std::wstring reportAge(long long reported, long long now) {
    const long long hours = (std::max)(0LL, (now - reported) / 3600);
    if (hours < 1) return L"under an hour ago";
    if (hours < 24) return std::to_wstring(hours) + L" h ago";
    const long long days = hours / 24;
    return std::to_wstring(days) + (days == 1 ? L" day ago" : L" days ago");
}

// glassSheet's glass on a body that does not let the window through: the
// news window's rock pane lies over nothing a blurred picture was taken of,
// and needs an opaque body - with the same shadow, and the same light and
// rim (glassEdges), so there is one kind of glass edge in the app
static void refplanGlassPane(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, float shadow,
                             const Gdiplus::Color& body) {
    dropShadow(g, r, radius, shadow);
    fillRoundRect(g, r, radius, body);
    glassEdges(g, r, radius);
}

// "6 Oct 2026", on the player's own calendar
static std::wstring dayOf(long long utc) {
    static const wchar_t* const MONTHS[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                            L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
    const std::time_t t = (std::time_t)utc;
    std::tm local{};
    if (utc <= 0 || localtime_s(&local, &t) != 0 || local.tm_mon < 0 || local.tm_mon > 11) return L"";
    return std::to_wstring(local.tm_mday) + L" " + MONTHS[local.tm_mon] + L" " + std::to_wstring(local.tm_year + 1900);
}

// The clipboard's text, for a key copied off the player's UEX profile
static std::string clipboardText(HWND owner) {
    std::wstring text;
    if (!OpenClipboard(owner)) return "";
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
            text = chars;
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    if (text.empty()) return "";
    const int need = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    if (need <= 0) return "";
    std::string out((size_t)need, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), need, nullptr, nullptr);
    return out;
}

void MinerGUI::pressUexCard(int action, UexCardView& view, HWND owner) {
    switch (action) {
        case 11:   // Paste key: what the clipboard holds - the application checks it
            view.keyChangesAtPaste = uexAccount_.keyChanges;
            if (onUexAccount_) onUexAccount_(1, clipboardText(owner));
            break;
        case 12:
            if (onUexAccount_) onUexAccount_(2, "");
            break;
        case 13:   // Refinery jobs...: the question, with a key in
            if (!uexAccount_.keyEnd.empty()) view.step = 3;
            break;
        case 14:   // Close, Done, Skip
            if (view.welcome) closeUexWelcome();
            else view.step = 0;
            break;
        case 17:   // Opt out
            if (onUexAccount_) onUexAccount_(4, "");
            break;
        case 18:   // Get key: the player's UEX account page, at its Secret Key - where the
                   // datarunner tools send their players too (behind UEX's login)
            ShellExecuteW(owner, L"open", L"https://uexcorp.space/account/home/tab/account_main#panel-secret-key",
                          nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case 19:   // Yes: refinery jobs go to UEX
            if (!uexAccount_.hasToken) break;
            if (onUexAccount_) onUexAccount_(3, "");
            if (view.welcome) closeUexWelcome();
            else view.step = 1;
            break;
        case 20:   // No: the account without reports
            if (onUexAccount_) onUexAccount_(4, "");
            if (view.welcome) closeUexWelcome();
            else view.step = 1;
            break;
        case 21:   // the UEX Datarunner on: pictures taken from now on are read
            if (uexAccount_.hasToken && onUexAccount_) onUexAccount_(6, "");
            break;
        case 22:
            if (onUexAccount_) onUexAccount_(7, "");
            break;
        case 23:   // UEX's page for becoming a datarunner
            ShellExecuteW(owner, L"open", L"https://uexcorp.space/data/signup", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        default:
            break;
    }
}

void MinerGUI::showUexWelcome(int step) {
    uexWelcome_.welcome = true;
    uexWelcome_.step = step;
    if (step) uexWelcome_.keyChangesAtPaste = -1;
    // a card drawn by the parent cannot cover a child window: the buttons
    // take turns with it, as with the other cards
    buttonsUnderCard(step != 0);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::closeUexWelcome() {
    showUexWelcome(0);
    if (onUexAccount_) onUexAccount_(5, "");
}

void MinerGUI::tickUexOffer() {
    if (!uexOfferPending_ || headless_ || overlayMode_ || !hwnd_ || !IsWindowVisible(hwnd_)) return;
    if (keysOpen_ || aboutOpen_ || backupOpen_ || whatsNewOpen_ || loadoutOpen_ || newsVisible_ || lookingOpen_ ||
        shipPickerOpen_ || placePickerOpen_ || datarunnerOpen_) {
        return;
    }
    uexOfferPending_ = false;
    showUexWelcome(1);
}

void MinerGUI::openUexWelcomeForShot(int step) {
    showUexWelcome(step);
}

// The UEX card, over the Ore Finder or - the first start's offer - over the
// main window. Step 1 the account: what it gives and the key (Get key, Paste
// key); once one is in, whether refinery jobs go to it and the way to that.
// Step 3 asks whether they should: yes, and they do; no, and the account is
// kept without.
void MinerGUI::drawUexCard(Gdiplus::Graphics& g, int cw, int ch, UexCardView& view, POINT hover) {
    view.hits.clear();
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font btnFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush redBrush(COL_RED);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);

    // the window behind it, veiled: the card is what is asked now (the main
    // window frosts its own)
    if (!view.welcome) {
        Gdiplus::SolidBrush veil(Gdiplus::Color(205, COL_BG.GetR(), COL_BG.GetG(), COL_BG.GetB()));
        g.FillRectangle(&veil, 0.0f, 0.0f, (float)cw, (float)ch);
    }

    const float M = (float)scale(MARGIN);
    const float cardX = M + (view.welcome ? scaleF(4) : scaleF(20));
    const float cardW = (float)cw - 2 * cardX;
    const float left = cardX + scaleF(18);
    const float width = cardW - 2 * scaleF(18);
    const UexAccount& account = uexAccount_;
    const long long now = (long long)std::time(nullptr);
    const bool keyed = !account.keyEnd.empty();

    // The words first: they decide how tall the card is
    struct Words { std::wstring text; const Gdiplus::Font* font; Gdiplus::SolidBrush* brush; float after; };
    std::vector<Words> words;
    std::wstring title;
    if (view.step == 3) {
        title = L"Send refinery jobs to UEX?";
        words.push_back({L"Bedrock can add the refinery jobs you start to the refinery list on your UEX account.",
                         &textFont, &dimBrush, scaleF(8)});
        words.push_back({L"For each job it sends the refinery, the method, the cost, the processing time and the "
                         L"materials with their amounts. Nothing else is sent.",
                         &textFont, &dimBrush, scaleF(8)});
        words.push_back({L"Your account stays connected either way.", &textFont, &textBrush, scaleF(16)});
    } else {
        title = view.welcome && !keyed ? L"Connect your UEX account?" : L"UEX account";
        if (account.on) {
            std::wstring state = L"Your UEX account is connected";
            if (!account.user.empty()) state += L" as " + toW(account.user);
            state += L". Your refinery jobs have been added to it since " + dayOf(account.since) + L".";
            words.push_back({state, &textFont, &textBrush, scaleF(10)});
        } else if (keyed) {
            words.push_back({L"Your UEX account is connected. Refinery jobs are not sent.", &textFont, &textBrush,
                             scaleF(6)});
            words.push_back({L"In the Ore Finder's UEX market tab, clicking a listing "
                             L"with an existing conversation opens that conversation.",
                             &textFont, &dimBrush, scaleF(10)});
        } else {
            words.push_back({L"Bedrock can use your account on UEX (uexcorp.space):", &textFont, &dimBrush, scaleF(6)});
            words.push_back({L"\u00B7  In the Ore Finder's UEX market tab, clicking a listing "
                             L"with an existing conversation opens that conversation.",
                             &textFont, &dimBrush, scaleF(2)});
            words.push_back({L"\u00B7  Optionally, Bedrock can also add your refinery "
                             L"jobs to your UEX account. This is asked next.",
                             &textFont, &dimBrush, scaleF(6)});
            words.push_back({view.welcome ? L"This is optional. If skipped, the account can be connected "
                                            L"later in the Ore Finder (Connect UEX, bottom right)."
                                          : L"This is optional. Prices and the UEX market tab work without an account.",
                             &textFont, &dimBrush, scaleF(12)});
        }
#ifdef _WIN32
        const wchar_t* kept = L"The key is stored only on this PC, encrypted for your Windows user.";
#else
        const wchar_t* kept = L"The key is stored only on this PC, readable only by your user.";
#endif
        words.push_back({std::wstring(L"Your secret key is on your UEX account page under Secret Key. Click Get key to "
                                      L"open that page (log in if prompted), copy the key, then click Paste key. ") + kept,
                         &subFont, &faintBrush, scaleF(8)});
    }
    float wordsH = 0;
    for (const Words& w : words) {
        Gdiplus::RectF room;
        g.MeasureString(w.text.c_str(), -1, w.font, Gdiplus::RectF(0, 0, width, scaleF(400)), nullptr, &room);
        wordsH += room.Height + w.after;
    }
    // The UEX Datarunner, once a key is in: what it does, what a report
    // carries, how a picture is taken - and its switch
    std::vector<Words> runner;
    if (view.step == 1 && keyed) {
        runner.push_back({L"Report commodity terminal prices to UEX from your own screenshots. Bedrock reads each new "
                          L"picture in the game's ScreenShots folder and shows every row with its part of the picture. "
                          L"Nothing is sent until you have checked the values and clicked Send.",
                          &textFont, &dimBrush, scaleF(6)});
        runner.push_back({L"A report carries the values you checked, the picture and your UEX name, and other "
                          L"datarunners can see it. UEX takes reports from registered datarunners only.",
                          &textFont, &dimBrush, scaleF(6)});
        runner.push_back({L"At a commodity terminal, select the terminal's own inventory, nothing picked, first row "
                          L"fully visible, then press Print Screen.",
                          &subFont, &faintBrush, scaleF(8)});
    }
    float runnerH = 0;
    if (!runner.empty()) {
        runnerH = scaleF(14) + scaleF(24) + scaleF(36);
        for (const Words& w : runner) {
            Gdiplus::RectF room;
            g.MeasureString(w.text.c_str(), -1, w.font, Gdiplus::RectF(0, 0, width, scaleF(400)), nullptr, &room);
            runnerH += room.Height + w.after;
        }
    }
    // what came of the last press or report, and what stands in the way
    std::wstring trouble;
    if (view.step != 1 && !account.hasToken) trouble = L"This build has no UEX app token. Reporting is unavailable.";
    else if (account.keyTrouble) trouble = L"UEX did not accept this key. Copy it again from your UEX account page and paste it.";
    else if (view.step == 1 && account.on && account.accountTrouble == "blocked") {
        trouble = L"UEX has blocked reports from this account.";
    } else if (view.step == 1 && account.on && account.accountTrouble == "unverified") {
        trouble = L"UEX needs this account verified with RSI first. You can do that on your UEX account page.";
    } else if (view.step == 1 && keyed && account.datarunner && account.accountTrouble == "datarunner") {
        trouble = L"UEX takes reports from registered datarunners only. Click Sign up on UEX, then send again.";
    }
    std::wstring news;
    if (!account.note.empty()) {
        news = (account.noteAt > 0 ? clockOf(account.noteAt, now) + L"  \u00B7  " : L"") + toW(account.note);
    }
    // the key's row: Get key, Paste key, the key's last four and Remove key -
    // Remove key under them where the row has no room (it ran into the key
    // in the narrowest window)
    const std::wstring keyText = keyed ? L"Key \u2026" + toW(account.keyEnd) : L"No key";
    bool removeBelow = false;
    if (view.step == 1 && keyed) {
        Gdiplus::RectF keyRoom;
        g.MeasureString(keyText.c_str(), -1, &textFont, Gdiplus::PointF(0, 0), &keyRoom);
        removeBelow = scaleF(96 + 10 + 96 + 12) + keyRoom.Width + scaleF(12 + 96) > width;
    }
    const float keyRowH = view.step == 1 ? scaleF(36) * (removeBelow ? 2 : 1) : 0.0f;
    const float lineH = scaleF(18);
    // what stands in the way takes the lines it needs - two in a narrow
    // window
    float troubleH = 0;
    if (!trouble.empty()) {
        Gdiplus::RectF room;
        g.MeasureString(trouble.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, width, scaleF(200)), nullptr, &room);
        troubleH = (std::max)(lineH, room.Height + scaleF(4));
    }
    // ...and so does the last word from UEX
    float newsH = 0;
    if (!news.empty()) {
        Gdiplus::RectF room;
        g.MeasureString(news.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, width, scaleF(200)), nullptr, &room);
        newsH = (std::max)(lineH, room.Height + scaleF(4));
    }
    const float buttonsH = scaleF(34);
    const float buttonW = scaleF(120);
    const float second = left + buttonW + scaleF(12);
    // The way out beside the title, or under it where the two do not fit
    // on one line
    const wchar_t* exitHint = view.welcome && view.step == 1 && !keyed ? L"Esc or click outside to skip"
                                                                       : L"Esc or click outside to close";
    Gdiplus::RectF titleW, exitW;
    g.MeasureString(title.c_str(), -1, &markFont, Gdiplus::PointF(0, 0), &titleW);
    g.MeasureString(exitHint, -1, &subFont, Gdiplus::PointF(0, 0), &exitW);
    const bool exitBelow = titleW.Width + scaleF(12) + exitW.Width > width;
    const float exitH = exitBelow ? scaleF(16) : 0.0f;
    const float cardH = scaleF(16) + scaleF(34) + exitH + wordsH + keyRowH + runnerH + troubleH +
                        newsH + scaleF(8) + buttonsH + scaleF(16);
    const float cardY = (std::max)(scaleF(view.welcome ? 70 : 100), ((float)ch - cardH) / 2.0f - scaleF(40));
    view.rect = Gdiplus::RectF(cardX, cardY, cardW, cardH);
    refplanGlassPane(g, view.rect, scaleF(R_CARD), scaleF(18), COL_CARD);

    float y = cardY + scaleF(16);
    g.DrawString(title.c_str(), -1, &markFont, Gdiplus::PointF(left, y), &textBrush);
    if (exitBelow) {
        g.DrawString(exitHint, -1, &subFont, Gdiplus::PointF(left, y + scaleF(30)), &faintBrush);
    } else {
        g.DrawString(exitHint, -1, &subFont, Gdiplus::RectF(left, y + scaleF(8), width, scaleF(16)), &rightAlign,
                     &faintBrush);
    }
    y += scaleF(34) + exitH;
    for (const Words& w : words) {
        Gdiplus::RectF room;
        g.MeasureString(w.text.c_str(), -1, w.font, Gdiplus::RectF(0, 0, width, scaleF(400)), nullptr, &room);
        g.DrawString(w.text.c_str(), -1, w.font, Gdiplus::RectF(left, y, width, room.Height + scaleF(2)), nullptr, w.brush);
        y += room.Height + w.after;
    }
    auto button = [&](const wchar_t* label, float x, float w, float top, ButtonKind kind, int action) {
        const Gdiplus::RectF box(x, top, w, scaleF(30));
        drawButton(g, box, label, btnFont, kind, isHot(hover, box), scaleF(R_CONTROL));
        view.hits.push_back({box, action});
        return box;
    };
    if (view.step == 1) {
        // the key: pasted, or not yet; its last four characters and nothing more
        const Gdiplus::RectF get = button(L"Get key", left, scaleF(96), y, ButtonKind::Secondary, 18);
        const Gdiplus::RectF paste = button(L"Paste key", get.GetRight() + scaleF(10), scaleF(96), y, ButtonKind::Secondary, 11);
        g.DrawString(keyText.c_str(), -1, &textFont, Gdiplus::PointF(paste.GetRight() + scaleF(12), y + scaleF(6)),
                     keyed ? &textBrush : &faintBrush);
        if (keyed) {
            button(L"Remove key", removeBelow ? left : left + width - scaleF(96), scaleF(96),
                   removeBelow ? y + scaleF(36) : y, ButtonKind::Ghost, 12);
        }
        y += keyRowH;
    }
    if (!runner.empty()) {
        hairline(g, left, y + scaleF(6), left + width);
        y += scaleF(14);
        const std::wstring heading = L"UEX DATARUNNER";
        g.DrawString(heading.c_str(), -1, &btnFont, Gdiplus::PointF(left, y + scaleF(2)), &textBrush);
        Gdiplus::RectF headRoom;
        g.MeasureString(heading.c_str(), -1, &btnFont, Gdiplus::PointF(0, 0), &headRoom);
        Gdiplus::SolidBrush stateBrush(account.datarunner ? COL_GREEN : COL_TEXT_FAINT);
        g.DrawString(account.datarunner ? L"  \u00B7  ON" : L"  \u00B7  OFF", -1, &btnFont,
                     Gdiplus::PointF(left + headRoom.Width, y + scaleF(2)), &stateBrush);
        y += scaleF(24);
        for (const Words& w : runner) {
            Gdiplus::RectF room;
            g.MeasureString(w.text.c_str(), -1, w.font, Gdiplus::RectF(0, 0, width, scaleF(400)), nullptr, &room);
            g.DrawString(w.text.c_str(), -1, w.font, Gdiplus::RectF(left, y, width, room.Height + scaleF(2)), nullptr,
                         w.brush);
            y += room.Height + w.after;
        }
        if (account.datarunner) {
            button(L"Turn off", left, buttonW, y, ButtonKind::Secondary, 22);
        } else {
            button(L"Turn on", left, buttonW, y, account.hasToken ? ButtonKind::Primary : ButtonKind::Ghost, 21);
        }
        button(L"Sign up on UEX", second, buttonW + scaleF(16), y, ButtonKind::Secondary, 23);
        y += scaleF(36);
    }
    if (!trouble.empty()) {
        g.DrawString(trouble.c_str(), -1, &subFont, Gdiplus::RectF(left, y, width, troubleH), nullptr, &redBrush);
        y += troubleH;
    }
    if (!news.empty()) {
        g.DrawString(news.c_str(), -1, &subFont, Gdiplus::RectF(left, y, width, newsH), nullptr, &dimBrush);
        y += newsH;
    }
    y += scaleF(8);
    if (view.step == 3) {
        button(L"Yes", left, buttonW, y, account.hasToken ? ButtonKind::Primary : ButtonKind::Ghost, 19);
        button(L"No", second, buttonW, y, ButtonKind::Secondary, 20);
    } else if (account.on) {
        button(L"Stop sending", left, buttonW, y, ButtonKind::Secondary, 17);
        button(L"Close", second, buttonW, y, ButtonKind::Ghost, 14);
    } else if (keyed) {
        button(L"Refinery jobs\u2026", left, buttonW + scaleF(20), y, ButtonKind::Secondary, 13);
        button(view.welcome ? L"Done" : L"Close", second + scaleF(20), buttonW, y, ButtonKind::Ghost, 14);
    } else {
        button(view.welcome ? L"Skip" : L"Close", left, buttonW, y, ButtonKind::Secondary, 14);
    }
}

// ---- UEX Datarunner ---------------------------------------------------------
// The pictures of a commodity terminal the player took with the game's Print
// Screen (Datarunner.h), one at a time on a card over the main window: each
// row's piece of the picture over what was read off it - green as read,
// yellow to check, red missing -, the terminal and the list, and Send once
// nothing stands in the way. The card never opens by itself: the foot of
// the window says pictures are waiting.

int MinerGUI::datarunnerWaiting() const {
    int waiting = 0;
    for (const auto& shot : datarunner_.shots) {
        if (shot->state != Datarunner::Shot::State::Sent && shot->state != Datarunner::Shot::State::Sending) waiting++;
    }
    return waiting;
}

std::wstring MinerGUI::datarunnerFootWords(bool reading, int waiting, int rows, int length) {
    const std::wstring dot = L"  \u00B7  ";
    // "4 of 14 rows"; more than the list holds - a name misread, one read
    // twice - or a length not known, the rows alone
    std::wstring count;
    if (rows > 0) {
        const bool within = length > 0 && rows <= length;
        count = std::to_wstring(rows) + (within ? L" of " + std::to_wstring(length) : std::wstring()) +
                ((within ? length : rows) == 1 ? L" row" : L" rows");
    }
    if (reading) {
        if (rows <= 0) return L"Reading the terminal" + dot + L"Hold the list still for a moment";
        const bool whole = length > 0 && rows == length;
        return L"Reading the terminal" + dot + count + dot + (whole ? L"Click to open" : L"Scroll down, then hold still");
    }
    if (waiting <= 0) return std::wstring();
    if (waiting > 1) return std::to_wstring(waiting) + L" terminal screenshots to check" + dot + L"Click to open";
    return L"1 terminal screenshot to check" + dot + (count.empty() ? std::wstring() : count + dot) + L"Click to open";
}

void MinerGUI::setDatarunner(const DatarunnerState& state) {
    const int shown = drIndex_ >= 0 && drIndex_ < (int)datarunner_.shots.size() ? datarunner_.shots[drIndex_]->id : 0;
    const bool had = !datarunner_.shots.empty();
    datarunner_ = state;
    int index = -1;
    for (size_t i = 0; i < datarunner_.shots.size(); i++) {
        if (datarunner_.shots[i]->id == shown) index = (int)i;
    }
    if (index >= 0) {
        drIndex_ = index;
    } else {
        // the picture on the card went: the next one in its place
        drIndex_ = (std::max)(0, (std::min)(drIndex_, (int)datarunner_.shots.size() - 1));
        drScroll_ = 0;
        endDatarunnerEdit();
    }
    // the pieces of pictures that are gone, let go
    for (auto it = drSnippets_.begin(); it != drSnippets_.end();) {
        const int id = std::atoi(it->first.c_str());
        const bool kept = std::any_of(datarunner_.shots.begin(), datarunner_.shots.end(),
                                      [&](const std::shared_ptr<const Datarunner::Shot>& s) { return s->id == id; });
        it = kept ? std::next(it) : drSnippets_.erase(it);
    }
    // the last picture gone: the card with it (the rail's page, opened
    // with none, stays)
    if (had && datarunner_.shots.empty() && datarunnerOpen_) showDatarunner(false);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::showDatarunner(bool on, bool evenEmpty) {
    if (on && datarunner_.shots.empty() && !evenEmpty) return;
    if (on) closeOtherSheets(datarunnerOpen_);
    if (on) toScanPage();   // (its card lies over the scan page)
    if (!on && drIntro_) showDatarunnerIntro(false);   // (and its introduction with it)
    datarunnerOpen_ = on;
    endDatarunnerEdit();
    drScroll_ = 0;
    // a card drawn by the parent cannot cover a child window: the buttons
    // take turns with it, as with the other cards
    buttonsUnderCard(on);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

// ---------------------------------------------------------------------------
// The Datarunner's introduction: how it works, five steps standing one under
// the other. They move up by themselves, one at a time, the one being read
// lit and the others faded; a wheel, a key or a click hands them over. The
// box and the ways out stay put at the foot.
// ---------------------------------------------------------------------------

namespace {

struct IntroStep {
    const wchar_t* heading;
    const wchar_t* text;
};
const IntroStep INTRO_STEPS[] = {
    {L"Connect your UEX account",
     L"Click Get key: your UEX account page opens at the Secret Key. Copy it, then click Paste key."},
    {L"Turn on the Datarunner",
     L"Click Turn on in the UEX account card. UEX takes reports from registered datarunners only: sign up on "
     L"UEX once."},
    {L"At a commodity terminal",
     L"Select the terminal\u2019s own inventory, nothing picked, first row fully visible. Hold the list still for "
     L"a moment. For a long list, scroll down, then hold still again. Print Screen works as well."},
    {L"Check the rows",
     L"When the list is read, click the line at the foot of the window. Every row is shown with its part of the "
     L"picture. Click a value to correct it."},
    {L"Send",
     L"Nothing is sent until you click Send. A report carries the values you checked, the picture and your UEX "
     L"name, and other datarunners can see it."},
};
constexpr int INTRO_STEP_COUNT = (int)(sizeof(INTRO_STEPS) / sizeof(INTRO_STEPS[0]));

}  // namespace

int MinerGUI::introReadMs(size_t characters) {
    return std::clamp(2000 + 30 * (int)characters, 4500, 8000);
}

MinerGUI::IntroAt MinerGUI::introAt(long long ms, const std::vector<int>& reads) {
    IntroAt at;
    const int n = (int)reads.size();
    long long t = (std::max)(0LL, ms), begun = 0;
    for (int i = 0; i < n; i++) {
        // the last one, reached: it stays, and nothing moves on any more
        if (i == n - 1) {
            at.step = i;
            at.done = true;
            return at;
        }
        // being read...
        if (t < reads[(size_t)i]) {
            at.step = i;
            at.nextMs = begun + reads[(size_t)i];
            return at;
        }
        t -= reads[(size_t)i];
        begun += reads[(size_t)i];
        // ...then moving on to the next
        if (t < INTRO_MOVE_MS) {
            at.step = i + 1;
            at.from = i;
            at.move = (float)t / (float)INTRO_MOVE_MS;
            at.nextMs = (std::max)(0LL, ms) + 16;
            return at;
        }
        t -= INTRO_MOVE_MS;
        begun += INTRO_MOVE_MS;
    }
    at.done = true;
    return at;
}

// each step's reading time, the first one's with the moment it takes to look up
static std::vector<int> introReads() {
    std::vector<int> reads;
    for (int i = 0; i < INTRO_STEP_COUNT; i++) {
        const size_t length = wcslen(INTRO_STEPS[i].heading) + wcslen(INTRO_STEPS[i].text);
        reads.push_back(MinerGUI::introReadMs(length) + (i == 0 ? MinerGUI::INTRO_LEAD_MS : 0));
    }
    return reads;
}

void MinerGUI::showDatarunnerIntro(bool on) {
    if (on) {
        drIntro_ = true;
        drIntroTicked_ = uexAccount_.introOff;
        drIntroAuto_ = true;
        drIntroStart_ = std::chrono::steady_clock::now();
        drIntroAtMs_ = -1;
        drIntroScroll_ = 0.0f;
        drIntroLit_ = 0;
        drIntroTick();
    } else if (drIntro_) {
        drIntro_ = false;
        drIntroAuto_ = false;
        drIntroAtMs_ = -1;
        if (hwnd_) KillTimer(hwnd_, TIMER_DR_INTRO);
        // the box as it was left, kept by the application
        if (drIntroTicked_ != uexAccount_.introOff && onUexAccount_) onUexAccount_(drIntroTicked_ ? 8 : 9, "");
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::stopDatarunnerIntro() {
    if (!drIntroAuto_) return;
    drIntroAuto_ = false;
    if (hwnd_) KillTimer(hwnd_, TIMER_DR_INTRO);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

// The clock looked at: drawn anew, and woken again when the next change is
// due - every frame while a step moves up, once a step while it is read
void MinerGUI::drIntroTick() {
    if (!hwnd_) return;
    KillTimer(hwnd_, TIMER_DR_INTRO);
    if (!drIntro_ || !drIntroAuto_) return;
    const long long ms = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::steady_clock::now() - drIntroStart_)
                             .count();
    const IntroAt at = introAt(ms, introReads());
    InvalidateRect(hwnd_, nullptr, FALSE);
    if (at.done) return;   // (the paint lets go of it once it is at the end)
    SetTimer(hwnd_, TIMER_DR_INTRO, (UINT)(std::max)(16LL, at.nextMs - ms), nullptr);
}

void MinerGUI::datarunnerIntroForShot(int step, bool ticked) {
    if (!datarunnerOpen_) showDatarunner(true, true);
    showDatarunnerIntro(true);
    if (hwnd_) KillTimer(hwnd_, TIMER_DR_INTRO);
    drIntroAuto_ = false;
    long long ms = 0;
    const std::vector<int> reads = introReads();
    if (step < 0) {
        ms = 3600000LL;
    } else {
        for (int k = 0; k < step && k < (int)reads.size(); k++) ms += reads[(size_t)k] + INTRO_MOVE_MS;
    }
    drIntroAtMs_ = ms;
    drIntroTicked_ = ticked;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::closeDatarunnerIntroForShot() {
    drIntroTicked_ = uexAccount_.introOff;
    showDatarunnerIntro(false);
}

void MinerGUI::showUexAccountCard() {
    uexWelcome_.welcome = false;
    uexWelcome_.step = 1;
    uexWelcome_.keyChangesAtPaste = -1;
    buttonsUnderCard(true);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, TRUE);
}

void MinerGUI::drawDatarunnerIntro(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font stepFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font btnFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font strongFont(&markFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT), greenBrush(COL_GREEN);
    Gdiplus::StringFormat rightLine;
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    Gdiplus::StringFormat middleLeft;
    middleLeft.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    middleLeft.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    const POINT hover = hoverMain_;
    auto measure = [&](const std::wstring& text, const Gdiplus::Font& font) {
        Gdiplus::RectF room;
        g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &room);
        return room.Width;
    };

    // The card the page's is, with its title, and what this is
    const float cardX = scaleF(8), cardY = scaleF(8);
    drRect_ = Gdiplus::RectF(cardX, cardY, (float)cw - 2 * cardX, (float)ch - 2 * cardY);
    refplanGlassPane(g, drRect_, scaleF(R_CARD), scaleF(18), COL_CARD);
    const float left = cardX + scaleF(14), width = drRect_.Width - 2 * scaleF(14), right = left + width;
    float y = cardY + scaleF(12);
    g.DrawString(L"UEX DATARUNNER", -1, &markFont, Gdiplus::PointF(left, y), &textBrush);
    g.DrawString(L"Esc to close", -1, &headFont, Gdiplus::RectF(left, y, width, scaleF(24)), &rightLine, &faintBrush);
    y += scaleF(32);
    g.DrawString(L"HOW IT WORKS", -1, &headFont, Gdiplus::PointF(left, y), &dimBrush);
    y += scaleF(26);
    const float viewTop = y;

    // The foot: the box on the left, the ways on the right - the box on a
    // line of its own where both do not fit on one
    const float bh = scaleF(30), gap = scaleF(10);
    const std::wstring tickWords = L"Don\u2019t show next time";
    const std::wstring uexWords = uexAccount_.keyEnd.empty() ? L"Connect UEX" : L"UEX account";
    const float boxS = scaleF(11), pad = scaleF(10);
    const float tickW = pad + boxS + scaleF(7) + measure(tickWords, btnFont) + pad;
    const float uexW = measure(uexWords, btnFont) + scaleF(32);
    const float closeW = scaleF(96);
    const bool oneLine = tickW + gap + uexW + gap + closeW <= width;
    const float buttonsY = drRect_.GetBottom() - scaleF(14) - bh;
    const float tickY = oneLine ? buttonsY : buttonsY - gap - bh;
    const Gdiplus::RectF closeBox(right - closeW, buttonsY, closeW, bh);
    const Gdiplus::RectF uexBox(closeBox.X - gap - uexW, buttonsY, uexW, bh);
    const Gdiplus::RectF tickBox(left, tickY, tickW, bh);
    hairline(g, left, tickY - scaleF(12), right);
    const float viewBottom = tickY - scaleF(20);
    drawButton(g, closeBox, L"Close", btnFont, ButtonKind::Primary, isHot(hover, closeBox), scaleF(R_CONTROL));
    drHits_.push_back({closeBox, 32, -1, 0});
    drawButton(g, uexBox, uexWords.c_str(), btnFont, ButtonKind::Secondary, isHot(hover, uexBox), scaleF(R_CONTROL));
    drHits_.push_back({uexBox, 31, -1, 0});
    {
        // the box, as the Blueprints window has its
        const bool hot = isHot(hover, tickBox);
        drawButton(g, tickBox, L"", btnFont, ButtonKind::Secondary, hot, scaleF(R_CONTROL));
        const Gdiplus::RectF box(tickBox.X + pad, tickBox.Y + (bh - boxS) / 2.0f, boxS, boxS);
        if (drIntroTicked_) {
            fillRoundRect(g, box, scaleF(2), COL_ACCENT);
            Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.8f));
            g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(5.5f), box.X + scaleF(4.5f), box.Y + scaleF(8));
            g.DrawLine(&tick, box.X + scaleF(4.5f), box.Y + scaleF(8), box.X + scaleF(8.5f), box.Y + scaleF(3));
        } else {
            strokeRoundRect(g, box, scaleF(2), hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
        }
        Gdiplus::SolidBrush ink(hot ? COL_TEXT : tint(COL_TEXT, 215));
        g.DrawString(tickWords.c_str(), -1, &btnFont,
                     Gdiplus::RectF(box.GetRight() + scaleF(7), tickBox.Y, tickBox.GetRight() - box.GetRight(), bh),
                     &middleLeft, &ink);
        drHits_.push_back({tickBox, 30, -1, 0});
    }

    // What goes with each step, under its words: the buttons it names as
    // the app draws them, the game's terminal, a row being checked. Its
    // height, and drawn where `draw` says so. Measuring, it notes where its
    // texts and buttons stand in the steps (`bands`, with the numbers,
    // headings and lines): the view shows each whole or not at all.
    const float numD = scaleF(24);
    const float textLeft = left + numD + scaleF(12);
    const float textW = right - textLeft;
    std::vector<std::pair<float, float>> bands;
    const auto lineHeight = [&](const Gdiplus::Font& font) {
        Gdiplus::RectF one;
        g.MeasureString(L"Ag", -1, &font, Gdiplus::PointF(0, 0), &one);
        return one.Height;
    };
    const float textLineH = lineHeight(textFont), strongLineH = lineHeight(strongFont);
    // A text broken by fitLines (at GDI+'s widths, so the Linux build breaks
    // where Windows does), drawn a line at a time: a line the view's edge
    // would cut is left out whole
    const auto linesOf = [](const std::wstring& text) {
        std::vector<std::wstring> lines;
        for (size_t from = 0;;) {
            const size_t at = text.find(L'\n', from);
            lines.push_back(text.substr(from, at == std::wstring::npos ? std::wstring::npos : at - from));
            if (at == std::wstring::npos) break;
            from = at + 1;
        }
        return lines;
    };
    Gdiplus::StringFormat plainLines;
    plainLines.SetTrimming(Gdiplus::StringTrimmingNone);
    const auto drawLines = [&](const std::vector<std::wstring>& lines, const Gdiplus::Font& font, float lineH, float x,
                               float y, const Gdiplus::Brush& brush) {
        for (size_t k = 0; k < lines.size(); k++) {
            g.DrawString(lines[k].c_str(), -1, &font,
                         Gdiplus::RectF(x, y + (float)k * lineH, textW, lineH + scaleF(2)), &plainLines, &brush);
        }
    };
    struct Fit {
        float w, h;
    };
    const auto sized = [&](Gdiplus::Bitmap* picture, float natural) {
        // a picture at its own size (`natural` of its pixels a point), no wider than the words
        if (!picture) return Fit{0.0f, 0.0f};
        const float w = (std::min)(textW, scaleF((float)picture->GetWidth() * natural));
        return Fit{w, w * (float)picture->GetHeight() / (float)picture->GetWidth()};
    };
    Gdiplus::Bitmap* terminal = carriedPicture("INTRO_TERMINAL", drIntroShots_[0]);
    Gdiplus::Bitmap* rowShot = carriedPicture("INTRO_ROW", drIntroShots_[1]);
    const auto visual = [&](int i, float vx, float vy, bool draw) -> float {
        const auto band = [&](float top, float height) {
            if (!draw) bands.push_back({top, top + height});
        };
        const auto button = [&](const wchar_t* label, float bx, float by2, ButtonKind kind) {
            const float bw = (std::max)(scaleF(96), measure(label, btnFont) + scaleF(32));
            if (draw) drawButton(g, Gdiplus::RectF(bx, by2, bw, bh), label, btnFont, kind, false, scaleF(R_CONTROL));
            band(by2, bh);
            return bw;
        };
        switch (i) {
            case 0: {
                const float w = button(L"Get key", vx, vy, ButtonKind::Secondary);
                button(L"Paste key", vx + w + gap, vy, ButtonKind::Secondary);
                return bh;
            }
            case 1: {
                if (draw) {
                    const std::wstring heading = L"UEX DATARUNNER";
                    g.DrawString(heading.c_str(), -1, &btnFont, Gdiplus::PointF(vx, vy), &textBrush);
                    g.DrawString(L"  \u00B7  OFF", -1, &btnFont, Gdiplus::PointF(vx + measure(heading, btnFont), vy),
                                 &faintBrush);
                }
                band(vy, lineHeight(btnFont));
                const float w = button(L"Turn on", vx, vy + scaleF(24), ButtonKind::Primary);
                button(L"Sign up on UEX", vx + w + gap, vy + scaleF(24), ButtonKind::Secondary);
                return scaleF(24) + bh;
            }
            case 2: {
                const Fit s = sized(terminal, 0.68f);
                const float lineY = vy + (s.h > 0 ? s.h + scaleF(8) : 0.0f);
                // the foot's line as it reads then, broken where its parts meet
                const Fitted line = fitLines(g, datarunnerFootWords(true, 0, 4, 14), strongFont, textW);
                const std::vector<std::wstring> lines = linesOf(line.text);
                if (draw) {
                    if (terminal) {
                        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                        g.DrawImage(terminal, Gdiplus::RectF(vx, vy, s.w, s.h));
                    }
                    drawLines(lines, strongFont, strongLineH, vx, lineY + scaleF(1), accentBrush);
                }
                for (size_t k = 0; k < lines.size(); k++) {
                    band(lineY + scaleF(1) + (float)k * strongLineH, strongLineH);
                }
                return lineY - vy + scaleF(18) + line.more;
            }
            case 3: {
                const Fit s = sized(rowShot, 1.0f);
                if (draw && rowShot) {
                    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                    g.DrawImage(rowShot, Gdiplus::RectF(vx, vy, s.w, s.h));
                }
                return s.h;
            }
            default: {
                if (draw) {
                    g.DrawString(L"READY - Click Send to report 3 rows to UEX", -1, &textFont,
                                 Gdiplus::RectF(vx, vy, textW, scaleF(18)), &middleLeft, &greenBrush);
                }
                band(vy, scaleF(18));
                button(L"Send", vx, vy + scaleF(26), ButtonKind::Primary);
                return scaleF(26) + bh;
            }
        }
    };

    // Laid out first, so the view knows where each step stands
    struct Laid {
        float top, height;
        std::vector<std::wstring> lines;   // its words, a line each
    };
    std::vector<Laid> laid;
    float contentY = 0.0f;
    const float between = scaleF(28);
    for (int i = 0; i < INTRO_STEP_COUNT; i++) {
        Laid l{contentY, 0.0f, linesOf(fitLines(g, INTRO_STEPS[i].text, textFont, textW).text)};
        bands.push_back({contentY, contentY + numD});   // its number and heading
        float y = contentY + numD + scaleF(6);
        for (size_t k = 0; k < l.lines.size(); k++) {
            bands.push_back({y + (float)k * textLineH, y + (float)(k + 1) * textLineH});
        }
        y += (float)l.lines.size() * textLineH + scaleF(10);
        y += visual(i, textLeft, y, false);
        l.height = y - contentY;
        laid.push_back(std::move(l));
        contentY = y + between;
    }
    const float content = contentY - between;
    const float view = (std::max)(scaleF(40), viewBottom - viewTop);
    const float most = (std::max)(0.0f, content - view);
    const auto target = [&](int i) { return std::clamp(laid[(size_t)i].top - scaleF(4), 0.0f, most); };

    // Where it stands: by the clock while it runs by itself (or where a
    // picture of it says), else where the wheel left it. Only the step
    // being read is lit while it runs; at the end and by hand all are.
    std::vector<float> lit(INTRO_STEP_COUNT, 1.0f);
    if (drIntroAuto_ || drIntroAtMs_ >= 0) {
        const long long ms =
            drIntroAtMs_ >= 0 ? drIntroAtMs_
                              : (long long)std::chrono::duration_cast<std::chrono::milliseconds>(
                                    std::chrono::steady_clock::now() - drIntroStart_)
                                    .count();
        const IntroAt at = introAt(ms, introReads());
        const float eased = at.from >= 0 ? at.move * at.move * (3.0f - 2.0f * at.move) : 1.0f;
        drIntroScroll_ = at.from >= 0 ? target(at.from) + (target(at.step) - target(at.from)) * eased : target(at.step);
        drIntroLit_ = at.step;
        if (!at.done) {
            std::fill(lit.begin(), lit.end(), 0.0f);
            lit[(size_t)at.step] = eased;
            if (at.from >= 0) lit[(size_t)at.from] = 1.0f - eased;
        } else if (drIntroAuto_) {
            drIntroAuto_ = false;   // at the end: from here on by hand
        }
    }
    drIntroScroll_ = std::clamp(drIntroScroll_, 0.0f, most);
    drIntroView_ = view;
    drIntroContent_ = content;
    drIntroTops_.clear();
    for (const Laid& l : laid) drIntroTops_.push_back(l.top);

    // ...and drawn, inside their view. It ends on whole pixels, and before a
    // line, a button or a heading its edge would cut by more than a pixel -
    // short of the pixel that one's smoothed edge would show in.
    const float onPage = viewTop - drIntroScroll_;
    float clipTop = std::round(viewTop), clipBottom = std::round(viewTop + view);
    for (bool moved = true; moved;) {
        moved = false;
        for (const auto& [bandTop, bandBottom] : bands) {
            const float y0 = onPage + bandTop, y1 = onPage + bandBottom;
            if (y0 < clipTop - 1.0f && y1 > clipTop) {
                clipTop = std::ceil(y1);
                moved = true;
            }
            if (y1 > clipBottom + 1.0f && y0 < clipBottom) {
                clipBottom = std::floor(y0);
                moved = true;
            }
        }
    }
    const Gdiplus::GraphicsState outside = g.Save();
    g.SetClip(Gdiplus::RectF(drRect_.X, clipTop, drRect_.Width, (std::max)(0.0f, clipBottom - clipTop)));
    for (int i = 0; i < INTRO_STEP_COUNT; i++) {
        const Laid& l = laid[(size_t)i];
        const float top = viewTop + l.top - drIntroScroll_;
        if (top > viewTop + view || top + l.height < viewTop) continue;
        const bool on = lit[(size_t)i] > 0.5f;
        const Gdiplus::RectF disc(left, top, numD, numD);
        Gdiplus::SolidBrush discBrush(on ? COL_ACCENT : tint(COL_TEXT, 26));
        g.FillEllipse(&discBrush, disc);
        Gdiplus::SolidBrush numberInk(on ? COL_ACCENT_INK : COL_TEXT_DIM);
        g.DrawString(std::to_wstring(i + 1).c_str(), -1, &btnFont, disc, &centred, &numberInk);
        g.DrawString(INTRO_STEPS[i].heading, -1, &stepFont, Gdiplus::RectF(textLeft, top, textW, numD), &middleLeft,
                     &textBrush);
        float sy = top + numD + scaleF(6);
        drawLines(l.lines, textFont, textLineH, textLeft, sy, dimBrush);
        sy += (float)l.lines.size() * textLineH + scaleF(10);
        visual(i, textLeft, sy, true);
        // the steps not being read, faded
        if (lit[(size_t)i] < 1.0f) {
            Gdiplus::SolidBrush veil(tint(COL_CARD, (int)std::lround(170.0f * (1.0f - lit[(size_t)i]))));
            g.FillRectangle(&veil, Gdiplus::RectF(drRect_.X, top - scaleF(8), drRect_.Width, l.height + scaleF(16)));
        }
        // a click on a step: read on by hand
        const float hitTop = (std::max)(top, viewTop), hitBottom = (std::min)(top + l.height, viewTop + view);
        if (hitBottom > hitTop) drHits_.push_back({Gdiplus::RectF(left, hitTop, width, hitBottom - hitTop), 33, i, 0});
    }
    g.Restore(outside);
}

void MinerGUI::openDatarunnerForShot(int index, int kind, int row, const std::wstring& entry) {
    if (index < 0 || index >= (int)datarunner_.shots.size()) {
        showDatarunner(false);
        return;
    }
    if (!datarunnerOpen_) showDatarunner(true);
    drIndex_ = index;
    endDatarunnerEdit();
    if (kind == 6 || kind == 7) {
        drEditRow_ = row;
        drEditField_ = kind;
        drEntry_ = entry;
    } else if (kind == 5 || kind == 8 || kind == 9) {
        drListKind_ = kind;
        drListRow_ = row;
        drFilter_ = entry;
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::datarunnerDo(int action, int row, int value) {
    if (drIndex_ < 0 || drIndex_ >= (int)datarunner_.shots.size() || !onDatarunner_) return;
    // (the application answers with the pictures anew: nothing of the old
    // ones is held across this)
    onDatarunner_(action, datarunner_.shots[drIndex_]->id, row, value);
}

void MinerGUI::endDatarunnerEdit() {
    drEditRow_ = -1;
    drEditField_ = 0;
    drEntry_.clear();
    drListKind_ = 0;
    drListRow_ = -1;
    drFilter_.clear();
}

// A figure typed into a value: kept. Nothing typed keeps the value as it
// stands - looked at and found right.
void MinerGUI::commitDatarunnerEdit() {
    if (drEditRow_ < 0 || drIndex_ < 0 || drIndex_ >= (int)datarunner_.shots.size()) {
        endDatarunnerEdit();
        return;
    }
    const Datarunner::Shot& shot = *datarunner_.shots[drIndex_];
    const int row = drEditRow_, field = drEditField_;
    const std::wstring entry = drEntry_;
    endDatarunnerEdit();
    if (row >= (int)shot.rows.size()) return;
    long long value = field == 6 ? shot.rows[row].stock : shot.rows[row].price;
    if (!entry.empty()) value = std::wcstoll(entry.c_str(), nullptr, 10);
    if (value < 0 || value > 2000000000LL) return;
    datarunnerDo(field, row, (int)value);
}

// What a dropped list offers: the game's words for the stock's level; UEX's
// commodities nearest the name read, or those with the letters typed; the
// terminals the picture can be of, or every one with the letters typed
std::vector<std::pair<std::wstring, int>> MinerGUI::datarunnerListEntries() const {
    std::vector<std::pair<std::wstring, int>> entries;
    if (drIndex_ < 0 || drIndex_ >= (int)datarunner_.shots.size()) return entries;
    const Datarunner::Shot& shot = *datarunner_.shots[drIndex_];
    auto folded = [](const std::wstring& s) {
        std::wstring out;
        for (wchar_t c : s) {
            if (std::iswalnum(c)) out += (wchar_t)std::towupper(c);
        }
        return out;
    };
    const std::wstring typed = folded(drFilter_);
    constexpr size_t SHOWN = 8;
    if (drListKind_ == 5) {
        for (int level = 7; level >= 1; level--) entries.push_back({toW(commodityLevelWords(level)), level});
    } else if (drListKind_ == 8 && datarunner_.commodities) {
        if (typed.empty() && drListRow_ >= 0 && drListRow_ < (int)shot.rows.size()) {
            for (const auto& [name, id] : Datarunner::nearestCommodities(shot.rows[drListRow_].read, *datarunner_.commodities, SHOWN)) {
                entries.push_back({toW(name), id});
            }
        } else {
            for (const auto& [name, id] : *datarunner_.commodities) {
                if (entries.size() >= SHOWN) break;
                if (folded(toW(name)).find(typed) != std::wstring::npos) entries.push_back({toW(name), id});
            }
        }
    } else if (drListKind_ == 9) {
        if (typed.empty() && !shot.terminals.empty()) {
            for (const auto& [id, name] : shot.terminals) entries.push_back({toW(name), id});
        } else if (datarunner_.terminals) {
            for (const auto& [id, name] : *datarunner_.terminals) {
                if (entries.size() >= SHOWN) break;
                if (folded(toW(name)).find(typed) != std::wstring::npos) entries.push_back({toW(name), id});
            }
        }
    }
    return entries;
}

// A row's piece of the picture, at the size it is drawn: brought down with
// OpenCV's area filter, as GDI+ and the Linux build's painter would blur it
Gdiplus::Bitmap* MinerGUI::datarunnerSnippet(const Datarunner::Shot& shot, size_t row, int w, int h) {
    if (row >= shot.rows.size() || shot.rows[row].snippet.empty() || w < 4 || h < 4) return nullptr;
    const std::string key = std::to_string(shot.id) + ":" + std::to_string(row) + ":" + std::to_string(w) + "x" +
                            std::to_string(h);
    const auto found = drSnippets_.find(key);
    if (found != drSnippets_.end()) return found->second.get();
    if (drSnippets_.size() > 400) drSnippets_.clear();   // a window dragged through many sizes
    cv::Mat sized, bgra;
    cv::resize(shot.rows[row].snippet, sized, cv::Size(w, h), 0, 0, cv::INTER_AREA);
    cv::cvtColor(sized, bgra, cv::COLOR_BGR2BGRA);   // opaque, so plain and premultiplied are one
    auto picture = std::make_unique<Gdiplus::Bitmap>(w, h, PixelFormat32bppPARGB);
    Gdiplus::Rect all(0, 0, w, h);
    Gdiplus::BitmapData bits;
    if (picture->LockBits(&all, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB, &bits) != Gdiplus::Ok) return nullptr;
    for (int y = 0; y < h; y++) {
        std::memcpy(static_cast<BYTE*>(bits.Scan0) + (ptrdiff_t)y * bits.Stride, bgra.ptr(y), (size_t)w * 4);
    }
    picture->UnlockBits(&bits);
    Gdiplus::Bitmap* kept = picture.get();
    drSnippets_[key] = std::move(picture);
    return kept;
}

bool MinerGUI::datarunnerChar(wchar_t c) {
    // its introduction: Esc puts it away and leaves the page; any other key
    // takes over from it
    if (drIntro_) {
        if (c == VK_ESCAPE) showDatarunnerIntro(false);
        else stopDatarunnerIntro();
        return true;
    }
    if (drEditRow_ >= 0) {
        if (c == VK_RETURN || c == VK_TAB) {
            commitDatarunnerEdit();
        } else if (c == VK_ESCAPE) {
            endDatarunnerEdit();
        } else if (c == VK_BACK) {
            if (!drEntry_.empty()) drEntry_.pop_back();
        } else if (c >= L'0' && c <= L'9' && drEntry_.size() < 9) {
            drEntry_ += c;
        }
    } else if (drListKind_ != 0) {
        if (c == VK_ESCAPE) {
            endDatarunnerEdit();
        } else if (c == VK_RETURN) {
            // the first one offered
            const auto entries = datarunnerListEntries();
            const int kind = drListKind_, row = drListRow_;
            endDatarunnerEdit();
            if (!entries.empty()) datarunnerDo(kind == 5 ? 5 : kind == 8 ? 8 : 9, row, entries.front().second);
        } else if (drListKind_ == 5 && c >= L'1' && c <= L'7') {
            const int row = drListRow_;
            endDatarunnerEdit();
            datarunnerDo(5, row, c - L'0');
        } else if (drListKind_ != 5 && c == VK_BACK) {
            if (!drFilter_.empty()) drFilter_.pop_back();
        } else if (drListKind_ != 5 && c >= L' ' && drFilter_.size() < 32) {
            drFilter_ += c;
        }
    } else if (c == VK_ESCAPE) {
        showDatarunner(false);
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void MinerGUI::pressDatarunner(const DrHit& hit, HWND owner) {
    // a figure being typed is kept by a click anywhere else
    if (drEditRow_ >= 0 && !((hit.kind == 9 || hit.kind == 10) && hit.row == drEditRow_)) commitDatarunnerEdit();
    if (hit.kind != 14) {
        drListKind_ = 0;
        drListRow_ = -1;
        drFilter_.clear();
    }
    const int count = (int)datarunner_.shots.size();
    switch (hit.kind) {
        case 1:   // Send
            datarunnerDo(1, -1, 0);
            break;
        case 2:   // Discard, or Close once sent
            datarunnerDo(2, -1, 0);
            break;
        case 3:   // Back
            if (drIndex_ > 0) drIndex_--;
            drScroll_ = 0;
            endDatarunnerEdit();
            break;
        case 4:   // Next
            if (drIndex_ + 1 < count) drIndex_++;
            drScroll_ = 0;
            endDatarunnerEdit();
            break;
        case 5:   // Remove, Restore
            datarunnerDo(3, hit.row, 0);
            break;
        case 6:   // Confirm
            datarunnerDo(4, hit.row, 0);
            break;
        case 7:   // the commodity: picked from UEX's
            drListKind_ = 8;
            drListRow_ = hit.row;
            break;
        case 8:   // the level: picked from the game's words
            drListKind_ = 5;
            drListRow_ = hit.row;
            break;
        case 9:   // the stock and the price: typed
        case 10:
            if (drEditRow_ != hit.row || drEditField_ != (hit.kind == 9 ? 6 : 7)) {
                drEditRow_ = hit.row;
                drEditField_ = hit.kind == 9 ? 6 : 7;
                drEntry_.clear();
            }
            break;
        case 11:  // the terminal: one of those it can be, or any
            drListKind_ = 9;
            drListRow_ = -1;
            break;
        case 12:  // BUY, SELL
        case 13:
            datarunnerDo(10, -1, hit.kind == 12 ? 1 : 2);
            break;
        case 14: {  // a list's entry
            const int kind = drListKind_, row = drListRow_;
            endDatarunnerEdit();
            datarunnerDo(kind == 5 ? 5 : kind == 8 ? 8 : 9, row, hit.value);
            break;
        }
        case 15:  // UEX's page for becoming a datarunner
            ShellExecuteW(owner, L"open", L"https://uexcorp.space/data/signup", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case 16:  // the picture, whole, in the player's own viewer: the game's, or Bedrock's own where the game's was black
            if (drIndex_ >= 0 && drIndex_ < count) {
                const Datarunner::Shot& open = *datarunner_.shots[drIndex_];
                const std::filesystem::path& picture = open.shown.empty() ? open.file : open.shown;
                if (!picture.empty()) {
                    ShellExecuteW(owner, L"open", picture.wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
            }
            break;
        // ...and its introduction
        case 30:  // Don't show next time
            drIntroTicked_ = !drIntroTicked_;
            break;
        case 31:  // Connect UEX, UEX account: the account card over it
            stopDatarunnerIntro();
            showUexAccountCard();
            break;
        case 32:  // Close: the page under it
            showDatarunnerIntro(false);
            break;
        case 33:  // a step: read on from there by hand
            stopDatarunnerIntro();
            drIntroLit_ = hit.row;
            break;
        case 34:  // How it works, from the page
            showDatarunnerIntro(true);
            break;
        default:
            break;
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::drawDatarunnerCard(Gdiplus::Graphics& g, int cw, int ch) {
    drHits_.clear();
    drRect_ = drRows_ = drList_ = Gdiplus::RectF();
    if (drIntro_) {
        drawDatarunnerIntro(g, cw, ch);
        return;
    }
    // Beside "Esc to close" on both cards: the way to the introduction
    const auto introLink = [&](const Gdiplus::Font& font, float left, float y, float width) {
        Gdiplus::RectF esc, words;
        g.MeasureString(L"Esc to close", -1, &font, Gdiplus::PointF(0, 0), &esc);
        g.MeasureString(L"How it works", -1, &font, Gdiplus::PointF(0, 0), &words);
        const Gdiplus::RectF at(left + width - esc.Width - scaleF(16) - words.Width, y, words.Width + scaleF(2),
                                scaleF(24));
        Gdiplus::StringFormat middle;
        middle.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        middle.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::SolidBrush linkBrush(isHot(hoverMain_, at) ? COL_ACCENT_HI : COL_ACCENT);
        g.DrawString(L"How it works", -1, &font, at, &middle, &linkBrush);
        drHits_.push_back({at, 34, -1, 0});
    };
    if (datarunner_.shots.empty()) {
        // the rail's page with no picture waiting: the card, saying so
        Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
        Gdiplus::StringFormat rightLine;
        rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
        rightLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        const float cardX = scaleF(8), cardY = scaleF(8);
        drRect_ = Gdiplus::RectF(cardX, cardY, (float)cw - 2 * cardX, (float)ch - 2 * cardY);
        refplanGlassPane(g, drRect_, scaleF(R_CARD), scaleF(18), COL_CARD);
        const float left = cardX + scaleF(14), width = drRect_.Width - 2 * scaleF(14);
        const float y = cardY + scaleF(12);
        g.DrawString(L"UEX DATARUNNER", -1, &markFont, Gdiplus::PointF(left, y), &textBrush);
        g.DrawString(L"Esc to close", -1, &headFont, Gdiplus::RectF(left, y, width, scaleF(24)), &rightLine,
                     &faintBrush);
        introLink(headFont, left, y, width);
        g.DrawString(L"NO TERMINAL SCREENSHOTS TO CHECK", -1, &headFont, Gdiplus::PointF(left, y + scaleF(32)),
                     &dimBrush);
        return;
    }
    if (drIndex_ < 0 || drIndex_ >= (int)datarunner_.shots.size()) drIndex_ = 0;
    const Datarunner::Shot& shot = *datarunner_.shots[drIndex_];
    const size_t index = (size_t)drIndex_;
    const std::string blocked = index < datarunner_.blocked.size() ? datarunner_.blocked[index] : std::string();
    const std::vector<int> noHolds;
    const std::vector<int>& holds = index < datarunner_.holds.size() ? datarunner_.holds[index] : noHolds;
    const std::string version = index < datarunner_.versions.size() ? datarunner_.versions[index] : std::string();
    using State = Datarunner::Shot::State;
    const bool open = shot.state != State::Sending && shot.state != State::Sent;
    const long long now = (long long)std::time(nullptr);
    const POINT hover = hoverMain_;

    Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font chipFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font btnFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font rowBtnFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush greenBrush(COL_GREEN), yellowBrush(COL_YELLOW), redBrush(COL_RED);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    Gdiplus::StringFormat rightLine;
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);

    // The whole window, but for a rim: the rows want the room
    const float cardX = scaleF(8), cardY = scaleF(8);
    const float cardW = (float)cw - 2 * cardX, cardH = (float)ch - 2 * cardY;
    drRect_ = Gdiplus::RectF(cardX, cardY, cardW, cardH);
    refplanGlassPane(g, drRect_, scaleF(R_CARD), scaleF(18), COL_CARD);
    const float left = cardX + scaleF(14);
    const float width = cardW - 2 * scaleF(14);
    auto measure = [&](const std::wstring& text, const Gdiplus::Font& font) {
        Gdiplus::RectF room;
        g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &room);
        return room.Width;
    };
    auto button = [&](const wchar_t* label, float x, float top, float w, float h, const Gdiplus::Font& font,
                      ButtonKind kind, int hitKind, int row) {
        const Gdiplus::RectF box(x, top, w, h);
        drawButton(g, box, label, font, kind, hitKind > 0 && isHot(hover, box), scaleF(R_CONTROL));
        if (hitKind > 0) drHits_.push_back({box, hitKind, row, 0});
        return box;
    };

    // The title, and the way out
    float y = cardY + scaleF(12);
    g.DrawString(L"UEX DATARUNNER", -1, &markFont, Gdiplus::PointF(left, y), &textBrush);
    g.DrawString(L"Esc to close", -1, &headFont, Gdiplus::RectF(left, y, width, scaleF(24)), &rightLine, &faintBrush);
    introLink(headFont, left, y, width);
    y += scaleF(32);

    // Which picture, when it was taken, and the way to see it whole
    {
        std::wstring which = L"PICTURE " + std::to_wstring(drIndex_ + 1) + L" OF " +
                             std::to_wstring(datarunner_.shots.size());
        if (shot.taken > 0) which += L"  \u00B7  TAKEN " + upperWords(clockOf(shot.taken, now));
        const std::wstring link = L"Open picture";
        const float linkW = measure(link, headFont);
        g.DrawString(which.c_str(), -1, &headFont, Gdiplus::RectF(left, y, width - linkW - scaleF(12), scaleF(16)),
                     &oneLine, &dimBrush);
        // the game's picture, or Bedrock's own where it was read instead
        if (!shot.shown.empty() || (!shot.file.empty() && !shot.own)) {
            const Gdiplus::RectF at(left + width - linkW - scaleF(2), y, linkW + scaleF(2), scaleF(16));
            Gdiplus::SolidBrush linkBrush(isHot(hover, at) ? COL_ACCENT_HI : COL_ACCENT);
            g.DrawString(link.c_str(), -1, &headFont, at, &rightLine, &linkBrush);
            drHits_.push_back({at, 16, -1, 0});
        }
        y += scaleF(22);
    }

    // The terminal, and the list it shows: BUY what it sells, SELL what it buys
    {
        const std::wstring label = L"TERMINAL";
        const float labelW = measure(label, headFont) + scaleF(8);
        const float sideW = scaleF(52);
        g.DrawString(label.c_str(), -1, &headFont, Gdiplus::RectF(left, y, labelW, scaleF(24)), &oneLine, &faintBrush);
        std::wstring name;
        for (const auto& [id, written] : shot.terminals) {
            if (id == shot.terminal) name = toW(written);
        }
        if (name.empty() && shot.terminal > 0 && datarunner_.terminals) {
            for (const auto& [id, written] : *datarunner_.terminals) {
                if (id == shot.terminal) name = toW(written);
            }
        }
        const bool known = shot.terminal > 0;
        if (!known) {
            name = shot.terminals.size() > 1 ? L"Select terminal  \u00B7  " + std::to_wstring(shot.terminals.size()) +
                                                   L" at this place"
                                             : std::wstring(L"Select terminal");
        }
        const Gdiplus::RectF box(left + labelW, y, width - labelW - 2 * sideW - scaleF(12), scaleF(24));
        drListAnchor_ = drListKind_ == 9 ? box : drListAnchor_;
        const bool hot = open && isHot(hover, box);
        const Gdiplus::Color tone = known ? COL_GREEN : COL_RED;
        fillRoundRect(g, box, scaleF(R_CONTROL), drListKind_ == 9 ? COL_CARD_HI : tint(tone, 26));
        strokeRoundRect(g, box, scaleF(R_CONTROL), drListKind_ == 9 ? COL_ACCENT : tint(tone, hot ? 255 : 170));
        Gdiplus::SolidBrush ink(known ? COL_TEXT : COL_RED);
        g.DrawString(name.c_str(), -1, &textFont,
                     Gdiplus::RectF(box.X + scaleF(8), box.Y, box.Width - scaleF(14), box.Height), &oneLine, &ink);
        if (open) drHits_.push_back({box, 11, -1, 0});
        const float sideX = box.GetRight() + scaleF(12);
        const ButtonKind buy = shot.side == 1 ? ButtonKind::Selected : ButtonKind::Secondary;
        const ButtonKind sell = shot.side == 2 ? ButtonKind::Selected : ButtonKind::Secondary;
        button(L"BUY", sideX, y, sideW, scaleF(24), rowBtnFont, buy, open ? 12 : 0, -1);
        button(L"SELL", sideX + sideW, y, sideW, scaleF(24), rowBtnFont, sell, open ? 13 : 0, -1);
        if (shot.side == 0) {
            // neither made out: the pair framed as missing
            strokeRoundRect(g, Gdiplus::RectF(sideX, y, 2 * sideW, scaleF(24)), scaleF(R_CONTROL), COL_RED);
        }
        y += scaleF(30);
    }

    // Where, and of which game
    {
        std::wstring where = L"PLACE  " + (shot.place.empty() ? std::wstring(L"NOT KNOWN") : upperWords(toW(shot.place)));
        where += L"  \u00B7  GAME " + (version.empty() ? std::wstring(L"VERSION NOT KNOWN")
                                                       : toW(version) + L" " + upperWords(toW(shot.channel)));
        g.DrawString(where.c_str(), -1, &headFont, Gdiplus::RectF(left, y, width, scaleF(16)), &oneLine, &faintBrush);
        y += scaleF(24);
    }

    // The columns the values stand in, under their names
    const float gap = scaleF(4);
    const float nameW = std::floor(width * 0.41f), levelW = std::floor(width * 0.26f);
    const float stockW = std::floor(width * 0.15f);
    const float priceW = width - nameW - levelW - stockW - 3 * gap;
    const float colX[4] = {left, left + nameW + gap, left + nameW + levelW + 2 * gap,
                           left + nameW + levelW + stockW + 3 * gap};
    const float colW[4] = {nameW, levelW, stockW, priceW};
    {
        const wchar_t* heads[4] = {L"COMMODITY", L"INVENTORY", L"SCU", L"aUEC / SCU"};
        for (int c = 0; c < 4; c++) {
            // a name wider than its column (the price's, in the narrowest
            // window) starts as much further left, at most at the column's
            // edge, and stays whole
            const float over = (std::min)(scaleF(6), (std::max)(0.0f, lineWidth(g, heads[c], headFont) - colW[c]));
            g.DrawString(heads[c], -1, &headFont, Gdiplus::RectF(colX[c] + scaleF(6) - over, y, colW[c] + over, scaleF(14)),
                         &oneLine, &faintBrush);
        }
        y += scaleF(18);
    }

    // The foot first: it decides how much room the rows have
    int toSend = 0;
    for (size_t i = 0; i < shot.rows.size(); i++) {
        if (!shot.rows[i].removed && (i >= holds.size() || holds[i] != (int)Datarunner::Hold::Sent)) toSend++;
    }
    std::wstring status;
    const Gdiplus::SolidBrush* statusBrush = &yellowBrush;
    switch (shot.state) {
        case State::Sending:
            status = L"SENDING - Waiting for UEX";
            statusBrush = &dimBrush;
            break;
        case State::Sent:
            status = L"SENT - The report is on UEX";
            if (!shot.ids.empty()) {
                status += L"  \u00B7  " + std::to_wstring(shot.ids.size()) + (shot.ids.size() == 1 ? L" row" : L" rows");
            }
            statusBrush = &greenBrush;
            break;
        case State::Partly:
            status = L"PARTLY SENT - " + toW(shot.note);
            break;
        case State::Refused:
            status = L"NOT TAKEN - " + toW(shot.note);
            statusBrush = &redBrush;
            break;
        case State::Failed:
            status = L"NOT SENT - " + toW(shot.note);
            statusBrush = &redBrush;
            break;
        default:
            break;
    }
    if (open && blocked.empty() && (shot.state == State::Check || status.empty())) {
        status = L"READY - Click Send to report " + std::to_wstring(toSend) + (toSend == 1 ? L" row" : L" rows") +
                 L" to UEX";
        statusBrush = &greenBrush;
    } else if (open && !blocked.empty() && shot.state == State::Check) {
        status = toW(blocked);
    } else if (open && !blocked.empty()) {
        status += L"  \u00B7  " + toW(blocked);
    }
    Gdiplus::RectF statusRoom;
    g.MeasureString(status.c_str(), -1, &textFont, Gdiplus::RectF(0, 0, width, scaleF(200)), nullptr, &statusRoom);
    const float statusH = (std::max)(scaleF(18), statusRoom.Height + scaleF(2));
    const float signUpH = datarunner_.signUp ? scaleF(30) : 0.0f;
    const float buttonsH = scaleF(30);
    const float footY = cardY + cardH - scaleF(12) - buttonsH;
    const float rowsBottom = footY - scaleF(10) - statusH - signUpH - scaleF(4);

    // The rows: each its piece of the picture, and under it what was read
    const float snipH = scaleF(54), chipH = scaleF(20);
    const float rowH = snipH + scaleF(4) + chipH + scaleF(12);
    const float sideW = scaleF(80);
    drRows_ = Gdiplus::RectF(left, y, width, (std::max)(0.0f, rowsBottom - y));
    const float total = rowH * (float)shot.rows.size();
    const float scrollMost = (std::max)(0.0f, total - drRows_.Height);
    drScroll_ = (std::max)(0.0f, (std::min)(drScroll_, scrollMost));
    g.SetClip(Gdiplus::RectF(cardX, drRows_.Y, cardW, drRows_.Height));
    for (size_t i = 0; i < shot.rows.size(); i++) {
        const Datarunner::Row& row = shot.rows[i];
        const float ry = drRows_.Y - drScroll_ + rowH * (float)i;
        if (ry + rowH < drRows_.Y || ry > drRows_.GetBottom()) continue;
        const int hold = i < holds.size() ? holds[i] : 0;
        const bool already = hold == (int)Datarunner::Hold::Sent;
        const bool gone = row.removed || already;
        const bool editable = open && !gone;
        // whole within the rows' room: what can be pressed
        auto visible = [&](const Gdiplus::RectF& r) { return r.Y >= drRows_.Y - 0.5f && r.GetBottom() <= drRows_.GetBottom() + 0.5f; };
        // the piece of the picture
        float snipW = width - sideW - scaleF(10);
        if (!row.snippet.empty()) snipW = (std::min)(snipW, snipH * (float)row.snippet.cols / (float)row.snippet.rows);
        const Gdiplus::RectF snip(left, ry, std::floor(snipW), snipH);
        if (Gdiplus::Bitmap* piece = datarunnerSnippet(shot, i, (int)snip.Width, (int)snip.Height)) {
            g.DrawImage(piece, snip);
        } else {
            fillRoundRect(g, snip, scaleF(3), COL_CARD_HI);
        }
        strokeRoundRect(g, snip, scaleF(3), COL_BORDER);
        if (gone) fillRoundRect(g, snip, scaleF(3), tint(COL_CARD, 170));
        // beside it: Confirm what is to check, Remove (or Restore) the row
        const float bx = left + width - sideW;
        if (already) {
            g.DrawString(L"ALREADY SENT", -1, &headFont, Gdiplus::RectF(bx, ry, sideW, scaleF(20)), &rightLine,
                         &faintBrush);
        } else if (open) {
            bool toCheck = false;
            for (Certainty sure : {row.nameSure, row.levelSure, row.stockSure, row.priceSure}) {
                toCheck = toCheck || sure == Certainty::Check;
            }
            if (toCheck && !row.removed) {
                const Gdiplus::RectF box(bx, ry, sideW, scaleF(20));
                button(L"Confirm", box.X, box.Y, box.Width, box.Height, rowBtnFont, ButtonKind::Secondary,
                       visible(box) ? 6 : 0, (int)i);
            }
            const Gdiplus::RectF box(bx, ry + scaleF(24), sideW, scaleF(20));
            button(row.removed ? L"Restore" : L"Remove", box.X, box.Y, box.Width, box.Height, rowBtnFont,
                   ButtonKind::Ghost, visible(box) ? 5 : 0, (int)i);
        }
        // the values, each in the colour of how sure it is
        const float cy = ry + snipH + scaleF(4);
        auto chip = [&](int column, std::wstring text, Certainty sure, int field, int hitKind) {
            const Gdiplus::RectF box(colX[column], cy, colW[column], chipH);
            const bool editing = (field == 6 || field == 7) && drEditRow_ == (int)i && drEditField_ == field;
            const bool listed = (field == 5 || field == 8) && drListRow_ == (int)i && drListKind_ == field;
            if (listed) drListAnchor_ = box;
            const Gdiplus::Color tone = sure == Certainty::Sure ? COL_GREEN : sure == Certainty::Check ? COL_YELLOW : COL_RED;
            const bool hot = editable && hitKind > 0 && isHot(hover, box);
            fillRoundRect(g, box, scaleF(R_CONTROL), editing || listed ? COL_CARD_HI : tint(tone, gone ? 8 : 26));
            strokeRoundRect(g, box, scaleF(R_CONTROL),
                            editing || listed ? COL_ACCENT : gone ? COL_BORDER : tint(tone, hot ? 255 : 170));
            Gdiplus::SolidBrush ink(gone ? COL_TEXT_FAINT : sure == Certainty::Sure ? COL_TEXT : tone);
            if (editing) {
                // the figure as typed, or the one there faint until a key is
                Gdiplus::SolidBrush typed(COL_TEXT);
                const std::wstring shown = drEntry_.empty() ? text : drEntry_;
                const Gdiplus::RectF inside(box.X + scaleF(6), box.Y, box.Width - scaleF(10), box.Height);
                g.DrawString(shown.c_str(), -1, &chipFont, inside, &oneLine, drEntry_.empty() ? &faintBrush : &typed);
                const float caret = (std::min)(inside.GetRight() - scaleF(1), inside.X + measure(shown, chipFont));
                Gdiplus::Pen caretPen(COL_ACCENT, scaleF(1.2f));
                g.DrawLine(&caretPen, caret, box.Y + scaleF(4), caret, box.GetBottom() - scaleF(4));
            } else {
                g.DrawString(text.c_str(), -1, &chipFont,
                             Gdiplus::RectF(box.X + scaleF(6), box.Y, box.Width - scaleF(10), box.Height), &oneLine, &ink);
            }
            if (editable && hitKind > 0 && visible(box)) drHits_.push_back({box, hitKind, (int)i, 0});
        };
        std::wstring name = row.commodity > 0 ? toW(row.name) : toW(row.read);
        if (name.empty()) name = L"Select commodity";
        chip(0, name, row.commodity > 0 ? row.nameSure : Certainty::Missing, 8, 7);
        // the level in the game's words, without the INVENTORY its column
        // says: MAX, VERY LOW, OUT OF STOCK
        std::wstring level = L"Select level";
        if (row.level >= 1 && row.level <= 7) {
            level = toW(commodityLevelWords(row.level));
            const std::wstring tail = L" INVENTORY";
            if (level.size() > tail.size() && level.compare(level.size() - tail.size(), tail.size(), tail) == 0) {
                level.erase(level.size() - tail.size());
            }
        }
        chip(1, level, row.level >= 1 && row.level <= 7 ? row.levelSure : Certainty::Missing, 5, 8);
        chip(2, row.stock >= 0 ? formatNumber(row.stock) : std::wstring(L"Type"),
             row.stock >= 0 ? row.stockSure : Certainty::Missing, 6, 9);
        if (row.perUnit) {
            // a cargo box picked: the price is one box's, as the game says
            // "/Units", and cannot be had here
            chip(3, L"PER UNIT", Certainty::Missing, 0, 0);
        } else {
            chip(3, row.price >= 0 ? formatNumber(row.price) : std::wstring(L"Type"),
                 row.price >= 0 ? row.priceSure : Certainty::Missing, 7, 10);
        }
    }
    g.ResetClip();
    if (scrollMost > 0) {
        // how far down the rows are: a thin bar at the card's edge
        const float barX = cardX + cardW - scaleF(8);
        const float barH = (std::max)(scaleF(24), drRows_.Height * drRows_.Height / total);
        const float barY = drRows_.Y + (drRows_.Height - barH) * (drScroll_ / scrollMost);
        fillRoundRect(g, Gdiplus::RectF(barX, drRows_.Y, scaleF(3), drRows_.Height), scaleF(1.5f), tint(COL_BORDER, 120));
        fillRoundRect(g, Gdiplus::RectF(barX, barY, scaleF(3), barH), scaleF(1.5f), COL_TEXT_FAINT);
    }

    // What stands in the way, or what came of it
    float fy = rowsBottom + scaleF(6);
    hairline(g, left, fy - scaleF(4), left + width);
    if (datarunner_.signUp) {
        const float signW = scaleF(124);
        g.DrawString(L"UEX takes reports from registered datarunners only", -1, &textFont,
                     Gdiplus::RectF(left, fy, width - signW - scaleF(8), scaleF(24)), &oneLine, &redBrush);
        button(L"Sign up on UEX", left + width - signW, fy, signW, scaleF(24), rowBtnFont, ButtonKind::Secondary, 15, -1);
        fy += signUpH;
    }
    g.DrawString(status.c_str(), -1, &textFont, Gdiplus::RectF(left, fy, width, statusH), nullptr, statusBrush);

    // Send, Discard; Back and Next where there are more pictures
    const float buttonW = scaleF(100);
    if (shot.state == State::Sent) {
        button(L"Close", left, footY, buttonW, buttonsH, btnFont, ButtonKind::Secondary, 2, -1);
    } else {
        const bool ready = open && blocked.empty();
        button(L"Send", left, footY, buttonW, buttonsH, btnFont, ready ? ButtonKind::Primary : ButtonKind::Ghost,
               ready ? 1 : 0, -1);
        button(L"Discard", left + buttonW + scaleF(10), footY, buttonW, buttonsH, btnFont, ButtonKind::Secondary,
               shot.state == State::Sending ? 0 : 2, -1);
    }
    if (datarunner_.shots.size() > 1) {
        const float stepW = scaleF(64);
        const bool later = drIndex_ + 1 < (int)datarunner_.shots.size();
        button(L"Next", left + width - stepW, footY, stepW, buttonsH, btnFont, later ? ButtonKind::Secondary : ButtonKind::Ghost,
               later ? 4 : 0, -1);
        button(L"Back", left + width - 2 * stepW - scaleF(8), footY, stepW, buttonsH, btnFont,
               drIndex_ > 0 ? ButtonKind::Secondary : ButtonKind::Ghost, drIndex_ > 0 ? 3 : 0, -1);
    }

    // A dropped list lies over everything: the levels, the commodities, the
    // terminals - the last two with the letters typed to narrow them
    if (drListKind_ != 0 && drListAnchor_.Width > 0) {
        const auto entries = datarunnerListEntries();
        const bool typed = drListKind_ != 5;
        const float entryH = scaleF(22);
        // as wide as its longest entry, within the card: a terminal's name
        // is the place, the outpost and the planet
        float widest = 0;
        for (const auto& entry : entries) widest = (std::max)(widest, lineWidth(g, entry.first, textFont));
        const float listW = (std::min)(width, (std::max)({drListAnchor_.Width, scaleF(260), widest + scaleF(16) + scaleF(4)}));
        const float listH = (typed ? entryH + scaleF(4) : 0.0f) + entryH * (float)(std::max)((size_t)1, entries.size()) +
                            scaleF(8);
        float lx = (std::min)(drListAnchor_.X, left + width - listW);
        float ly = drListAnchor_.GetBottom() + scaleF(2);
        if (ly + listH > cardY + cardH - scaleF(8)) ly = drListAnchor_.Y - scaleF(2) - listH;
        drList_ = Gdiplus::RectF(lx, ly, listW, listH);
        dropShadow(g, drList_, scaleF(R_CONTROL), scaleF(10));
        fillRoundRect(g, drList_, scaleF(R_CONTROL), COL_CARD_HI);
        float ey = ly + scaleF(4);
        if (typed) {
            const std::wstring shown = drFilter_.empty() ? std::wstring(L"Type to filter") : drFilter_;
            const Gdiplus::RectF field(lx + scaleF(8), ey, listW - scaleF(16), entryH);
            g.DrawString(shown.c_str(), -1, &textFont, field, &oneLine, drFilter_.empty() ? &faintBrush : &textBrush);
            if (!drFilter_.empty()) {
                const float caret = (std::min)(field.GetRight(), field.X + measure(drFilter_, textFont));
                Gdiplus::Pen caretPen(COL_ACCENT, scaleF(1.2f));
                g.DrawLine(&caretPen, caret, field.Y + scaleF(5), caret, field.GetBottom() - scaleF(5));
            }
            hairline(g, lx + scaleF(6), ey + entryH + scaleF(1), lx + listW - scaleF(6));
            ey += entryH + scaleF(4);
        }
        if (entries.empty()) {
            g.DrawString(L"No match", -1, &textFont, Gdiplus::RectF(lx + scaleF(8), ey, listW - scaleF(16), entryH),
                         &oneLine, &faintBrush);
        }
        for (const auto& [text, value] : entries) {
            const Gdiplus::RectF entry(lx + scaleF(4), ey, listW - scaleF(8), entryH);
            if (isHot(hover, entry)) fillRoundRect(g, entry, scaleF(4), COL_HOVER);
            g.DrawString(text.c_str(), -1, &textFont,
                         Gdiplus::RectF(entry.X + scaleF(4), entry.Y, entry.Width - scaleF(8), entry.Height), &oneLine,
                         &textBrush);
            drHits_.push_back({entry, 14, drListRow_, value});
            ey += entryH;
        }
    }
}

// The gems of a ground family, as the places table lists them
static std::vector<std::string> gemsOf(MiningFamily family) {
    std::vector<std::string> gems;
    for (const auto& place : ORE_LOCATIONS) {
        if (place.family == family && std::find(gems.begin(), gems.end(), place.mineral) == gems.end()) {
            gems.push_back(place.mineral);
        }
    }
    return gems;
}

// ...those of them found in a system ("ALL" for any), each with how many
// places there are of it there
static std::vector<std::pair<std::string, int>> gemsIn(MiningFamily family, const std::string& system) {
    std::vector<std::pair<std::string, int>> out;
    for (const std::string& gem : gemsOf(family)) {
        int places = 0;
        for (const OreLocation& o : locationsFor(gem, family)) {
            if (system == "ALL" || _stricmp(o.system, system.c_str()) == 0) places++;
        }
        if (places) out.push_back({gem, places});
    }
    return out;
}

// The list a ground family's arrow opens over the ores: all of its gems,
// then each gem of the system on the tabs with how many places it has
// there. Under the row where the window has room, else over it - in the
// window as it is, both rows sit at its foot. The UEX tab shows one gem's
// market, so there it has no "All".
void MinerGUI::paintGemMenu(Gdiplus::Graphics& g, int ch) {
    gemMenuHitsFrom_ = planHits_.size();
    gemMenuList_ = Gdiplus::RectF();
    if (gemMenu_.empty() || gemMenuAnchor_.Width <= 0) return;
    const MiningFamily family = gemMenu_ == "ROC deposits" ? MiningFamily::ROC : MiningFamily::FPS;
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), faintBrush(COL_TEXT_FAINT), accentBrush(COL_ACCENT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat rightOne;
    rightOne.SetAlignment(Gdiplus::StringAlignmentFar);
    rightOne.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightOne.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const auto placesWord = [](int n) { return std::to_wstring(n) + (n == 1 ? L" place" : L" places"); };
    struct Entry { std::wstring label, count; std::string value; };
    std::vector<Entry> entries;
    if (!plannerUex_) {
        int all = 0;
        for (const OreLocation& o : bestOfFamily(family)) {
            if (plannerSystem_ == "ALL" || _stricmp(o.system, plannerSystem_.c_str()) == 0) all++;
        }
        entries.push_back({L"All", placesWord(all), ""});
    }
    const auto gems = gemsIn(family, plannerSystem_);
    for (const auto& gem : gems) entries.push_back({toW(gem.first), placesWord(gem.second), gem.first});
    // lit: what the column beside it shows, when it shows this family
    const bool lit = plannerMineral_ == gemMenu_ && plannerPlace_.empty();
    std::string on;
    if (lit && plannerUex_) {
        on = marketOre();
    } else if (lit) {
        for (const auto& gem : gems) {
            if (gem.first == plannerGem_) on = plannerGem_;
        }
    }

    const float entryH = scaleF(22), pad = scaleF(4);
    const float listW = gemMenuAnchor_.Width;
    const float listH = entryH * (float)entries.size() + 2 * pad;
    const float lx = gemMenuAnchor_.X;
    float ly = gemMenuAnchor_.GetBottom() + scaleF(4);
    // under its row where it ends above the footer, else over the row
    if (ly + listH > (float)ch - scaleF(24)) ly = (std::max)(scaleF(8), gemMenuAnchor_.Y - scaleF(4) - listH);
    gemMenuList_ = Gdiplus::RectF(lx, ly, listW, listH);
    dropShadow(g, gemMenuList_, scaleF(R_CONTROL), scaleF(10));
    fillRoundRect(g, gemMenuList_, scaleF(R_CONTROL), COL_CARD_HI);

    float ey = ly + pad;
    for (const auto& e : entries) {
        const Gdiplus::RectF entry(lx + pad, ey, listW - 2 * pad, entryH);
        const bool held = lit && e.value == on;
        const bool hot = isHot(hoverPlan_, entry);
        if (held) fillRoundRect(g, entry, scaleF(4), tint(COL_ACCENT, hot ? 62 : 44));
        else if (hot) fillRoundRect(g, entry, scaleF(4), COL_HOVER);
        const Gdiplus::RectF words(entry.X + scaleF(8), entry.Y, entry.Width - scaleF(16), entry.Height);
        g.DrawString(e.count.c_str(), -1, &textFont, words, &rightOne, &faintBrush);
        g.DrawString(e.label.c_str(), -1, &textFont, words, &oneLine, held ? &accentBrush : &textBrush);
        planHits_.push_back({entry, 14, e.value});
        ey += entryH;
    }
}

// ---- the Aaron Halo's way in, in the Ore Finder ---------------------------

MinerGUI::HaloPlan MinerGUI::haloPlan() const {
    HaloPlan plan;
    NavPoint a, b;
    auto inStanton = [](const std::string& name, NavPoint& p) { return !name.empty() && navPoint(name, "Stanton", p); };
    // From: picked by hand; else where the route plotted set off, or where
    // the player is; else ARC-L1
    const std::string here = _stricmp(whereSystem_.c_str(), "Stanton") == 0 ? wherePlace_ : std::string();
    for (const std::string& name : {haloFrom_, routeFrom_, here, std::string("ARC-L1")}) {
        if (inStanton(name, a)) {
            plan.from = name;
            break;
        }
    }
    // To: only a place a route from there runs through the belt to - picked
    // by hand; else the route plotted; else the nearest such place through
    // the densest band
    auto through = [&](const std::string& name) {
        return name != plan.from && inStanton(name, b) && runsThroughHalo(a, b);
    };
    if (through(haloTo_)) {
        plan.to = haloTo_;
    } else if (through(routeTo_)) {
        plan.to = routeTo_;
        plan.plotted = true;
    } else {
        plan.to = nearestHaloDestination(plan.from);
        if (!plan.to.empty()) navPoint(plan.to, "Stanton", b);
    }
    if (!plan.to.empty()) plan.passes = haloBandsReached(a, b);
    return plan;
}

// Under the Aaron Halo's ores: the way in from one place to another, band by
// band - where to leave quantum travel (the distance left to the
// destination) and while how much is left the ship is still in the band
float MinerGUI::drawHaloCard(Gdiplus::Graphics& g, float x, float y, float width, const HaloPlan& plan, bool draw) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font fieldFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font figureFont(&numeralFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font windowFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font noteFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::SolidBrush greenBrush(COL_GREEN);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
    Gdiplus::StringFormat oneLine;
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    float yy = y + scaleF(12);
    if (draw) g.DrawString(L"GETTING THERE", -1, &labelFont, Gdiplus::PointF(x, yy), &faintBrush);
    yy += scaleF(20);
    // From and to, each a field that drops the list of places
    const float gap = scaleF(10);
    const float fieldW = (width - gap) / 2;
    const float fieldH = scaleF(26);
    if (draw) {
        g.DrawString(L"FROM", -1, &labelFont, Gdiplus::PointF(x, yy), &faintBrush);
        g.DrawString(L"TO", -1, &labelFont, Gdiplus::PointF(x + fieldW + gap, yy), &faintBrush);
    }
    yy += scaleF(15);
    for (int side = 1; draw && side <= 2; side++) {
        const Gdiplus::RectF field(side == 1 ? x : x + fieldW + gap, yy, fieldW, fieldH);
        const bool open = haloMenu_ == side;
        mainscanField(g, field, scaleF(1.0f), isHot(hoverPlan_, field), open,
                      !(side == 1 ? haloFrom_ : haloTo_).empty());
        float tx = field.X + scaleF(10);
        // the destination plotted in the star map: a green dot before it
        if (side == 2 && plan.plotted) {
            Gdiplus::SolidBrush dot(COL_GREEN);
            g.FillEllipse(&dot, tx, field.Y + fieldH / 2 - scaleF(3.5f), scaleF(7), scaleF(7));
            tx += scaleF(14);
        }
        const std::wstring name = toW(side == 1 ? plan.from : plan.to);
        g.DrawString(name.c_str(), -1, &fieldFont, Gdiplus::RectF(tx, field.Y, field.GetRight() - scaleF(30) - tx, fieldH),
                     &oneLine, &textBrush);
        planHits_.push_back({field, 15, side == 1 ? "from" : "to"});
        if (open) haloMenuAnchor_ = Gdiplus::RectF(x, field.Y, width, fieldH);
    }
    yy += fieldH + scaleF(8);

    // The bands the route reaches, the one to go for marked
    const HaloPass* best = bestHaloPass(plan.passes);
    const float rowH = scaleF(23);
    if (best) {
        const float tx = x + scaleF(8), tw = width - scaleF(16);
        const float exitX = tx + scaleF(56), noteX = tx + scaleF(132);
        if (draw) {
            g.DrawString(L"BAND", -1, &labelFont, Gdiplus::PointF(tx, yy), &faintBrush);
            g.DrawString(L"EXIT AT", -1, &labelFont, Gdiplus::PointF(exitX, yy), &faintBrush);
            g.DrawString(L"WINDOW", -1, &labelFont, Gdiplus::RectF(tx, yy, tw, scaleF(14)), &rightAlign, &faintBrush);
        }
        yy += scaleF(18);
        for (const HaloPass& pass : plan.passes) {
            if (draw) {
                const bool marked = &pass == best;
                if (marked) {
                    fillRoundRect(g, Gdiplus::RectF(x, yy - scaleF(2), width, rowH), scaleF(R_CONTROL), tint(COL_GREEN, 34));
                    fillRoundRect(g, Gdiplus::RectF(x, yy - scaleF(2), scaleF(3), rowH), scaleF(1.5f), COL_GREEN);
                }
                // all on one baseline, the figures' capitals in the middle of the row
                const float baseline = yy - scaleF(2) + rowH / 2 + scaleF(4.5f);
                const std::wstring number = std::to_wstring(pass.band);
                g.DrawString(number.c_str(), -1, &figureFont,
                             Gdiplus::PointF(tx + scaleF(2), std::round(baseline - fontAscent(figureFont))), &textBrush);
                const std::wstring exit = toW(gigametres(pass.exitKm * 1000));
                g.DrawString(exit.c_str(), -1, &figureFont,
                             Gdiplus::PointF(exitX, std::round(baseline - fontAscent(figureFont))),
                             marked ? &accentBrush : &textBrush);
                const wchar_t* note = pass.band == HALO_DENSEST_BAND ? L"densest"
                                      : pass.band == HALO_SPARSE_BAND ? L"sparse"
                                                                      : L"";
                g.DrawString(note, -1, &noteFont, Gdiplus::PointF(noteX, std::round(baseline - fontAscent(noteFont))),
                             marked && pass.band == HALO_DENSEST_BAND ? &greenBrush : &faintBrush);
                wchar_t window[48];
                std::swprintf(window, 48, L"%.1f \u2013 %.1f", pass.enterKm / 1e6, pass.leaveKm / 1e6);
                g.DrawString(window, -1, &windowFont,
                             Gdiplus::RectF(tx, std::round(baseline - fontAscent(windowFont)), tw, rowH), &rightAlign,
                             &dimBrush);
            }
            yy += rowH;
        }
    }

    // ...and what to do with them
    if (best) {
        const std::wstring foot = L"Plot " + toW(plan.to) + L", then leave quantum travel at the distance left.";
        yy += scaleF(8);
        Gdiplus::RectF footH;
        g.MeasureString(foot.c_str(), -1, &noteFont, Gdiplus::RectF(0, 0, width, scaleF(200)), nullptr, &footH);
        if (draw) {
            g.DrawString(foot.c_str(), -1, &noteFont, Gdiplus::RectF(x, yy, width, footH.Height + scaleF(2)), nullptr,
                         &faintBrush);
        }
        yy += footH.Height + scaleF(4);
    }
    return yy - y;
}

// The places a route can be planned from and to, over the Aaron Halo's
// card: a planet and its moons to a row, then a planet's Lagrange points,
// each place in its own column. To go to, only the places a route from the
// start runs through the belt to; every place is one to set off from (each
// has some). The other end of the route is not one to pick.
void MinerGUI::paintHaloMenu(Gdiplus::Graphics& g, int ch) {
    haloMenuHitsFrom_ = planHits_.size();
    haloMenuList_ = Gdiplus::RectF();
    if (!haloMenu_ || haloMenuAnchor_.Width <= 0) return;
    const HaloPlan plan = haloPlan();
    const std::string& shown = haloMenu_ == 1 ? plan.from : plan.to;
    const std::string& other = haloMenu_ == 1 ? plan.to : plan.from;
    std::vector<const HaloPlace*> places;
    if (haloMenu_ == 2) {
        places = haloDestinations(plan.from);
    } else {
        for (const HaloPlace& place : HALO_PLACES) places.push_back(&place);
    }
    if (places.empty()) return;
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), faintBrush(COL_TEXT_FAINT), accentBrush(COL_ACCENT);
    Gdiplus::StringFormat oneLine;
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    // the rows that keep a place, the planets and moons over the Lagrange
    // points with a rule between them; a place's column is its own
    int rowAt[HALO_PLACE_ROWS];
    int rows = 0, bodyRows = 0;
    for (int r = 0; r < HALO_PLACE_ROWS; r++) {
        const bool kept =
            std::any_of(places.begin(), places.end(), [r](const HaloPlace* place) { return place->row == r; });
        rowAt[r] = kept ? rows++ : -1;
        if (kept && r < HALO_BODY_ROWS) bodyRows++;
    }
    int columnOf[HALO_PLACE_COUNT];
    for (int i = 0, row = -1, column = 0; i < HALO_PLACE_COUNT; i++) {
        column = HALO_PLACES[i].row == row ? column + 1 : 0;
        row = HALO_PLACES[i].row;
        columnOf[i] = column;
    }
    const bool ruled = bodyRows > 0 && bodyRows < rows;

    const int columns = 5;
    const float entryH = scaleF(22), pad = scaleF(4), rule = scaleF(7);
    const float listW = haloMenuAnchor_.Width;
    const float listH = entryH * (float)rows + (ruled ? rule : 0.0f) + 2 * pad;
    const float lx = haloMenuAnchor_.X;
    float ly = haloMenuAnchor_.GetBottom() + scaleF(4);
    if (ly + listH > (float)ch - scaleF(8)) ly = (std::max)(scaleF(8), haloMenuAnchor_.Y - scaleF(4) - listH);
    haloMenuList_ = Gdiplus::RectF(lx, ly, listW, listH);
    dropShadow(g, haloMenuList_, scaleF(R_CONTROL), scaleF(10));
    fillRoundRect(g, haloMenuList_, scaleF(R_CONTROL), COL_CARD_HI);

    const float cellW = (listW - 2 * pad) / (float)columns;
    if (ruled) {
        hairline(g, lx + pad + scaleF(8), ly + pad + entryH * (float)bodyRows + rule / 2, lx + listW - pad - scaleF(8));
    }
    for (const HaloPlace* place : places) {
        const float ey =
            ly + pad + entryH * (float)rowAt[place->row] + (ruled && place->row >= HALO_BODY_ROWS ? rule : 0.0f);
        const Gdiplus::RectF entry(lx + pad + cellW * (float)columnOf[place - HALO_PLACES], ey, cellW, entryH);
        const bool held = shown == place->name;
        const bool taken = other == place->name;
        const bool hot = !taken && isHot(hoverPlan_, entry);
        if (held) fillRoundRect(g, entry, scaleF(4), tint(COL_ACCENT, hot ? 62 : 44));
        else if (hot) fillRoundRect(g, entry, scaleF(4), COL_HOVER);
        const std::wstring name = toW(place->name);
        // (the whole cell but a little at its left: "microTech" takes most of it)
        g.DrawString(name.c_str(), -1, &textFont,
                     Gdiplus::RectF(entry.X + scaleF(6), entry.Y, entry.Width - scaleF(6), entryH), &oneLine,
                     held ? &accentBrush : taken ? &faintBrush : &textBrush);
        if (!taken) planHits_.push_back({entry, 16, place->name});
    }
}

void MinerGUI::openHaloForShot(const std::string& from, const std::string& to, int menu) {
    haloFrom_ = from;
    haloTo_ = to;
    showPlaceFinderFor("Aaron Halo");
    haloMenu_ = menu;
    if (planner_) InvalidateRect(planner_, nullptr, TRUE);
}

std::string MinerGUI::marketOre() const {
    if (plannerMineral_ == "ROC deposits" || plannerMineral_ == "Hand minables") {
        const auto gems = gemsOf(plannerMineral_ == "ROC deposits" ? MiningFamily::ROC : MiningFamily::FPS);
        if (std::find(gems.begin(), gems.end(), plannerGem_) != gems.end()) return plannerGem_;
        return gems.empty() ? std::string() : gems.front();
    }
    return plannerMineral_;
}

std::string MinerGUI::uexMarketWanted() const {
    if (!plannerVisible_ || !plannerUex_ || !uexEnabled_) return "";
    return marketOre();
}

// A listing's unit as its player wrote it, SCU written the usual way
static std::wstring unitWord(const std::string& unit) {
    if (unit.empty()) return L"unit";
    std::string lower = unit;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    if (lower == "scu") return L"SCU";
    if (lower == "cscu") return L"cSCU";
    return toW(unit);
}

std::wstring MinerGUI::rockMarketLine() const {
    if (!uexEnabled_ || !everRead_) return L"";
    // the best part first: of two good ones, the one a player pays more for
    const RockPartRead* bestPart = nullptr;
    const UexListing* bestBuyer = nullptr;
    for (const RockPartRead& part : rockContents_.parts) {
        if (part.inert || part.quality < 900) continue;
        const auto entry = uexMarket_.find(part.ore);
        if (entry == uexMarket_.end() || !entry->second.listings) continue;
        const auto buyers = UexMarket::buyersFor(*entry->second.listings, part.quality);
        if (buyers.empty()) continue;
        const UexListing* top = nullptr;
        for (const UexListing& listing : *entry->second.listings) {
            if (listing.buying && listing.slug == buyers.front().slug) top = &listing;
        }
        if (top && (!bestBuyer || top->price > bestBuyer->price)) {
            bestBuyer = top;
            bestPart = &part;
        }
    }
    if (!bestBuyer) return L"";
    return L"UEX market: Player buying " + toW(bestPart->ore) + L" (quality " + std::to_wstring(bestPart->quality) +
           L") at " + formatNumber((int)(std::min)(bestBuyer->price, 2.0e9)) + L" aUEC per " +
           unitWord(bestBuyer->unit);
}

// The UEX tab's column: what players buy the ore for - the dearest first, as
// the one to sell to - and what they sell it for, the cheapest first; each
// with its quality in its rarity's colour, where and who. A listing opens
// its page on uexcorp.space, where writing to the player starts: the API has
// no way to begin a conversation.
void MinerGUI::paintMarketColumn(Gdiplus::Graphics& g, int cw, int ch, float cardX, float top) {
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font titleFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font priceFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font qualityFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::StringFormat rightAlign;
    rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
    Gdiplus::StringFormat oneLine;
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);

    const float M = (float)scale(MARGIN);
    const float pad = scaleF(14);
    const float rx = cardX + pad;
    const float rw = (float)cw - M - pad - rx;
    const float cardW = (float)cw - M - cardX;
    const std::string ore = marketOre();
    const long long now = (long long)std::time(nullptr);

    // for the ground's families, a row of their gems to pick from
    float y = top - scaleF(6);
    if (plannerMineral_ == "ROC deposits" || plannerMineral_ == "Hand minables") {
        float gx = cardX;
        for (const std::string& gem : gemsOf(plannerMineral_ == "ROC deposits" ? MiningFamily::ROC : MiningFamily::FPS)) {
            Gdiplus::RectF measured;
            g.MeasureString(toW(gem).c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &measured);
            const float w = measured.Width + scaleF(14);
            if (gx + w > (float)cw - M) {
                gx = cardX;
                y += scaleF(24);
            }
            const Gdiplus::RectF chip(gx, y, w, scaleF(20));
            const bool on = gem == ore;
            drawButton(g, chip, toW(gem).c_str(), subFont, on ? ButtonKind::Selected : ButtonKind::Secondary,
                       isHot(hoverPlan_, chip), scaleF(R_CONTROL));
            planHits_.push_back({chip, 8, gem});
            gx += w + scaleF(6);
        }
        y += scaleF(30);
    }

    const auto entry = uexMarket_.find(ore);
    const std::vector<UexListing>* listings =
        entry != uexMarket_.end() && entry->second.listings ? entry->second.listings.get() : nullptr;
    std::vector<const UexListing*> buying, selling;
    if (listings) {
        for (const UexListing& listing : *listings) (listing.buying ? buying : selling).push_back(&listing);
        if (marketByRecent_) {
            // the most lately renewed first, either side
            auto newer = [](const UexListing* a, const UexListing* b) { return a->renewed > b->renewed; };
            std::stable_sort(buying.begin(), buying.end(), newer);
            std::stable_sort(selling.begin(), selling.end(), newer);
        } else {
            // a seller is worth looking at for asking least
            std::reverse(selling.begin(), selling.end());
        }
    }
    const float rowH = scaleF(38);
    const float headH = scaleF(34);
    const float footH = scaleF(30);
    const float room = (float)ch - scaleF(64) - y;

    std::wstring oreUpper = toW(ore);
    std::transform(oreUpper.begin(), oreUpper.end(), oreUpper.begin(), ::towupper);
    // The heading and, on the right, how many and the order: on one line
    // where they fit, the count and the order on a line under the heading
    // where a long ore's name would run into them
    float sortW = 0;
    for (const wchar_t* way : {L"Newest", L"Price"}) {
        Gdiplus::RectF wayW;
        g.MeasureString(way, -1, &subFont, Gdiplus::PointF(0, 0), &wayW);
        sortW += wayW.Width + scaleF(8);
    }
    auto countOf = [](const std::vector<const UexListing*>& rows) {
        std::wstring count = rows.empty() ? L"" : std::to_wstring(rows.size()) + (rows.size() == 1 ? L" listing" : L" listings");
        if (!count.empty()) count += L"  \u00B7  sort:";
        return count;
    };
    auto headTwoLines = [&](const wchar_t* label, const std::vector<const UexListing*>& rows) {
        Gdiplus::RectF labelW;
        g.MeasureString(label, -1, &smallFont, Gdiplus::PointF(0, 0), &labelW);
        const std::wstring count = countOf(rows);
        const float countW = count.empty() ? 0.0f : lineWidth(g, count, subFont);
        return labelW.Width + scaleF(3) + lineWidth(g, oreUpper, smallFont) + scaleF(8) + countW + sortW > rw;
    };
    const float headMore = scaleF(16);   // the count and the order, on a line of their own
    const wchar_t* buyLabel = L"PLAYERS BUYING  \u00B7";
    const wchar_t* sellLabel = L"PLAYERS SELLING  \u00B7";
    const float buyHeadH = headH + (headTwoLines(buyLabel, buying) ? headMore : 0.0f);
    const float sellHeadH = headH + (headTwoLines(sellLabel, selling) ? headMore : 0.0f);
    // A listing's title beside its price, on more lines where it is longer
    // than that (three at most: the rest of a longer one is cut). The room
    // is what Windows leaves it, the quality and the price as wide as GDI+
    // lays them out, so a shot breaks a title where Windows does.
    struct TitlePlace {
        float x = 0, room = 0, more = 0;
        std::wstring lines;   // the title broken into lines, as many as hold it
        std::wstring rest;    // the third line and what follows it, on the third and cut
    };
    Gdiplus::RectF oneTitle, twoTitles;
    g.MeasureString(L"Ag", -1, &titleFont, Gdiplus::PointF(0, 0), &oneTitle);
    g.MeasureString(L"Ag\nAg", -1, &titleFont, Gdiplus::RectF(0, 0, 100000.0f, 100000.0f), &twoTitles);
    const float titleStep = (std::max)(1.0f, twoTitles.Height - oneTitle.Height);   // a line, to the next
    auto titlePlace = [&](const UexListing& listing) {
        TitlePlace at;
        const std::wstring price = formatNumber((int)(std::min)(listing.price, 2.0e9));
        const std::wstring unit = L" aUEC / " + unitWord(listing.unit);
        at.x = rx;
        if (listing.quality > 0) at.x += lineWidth(g, L"Q" + std::to_wstring(listing.quality), qualityFont) + scaleF(4);
        at.room = rx + rw - lineWidth(g, unit, subFont) - lineWidth(g, price, priceFont) - scaleF(10) - at.x;
        const Fitted fitted = fitLines(g, toW(listing.title), titleFont, at.room);
        if (fitted.more <= 0) return at;
        std::vector<std::wstring> lines;
        for (size_t from = 0;;) {
            const size_t end = fitted.text.find(L'\n', from);
            lines.push_back(fitted.text.substr(from, end == std::wstring::npos ? std::wstring::npos : end - from));
            if (end == std::wstring::npos) break;
            from = end + 1;
        }
        if (lines.size() <= 3) {
            at.lines = fitted.text;
            at.more = fitted.more;
        } else {
            at.lines = lines[0] + L"\n" + lines[1];
            for (size_t k = 2; k < lines.size(); k++) at.rest += (k > 2 ? L" " : L"") + lines[k];
            at.more = titleStep * 2.0f;
        }
        return at;
    };
    auto rowsOnly = [&](const std::vector<const UexListing*>& rows, int shown) {
        float h = 0;
        for (int i = 0; i < shown && i < (int)rows.size(); i++) h += rowH + titlePlace(*rows[(size_t)i]).more;
        return h;
    };
    auto rowsHeight = [&](const std::vector<const UexListing*>& rows, int shown) {
        return rows.empty() || shown == 0 ? scaleF(24) : rowsOnly(rows, shown);
    };
    // the hint under the last card: in the card's padding as well, and on
    // two lines where even that is too narrow
    const std::wstring hint = L"Click a listing to open it on uexcorp.space and message the player";
    const float hintLeft = cardX + scaleF(6);
    const Fitted hintLines = fitLines(g, hint, subFont, rx + rw - hintLeft);
    const float lastFootH = footH + hintLines.more;
    // the two cards share what room there is, the buyers first: they are
    // who the miner sells to
    const float rowsRoom = room - buyHeadH - sellHeadH - lastFootH - scaleF(20);
    const int fits = (std::max)(1, (int)(rowsRoom / rowH));
    int buyShown = (int)(std::min)(buying.size(), (size_t)(std::max)(1, fits - (std::min)((int)selling.size(), fits / 2)));
    int sellShown = (int)(std::min)(selling.size(), (size_t)(std::max)(0, fits - buyShown));
    // ...a row fewer where long titles take second lines, the sellers first
    while (buyShown + sellShown > 1 && rowsOnly(buying, buyShown) + rowsOnly(selling, sellShown) > rowsRoom) {
        if (sellShown > 0 && sellShown >= buyShown) sellShown--;
        else if (buyShown > 1) buyShown--;
        else sellShown--;
    }

    auto card = [&](const wchar_t* label, const std::vector<const UexListing*>& rows, int shown, bool last) {
        const float cardHeadH = last ? sellHeadH : buyHeadH;
        const bool twoLineHead = cardHeadH > headH;
        const float rowsH = rowsHeight(rows, shown);
        const float h = cardHeadH + rowsH + (last ? lastFootH : scaleF(8));
        const Gdiplus::RectF box(cardX, y, cardW, h);
        fillRoundRect(g, box, scaleF(R_CARD), COL_CARD);
        cardLight(g, box, scaleF(R_CARD), scaleF(44));
        cardEdge(g, box, scaleF(R_CARD));
        float ry = y + scaleF(10);
        g.DrawString(label, -1, &smallFont, Gdiplus::PointF(rx, ry), &faintBrush);
        {
            Gdiplus::RectF measured;
            g.MeasureString(label, -1, &smallFont, Gdiplus::PointF(0, 0), &measured);
            g.DrawString(oreUpper.c_str(), -1, &smallFont, Gdiplus::PointF(rx + measured.Width + scaleF(3), ry), &textBrush);
        }
        const float sortY = twoLineHead ? ry + headMore : ry;
        // the order, on the right: the one in use bright, the other a link
        float sortLeft = rx + rw;
        for (const wchar_t* way : {L"Newest", L"Price"}) {
            const bool on = (way == std::wstring(L"Newest")) == marketByRecent_;
            Gdiplus::RectF wayW;
            g.MeasureString(way, -1, &subFont, Gdiplus::PointF(0, 0), &wayW);
            sortLeft -= wayW.Width;
            const Gdiplus::RectF hit(sortLeft - scaleF(3), sortY - scaleF(2), wayW.Width + scaleF(6), scaleF(18));
            Gdiplus::SolidBrush wayBrush(on ? COL_TEXT : (isHot(hoverPlan_, hit) ? COL_ACCENT_HI : COL_ACCENT));
            g.DrawString(way, -1, &subFont, Gdiplus::PointF(sortLeft, sortY + scaleF(1)), &wayBrush);
            if (!on) planHits_.push_back({hit, 9, MinerGUI::fromW(way)});
            sortLeft -= scaleF(8);
        }
        const std::wstring count = countOf(rows);
        g.DrawString(count.c_str(), -1, &subFont, Gdiplus::RectF(rx, sortY + scaleF(1), sortLeft - rx, scaleF(15)),
                     &rightAlign, &faintBrush);
        ry += scaleF(24) + (twoLineHead ? headMore : 0.0f);
        if (rows.empty()) {
            std::wstring none;
            if (!uexEnabled_) none = L"";
            else if (entry == uexMarket_.end()) none = L"Loading listings from uexcorp.space\u2026";
            else if (!entry->second.listings) none = L"Listings could not be loaded from uexcorp.space (" + toW(entry->second.note) + L")";
            else none = L"No open listings";
            g.DrawString(none.c_str(), -1, &subFont, Gdiplus::PointF(rx, ry + scaleF(2)), &dimBrush);
        }
        for (int i = 0; i < shown && i < (int)rows.size(); i++) {
            const UexListing& listing = *rows[(size_t)i];
            const TitlePlace at = titlePlace(listing);
            const float thisH = rowH + at.more;
            const Gdiplus::RectF band(rx - scaleF(8), ry - scaleF(3), rw + scaleF(16), thisH - scaleF(2));
            const bool hot = isHot(hoverPlan_, band);
            if (hot) fillRoundRect(g, band, scaleF(R_CONTROL), COL_HOVER);
            // a listing the player is talking about opens at their thread; one they
            // are not, at the listing, where a conversation starts - logged in by
            // the browser's cookie
            const bool talking = uexThreads_ && uexThreads_->hasThread(listing.id);
            const std::string thread = talking ? uexThreads_->threadUrl(listing.id) : std::string();
            planHits_.push_back({band, 7, thread.empty() ? listing.url() : thread});
            // the price and its unit, as the player wrote them
            const std::wstring price = formatNumber((int)(std::min)(listing.price, 2.0e9));
            const std::wstring unit = L" aUEC / " + unitWord(listing.unit);
            Gdiplus::RectF priceW, unitW;
            g.MeasureString(price.c_str(), -1, &priceFont, Gdiplus::PointF(0, 0), &priceW);
            g.MeasureString(unit.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &unitW);
            const float unitX = rx + rw - unitW.Width;
            g.DrawString(unit.c_str(), -1, &subFont, Gdiplus::PointF(unitX, ry + scaleF(3)), &dimBrush);
            g.DrawString(price.c_str(), -1, &priceFont, Gdiplus::PointF(unitX - priceW.Width, ry), &textBrush);
            // the quality, in its rarity's colour, before the title
            if (listing.quality > 0) {
                const std::wstring q = L"Q" + std::to_wstring(listing.quality);
                Gdiplus::SolidBrush qualityBrush(qualityColor(listing.quality));
                g.DrawString(q.c_str(), -1, &qualityFont, Gdiplus::PointF(rx, ry + scaleF(1)), &qualityBrush);
            }
            if (!at.lines.empty()) {
                // on lines of their own, broken between words; past three,
                // the third ends in dots
                Gdiplus::StringFormat lines;
                lines.SetTrimming(Gdiplus::StringTrimmingNone);
                const float linesH = at.rest.empty() ? oneTitle.Height + at.more : oneTitle.Height + titleStep;
                g.DrawString(at.lines.c_str(), -1, &titleFont, Gdiplus::RectF(at.x, ry, at.room, linesH + scaleF(1)),
                             &lines, hot ? &accentBrush : &textBrush);
                if (!at.rest.empty()) {
                    g.DrawString(at.rest.c_str(), -1, &titleFont,
                                 Gdiplus::RectF(at.x, ry + titleStep * 2.0f, at.room, oneTitle.Height + scaleF(1)),
                                 &oneLine, hot ? &accentBrush : &textBrush);
                }
            } else {
                g.DrawString(toW(listing.title).c_str(), -1, &titleFont, Gdiplus::RectF(at.x, ry, at.room, scaleF(18)),
                             &oneLine, hot ? &accentBrush : &textBrush);
            }
            const float subY = ry + scaleF(18) + at.more;
            // where, who, and how long it stands - and the player's own
            // conversation about it, where there is one
            std::wstring sub = toW(listing.user);
            if (!listing.location.empty()) sub = toW(listing.location) + L"  \u00B7  " + sub;
            // how lately its player touched it: UEX approves a listing anew
            // on every edit or renewal, and lets it lapse 60 days after
            if (listing.renewed > 0) {
                sub += (listing.renewed - listing.added > 86400 ? L"  \u00B7  renewed " : L"  \u00B7  posted ") +
                       reportAge(listing.renewed, now);
            }
            float subX = rx;
            if (talking) {
                const wchar_t* mine = L"Your conversation  \u00B7  ";
                Gdiplus::RectF mineW;
                g.MeasureString(mine, -1, &subFont, Gdiplus::PointF(0, 0), &mineW);
                g.DrawString(mine, -1, &subFont, Gdiplus::PointF(rx, subY), &accentBrush);
                subX += mineW.Width;
            }
            g.DrawString(sub.c_str(), -1, &subFont, Gdiplus::RectF(subX, subY, rx + rw - subX, scaleF(15)), &oneLine,
                         &dimBrush);
            ry += thisH;
        }
        if (last) {
            Gdiplus::StringFormat hintFormat;
            hintFormat.SetAlignment(Gdiplus::StringAlignmentFar);
            hintFormat.SetTrimming(Gdiplus::StringTrimmingNone);
            g.DrawString(hintLines.text.c_str(), -1, &subFont,
                         Gdiplus::RectF(hintLeft, y + h - scaleF(22) - hintLines.more, rx + rw - hintLeft,
                                        scaleF(15) + hintLines.more),
                         &hintFormat, &faintBrush);
        }
        y += h + scaleF(10);
    };
    card(buyLabel, buying, buyShown, false);
    card(sellLabel, selling, sellShown, true);
}

void MinerGUI::paintPlanner(HDC hdc) {
    RECT rc;
    GetClientRect(planner_, &rc);
    const int cw = rc.right, ch = rc.bottom;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        Gdiplus::SolidBrush bgBrush(COL_BG);
        g.FillRectangle(&bgBrush, 0, 0, cw, ch);
        planHits_.clear();

        Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font smallFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font pctFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font tabFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font placeFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
        Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
        Gdiplus::SolidBrush textBrush(COL_TEXT);
        Gdiplus::SolidBrush accentBrush(COL_ACCENT);
        Gdiplus::StringFormat centered;
        centered.SetAlignment(Gdiplus::StringAlignmentCenter);
        centered.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::StringFormat rightAlign;
        rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);

        const float M = (float)scale(MARGIN);
        g.FillRectangle(&accentBrush, M, (float)scale(18), scaleF(8), scaleF(8));
        g.DrawString(L"Ore Finder", -1, &markFont, Gdiplus::PointF(M + scaleF(14), (float)scale(8)), &textBrush);
        // UEX's badge in the top right, small and faded so it does not catch the
        // eye: the prices under WHERE TO SELL are theirs. Its lettering alone, on
        // the window's own ground - a black plate behind it stands out too much.
        // Level with the title; a click opens their site.
        if (uexEnabled_) {
            const int badgeH = scale(12);
            if (Gdiplus::Bitmap* badge = uexBadge(badgeH)) {
                const Gdiplus::RectF at((float)std::lround((float)cw - M - (float)badge->GetWidth()), (float)scale(16),
                                        (float)badge->GetWidth(), (float)badgeH);
                g.DrawImage(badge, at);
                // a little more than the letters take the click: they are small
                planHits_.push_back({Gdiplus::RectF(at.X - scaleF(4), at.Y - scaleF(5), at.Width + scaleF(8),
                                                    at.Height + scaleF(10)),
                                     4, "https://uexcorp.space"});
            }
        }
        g.DrawString(plannerByPlace_
                         ? L"Select a place before the trip \u00B7 Ores mined there, highest chance first"
                         : L"Select an ore before the trip \u00B7 Locations where it is the main ore, highest chance first",
                     -1, &subFont, Gdiplus::PointF(M + scaleF(15), (float)scale(36)), &dimBrush);

        // System tabs: words, the one in use bright with an amber bar lying
        // on the rule under the row
        const wchar_t* systems[4] = {L"All", L"Stanton", L"Pyro", L"Nyx"};
        const char* systemKeys[4] = {"ALL", "STANTON", "PYRO", "NYX"};
        float px = M;
        const float tabY = (float)scale(64), tabH = scaleF(24);
        hairline(g, M, tabY + tabH, (float)cw - M);
        for (int i = 0; i < 4; i++) {
            Gdiplus::RectF measured;
            g.MeasureString(systems[i], -1, &tabFont, Gdiplus::PointF(0, 0), &measured);
            const float tabW = measured.Width + scaleF(16);
            Gdiplus::RectF tab(px, tabY, tabW, tabH);
            const bool on = !plannerUex_ && plannerSystem_ == systemKeys[i];
            Gdiplus::RectF words(tab.X, tab.Y - scaleF(2), tab.Width, tab.Height);
            g.DrawString(systems[i], -1, &tabFont, words, &centered,
                         (on || isHot(hoverPlan_, tab)) ? &textBrush : &dimBrush);
            if (on) {
                fillRoundRect(g, Gdiplus::RectF(px + scaleF(8), tabY + tabH - scaleF(1.5f), tabW - scaleF(16), scaleF(2)),
                              scaleF(1), COL_ACCENT);
            }
            planHits_.push_back({tab, 1, systemKeys[i]});
            px += tabW + scaleF(4);
        }
        // ...and at the row's far end the marketplace: what players on UEX
        // buy and sell the ore for
        if (uexEnabled_) {
            Gdiplus::RectF measured;
            g.MeasureString(L"UEX market", -1, &tabFont, Gdiplus::PointF(0, 0), &measured);
            const float tabW = measured.Width + scaleF(16);
            const Gdiplus::RectF tab((float)cw - M - tabW, tabY, tabW, tabH);
            Gdiplus::RectF words(tab.X, tab.Y - scaleF(2), tab.Width, tab.Height);
            g.DrawString(L"UEX market", -1, &tabFont, words, &centered,
                         (plannerUex_ || isHot(hoverPlan_, tab)) ? &textBrush : &dimBrush);
            if (plannerUex_) {
                fillRoundRect(g, Gdiplus::RectF(tab.X + scaleF(8), tabY + tabH - scaleF(1.5f), tabW - scaleF(16), scaleF(2)),
                              scaleF(1), COL_ACCENT);
            }
            planHits_.push_back({tab, 6, ""});
        }

        // A place link turns the list on the right round: what is mined
        // HERE. The card then answers for the place, not for an ore, so no
        // ore on the left is marked as the one picked - two selections on
        // one window would each say the card is about them.
        const bool byPlace = !plannerPlace_.empty();

        // The ore that fetches most once refined, of those listed: its row
        // blinks red - by the best price UEX knows for a SCU of it, anywhere
        std::string paysMost;
        if (uexEnabled_ && uexPrices_ && !plannerByPlace_) {
            std::vector<std::string> listed;
            for (const auto& m : MINERAL_SIGNATURES) {
                if (oreInSystem(m.name, plannerSystem_)) listed.push_back(m.name);
            }
            paysMost = uexPrices_->mostValuable(listed);
        }
        planBlinkRow_ = Gdiplus::RectF();

        // Left column: the ship ores by rarity, then the ground families -
        // or the places. Two tabs over it, as the Blueprints window has
        // them over its two lists: the words alone, the chosen one in full
        // ink on a short amber rule, both on one hairline.
        const float listTop = (float)scale(108);
        const float leftW = scaleF(214);
        const float rowH = scaleF(21), groupH = scaleF(20);
        {
            const wchar_t* lists[2] = {L"By ore", L"By place"};
            hairline(g, M, listTop + scaleF(17), M + leftW);
            float tx = M;
            for (int i = 0; i < 2; i++) {
                const bool on = plannerByPlace_ == (i == 1);
                Gdiplus::RectF tab(tx, listTop - scaleF(4), leftW / 2 - scaleF(2), scaleF(22));
                const bool hot = isHot(hoverPlan_, tab);
                g.DrawString(lists[i], -1, &tabFont, tab, &centered, (on || hot) ? &textBrush : &dimBrush);
                if (on) {
                    Gdiplus::RectF w;
                    g.MeasureString(lists[i], -1, &tabFont, Gdiplus::PointF(0, 0), &w);
                    const float lineW = w.Width - scaleF(2);
                    fillRoundRect(g, Gdiplus::RectF(tab.X + (tab.Width - lineW) / 2, tab.GetBottom() - scaleF(2),
                                                    lineW, scaleF(2)),
                                  scaleF(1), COL_ACCENT);
                }
                planHits_.push_back({tab, 18, i == 1 ? "place" : "ore"});
                tx += leftW / 2 + scaleF(4);
            }
        }
        float y = listTop + scaleF(26);
        plannerPlaceList_ = Gdiplus::RectF();
        bool placesScroll = false;   // (the footer says how to see the rest)
        const Rarity order[5] = {Rarity::Legendary, Rarity::Epic, Rarity::Rare, Rarity::Uncommon, Rarity::Common};
        auto oreRow = [&](const std::string& name, const Gdiplus::Color& chipColor, const std::wstring& right,
                          int kind, bool chosen) {
            Gdiplus::RectF row(M, y, leftW, rowH);
            if (!chosen && isHot(hoverPlan_, row)) fillRoundRect(g, row, scaleF(R_CONTROL), COL_CARD_HI);
            // the ore that fetches most: red over whatever else the row is,
            // beating as a wanted ore beats in the reader, its frame with it
            const bool most = !paysMost.empty() && name == paysMost;
            if (most) {
                if (planPulse_) fillRoundRect(g, row, scaleF(R_CONTROL), tint(COL_WANTED, 58));
                strokeRoundRect(g, row, scaleF(R_CONTROL), planPulse_ ? COL_WANTED : tint(COL_WANTED, 170),
                                planPulse_ ? scaleF(1.6f) : 1.0f);
                planBlinkRow_ = row;
            } else if (chosen) {
                selectionFrame(g, row, scaleF(R_CONTROL));
            }
            // A tick box in front of every ore puts it on the list: ticked, a
            // marker that says this ore blinks red in the reader. The box takes
            // the click; the rest of the row still picks the ore.
            const bool watched = lookingForOre(watchName(name));
            Gdiplus::RectF box(M + scaleF(8), y + rowH / 2 - scaleF(6), scaleF(12), scaleF(12));
            if (watched) {
                fillRoundRect(g, box, scaleF(2), COL_WANTED);
                Gdiplus::Pen tick(inkOn(COL_WANTED), scaleF(1.8f));
                g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(6), box.X + scaleF(5), box.Y + scaleF(8.5f));
                g.DrawLine(&tick, box.X + scaleF(5), box.Y + scaleF(8.5f), box.X + scaleF(9.5f), box.Y + scaleF(3.5f));
            } else {
                fillRoundRect(g, box, scaleF(2), COL_CARD);
                strokeRoundRect(g, box, scaleF(2), isHot(hoverPlan_, row) ? COL_TEXT_FAINT : COL_BORDER);
            }
            // the chip red while the blink is on, so the row reads as one thing
            Gdiplus::SolidBrush chip((most && planPulse_) ? COL_WANTED : chipColor);
            g.FillEllipse(&chip, M + scaleF(26), y + rowH / 2 - scaleF(3), scaleF(6), scaleF(6));
            g.DrawString(toW(name).c_str(), -1, &rowFont, Gdiplus::PointF(M + scaleF(38), y + scaleF(2)),
                         (chosen || most) ? &textBrush : &dimBrush);
            // A ground family's arrow at the row's end opens the list of its
            // gems over the ores; the figure moves in for it
            const bool family = kind == 2;
            Gdiplus::RectF sig(M, y + scaleF(4), leftW - scaleF(family ? 24 : 8), rowH);
            g.DrawString(right.c_str(), -1, &numFont, sig, &rightAlign, &faintBrush);
            planHits_.push_back({box, 3, name});   // before the row, so the box wins the click
            if (family) {
                const bool open = gemMenu_ == name;
                // the whole end of the row takes the click; its face sits
                // inside the row's frame
                const Gdiplus::RectF arrow(M + leftW - scaleF(22), y, scaleF(22), rowH);
                const Gdiplus::RectF face(arrow.X + scaleF(2), y + scaleF(3), arrow.Width - scaleF(5), rowH - scaleF(6));
                const bool arrowHot = isHot(hoverPlan_, arrow);
                if (arrowHot || open) fillRoundRect(g, face, scaleF(4), COL_HOVER);
                drawChevron(g, face.X + face.Width / 2, y + rowH / 2, scaleF(1), open,
                            (arrowHot || open) ? COL_TEXT : COL_TEXT_DIM);
                planHits_.push_back({arrow, 13, name});   // ...and the arrow too
                if (open) gemMenuAnchor_ = row;
            }
            planHits_.push_back({row, kind, name});
            y += rowH;
        };
        for (Rarity rarity : order) {
            if (plannerByPlace_) break;
            // Counted first: a heading with nothing under it reads worse than
            // no heading at all, and with a system picked most groups lose
            // members - Stanton has no Legendary ore of its own.
            int inGroup = 0;
            for (const auto& m : MINERAL_SIGNATURES) {
                if (m.rarity == rarity && oreInSystem(m.name, plannerSystem_)) inGroup++;
            }
            if (!inGroup) continue;
            std::wstring head = toW(rarityName(rarity));
            std::transform(head.begin(), head.end(), head.begin(), ::towupper);
            Gdiplus::SolidBrush headBrush(getRarityColor(rarity));
            g.DrawString(head.c_str(), -1, &smallFont, Gdiplus::PointF(M, y + scaleF(4)), &headBrush);
            y += groupH;
            for (const auto& m : MINERAL_SIGNATURES) {
                if (m.rarity != rarity) continue;
                if (!oreInSystem(m.name, plannerSystem_)) continue;
                oreRow(m.name, getMineralColor(m.name), formatNumber(m.baseSignature), 0,
                       !byPlace && plannerMineral_ == m.name);
            }
        }
        const bool anyRoc = familyInSystem((int)MiningFamily::ROC, plannerSystem_);
        const bool anyFps = familyInSystem((int)MiningFamily::FPS, plannerSystem_);
        gemMenuAnchor_ = Gdiplus::RectF();
        if ((anyRoc || anyFps) && !plannerByPlace_) {
            y += scaleF(4);
            g.DrawString(L"GROUND", -1, &smallFont, Gdiplus::PointF(M, y + scaleF(4)), &faintBrush);
            y += groupH;
            if (anyRoc) {
                oreRow("ROC deposits", COL_ACCENT, L"4,000 / node", 2,
                       !byPlace && plannerMineral_ == "ROC deposits");
            }
            if (anyFps) {
                oreRow("Hand minables", COL_GREEN, L"3,000 / node", 2,
                       !byPlace && plannerMineral_ == "Hand minables");
            }
        }
        if (plannerByPlace_) {
            // The places in the system on the tabs, each kind under its
            // heading (OrePlaces.h), the figure how many ores the card lists
            // for it. Over all systems the list is longer than the column:
            // the wheel walks it, a group's heading staying on top while its
            // rows go by, and a bar at the column's side shows where in it
            // the view is. A heading counts as a row.
            struct PlaceItem { std::wstring heading; std::string place; int group; };
            std::vector<PlaceItem> items;
            int pickAt = -1;
            for (const PlaceGroup& group : placeGroups(plannerSystem_)) {
                std::wstring head = toW(group.kind);
                if (!group.system.empty()) head = toW(group.system) + L"  \u00B7  " + head;
                std::transform(head.begin(), head.end(), head.begin(), ::towupper);
                const int at = (int)items.size();
                items.push_back({head, "", at});
                for (const std::string& place : group.places) {
                    if (place == plannerPlace_) pickAt = (int)items.size();
                    items.push_back({L"", place, at});
                }
            }
            const float top = y;
            const float room = (float)ch - scaleF(28) - top;   // down to the footer
            auto itemH = [&](int i) { return items[(size_t)i].heading.empty() ? rowH : groupH; };
            // how many fit from `first` on, under its group's heading kept on
            // top - and no heading last with none of its rows under it
            auto fitFrom = [&](int first) {
                float h = items[(size_t)first].heading.empty() ? groupH : 0.0f;
                int n = 0;
                for (int i = first; i < (int)items.size() && h + itemH(i) <= room; i++, n++) h += itemH(i);
                if (n > 1 && !items[(size_t)(first + n - 1)].heading.empty()) n--;
                return n;
            };
            int lastFirst = 0;   // the first row in view with the list's end in view
            while (lastFirst < (int)items.size() && lastFirst + fitFrom(lastFirst) < (int)items.size()) lastFirst++;
            plannerPlaceScroll_ = std::clamp(plannerPlaceScroll_, 0, lastFirst);
            if (plannerRevealPlace_ && pickAt >= 0 &&
                (pickAt < plannerPlaceScroll_ || pickAt >= plannerPlaceScroll_ + fitFrom(plannerPlaceScroll_))) {
                // the pick out of view: its group from the top
                plannerPlaceScroll_ = (std::min)(items[(size_t)pickAt].group, lastFirst);
            }
            plannerRevealPlace_ = false;
            const int first = plannerPlaceScroll_;
            const int shown = items.empty() ? 0 : fitFrom(first);
            plannerPlaceList_ = Gdiplus::RectF(0, top, M + leftW + M / 2, room);
            placesScroll = lastFirst > 0;
            auto heading = [&](const std::wstring& words) {
                g.DrawString(words.c_str(), -1, &smallFont, Gdiplus::PointF(M, y + scaleF(4)), &faintBrush);
                y += groupH;
            };
            Gdiplus::StringFormat trimmed;   // (no name is too long today, at any scale)
            trimmed.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            trimmed.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            if (shown > 0 && items[(size_t)first].heading.empty()) heading(items[(size_t)items[(size_t)first].group].heading);
            for (int i = first; i < first + shown; i++) {
                const PlaceItem& item = items[(size_t)i];
                if (!item.heading.empty()) {
                    heading(item.heading);
                    continue;
                }
                Gdiplus::RectF row(M, y, leftW, rowH);
                const bool chosen = item.place == plannerPlace_;
                if (chosen) selectionFrame(g, row, scaleF(R_CONTROL));
                else if (isHot(hoverPlan_, row)) fillRoundRect(g, row, scaleF(R_CONTROL), COL_CARD_HI);
                const std::wstring count = std::to_wstring(oresAtCount(item.place));
                g.DrawString(count.c_str(), -1, &numFont, Gdiplus::RectF(M, y + scaleF(4), leftW - scaleF(8), rowH),
                             &rightAlign, &faintBrush);
                // a place has neither box nor dot: its name further left than
                // an ore's, where the Blueprints window's lists have theirs
                const float nx = M + scaleF(22);
                const float nameW = M + leftW - scaleF(8) - lineWidth(g, count, numFont) - scaleF(6) - nx;
                g.DrawString(toW(item.place).c_str(), -1, &rowFont, Gdiplus::RectF(nx, y + scaleF(2), nameW, rowH),
                             &trimmed, chosen ? &textBrush : &dimBrush);
                planHits_.push_back({row, 17, item.place});
                y += rowH;
            }
            if (placesScroll) {
                // as the What's new card has it: the track only just there,
                // the part in view clearly on it
                const float thumb = (std::max)(scaleF(28), room * (float)shown / (float)items.size());
                const float at = (room - thumb) * (float)first / (float)lastFirst;
                const float bx = M + leftW + scaleF(4);
                fillRoundRect(g, Gdiplus::RectF(bx, top, scaleF(3), room), scaleF(1.5f), tint(COL_TEXT, 18));
                fillRoundRect(g, Gdiplus::RectF(bx, top + at, scaleF(3), thumb), scaleF(1.5f), tint(COL_TEXT, 80));
            }
        }
        // a list whose family is not in the system on the tabs goes with it
        if (gemMenuAnchor_.Width <= 0) gemMenu_.clear();

        haloMenuAnchor_ = Gdiplus::RectF();   // (the Aaron Halo's fields set it while one's list is open)
        // The UEX tab puts the marketplace where the places are
        if (plannerUex_) {
            paintMarketColumn(g, cw, ch, M + leftW + M, listTop);
        } else {
            // Right column: where the picked ore is, on a card of its own - the
            // answer to the pick on the left, and as tall as the answer is. The
            // gutter to it is the window's margin, as in the Refinery.
            const float cardX = M + leftW + M;
            const float pad = scaleF(14);
            const float rx = cardX + pad;
            const float rw = (float)cw - M - pad - rx;

            const bool roc = (plannerMineral_ == "ROC deposits");
            const bool fps = (plannerMineral_ == "Hand minables");
            // For the ground's two families, the gem picked in their list on
            // the left, if the system on the tabs has it; else all of them,
            // each place by its likeliest gem
            std::string pickedGem;
            if ((roc || fps) && !byPlace && !plannerGem_.empty()) {
                for (const auto& gem : gemsIn(roc ? MiningFamily::ROC : MiningFamily::FPS, plannerSystem_)) {
                    if (gem.first == plannerGem_) pickedGem = plannerGem_;
                }
            }
            std::vector<OreLocation> rows = byPlace ? minedAt(plannerPlace_)
                                          : !pickedGem.empty()
                                              ? locationsFor(pickedGem, roc ? MiningFamily::ROC : MiningFamily::FPS)
                                          : roc ? bestOfFamily(MiningFamily::ROC)
                                          : fps ? bestOfFamily(MiningFamily::FPS)
                                                : locationsFor(plannerMineral_, MiningFamily::Ship);
            if (plannerSystem_ != "ALL") {
                rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const OreLocation& o) {
                               return _stricmp(o.system, plannerSystem_.c_str()) != 0;
                           }), rows.end());
            }

            // The heading names what is asked about in the bright ink, after
            // the quiet words that say which way round the list runs; on the
            // right, the system and how many. Those go on a line under the
            // heading where a long place's name would run into them (Breaker
            // Stations Large Geode), as the market's count does.
            const std::wstring label = byPlace ? L"MINED AT  \u00B7" : L"WHERE TO FIND  \u00B7";
            std::wstring subject = toW(byPlace ? plannerPlace_ : !pickedGem.empty() ? pickedGem : plannerMineral_);
            std::transform(subject.begin(), subject.end(), subject.begin(), ::towupper);
            const size_t count = rows.size();
            std::wstring scope = (plannerSystem_ == "ALL") ? L"All systems" : toW(plannerSystem_);
            scope += L"  \u00B7  " + std::to_wstring(count) +
                     (byPlace ? (count == 1 ? L" ore" : L" ores") : (count == 1 ? L" place" : L" places"));
            Gdiplus::RectF labelW;
            g.MeasureString(label.c_str(), -1, &smallFont, Gdiplus::PointF(0, 0), &labelW);
            const bool scopeUnder =
                labelW.Width + scaleF(3) + lineWidth(g, subject, smallFont) + scaleF(8) + lineWidth(g, scope, subFont) > rw;
            const float scopeDown = scopeUnder ? scaleF(16) : 0.0f;
            // A place whose surface asks for a suit names it on a line of
            // its own under the heading; the rows go down by that line
            const SuitWords placeSuit = byPlace ? suitWordsAt(plannerPlace_) : SuitWords();
            const float suitDown = placeSuit.state.empty() ? 0.0f : scaleF(16);
            Gdiplus::SolidBrush cautionBrush(COL_YELLOW);

            float ry = listTop + scaleF(28) + scopeDown + suitDown;
            const float prowH = scaleF(27);
            // Each row's words: the name, and after it in the small face what
            // kind of place it is, which ones a generic name stands for, the
            // system and, in the Caution colour, the suit where the surface asks
            // for one. Where the two do not fit beside the figure, the small
            // words take a second line under the name (Lagrange C names five
            // points, the Pyro belt a sentence). A place's gems follow its ship's
            // ores, each family under its name and signature as on the left.
            struct PlaceWords { std::wstring name, sub, suit; bool twoLines = false, headed = false; };
            std::vector<PlaceWords> words;
            const float lineH = scaleF(14);   // the second line
            const float headH = scaleF(26);   // a family's heading over its first gem
            {
                Gdiplus::RectF pctW;
                g.MeasureString(L"100.0 %", -1, &pctFont, Gdiplus::PointF(0, 0), &pctW);
                const float room = rw - pctW.Width - scaleF(10);
                MiningFamily before = MiningFamily::Ship;
                for (const OreLocation& row : rows) {
                    PlaceWords w;
                    w.name = byPlace ? toW(row.mineral) : toW(row.location);
                    if (!byPlace && (roc || fps) && pickedGem.empty()) w.name += L"  ·  " + toW(row.mineral);
                    w.sub = toW(row.kind);
                    if (row.note[0]) w.sub += L"  ·  " + toW(row.note);
                    if (plannerSystem_ == "ALL") w.sub += L"  ·  " + toW(row.system);
                    if (byPlace) w.sub = toW(row.system) + L"  ·  " + toW(row.kind);
                    if (!byPlace) w.suit = suitWordsAt(row.location).row;
                    if (!w.suit.empty()) w.sub += L"  \u00B7  ";
                    w.headed = byPlace && row.family != before;
                    before = row.family;
                    Gdiplus::RectF nameW, subW;
                    g.MeasureString(w.name.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &nameW);
                    g.MeasureString((w.sub + w.suit).c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &subW);
                    w.twoLines = nameW.Width + subW.Width > room;
                    words.push_back(std::move(w));
                }
            }
            // Under the places, for a ship's ore: what a rock of it is made of,
            // part by part, and at what quality each part comes (ROCK_PARTS) -
            // why the scan panel lists the same ore twice, and where the quality
            // a recipe asks for is to be had. Worked out first: the list above
            // gives way to it.
            struct PartLine { std::wstring name, share, quality; };
            std::vector<PartLine> partLines;
            std::wstring sideNote;
            if (!byPlace && !roc && !fps) {
                auto shareOf = [](float low, float high) {
                    auto one = [](float v) {
                        wchar_t text[16];
                        std::swprintf(text, 16, L"%.1f", v);
                        std::wstring s = text;
                        if (s.size() > 2 && s.compare(s.size() - 2, 2, L".0") == 0) s.resize(s.size() - 2);
                        return s;
                    };
                    return one(low) + L"\u2013" + one(high) + L" %";
                };
                // the rocks this ore is a side ore of, by its share of them
                std::vector<std::pair<std::wstring, std::vector<std::wstring>>> hosts;
                const RockPart* sidePart = nullptr;
                for (int i = 0; i < ROCK_PART_COUNT; i++) {
                    const RockPart& part = ROCK_PARTS[i];
                    if (_stricmp(part.rock, plannerMineral_.c_str()) == 0) {
                        partLines.push_back({toW(part.ore), shareOf(part.least, part.most), rockPartQuality(part)});
                    } else if (_stricmp(part.ore, plannerMineral_.c_str()) == 0) {
                        const std::wstring share = shareOf(part.least, part.most);
                        sidePart = &part;
                        auto at = std::find_if(hosts.begin(), hosts.end(), [&](const auto& h) { return h.first == share; });
                        if (at == hosts.end()) {
                            hosts.push_back({share, {}});
                            at = hosts.end() - 1;
                        }
                        const std::wstring rock = toW(part.rock);
                        if (std::find(at->second.begin(), at->second.end(), rock) == at->second.end()) at->second.push_back(rock);
                    }
                }
                if (!partLines.empty() && !hosts.empty()) {
                    sideNote = L"Also secondary ore: ";
                    for (size_t h = 0; h < hosts.size(); h++) {
                        if (h) sideNote += L", ";
                        sideNote += hosts[h].first + L" of ";
                        const auto& rocks = hosts[h].second;
                        // "an Ouratite rock", "an Aluminium rock"
                        if (rocks.size() == 1) {
                            const wchar_t first = rocks[0].empty() ? L'x' : (wchar_t)::towlower(rocks[0][0]);
                            sideNote += std::wstring(L"aeiou").find(first) != std::wstring::npos ? L"an " : L"a ";
                        }
                        for (size_t k = 0; k < rocks.size(); k++) {
                            if (k) sideNote += k + 1 == rocks.size() ? L" and " : L", ";
                            sideNote += rocks[k];
                        }
                        sideNote += rocks.size() == 1 ? L" rock" : L" rocks";
                    }
                    // (the quality in one piece, "Mostly 511 · 318–783": the
                    // line breaks before it, not at its dot)
                    if (sidePart) {
                        std::wstring quality = rockPartQuality(*sidePart);
                        std::replace(quality.begin(), quality.end(), L' ', L'\u00A0');
                        sideNote += L" \u2014 " + quality + L".";
                    }
                }
            }
            const float partH = scaleF(20);
            float sideH = 0;
            if (!sideNote.empty()) {
                Gdiplus::RectF measured;
                g.MeasureString(sideNote.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, rw, scaleF(200)), nullptr, &measured);
                sideH = measured.Height + scaleF(6);
            }
            const float rockCardH =
                partLines.empty() ? 0.0f : scaleF(34) + partH * (float)partLines.size() + sideH + scaleF(8);
            // ...and where the ore sells best once refined: the five terminals
            // paying most for a SCU of it, out of every system, as players report
            // them to uexcorp.space, each with how old its report is. Under the
            // five, where none of them is in the system the player is in, the best
            // buyer there - the best price is often a jump away. A terminal whose
            // stock of it is high says it is nearly full: it may not take a whole
            // hold. For the ground's two families, a line a gem instead: the
            // terminal paying most for it.
            struct SellLine {
                std::wstring terminal, sub, price;
                bool twoLines = false;
                bool nearlyFull = false;
                bool home = false;   // the best in the player's own system, under the five
            };
            std::vector<SellLine> sellLines;
            std::wstring sellNote;   // in place of the lines: still asking, could not ask, nobody buys it
            std::wstring sellTail;   // under them: the gems no price was reported for
            const bool sellCard = uexEnabled_ && !byPlace && !plannerMineral_.empty();
            const long long nowUtc = (long long)std::time(nullptr);
            const std::wstring fullTag = L"  \u00B7  Nearly full";
            if (sellCard) {
                if (!uexPrices_) {
                    sellNote = uexNote_.empty() ? L"Loading prices from uexcorp.space\u2026"
                                                : L"Prices could not be loaded from uexcorp.space (" + toW(uexNote_) +
                                                      L") - Retrying in a few minutes";
                } else {
                    Gdiplus::RectF priceW, fullW;
                    g.MeasureString((roc || fps) ? L"0,000,000" : L"000,000", -1, &pctFont, Gdiplus::PointF(0, 0), &priceW);
                    g.MeasureString(fullTag.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &fullW);
                    const float room = rw - priceW.Width - scaleF(10);
                    // `lead` stands in the small words before the place: the
                    // terminal, where the line is named after a gem
                    auto lineOf = [&](const std::wstring& name, const UexOffer& offer, const std::wstring& lead) {
                        SellLine line;
                        line.terminal = name;
                        line.sub = lead + toW(offer.place);
                        // a price is as good as how lately someone saw it
                        if (offer.reported > 0) {
                            line.sub += (line.sub.empty() ? L"" : L"  \u00B7  ") + reportAge(offer.reported, nowUtc);
                        }
                        line.price = formatNumber((int)(offer.price + 0.5));
                        line.nearlyFull = offer.nearlyFull();
                        Gdiplus::RectF nameW, subW;
                        g.MeasureString(line.terminal.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &nameW);
                        g.MeasureString(line.sub.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &subW);
                        line.twoLines = nameW.Width + subW.Width + (line.nearlyFull ? fullW.Width : 0.0f) > room;
                        return line;
                    };
                    if (roc || fps) {
                        // the family's gems, each by the terminal paying most for
                        // it, the dearest first - or the one gem picked. UEX knows
                        // a few only as ore: Saldynium is "Saldynium (Ore)" there
                        const MiningFamily family = roc ? MiningFamily::ROC : MiningFamily::FPS;
                        std::vector<std::pair<std::string, const UexOffer*>> gems;
                        std::vector<std::string> unpriced;
                        for (const auto& place : ORE_LOCATIONS) {
                            if (place.family != family) continue;
                            const std::string gem = place.mineral;
                            if (!pickedGem.empty() && gem != pickedGem) continue;
                            const bool seen = std::any_of(gems.begin(), gems.end(), [&](const auto& g2) { return g2.first == gem; }) ||
                                              std::find(unpriced.begin(), unpriced.end(), gem) != unpriced.end();
                            if (seen) continue;
                            const UexOffer* best = nullptr;
                            for (const char* suffix : {"", " (Ore)", " (Raw)"}) {
                                const auto& offers = uexPrices_->offersFor(gem + suffix);
                                if (!offers.empty()) {
                                    best = &offers.front();
                                    break;
                                }
                            }
                            if (best) gems.push_back({gem, best});
                            else unpriced.push_back(gem);
                        }
                        std::sort(gems.begin(), gems.end(), [](const auto& a, const auto& b) { return a.second->price > b.second->price; });
                        for (const auto& gem : gems) {
                            sellLines.push_back(lineOf(toW(gem.first), *gem.second, toW(gem.second->terminal) + L"  \u00B7  "));
                        }
                        if (gems.empty()) {
                            sellNote = pickedGem.empty()
                                           ? std::wstring(L"No terminal reported buying any of these in the last 30 days")
                                           : L"No terminal reported buying " + toW(pickedGem) + L" in the last 30 days";
                        }
                        if (!unpriced.empty() && pickedGem.empty()) {
                            sellTail = L"No prices reported for ";
                            for (size_t i = 0; i < unpriced.size(); i++) {
                                if (i) sellTail += i + 1 == unpriced.size() ? L" and " : L", ";
                                sellTail += toW(unpriced[i]);
                            }
                            sellTail += L".";
                        }
                    } else {
                        const auto& offers = uexPrices_->offersFor(plannerMineral_);
                        if (offers.empty()) {
                            sellNote = L"No terminal reported buying refined " + toW(plannerMineral_) +
                                       L" in the last 30 days";
                        }
                        bool homeListed = false;
                        for (const UexOffer& offer : offers) {
                            sellLines.push_back(lineOf(toW(offer.terminal), offer, L""));
                            if (!currentSystem_.empty() && _stricmp(offer.system.c_str(), currentSystem_.c_str()) == 0) {
                                homeListed = true;
                            }
                        }
                        if (!offers.empty() && !homeListed) {
                            if (const UexOffer* home = uexPrices_->bestIn(plannerMineral_, currentSystem_)) {
                                SellLine line = lineOf(toW(home->terminal), *home, L"Best in your system  \u00B7  ");
                                line.home = true;
                                sellLines.push_back(std::move(line));
                            }
                        }
                    }
                }
            }
            const float sellRowH = scaleF(22);
            const float homeGap = scaleF(7);   // the rule over the player's own system's line
            float sellTailH = 0;
            if (!sellTail.empty()) {
                Gdiplus::RectF measured;
                g.MeasureString(sellTail.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, rw, scaleF(200)), nullptr, &measured);
                sellTailH = measured.Height + scaleF(4);
            }
            float sellCardH = 0;
            if (sellCard) {
                float lines = 0;
                for (const SellLine& line : sellLines) {
                    lines += sellRowH + (line.twoLines ? lineH : 0.0f) + (line.home ? homeGap : 0.0f);
                }
                if (sellLines.empty()) {
                    Gdiplus::RectF measured;
                    g.MeasureString(sellNote.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, rw, scaleF(200)), nullptr,
                                    &measured);
                    lines = measured.Height + scaleF(6);
                }
                sellCardH = scaleF(34) + lines + sellTailH + (uexPrices_ ? scaleF(22) : scaleF(6));   // the source under them
            }
            // ...and under that what the player bought and sold of the ore at
            // the terminals, the newest deal first - the refined material or the
            // ore as it came out of the rock, whichever the terminal took. A
            // request the shop refused is no deal.
            std::vector<const Trade*> deals;
            if (!byPlace && !roc && !fps && !plannerMineral_.empty()) {
                for (auto deal = trades_.rbegin(); deal != trades_.rend(); ++deal) {
                    if (deal->refused) continue;
                    std::string name = TradeBook::nameOf(deal->resource);
                    // a commodity the tables do not know - one a later patch
                    // brought - has no name, and no name is no ore's
                    if (name.empty()) continue;
                    const size_t bracket = name.find(" (");
                    if (bracket != std::string::npos) name.resize(bracket);
                    bool same = _stricmp(name.c_str(), plannerMineral_.c_str()) == 0;
                    // the recipes' spelling against the tables': Aluminum, Aluminium
                    for (int m = 0; !same && m < CRAFT_MATERIAL_COUNT; m++) {
                        same = _stricmp(CRAFT_MATERIALS[m].name, name.c_str()) == 0 &&
                               _stricmp(CRAFT_MATERIALS[m].locationName, plannerMineral_.c_str()) == 0;
                    }
                    if (same) deals.push_back(&*deal);
                }
            }
            // Each deal's words, and how they lie - worked out once for the
            // card's height and again to draw it
            struct DealWords {
                std::wstring verb, price, day, sub, market;
                bool marketFirst = false;   // after the price, on the first line
                float subRoom = 0;
                Fitted subLines;            // what, how much and where, broken where its parts meet
            };
            auto dealWords = [&](const Trade& deal) {
                static const wchar_t* const MONTHS[] = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                                        L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
                DealWords w;
                w.verb = deal.sold ? L"Sold" : L"Bought";
                w.price = formatNumber((int)(deal.perScu() + 0.5)) + L" aUEC / SCU";
                // the player's own day: the log's stamp is UTC, and an evening's deal
                // in America or a morning's in Australia would stand a day off
                if (const long long utc = Reputation::epochOf(deal.stamp); utc > 0) {
                    const std::time_t t = (std::time_t)utc;
                    std::tm local{};
                    if (localtime_s(&local, &t) == 0 && local.tm_mon >= 0 && local.tm_mon < 12) {
                        w.day = std::to_wstring(local.tm_mday) + L" " + MONTHS[local.tm_mon] + L" " +
                                std::to_wstring(local.tm_year + 1900);
                    }
                } else if (deal.stamp.size() >= 10) {
                    const int month = std::atoi(deal.stamp.substr(5, 2).c_str());
                    const int dayOfMonth = std::atoi(deal.stamp.substr(8, 2).c_str());
                    if (month >= 1 && month <= 12 && dayOfMonth >= 1) {
                        w.day = std::to_wstring(dayOfMonth) + L" " + MONTHS[month - 1] + L" " + toW(deal.stamp.substr(0, 4));
                    }
                }
                // "50 SCU", "12.40 SCU": whole where it is whole
                wchar_t amount[48];
                std::swprintf(amount, 48, std::abs(deal.scu - std::round(deal.scu)) < 0.005 ? L"%.0f SCU" : L"%.2f SCU",
                              deal.scu);
                std::wstring where = toW(deal.place);
                if (where.empty()) {
                    // the shop as the game names it, without the prefix every one of them has
                    std::string shop = deal.shop;
                    if (shop.rfind("SCShop_", 0) == 0) shop = shop.substr(7);
                    std::replace(shop.begin(), shop.end(), '_', ' ');
                    where = toW(shop);
                }
                w.sub = toW(TradeBook::nameOf(deal.resource)) + L"  \u00B7  " + amount + L"  \u00B7  " + where;
                // ...and beside it what the market says now: for a sale what
                // the best buyer pays, for a purchase what the cheapest seller
                // asks. The refined material only: UEX has next to no prices for
                // ore as it came out of the rock.
                if (uexEnabled_ && uexPrices_) {
                    const std::string traded = TradeBook::nameOf(deal.resource);
                    if (!traded.empty() && traded.find(" (") == std::string::npos) {
                        if (deal.sold) {
                            const double best = uexPrices_->bestPrice(traded);
                            if (best > 0) w.market = L"Currently up to " + formatNumber((int)(best + 0.5));
                        } else if (const UexOffer* cheapest = uexPrices_->cheapestBuy(traded)) {
                            w.market = L"Currently from " + formatNumber((int)(cheapest->price + 0.5));
                        }
                    }
                }
                // On the first line, right after the player's own price, where
                // there is room between it and the day; else on the second, at
                // its end, and the words before it go on to a third line where
                // the two do not fit side by side
                float marketW = 0;
                if (!w.market.empty()) {
                    Gdiplus::RectF marketR, priceR, dayR;
                    g.MeasureString(w.market.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &marketR);
                    g.MeasureString(w.price.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &priceR);
                    g.MeasureString(w.day.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &dayR);
                    const float at = rx + scaleF(48) + priceR.Width + scaleF(4);
                    w.marketFirst = at + marketR.Width + scaleF(8) <= rx + rw - dayR.Width;
                    if (!w.marketFirst) marketW = marketR.Width + scaleF(8);
                }
                w.subRoom = rw - scaleF(48) - marketW;
                w.subLines = fitLines(g, w.sub, subFont, w.subRoom);
                return w;
            };
            const int dealsShown = (std::min)((int)deals.size(), 4);
            const float dealH = scaleF(34);
            float dealsH = 0;
            for (int i = 0; i < dealsShown; i++) dealsH += dealH + dealWords(*deals[(size_t)i]).subLines.more;
            const float dealCardH = deals.empty() ? 0.0f
                                                  : scaleF(34) + dealsH +
                                                        ((int)deals.size() > dealsShown ? scaleF(14) : 0.0f) + scaleF(4);
            // For the Aaron Halo, the way into it under its ores, on the same
            // card: the list above gives way to it
            const bool haloPlace = byPlace && plannerPlace_ == "Aaron Halo";
            HaloPlan halo;
            float haloH = 0;
            if (haloPlace) {
                halo = haloPlan();
                haloH = drawHaloCard(g, rx, 0, rw, halo, false);
            }
            const float roomDown = (float)ch - scaleF(64) - ry - (rockCardH > 0 ? rockCardH + scaleF(10) : 0.0f) -
                                   (sellCardH > 0 ? sellCardH + scaleF(10) : 0.0f) -
                                   (dealCardH > 0 ? dealCardH + scaleF(10) : 0.0f) - haloH;
            // More rows than the card has room for and the wheel walks them;
            // a list of another ore, place or system starts at its top
            const std::string listKey = (byPlace ? "at " + plannerPlace_ : "ore " + plannerMineral_ + " " + pickedGem) +
                                        " in " + plannerSystem_;
            if (listKey != plannerScrollList_) {
                plannerScrollList_ = listKey;
                plannerScroll_ = 0;
            }
            auto rowHeight = [&](int i) {
                return prowH + (words[i].twoLines ? lineH : 0.0f) + (words[i].headed ? headH : 0.0f);
            };
            // the furthest it goes: its last rows filling the room (and, with
            // not even the last row fitting, nowhere)
            int lastFirst = (int)words.size();
            for (float h = 0; lastFirst > 0 && h + rowHeight(lastFirst - 1) <= roomDown;) h += rowHeight(--lastFirst);
            plannerScroll_ = std::clamp(plannerScroll_, 0, lastFirst < (int)words.size() ? lastFirst : 0);
            const int first = plannerScroll_;
            int shown = 0;
            float rowsH = 0;
            for (int i = first; i < (int)words.size(); i++) {
                const float h = rowHeight(i);
                if (rowsH + h > roomDown) break;
                rowsH += h;
                shown++;
            }
            // ...in a card as tall as at the top of the list, so the cards
            // under it stay where they are while it scrolls
            float topH = 0;
            for (int i = 0; i < (int)words.size() && topH + rowHeight(i) <= roomDown; i++) topH += rowHeight(i);
            const bool more = first > 0 || first + shown < (int)rows.size();
            const float listH = more ? (std::max)(rowsH, topH) : rowsH;
            const float cardBottom = ry + listH + (rows.empty() ? scaleF(22) : 0.0f) +
                                     (more ? scaleF(14) : 0.0f) + haloH + scaleF(8);
            const Gdiplus::RectF card(cardX, listTop - scaleF(6), (float)cw - M - cardX, cardBottom - (listTop - scaleF(6)));
            fillRoundRect(g, card, scaleF(R_CARD), COL_CARD);
            cardLight(g, card, scaleF(R_CARD), scaleF(44));
            cardEdge(g, card, scaleF(R_CARD));

            g.DrawString(label.c_str(), -1, &smallFont, Gdiplus::PointF(rx, listTop + scaleF(4)), &faintBrush);
            g.DrawString(subject.c_str(), -1, &smallFont,
                         Gdiplus::PointF(rx + labelW.Width + scaleF(3), listTop + scaleF(4)), &textBrush);
            Gdiplus::RectF scopeRect(rx, listTop + scaleF(5) + scopeDown, rw, scaleF(14));
            g.DrawString(scope.c_str(), -1, &subFont, scopeRect, &rightAlign, &faintBrush);
            if (!placeSuit.state.empty()) {
                const Gdiplus::PointF at(rx, listTop + scaleF(5) + scopeDown + scaleF(16));
                g.DrawString(placeSuit.state.c_str(), -1, &subFont, at, &cautionBrush);
                g.DrawString(placeSuit.rest.c_str(), -1, &subFont,
                             Gdiplus::PointF(at.X + tailOffset(g, placeSuit.state, placeSuit.rest, subFont), at.Y),
                             &dimBrush);
            }

            if (rows.empty()) {
                g.DrawString(L"No known locations for this ore", -1, &subFont, Gdiplus::PointF(rx, ry + scaleF(4)), &dimBrush);
            }
            Gdiplus::StringFormat trimmed;   // a line longer than the card itself, still
            trimmed.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            trimmed.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            const float rowsTop = ry;
            for (int i = first; i < first + shown; i++) {
                const OreLocation& row = rows[i];
                const PlaceWords& w = words[i];
                if (w.headed) {
                    // a ground family's first gem at the place: the family's
                    // name and signature over it, as on the left, on one baseline
                    const bool rocGems = row.family == MiningFamily::ROC;
                    std::wstring head = toW(rocGems ? "ROC deposits" : "Hand minables");
                    std::transform(head.begin(), head.end(), head.begin(), ::towupper);
                    const float headY = ry + scaleF(10);
                    const float sigY = headY + fontAscent(smallFont) - fontAscent(numFont);
                    g.DrawString(head.c_str(), -1, &smallFont, Gdiplus::PointF(rx, headY), &faintBrush);
                    g.DrawString(rocGems ? L"4,000 / node" : L"3,000 / node", -1, &numFont,
                                 Gdiplus::RectF(rx, sigY, rw, scaleF(14)), &rightAlign, &faintBrush);
                    ry += headH;
                }
                const float rowH = prowH + (w.twoLines ? lineH : 0.0f);
                // the row the pointer is on, so the name and its figure stay
                // on one line for the eye. A click turns the list round: a
                // place opens what is mined there, an ore of a place its
                // places, a gem the places of that gem.
                const Gdiplus::RectF band(rx - scaleF(8), ry, rw + scaleF(16), rowH);
                const bool hot = isHot(hoverPlan_, band);
                if (hot) fillRoundRect(g, band, scaleF(R_CONTROL), COL_HOVER);
                if (!byPlace) planHits_.push_back({band, 10, row.location});
                else if (row.family == MiningFamily::Ship) planHits_.push_back({band, 0, row.mineral});
                else planHits_.push_back({band, row.family == MiningFamily::ROC ? 11 : 12, row.mineral});
                g.DrawString(w.name.c_str(), -1, &placeFont, Gdiplus::PointF(rx, ry + scaleF(3)),
                             hot ? &accentBrush : &textBrush);
                Gdiplus::PointF subAt(rx, ry + scaleF(22));
                if (w.twoLines) {
                    g.DrawString(w.sub.c_str(), -1, &subFont, Gdiplus::RectF(subAt.X, subAt.Y, rw, lineH),
                                 &trimmed, &dimBrush);
                } else {
                    Gdiplus::RectF measured;
                    g.MeasureString(w.name.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &measured);
                    subAt = Gdiplus::PointF(rx + measured.Width, ry + scaleF(6));
                    g.DrawString(w.sub.c_str(), -1, &subFont, subAt, &dimBrush);
                }
                if (!w.suit.empty()) {
                    const float sx = subAt.X + tailOffset(g, w.sub, w.suit, subFont);
                    if (!w.twoLines) {
                        g.DrawString(w.suit.c_str(), -1, &subFont, Gdiplus::PointF(sx, subAt.Y), &cautionBrush);
                    } else if (sx < rx + rw) {
                        g.DrawString(w.suit.c_str(), -1, &subFont, Gdiplus::RectF(sx, subAt.Y, rx + rw - sx, lineH),
                                     &trimmed, &cautionBrush);
                    }
                }
                std::wstringstream pct;
                pct << std::fixed << std::setprecision(1) << row.chance << L" %";
                Gdiplus::RectF pctRect(rx, ry + scaleF(3), rw, prowH);
                g.DrawString(pct.str().c_str(), -1, &pctFont, pctRect, &rightAlign, &textBrush);
                // No rule under the row: the figure on the right says the same thing,
                // and a stack of part-width lines reads as a fence. The row under the
                // pointer lifts instead.
                ry += rowH;
            }
            if (more && shown > 0) {
                // The way the Blueprints list says it
                std::wstring moreText = L"Showing " + std::to_wstring(first + 1) + L"\u2013" +
                                        std::to_wstring(first + shown) + L"  \u00B7  Scroll with mouse wheel";
                // (as tall as the line: the descenders of "Showing" hang below 12 px)
                Gdiplus::RectF r(rx, rowsTop + listH, rw, scaleF(15));
                g.DrawString(moreText.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
            } else if (more) {
                // no room for a single row under the cards below it
                std::wstring moreText = L"+" + std::to_wstring((int)rows.size() - first) + L" more";
                Gdiplus::RectF r(rx, rowsTop, rw, scaleF(12));
                g.DrawString(moreText.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
            }
            if (haloPlace) {
                drawHaloCard(g, rx, rowsTop + listH + (rows.empty() ? scaleF(22) : 0.0f) + (more ? scaleF(14) : 0.0f), rw,
                             halo, true);
            }

            // ...and what a rock of the ore holds, on a card of its own
            if (rockCardH > 0) {
                const Gdiplus::RectF rockCard(cardX, cardBottom + scaleF(10), (float)cw - M - cardX, rockCardH);
                fillRoundRect(g, rockCard, scaleF(R_CARD), COL_CARD);
                cardLight(g, rockCard, scaleF(R_CARD), scaleF(44));
                cardEdge(g, rockCard, scaleF(R_CARD));
                float py = rockCard.Y + scaleF(10);
                const std::wstring label2 = L"ROCK COMPOSITION  \u00B7";
                std::wstring ore = toW(plannerMineral_);
                std::transform(ore.begin(), ore.end(), ore.begin(), ::towupper);
                g.DrawString(label2.c_str(), -1, &smallFont, Gdiplus::PointF(rx, py), &faintBrush);
                {
                    Gdiplus::RectF measured;
                    g.MeasureString(label2.c_str(), -1, &smallFont, Gdiplus::PointF(0, 0), &measured);
                    g.DrawString(ore.c_str(), -1, &smallFont, Gdiplus::PointF(rx + measured.Width + scaleF(3), py),
                                 &textBrush);
                }
                g.DrawString(L"Share of rock  \u00B7  Quality", -1, &subFont,
                             Gdiplus::RectF(rx, py + scaleF(1), rw, scaleF(14)), &rightAlign, &faintBrush);
                py += scaleF(24);
                // the share after the longest name, the quality right of it
                // in what is left of the line
                float nameW = 0;
                for (const PartLine& part : partLines) {
                    Gdiplus::RectF m;
                    g.MeasureString(part.name.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &m);
                    nameW = (std::max)(nameW, m.Width);
                }
                const float shareX = rx + (std::min)(scaleF(128), nameW + scaleF(12));
                Gdiplus::StringFormat qualityLine;
                qualityLine.SetAlignment(Gdiplus::StringAlignmentFar);
                qualityLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                qualityLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
                for (const PartLine& part : partLines) {
                    g.DrawString(part.name.c_str(), -1, &placeFont, Gdiplus::PointF(rx, py), &textBrush);
                    g.DrawString(part.share.c_str(), -1, &subFont, Gdiplus::PointF(shareX, py + scaleF(3)), &dimBrush);
                    Gdiplus::RectF shareW;
                    g.MeasureString(part.share.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &shareW);
                    const float qx = shareX + shareW.Width + scaleF(8);
                    g.DrawString(part.quality.c_str(), -1, &subFont,
                                 Gdiplus::RectF(qx, py + scaleF(3), (std::max)(scaleF(20), rx + rw - qx), scaleF(16)),
                                 &qualityLine, &dimBrush);
                    py += partH;
                }
                if (!sideNote.empty()) {
                    g.DrawString(sideNote.c_str(), -1, &subFont,
                                 Gdiplus::RectF(rx, py + scaleF(4), rw, sideH), nullptr, &faintBrush);
                }
            }

            // ...and where it sells best, on a card of its own
            const float sellTop = cardBottom + scaleF(10) + (rockCardH > 0 ? rockCardH + scaleF(10) : 0.0f);
            if (sellCardH > 0) {
                const Gdiplus::RectF sellCardR(cardX, sellTop, (float)cw - M - cardX, sellCardH);
                fillRoundRect(g, sellCardR, scaleF(R_CARD), COL_CARD);
                cardLight(g, sellCardR, scaleF(R_CARD), scaleF(44));
                cardEdge(g, sellCardR, scaleF(R_CARD));
                float sy = sellCardR.Y + scaleF(10);
                const std::wstring label4 = L"WHERE TO SELL  \u00B7";
                std::wstring ore = toW(pickedGem.empty() ? plannerMineral_ : pickedGem);
                std::transform(ore.begin(), ore.end(), ore.begin(), ::towupper);
                g.DrawString(label4.c_str(), -1, &smallFont, Gdiplus::PointF(rx, sy), &faintBrush);
                {
                    Gdiplus::RectF measured;
                    g.MeasureString(label4.c_str(), -1, &smallFont, Gdiplus::PointF(0, 0), &measured);
                    g.DrawString(ore.c_str(), -1, &smallFont, Gdiplus::PointF(rx + measured.Width + scaleF(3), sy),
                                 &textBrush);
                }
                g.DrawString((roc || fps) ? L"Best terminal  \u00B7  aUEC per SCU" : L"Refined  \u00B7  aUEC per SCU", -1,
                             &subFont, Gdiplus::RectF(rx, sy + scaleF(1), rw, scaleF(14)), &rightAlign, &faintBrush);
                sy += scaleF(24);
                if (sellLines.empty()) {
                    g.DrawString(sellNote.c_str(), -1, &subFont, Gdiplus::RectF(rx, sy + scaleF(2), rw, scaleF(200)), nullptr,
                                 &dimBrush);
                }
                Gdiplus::SolidBrush fullBrush(COL_ACCENT);
                for (const SellLine& line : sellLines) {
                    if (line.home) {
                        // set off from the five: it is not one of them
                        hairline(g, rx, sy + scaleF(1), rx + rw);
                        sy += homeGap;
                    }
                    const float tall = sellRowH + (line.twoLines ? lineH : 0.0f);
                    {
                        Gdiplus::RectF band(rx - scaleF(8), sy - scaleF(2), rw + scaleF(16), tall);
                        if (isHot(hoverPlan_, band)) fillRoundRect(g, band, scaleF(R_CONTROL), COL_HOVER);
                    }
                    g.DrawString(line.terminal.c_str(), -1, &placeFont, Gdiplus::PointF(rx, sy), &textBrush);
                    // the small words, and after them in amber when the terminal
                    // is nearly full
                    Gdiplus::PointF subAt;
                    if (line.twoLines) {
                        subAt = Gdiplus::PointF(rx, sy + scaleF(19));
                        g.DrawString(line.sub.c_str(), -1, &subFont, Gdiplus::RectF(rx, subAt.Y, rw, lineH), &trimmed, &dimBrush);
                    } else {
                        Gdiplus::RectF measured;
                        g.MeasureString(line.terminal.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &measured);
                        subAt = Gdiplus::PointF(rx + measured.Width, sy + scaleF(3));
                        g.DrawString(line.sub.c_str(), -1, &subFont, subAt, &dimBrush);
                    }
                    if (line.nearlyFull) {
                        Gdiplus::RectF subW;
                        g.MeasureString(line.sub.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &subW);
                        g.DrawString(fullTag.c_str(), -1, &subFont, Gdiplus::PointF(subAt.X + subW.Width, subAt.Y), &fullBrush);
                    }
                    g.DrawString(line.price.c_str(), -1, &pctFont, Gdiplus::RectF(rx, sy, rw, sellRowH), &rightAlign,
                                 &textBrush);
                    sy += tall;
                }
                if (!sellTail.empty()) {
                    g.DrawString(sellTail.c_str(), -1, &subFont, Gdiplus::RectF(rx, sy + scaleF(2), rw, sellTailH), nullptr,
                                 &faintBrush);
                }
                // whose prices they are, and how old the list is
                if (uexPrices_) {
                    std::wstring source = L"Prices reported by players on uexcorp.space";
                    if (uexFetchedAt_ > 0) {
                        source += L"  \u00B7  As of " + clockOf(uexFetchedAt_, nowUtc);
                        if (!uexNote_.empty()) source += L" (update failed since)";
                    }
                    g.DrawString(source.c_str(), -1, &subFont,
                                 Gdiplus::RectF(rx, sellCardR.Y + sellCardH - scaleF(21), rw, scaleF(14)), &rightAlign,
                                 &faintBrush);
                }
            }

            // ...and the deals, on the last card
            if (dealCardH > 0) {
                const float dealTop = sellTop + (sellCardH > 0 ? sellCardH + scaleF(10) : 0.0f);
                const Gdiplus::RectF dealCard(cardX, dealTop, (float)cw - M - cardX, dealCardH);
                fillRoundRect(g, dealCard, scaleF(R_CARD), COL_CARD);
                cardLight(g, dealCard, scaleF(R_CARD), scaleF(44));
                cardEdge(g, dealCard, scaleF(R_CARD));
                float dy = dealCard.Y + scaleF(10);
                const std::wstring label3 = L"YOUR TRADES  \u00B7";
                std::wstring ore = toW(plannerMineral_);
                std::transform(ore.begin(), ore.end(), ore.begin(), ::towupper);
                g.DrawString(label3.c_str(), -1, &smallFont, Gdiplus::PointF(rx, dy), &faintBrush);
                {
                    Gdiplus::RectF measured;
                    g.MeasureString(label3.c_str(), -1, &smallFont, Gdiplus::PointF(0, 0), &measured);
                    g.DrawString(ore.c_str(), -1, &smallFont, Gdiplus::PointF(rx + measured.Width + scaleF(3), dy),
                                 &textBrush);
                }
                g.DrawString(L"From game log", -1, &subFont,
                             Gdiplus::RectF(rx, dy + scaleF(1), rw, scaleF(14)), &rightAlign, &faintBrush);
                dy += scaleF(24);
                Gdiplus::StringFormat lines;
                lines.SetTrimming(Gdiplus::StringTrimmingNone);
                for (int i = 0; i < dealsShown; i++) {
                    const DealWords w = dealWords(*deals[(size_t)i]);
                    // "sold  15,960 aUEC / SCU" and on the right the day; under it
                    // what exactly, how much, and where
                    g.DrawString(w.verb.c_str(), -1, &subFont, Gdiplus::PointF(rx, dy + scaleF(3)), &dimBrush);
                    g.DrawString(w.price.c_str(), -1, &placeFont, Gdiplus::PointF(rx + scaleF(48), dy), &textBrush);
                    g.DrawString(w.day.c_str(), -1, &subFont, Gdiplus::RectF(rx, dy + scaleF(3), rw, scaleF(14)), &rightAlign,
                                 &dimBrush);
                    if (!w.market.empty()) {
                        if (w.marketFirst) {
                            Gdiplus::RectF priceR;
                            g.MeasureString(w.price.c_str(), -1, &placeFont, Gdiplus::PointF(0, 0), &priceR);
                            g.DrawString(w.market.c_str(), -1, &subFont,
                                         Gdiplus::PointF(rx + scaleF(48) + priceR.Width + scaleF(4), dy + scaleF(3)), &dimBrush);
                        } else {
                            g.DrawString(w.market.c_str(), -1, &subFont, Gdiplus::RectF(rx, dy + scaleF(17), rw, scaleF(14)),
                                         &rightAlign, &dimBrush);
                        }
                    }
                    g.DrawString(w.subLines.text.c_str(), -1, &subFont,
                                 Gdiplus::RectF(rx + scaleF(48), dy + scaleF(17), w.subRoom, scaleF(15) + w.subLines.more),
                                 &lines, &faintBrush);
                    dy += dealH + w.subLines.more;
                }
                if ((int)deals.size() > dealsShown) {
                    const std::wstring more = L"+" + std::to_wstring((int)deals.size() - dealsShown) + L" earlier";
                    g.DrawString(more.c_str(), -1, &subFont, Gdiplus::RectF(rx, dy, rw, scaleF(12)), &rightAlign, &faintBrush);
                }
            }

        }

        // Footer, without a rule over it, as the Refinery has it: the list
        // and the card end the page on their own
        const float fy = (float)ch - scaleF(20);
        Gdiplus::RectF fr(M, fy, (float)cw - 2 * M, scaleF(16));
        g.DrawString(L"Game data 4.10", -1, &subFont, fr, &rightAlign, &faintBrush);
        // ...and before it the way to Report to UEX, a link as the main
        // window's tip jar is one
        float footerRoom = (float)cw - M;
        if (uexEnabled_) {
            Gdiplus::RectF dataW, linkW;
            g.MeasureString(L"game data 4.10", -1, &subFont, Gdiplus::PointF(0, 0), &dataW);
            const std::wstring link = uexAccount_.on              ? L"UEX account \u00B7 Reporting on"
                                      : uexAccount_.keyEnd.empty() ? L"Connect UEX"
                                                                   : L"UEX account";
            g.MeasureString(link.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &linkW);
            const float lx = (float)cw - M - dataW.Width - scaleF(16) - linkW.Width;
            const Gdiplus::RectF hit(lx - scaleF(4), fy - scaleF(3), linkW.Width + scaleF(8), linkW.Height + scaleF(6));
            const bool hot = isHot(hoverPlan_, hit);
            Gdiplus::SolidBrush linkBrush(hot ? COL_ACCENT_HI : COL_ACCENT);
            g.DrawString(link.c_str(), -1, &subFont, Gdiplus::PointF(lx, fy), &linkBrush);
            Gdiplus::Pen rule(hot ? COL_ACCENT_HI : tint(COL_ACCENT, 150), 1.0f);
            g.DrawLine(&rule, lx, fy + linkW.Height - scaleF(2), lx + linkW.Width - scaleF(2), fy + linkW.Height - scaleF(2));
            planHits_.push_back({hit, 5, ""});
            footerRoom = lx - scaleF(12);
        }
        // the left's words, as many of them as end before it
        std::wstring footer = plannerByPlace_ ? L"F / Esc: Close"
                                              : L"F / Esc: Close  \u00B7  Tick an ore to highlight it in scans";
        if (placesScroll) footer += L"  \u00B7  Scroll for more places";
        if (!paysMost.empty()) {
            // (not "red": the colour is the player's to pick - the beat is not)
            const std::wstring longer = footer + L"  \u00B7  Blinking: highest price right now";
            Gdiplus::RectF longW;
            g.MeasureString(longer.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &longW);
            if (M + longW.Width <= footerRoom) footer = longer;
        }
        g.DrawString(footer.c_str(), -1, &subFont, Gdiplus::PointF(M, fy), &faintBrush);
        // a family's list of gems over all of it but the UEX card, and the
        // Aaron Halo's list of places
        paintGemMenu(g, ch);
        if (haloMenuAnchor_.Width <= 0) haloMenu_ = 0;
        paintHaloMenu(g, ch);
        // Report to UEX, over everything else
        if (uexCard_.step) drawUexCard(g, cw, ch, uexCard_, hoverPlan_);
        else uexCard_.hits.clear();
    }
    BitBlt(hdc, 0, 0, cw, ch, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

// ---------------------------------------------------------------------------
// Refinery: which station pays best for what is in the hold. The numbers are
// the station's own modifier in percent. Stations share profiles - every Pyro
// refinery runs the same one - which is why whole groups read alike, and why
// a station with no entry for a material shows a dash rather than a nought:
// "no modifier listed" is what the data says, and zero would be a claim.
// ---------------------------------------------------------------------------
LRESULT CALLBACK MinerGUI::RefineryProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->handleRefineryMessage(hwnd, uMsg, wParam, lParam);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

bool MinerGUI::refineryPicked(int material) const {
    return std::find(refineryPicked_.begin(), refineryPicked_.end(), material) !=
           refineryPicked_.end();
}

int MinerGUI::refineryIndexOfCraftMaterial(int craftMaterial) {
    if (craftMaterial < 0 || craftMaterial >= CRAFT_MATERIAL_COUNT) return -1;
    std::string want = CRAFT_MATERIALS[craftMaterial].name;
    const size_t bracket = want.find(" (");
    if (bracket != std::string::npos) want = want.substr(0, bracket);
    for (int m = 0; m < REFINERY_MATERIAL_COUNT; m++) {
        std::string have = REFINERY_MATERIALS[m];
        const size_t b2 = have.find(" (");
        if (b2 != std::string::npos) have = have.substr(0, b2);
        if (_stricmp(have.c_str(), want.c_str()) == 0) return m;
    }
    return -1;
}

float MinerGUI::refineryAmountOf(int material) const {
    if (material < 0 || material >= (int)refineryAmount_.size()) return 0.0f;
    return refineryAmount_[material];
}

// Puts one amount in the hold, or takes it out when it falls to nothing.
// Everything that changes a figure goes through here so the tick list and
// the figures cannot drift apart.
void MinerGUI::refinerySet(int material, float v) {
    if (refineryAmount_.empty()) refineryAmount_.assign(REFINERY_MATERIAL_COUNT, 0.0f);
    if (material < 0 || material >= (int)refineryAmount_.size()) return;
    if (v < 0.0f) v = 0.0f;
    if (v > 999.0f) v = 999.0f;
    // The terminal counts in cSCU, so hundredths are the finest real amount
    v = std::round(v * 100.0f) / 100.0f;
    refineryAmount_[material] = v;
    // An amount of nothing is not in the hold
    auto at = std::find(refineryPicked_.begin(), refineryPicked_.end(), material);
    if (v <= 0.0f && at != refineryPicked_.end()) refineryPicked_.erase(at);
    else if (v > 0.0f && at == refineryPicked_.end()) refineryPicked_.push_back(material);
}

// One step of the amount. Coarse near a full hold, fine near nothing - a
// Prospector carries 32 SCU and a recipe wants hundredths, and one step size
// cannot serve both without a lot of clicking at one end or the other. The
// rungs below ten are fractions because that is where real holds sit; for
// anything that would take a lot of clicking, the figure is typed instead.
void MinerGUI::refineryStep(int material, float by) {
    if (material < 0 || material >= REFINERY_MATERIAL_COUNT) return;
    const float v = refineryAmountOf(material);
    const float step = v >= 50.0f ? 5.0f
                     : (v >= 10.0f ? 1.0f
                     : (v >= 1.0f ? 0.25f : 0.05f));
    // Stepping DOWN out of a band uses the band below's rung, or 10.00 would
    // step to 9.00 and 1.00 to 0.75 - a rung the way up never lands on
    const float down = v > 50.0f ? 5.0f : (v > 10.0f ? 1.0f : (v > 1.0f ? 0.25f : 0.05f));
    refinerySet(material, v + by * (by < 0 ? down : step));
}

// Click the figure and it takes digits until Enter. The buffer starts empty
// rather than pre-filled: the amount is read off a cargo screen and typed
// whole, and having to clear an old figure first is a step for nothing.
void MinerGUI::refineryTypeStart(int material) {
    refineryTypeCommit();
    refineryTyping_ = material;
    refineryTypeBuf_.clear();
}

void MinerGUI::refineryTypeCommit() {
    if (refineryTyping_ < 0) return;
    const int material = refineryTyping_;
    const std::wstring buf = refineryTypeBuf_;
    refineryTyping_ = -1;
    refineryTypeBuf_.clear();
    if (buf.empty()) return;   // clicked away without typing: leave it alone
    // "1." and "." are half-typed, not zero - wcstod stops where it stops and
    // an empty parse leaves the amount as it was
    wchar_t* end = nullptr;
    const double v = std::wcstod(buf.c_str(), &end);
    if (end == buf.c_str()) return;
    refinerySet(material, (float)v);
}

void MinerGUI::refineryTypeCancel() {
    refineryTyping_ = -1;
    refineryTypeBuf_.clear();
}

bool MinerGUI::createRefinery() {
    if (refinery_) return true;
    RECT desired = {0, 0, scale(REFINERY_WIDTH), scale(REFINERY_HEIGHT)};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    AdjustWindowRectExForDpi(&desired, style, FALSE, 0, dpi_);
    refinery_ = CreateWindowExW(0, L"BedrockRefinery", L"Bedrock · Refinery",
                                style, CW_USEDEFAULT, CW_USEDEFAULT,
                                desired.right - desired.left, desired.bottom - desired.top,
                                hwnd_, nullptr, hInstance_, nullptr);
    if (!refinery_) {
        std::cerr << "[GUI] refinery window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(refinery_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    placeRefinery();
    return true;
}

// To the right of the main window when the screen has room, else to its left
void MinerGUI::placeRefinery() {
    if (headless_) {
        SetWindowPos(refinery_, HWND_BOTTOM, -32000, -30000, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        return;
    }
    RECT main, mine;
    GetWindowRect(hwnd_, &main);
    GetWindowRect(refinery_, &mine);
    const int w = mine.right - mine.left, h = mine.bottom - mine.top;
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfo(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    int x = main.right + scale(8);
    if (x + w > mi.rcWork.right) x = main.left - w - scale(8);
    if (x < mi.rcWork.left) x = (int)mi.rcWork.left;
    int y = main.top;
    if (y + h > mi.rcWork.bottom) y = (std::max)((int)mi.rcWork.top, (int)mi.rcWork.bottom - h);
    SetWindowPos(refinery_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// The work orders the refinery's terminal showed (Application::lookForRefinery):
// a card each, the soonest done first - where, what comes out of it, and when
void MinerGUI::paintRefineryOrders(Gdiplus::Graphics& g, int cw, int ch, float top) {
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font stationFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font statusFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::BODY), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT), goodBrush(COL_GREEN);
    Gdiplus::StringFormat leftMid, rightMid, centredMid;
    leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    leftMid.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    rightMid.SetAlignment(Gdiplus::StringAlignmentFar);
    rightMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    centredMid.SetAlignment(Gdiplus::StringAlignmentCenter);
    centredMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centredMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat rightTop;
    rightTop.SetAlignment(Gdiplus::StringAlignmentFar);
    rightTop.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const float M = (float)scale(MARGIN);
    const long long now = (long long)std::time(nullptr);
    auto clock = [](long long t) {
        std::time_t at = (std::time_t)t;
        std::tm local = {};
#ifdef _WIN32
        localtime_s(&local, &at);
#else
        localtime_r(&at, &local);
#endif
        wchar_t buf[16];
        std::wcsftime(buf, 16, L"%H:%M", &local);
        return std::wstring(buf);
    };
    auto span = [](long long seconds) {
        std::wstringstream s;
        const long long mins = (seconds + 59) / 60;
        if (mins < 90) { s << mins << L" min"; return s.str(); }
        const long long hours = mins / 60;
        if (hours < 48) { s << hours << L" h " << (mins % 60) << L" min"; return s.str(); }
        s << (hours / 24) << L" d " << (hours % 24) << L" h";
        return s.str();
    };
    auto shortName = [](const std::string& s) {
        const size_t bracket = s.find(" (");
        return bracket == std::string::npos ? s : s.substr(0, bracket);
    };

    float y = top + scaleF(18);
    const float footY = (float)ch - scaleF(24);
    g.DrawString(L"YOUR WORK ORDERS", -1, &smallFont, Gdiplus::PointF(M, y), &faintBrush);
    if (refineryOrders_.empty()) {
        refineryQrOrder_.clear();
        Gdiplus::RectF text(M, y + scaleF(24), (float)cw - 2 * M, scaleF(60));
        g.DrawString(L"No work orders yet. Open a refinery's REFINEMENT CENTER while Bedrock is running: the work orders "
                     L"shown there are read from the screen and listed here with output and completion time.",
                     -1, &rowFont, text, nullptr, &dimBrush);
    } else {
        int ready = 0;
        for (const RefineryOrder& o : refineryOrders_) ready += o.due <= now ? 1 : 0;
        std::wstring count = std::to_wstring(refineryOrders_.size() - ready) + L" running";
        if (ready > 0) count += L"  ·  " + std::to_wstring(ready) + L" done";
        g.DrawString(count.c_str(), -1, &subFont, Gdiplus::RectF(M, y, (float)cw - 2 * M, scaleF(14)), &rightMid,
                     &faintBrush);
        y += scaleF(22);
        // A row for each part: a card grows by a row for each part past the
        // first, and the columns - material, quality, SCU - line up in all
        const float cardH = scaleF(70), gap = scaleF(8), rowStep = scaleF(20);
        auto partsDown = [&](const RefineryOrder& o) {
            return (float)((std::max)(1, (int)o.parts.size()) - 1) * rowStep;
        };
        auto scuText = [](int cscu) {
            std::wstringstream s;
            s << std::fixed << std::setprecision(2) << (cscu / 100.0) << L" SCU";
            return s.str();
        };
        float nameW = 0, scuW = 0;
        for (const RefineryOrder& o : refineryOrders_) {
            for (const RefineryOrder::Part& p : o.parts) {
                nameW = (std::max)(nameW, lineWidth(g, toW(shortName(p.material)), rowFont));
                scuW = (std::max)(scuW, lineWidth(g, scuText(p.yield), numFont));
            }
        }
        const float qualityRight = nameW + scaleF(40), scuRight = qualityRight + scaleF(12) + scuW;
        const int total = (int)refineryOrders_.size();
        // The running order whose calendar code is unfolded under its card -
        // folded again once it is done or gone - and the code, made again
        // only when the entry it carries changes
        const int unfolded = unfoldedOrder(refineryOrders_, refineryQrOrder_, now);
        if (unfolded < 0) refineryQrOrder_.clear();
        const int qrQuiet = 3, qrModule = (std::max)(2, (int)std::lround(scaleF(3)));
        float qrH = 0;
        if (unfolded >= 0) {
            const std::string entry = refineryOrderEvent(refineryOrders_[unfolded]);
            if (entry != refineryQrOf_) {
                refineryQr_ = PhoneServer::qrCode(entry, refineryQrSize_);
                refineryQrOf_ = entry;
            }
            if (refineryQrSize_ > 0) qrH = (float)(qrModule * (refineryQrSize_ + 2 * qrQuiet)) + scaleF(16);
        }
        auto cardHeight = [&](int i) { return cardH + partsDown(refineryOrders_[i]) + (i == unfolded ? qrH : 0.0f); };
        // As many cards as stand above the footer; with more orders than
        // that, the wheel walks them and the line under the last card says
        // so. The list goes as far as its last card at the foot, and a card
        // just unfolded comes into view whole.
        const float room = footY - scaleF(18) - y + gap;
        auto fitFrom = [&](int from) {
            int n = 0;
            float used = 0;
            for (int i = from; i < total; i++) {
                used += cardHeight(i) + gap;
                if (n > 0 && used > room) break;
                n++;
            }
            return n;
        };
        int lastFirst = total - 1;
        for (float used = cardHeight(lastFirst) + gap; lastFirst > 0 && used + cardHeight(lastFirst - 1) + gap <= room;) {
            lastFirst--;
            used += cardHeight(lastFirst) + gap;
        }
        refineryOrdersScroll_ = std::clamp(refineryOrdersScroll_, 0, lastFirst);
        if (refineryQrReveal_ && unfolded >= 0) {
            refineryOrdersScroll_ = (std::min)(refineryOrdersScroll_, unfolded);
            while (refineryOrdersScroll_ + fitFrom(refineryOrdersScroll_) <= unfolded) refineryOrdersScroll_++;
        }
        refineryQrReveal_ = false;
        const int first = refineryOrdersScroll_;
        const int last = first + fitFrom(first);
        for (int i = first; i < last; i++) {
            const RefineryOrder& o = refineryOrders_[i];
            const Gdiplus::RectF card(M, y, (float)cw - 2 * M, cardHeight(i));
            const bool done = o.due <= now;
            fillRoundRect(g, card, scaleF(R_CARD), COL_CARD);
            if (done) markedSurface(g, card, scaleF(R_CARD), scaleF(1.0f), COL_GREEN);
            const float in = scaleF(14);
            const float x0 = card.X + in, w = card.Width - 2 * in;
            // where, and which order
            std::wstring where = toW(o.station);
            if (o.number >= 0) where += L"   ·  Work order " + std::to_wstring(o.number);
            g.DrawString(where.c_str(), -1, &stationFont, Gdiplus::RectF(x0, card.Y + scaleF(6), w * 0.6f, scaleF(20)),
                         &leftMid, &textBrush);
            // when - and since when only where the terminal said so: an order
            // first read COMPLETED was done before anyone looked
            const bool sinceKnown = !(o.completed > 0 && o.due >= o.completed);
            const std::wstring when = done ? (sinceKnown ? L"Complete  ·  Since " + clock(o.due) : std::wstring(L"Complete"))
                                           : L"Complete in " + span(o.due - now) + L"  ·  " + clock(o.due);
            g.DrawString(when.c_str(), -1, &statusFont, Gdiplus::RectF(x0, card.Y + scaleF(6), w, scaleF(20)), &rightMid,
                         done ? &goodBrush : &accentBrush);
            // what comes out, the best quality first: material, its quality in
            // its rarity's colour, SCU - two faces, set on one baseline rather
            // than from the same top. The parts keep the terminal's order: the
            // order's key and the calendar entry go by the first.
            std::vector<const RefineryOrder::Part*> rows;
            for (const RefineryOrder::Part& p : o.parts) rows.push_back(&p);
            std::stable_sort(rows.begin(), rows.end(), [](const RefineryOrder::Part* a, const RefineryOrder::Part* b) {
                return a->quality > b->quality;
            });
            for (size_t r = 0; r < rows.size(); r++) {
                const RefineryOrder::Part& p = *rows[r];
                const float baseline = std::round(card.Y + scaleF(29) + fontAscent(rowFont) + (float)r * rowStep);
                const float nameTop = std::round(baseline - fontAscent(rowFont));
                const float figureTop = std::round(baseline - fontAscent(numFont));
                g.DrawString(toW(shortName(p.material)).c_str(), -1, &rowFont, Gdiplus::PointF(x0, nameTop),
                             &textBrush);
                const std::wstring q = std::to_wstring(p.quality);
                Gdiplus::SolidBrush qb(qualityColor(p.quality));
                const Gdiplus::RectF qualityBox(x0 + qualityRight - scaleF(40), figureTop, scaleF(40), scaleF(20));
                g.DrawString(q.c_str(), -1, &numFont, qualityBox, &rightTop, &qb);
                const std::wstring scu = scuText(p.yield);
                const Gdiplus::RectF scuBox(x0 + qualityRight, figureTop, scuRight - qualityRight, scaleF(20));
                g.DrawString(scu.c_str(), -1, &numFont, scuBox, &rightTop, &textBrush);
            }
            const float down = partsDown(o);
            // how, what it cost, and when it went in
            std::wstring how;
            if (!o.method.empty()) how += toW(o.method);
            if (o.cost >= 0) {
                std::wstringstream c;
                c << std::fixed << std::setprecision(0) << o.cost << L" aUEC";
                how += (how.empty() ? L"" : L"  ·  ") + c.str();
            }
            if (o.placed > 0) how += (how.empty() ? L"" : L"  ·  ") + std::wstring(L"placed ") + clock(o.placed);
            if (how.empty()) how = L"Read at terminal, " + clock(o.seen);
            const Gdiplus::RectF collected(card.X + card.Width - in - scaleF(82), card.Y + down + scaleF(46),
                                           scaleF(82), scaleF(20));
            drawButton(g, collected, L"Collected", buttonFont, ButtonKind::Ghost, isHot(hoverRef_, collected),
                       scaleF(R_CONTROL));
            refHits_.push_back({collected, 9, i});
            // ...and while it runs, its calendar entry for the phone: a code
            // to scan, unfolded under the card by the button beside it
            float buttonsLeft = collected.X;
            if (!done) {
                const bool open = (i == unfolded);
                const wchar_t* label = L"Calendar";
                const float arrow = scaleF(14);
                const float bw = lineWidth(g, label, buttonFont) + scaleF(16) + arrow;
                const Gdiplus::RectF calendar(collected.X - scaleF(6) - bw, collected.Y, bw, collected.Height);
                const bool hot = isHot(hoverRef_, calendar);
                drawButton(g, calendar, L"", buttonFont, open ? ButtonKind::Selected : ButtonKind::Ghost, hot,
                           scaleF(R_CONTROL));
                const Gdiplus::Color ink = open ? COL_ACCENT : (hot ? COL_TEXT : COL_TEXT_DIM);
                Gdiplus::SolidBrush inkBrush(ink);
                g.DrawString(label, -1, &buttonFont,
                             Gdiplus::RectF(calendar.X, calendar.Y, calendar.Width - arrow, calendar.Height), &centredMid,
                             &inkBrush);
                chevron(g, calendar.GetRight() - scaleF(12), calendar.Y + calendar.Height / 2, scaleF(3.5f), scaleF(1.5f),
                        ink, open);
                refHits_.push_back({calendar, 12, i});
                buttonsLeft = calendar.X;
                if (open && qrH > 0) {
                    const float side = (float)(qrModule * (refineryQrSize_ + 2 * qrQuiet));
                    const float qx = std::round(x0), qy = std::round(card.Y + cardH + down + scaleF(2));
                    drawQrCode(g, refineryQr_, refineryQrSize_, qx, qy, qrModule, qrQuiet, scaleF(R_CONTROL));
                    g.DrawString(L"Scan with the phone's camera", -1, &subFont,
                                 Gdiplus::RectF(qx + side + scaleF(14), qy, x0 + w - (qx + side + scaleF(14)), side),
                                 &leftMid, &dimBrush);
                }
            }
            g.DrawString(how.c_str(), -1, &subFont,
                         Gdiplus::RectF(x0, card.Y + down + scaleF(48), buttonsLeft - scaleF(14) - x0, scaleF(16)),
                         &leftMid, &dimBrush);
            y += card.Height + gap;
        }
        if (first > 0 || last < total) {
            const std::wstring more = L"Showing " + std::to_wstring(first + 1) + L"\u2013" + std::to_wstring(last) +
                                      L"  \u00B7  Scroll with mouse wheel";
            g.DrawString(more.c_str(), -1, &subFont, Gdiplus::RectF(M, y, (float)cw - 2 * M, scaleF(14)), &rightMid,
                         &faintBrush);
        }
    }
    g.DrawString(L"Read at the REFINEMENT CENTER  ·  Collected orders are removed "
                 L"automatically  ·  \"Collected\" removes one manually",
                 -1, &subFont, Gdiplus::PointF(M, footY), &faintBrush);
}

void MinerGUI::paintRefineryTo(HDC hdc) {
    if (refinery_) paintRefinery(hdc);
}

void MinerGUI::toggleRefinery() {
    if (!refinery_ && !createRefinery()) return;
    refineryVisible_ = !refineryVisible_;
    railRepaint();   // the rail shows it open or shut
    if (refineryVisible_) {
        refineryScroll_ = 0;
        refineryOrdersScroll_ = 0;
        refineryQrOrder_.clear();
        placeRefinery();
        ShowWindow(refinery_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
        InvalidateRect(refinery_, nullptr, TRUE);
    } else {
        refineryMethodOpen_ = false;
        ShowWindow(refinery_, SW_HIDE);
    }
}

// --screenshot only: a hold worth ranking
bool MinerGUI::typeAmountForShot(int material, const wchar_t* digits) {
    if (!refinery_) return false;
    for (const auto& hit : refHits_) {
        if (hit.kind != 6 || hit.value != material) continue;
        const LPARAM at = MAKELPARAM((int)(hit.rect.X + hit.rect.Width / 2),
                                     (int)(hit.rect.Y + hit.rect.Height / 2));
        SendMessageW(refinery_, WM_LBUTTONDOWN, 0, at);
        for (const wchar_t* p = digits; p && *p; p++) {
            SendMessageW(refinery_, WM_CHAR, (WPARAM)*p, 0);
        }
        return refineryTyping_ == material;
    }
    return false;
}

void MinerGUI::showRefineryOrdersForShot(bool on) {
    refineryOrdersView_ = on;
    refineryMethodOpen_ = false;
    if (refinery_) InvalidateRect(refinery_, nullptr, TRUE);
}

void MinerGUI::setRefineryCheapestForShot(bool on) {
    refineryCheapest_ = on;
    refineryScroll_ = 0;
    if (refinery_) InvalidateRect(refinery_, nullptr, TRUE);
}

bool MinerGUI::openRefineryCalendarForShot(int index) {
    if (!refinery_) return false;
    for (const auto& hit : refHits_) {
        if (hit.kind != 12 || hit.value != index) continue;
        SendMessageW(refinery_, WM_LBUTTONDOWN, 0,
                     MAKELPARAM((int)(hit.rect.X + hit.rect.Width / 2), (int)(hit.rect.Y + hit.rect.Height / 2)));
        // unfolded under this card, not some other
        return unfoldedOrder(refineryOrders_, refineryQrOrder_, (long long)std::time(nullptr)) == index;
    }
    return false;
}

void MinerGUI::pickForShot(bool withHold) {
    refineryPicked_.clear();
    refineryAmount_.assign(REFINERY_MATERIAL_COUNT, 0.0f);
    if (!withHold) {
        if (refinery_) InvalidateRect(refinery_, nullptr, TRUE);
        return;
    }
    const struct { const char* ore; float scu; } hold[] = {
        {"Titanium (Ore)", 12.0f}, {"Quartz (Raw)", 6.0f}, {"Quantainium (Raw)", 1.5f}};
    for (int m = 0; m < REFINERY_MATERIAL_COUNT; m++) {
        for (const auto& h : hold) {
            if (std::string(REFINERY_MATERIALS[m]) == h.ore) {
                refineryPicked_.push_back(m);
                refineryAmount_[m] = h.scu;
            }
        }
    }
    if (refinery_) InvalidateRect(refinery_, nullptr, TRUE);
}

LRESULT MinerGUI::handleRefineryMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    static const char* const SYSTEM_KEYS[4] = {"ALL", "STANTON", "PYRO", "NYX"};
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintRefinery(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE:
            trackHover(hwnd, hoverRef_, lParam);
            return 0;
        case WM_MOUSELEAVE:
            clearHover(hwnd, hoverRef_);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEWHEEL: {
            // The wheel walks the list in view, the stations or the work
            // orders, where there are more than the window has room for (the
            // painting keeps it in range). Not under the dropped method list.
            if (refineryMethodOpen_) return 0;
            const int notches = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
            int& first = refineryOrdersView_ ? refineryOrdersScroll_ : refineryScroll_;
            first = (std::max)(0, first - notches);
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            const float px = (float)(short)LOWORD(lParam);
            const float py = (float)(short)HIWORD(lParam);
            if (refineryMethodOpen_) {
                // The dropped list takes the click, whatever lies under it:
                // an entry picks, anywhere else - the field included - only
                // closes the list
                for (const auto& hit : refHits_) {
                    if (hit.kind == 7 && hit.rect.Contains(px, py)) refineryMethod_ = hit.value;
                }
                refineryMethodOpen_ = false;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            for (const auto& hit : refHits_) {
                if (!hit.rect.Contains(px, py)) continue;
                // Anything but the field being typed in ends the typing first,
                // so a click never both commits and does something else with
                // a figure that is only half entered
                if (hit.kind != 6 || hit.value != refineryTyping_) refineryTypeCommit();
                // What is ticked, or which system, ranks the stations anew:
                // the list starts again at its best
                if (hit.kind == 0 || hit.kind == 1 || hit.kind == 2 || hit.kind == 11) refineryScroll_ = 0;
                if (hit.kind == 6) {
                    refineryTypeStart(hit.value);
                } else if (hit.kind == 0) {
                    // Ticking one starts it at a single SCU; the steppers
                    // beside it take it from there
                    auto at = std::find(refineryPicked_.begin(), refineryPicked_.end(), hit.value);
                    if (at != refineryPicked_.end()) {
                        refineryPicked_.erase(at);
                        if (hit.value < (int)refineryAmount_.size()) refineryAmount_[hit.value] = 0.0f;
                    } else {
                        if (refineryAmount_.empty()) refineryAmount_.assign(REFINERY_MATERIAL_COUNT, 0.0f);
                        refineryPicked_.push_back(hit.value);
                        refineryAmount_[hit.value] = 1.0f;
                    }
                } else if (hit.kind == 1) {
                    refinerySystem_ = SYSTEM_KEYS[hit.value];
                    refineryOrdersView_ = false;
                } else if (hit.kind == 8) {
                    refineryOrdersView_ = true;
                    refineryMethodOpen_ = false;
                    refineryOrdersScroll_ = 0;
                    // the minutes count down while the view is up
                    SetTimer(hwnd, REFINERY_TICK, 20000, nullptr);
                } else if (hit.kind == 9) {
                    if (hit.value >= 0 && hit.value < (int)refineryOrders_.size() && onRefineryOrderDone_) {
                        const RefineryOrder done = refineryOrders_[hit.value];
                        onRefineryOrderDone_(done);
                    }
                } else if (hit.kind == 12) {
                    // a running order's calendar code, unfolded or folded
                    // again; unfolding one folds any other
                    if (hit.value >= 0 && hit.value < (int)refineryOrders_.size()) {
                        const std::string key = refineryOrderKey(refineryOrders_[hit.value]);
                        refineryQrOrder_ = (refineryQrOrder_ == key) ? std::string() : key;
                        refineryQrReveal_ = !refineryQrOrder_.empty();
                    }
                } else if (hit.kind == 2) {
                    refineryPicked_.clear();
                    refineryAmount_.assign(REFINERY_MATERIAL_COUNT, 0.0f);
                } else if (hit.kind == 3) {
                    refineryMethodOpen_ = true;
                } else if (hit.kind == 4 || hit.kind == 5) {
                    refineryStep(hit.value, hit.kind == 5 ? 1.0f : -1.0f);
                } else if (hit.kind == 10) {
                    refineryShareOn_ = !refineryShareOn_;
                    if (onRefineryShare_) onRefineryShare_(refineryShareOn_);
                } else if (hit.kind == 11) {
                    refineryCheapest_ = (hit.value == 1);
                }
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            break;
        }
        case WM_TIMER:
            if (wParam == REFINERY_TICK) {
                if (refineryOrdersView_ && refineryVisible_) InvalidateRect(hwnd, nullptr, FALSE);
                else KillTimer(hwnd, REFINERY_TICK);
                return 0;
            }
            break;
        case WM_CHAR: {
            if (refineryTyping_ < 0) return 0;
            const wchar_t c = (wchar_t)wParam;
            if (c == VK_BACK) {
                if (!refineryTypeBuf_.empty()) refineryTypeBuf_.pop_back();
            } else if (c == L'.' || c == L',') {
                // One separator only, and a comma is what a German keyboard
                // puts under the right hand - both mean the same thing here
                if (refineryTypeBuf_.find(L'.') == std::wstring::npos) {
                    if (refineryTypeBuf_.empty()) refineryTypeBuf_ += L'0';
                    refineryTypeBuf_ += L'.';
                }
            } else if (c >= L'0' && c <= L'9') {
                if (refineryTypeBuf_.size() < 6) refineryTypeBuf_ += c;
            } else {
                return 0;
            }
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        }
        case WM_KEYDOWN:
            if (refineryTyping_ >= 0) {
                // While a figure is being typed the window's letter shortcuts
                // are off - 'R' belongs to the number, not to the window
                if (wParam == VK_RETURN) {
                    refineryTypeCommit();
                } else if (wParam == VK_ESCAPE) {
                    refineryTypeCancel();
                } else {
                    return 0;
                }
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            if (refineryMethodOpen_) {
                // The dropped list: the arrows walk it, Enter and Esc close
                // it, and no letter reaches the window's shortcuts meanwhile
                if (wParam == VK_DOWN) refineryMethod_ = (refineryMethod_ + 1) % REFINING_METHOD_COUNT;
                else if (wParam == VK_UP) refineryMethod_ = (refineryMethod_ + REFINING_METHOD_COUNT - 1) % REFINING_METHOD_COUNT;
                else if (wParam == VK_RETURN || wParam == VK_ESCAPE) refineryMethodOpen_ = false;
                else return 0;
                InvalidateRect(hwnd, nullptr, TRUE);
                return 0;
            }
            switch (wParam) {
                case VK_ESCAPE:
                    // Esc drops the ticks first and only then the window: a
                    // hold picked out by hand is not worth losing to a stray key
                    if (!refineryPicked_.empty()) {
                        refineryPicked_.clear();
                        refineryScroll_ = 0;
                        InvalidateRect(hwnd, nullptr, TRUE);
                        return 0;
                    }
                    toggleRefinery();
                    return 0;
                case 'R':
                    toggleRefinery();
                    return 0;
                case 'O':
                    toggleOverlayMode();
                    return 0;
                case 'F':
                    togglePlanner();
                    return 0;
                case 'B':
                    toggleCrafting();
                    return 0;
                case 'N':
                    toggleNotes();
                    return 0;
                case VK_F1:
                    showKeys(!keysOpen_);
                    if (hwnd_) SetForegroundWindow(hwnd_);
                    return 0;
                default:
                    break;
            }
            break;
        case WM_KILLFOCUS:
            // The focus gone elsewhere: a list left hanging would take the
            // next click meant for something else
            if (refineryMethodOpen_) {
                refineryMethodOpen_ = false;
                InvalidateRect(hwnd, nullptr, TRUE);
            }
            break;
        case WM_CLOSE:
            refineryVisible_ = false;
            railRepaint();
            refineryMethodOpen_ = false;
            ShowWindow(hwnd, SW_HIDE);
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

void MinerGUI::paintRefinery(HDC hdc) {
    RECT rc;
    GetClientRect(refinery_, &rc);
    const int cw = rc.right, ch = rc.bottom;

    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        // While the method list is down the page is drawn into a picture
        // rather than onto the window. Once the page is done the picture is
        // put down on the window, its blurred copy taken for the list's glass
        // to show, and the list drawn onto the window over it. (The picture's
        // painter is given up first: nothing reads a picture that is still
        // being painted on.)
        Gdiplus::Graphics window(memDC);
        std::unique_ptr<Gdiplus::Bitmap> page;
        std::unique_ptr<Gdiplus::Graphics> onPage;
        if (!refineryMethodOpen_) frostRef_.clear();   // no glass up: its blur is not kept
        if (refineryMethodOpen_) {
            page = std::make_unique<Gdiplus::Bitmap>((std::max)(1, cw), (std::max)(1, ch), PixelFormat32bppPARGB);
            onPage = std::make_unique<Gdiplus::Graphics>(page.get());
        }
        prepareGraphics(window);
        Gdiplus::Graphics& g = onPage ? *onPage : window;
        if (onPage) prepareGraphics(g);
        Gdiplus::SolidBrush bgBrush(COL_BG);
        g.FillRectangle(&bgBrush, 0, 0, cw, ch);
        refHits_.clear();
        // While the method list is down nothing under it lights up: the
        // hover point is kept back for the list alone, drawn at the end
        const POINT hover = hoverRef_;
        if (refineryMethodOpen_) hoverRef_ = {-1, -1};

        Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font smallFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font rowFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font totalFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font tabFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font stationFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
        Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
        Gdiplus::SolidBrush textBrush(COL_TEXT);
        Gdiplus::SolidBrush accentBrush(COL_ACCENT);
        Gdiplus::SolidBrush goodBrush(COL_GREEN);
        Gdiplus::SolidBrush badBrush(COL_RED);
        Gdiplus::StringFormat centred;
        centred.SetAlignment(Gdiplus::StringAlignmentCenter);
        centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        Gdiplus::StringFormat rightAlign;
        rightAlign.SetAlignment(Gdiplus::StringAlignmentFar);
        // One line, vertically centred in its box, cut with an ellipsis
        Gdiplus::StringFormat leftMid;
        leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        leftMid.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        Gdiplus::StringFormat rightMid;
        rightMid.SetAlignment(Gdiplus::StringAlignmentFar);
        rightMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        rightMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        // "yield x1.00   time x12.00   cost x1.00": the three factors of a method
        auto factors = [](const RefiningMethod& m) {
            std::wstringstream fac;
            fac << std::fixed << std::setprecision(2)
                << L"Yield \u00D7" << m.yield << L"   Time \u00D7" << m.time
                << L"   Cost \u00D7" << m.cost;
            return fac.str();
        };

        const float M = (float)scale(MARGIN);
        g.FillRectangle(&accentBrush, M, (float)scale(18), scaleF(8), scaleF(8));
        g.DrawString(L"Refinery", -1, &markFont, Gdiplus::PointF(M + scaleF(14), (float)scale(8)), &textBrush);
        // The box that shares the refineries' workloads with other players
        // (RefineryShare), drawn as the Blueprints window draws its box: a
        // quiet button carrying its tick. Only where the build can share.
        float subRight = (float)cw - M;
        if (refineryShareAvailable_) {
            const wchar_t* label = L"Share refinery workloads";
            Gdiplus::RectF w;
            g.MeasureString(label, -1, &buttonFont, Gdiplus::PointF(0, 0), &w);
            const float boxS = scaleF(11), pad = scaleF(10);
            const float bw = pad + boxS + scaleF(7) + w.Width + pad;
            const Gdiplus::RectF b((float)cw - M - bw, (float)scale(14), bw, scaleF(28));
            const bool hot = isHot(hoverRef_, b);
            drawButton(g, b, L"", buttonFont, ButtonKind::Secondary, hot, scaleF(R_CONTROL));
            const Gdiplus::RectF box(b.X + pad, b.Y + (b.Height - boxS) / 2.0f, boxS, boxS);
            if (refineryShareOn_) {
                fillRoundRect(g, box, scaleF(2), COL_ACCENT);
                Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.8f));
                g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(5.5f), box.X + scaleF(4.5f), box.Y + scaleF(8));
                g.DrawLine(&tick, box.X + scaleF(4.5f), box.Y + scaleF(8), box.X + scaleF(8.5f), box.Y + scaleF(3));
            } else {
                strokeRoundRect(g, box, scaleF(2), hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
            }
            Gdiplus::SolidBrush ink(hot ? COL_TEXT : tint(COL_TEXT, 215));
            g.DrawString(label, -1, &buttonFont,
                         Gdiplus::RectF(box.GetRight() + scaleF(7), b.Y, w.Width + pad, b.Height), &leftMid, &ink);
            refHits_.push_back({b, 10, 0});
            subRight = b.X - scaleF(10);
        }
        g.DrawString(refineryOrdersView_
                         ? L"Work orders read at refinery terminals · Output and completion time"
                         : refineryCheapest_
                               ? L"Tick the cargo, set the amount, select a method · Stations sorted by price"
                               : L"Tick the cargo, set the amount, select a method · Stations sorted by yield",
                     -1, &subFont,
                     Gdiplus::RectF(M + scaleF(15), (float)scale(35), (std::max)(scaleF(40), subRight - M - scaleF(15)),
                                    scaleF(16)),
                     &leftMid, &dimBrush);

        // System tabs, the same words the Ore Finder uses
        const wchar_t* systems[4] = {L"All", L"Stanton", L"Pyro", L"Nyx"};
        const char* systemKeys[4] = {"ALL", "STANTON", "PYRO", "NYX"};
        float px = M;
        const float tabY = (float)scale(64), tabH = scaleF(24);
        hairline(g, M, tabY + tabH, (float)cw - M);
        for (int i = 0; i < 4; i++) {
            Gdiplus::RectF measured;
            g.MeasureString(systems[i], -1, &tabFont, Gdiplus::PointF(0, 0), &measured);
            const float tabW = measured.Width + scaleF(16);
            Gdiplus::RectF tab(px, tabY, tabW, tabH);
            const bool on = !refineryOrdersView_ && (refinerySystem_ == systemKeys[i]);
            Gdiplus::RectF words(tab.X, tab.Y - scaleF(2), tab.Width, tab.Height);
            g.DrawString(systems[i], -1, &tabFont, words, &centred,
                         (on || isHot(hoverRef_, tab)) ? &textBrush : &dimBrush);
            if (on) {
                fillRoundRect(g, Gdiplus::RectF(px + scaleF(8), tabY + tabH - scaleF(1.5f), tabW - scaleF(16), scaleF(2)),
                              scaleF(1), COL_ACCENT);
            }
            refHits_.push_back({tab, 1, i});
            px += tabW + scaleF(4);
        }
        // ...and at the row's other end the work orders the terminal showed,
        // a view of their own: how many there are, and in green when one of
        // them is done
        {
            const long long now = (long long)std::time(nullptr);
            int ready = 0;
            for (const RefineryOrder& o : refineryOrders_) ready += o.due <= now ? 1 : 0;
            std::wstring label = L"Work orders";
            if (!refineryOrders_.empty()) label += L"  " + std::to_wstring(refineryOrders_.size());
            Gdiplus::RectF measured;
            g.MeasureString(label.c_str(), -1, &tabFont, Gdiplus::PointF(0, 0), &measured);
            const float tabW = measured.Width + scaleF(16) + (ready > 0 ? scaleF(12) : 0.0f);
            Gdiplus::RectF tab((float)cw - M - tabW, tabY, tabW, tabH);
            Gdiplus::RectF words(tab.X, tab.Y - scaleF(2), tab.Width - (ready > 0 ? scaleF(12) : 0.0f), tab.Height);
            g.DrawString(label.c_str(), -1, &tabFont, words, &centred,
                         (refineryOrdersView_ || isHot(hoverRef_, tab)) ? &textBrush : &dimBrush);
            if (ready > 0) {
                Gdiplus::SolidBrush dot(COL_GREEN);
                g.FillEllipse(&dot, tab.X + tab.Width - scaleF(14), tab.Y + tabH / 2 - scaleF(4), scaleF(6), scaleF(6));
            }
            if (refineryOrdersView_) {
                fillRoundRect(g, Gdiplus::RectF(tab.X + scaleF(8), tabY + tabH - scaleF(1.5f), tabW - scaleF(16), scaleF(2)),
                              scaleF(1), COL_ACCENT);
            }
            refHits_.push_back({tab, 8, 0});
        }

        // ---- the method, as a dropdown ---------------------------------
        // One field with the chosen method spelled out and a chevron that
        // says it opens. The game's own rating and the three factors - what
        // actually decides the choice - stand on the field's line for the
        // chosen method, and beside every entry once the list is down. The
        // list is drawn last, over everything, at the end of this function.
        const float methodY = tabY + tabH + scaleF(16);
        const float fieldX = M + scaleF(56), fieldW = scaleF(230), fieldH = scaleF(24);
        const Gdiplus::RectF field(fieldX, methodY, fieldW, fieldH);
        g.DrawString(L"METHOD", -1, &smallFont, Gdiplus::RectF(M, methodY, fieldX - M, fieldH), &leftMid,
                     &faintBrush);
        {
            // A dropdown is a button that shows its choice, so it wears the
            // secondary button's surface; amber rims it while the list is down
            const bool hot = isHot(hoverRef_, field);
            fillRoundRect(g, field, scaleF(R_CONTROL), hot ? COL_HOVER : COL_CARD_HI);
            strokeRoundRect(g, field, scaleF(R_CONTROL),
                            refineryMethodOpen_ ? tint(COL_ACCENT, 200) : (hot ? tint(COL_TEXT, 40) : COL_BORDER));
            const RefiningMethod& m = REFINING_METHODS[refineryMethod_];
            Gdiplus::RectF nameRect(fieldX + scaleF(10), methodY, fieldW - scaleF(34), fieldH);
            g.DrawString(toW(m.name).c_str(), -1, &rowFont, nameRect, &leftMid, &textBrush);
            chevron(g, fieldX + fieldW - scaleF(15), methodY + fieldH / 2, scaleF(4), scaleF(1.6f),
                    refineryMethodOpen_ ? COL_ACCENT : (hot ? COL_TEXT : COL_TEXT_DIM), refineryMethodOpen_);
            refHits_.push_back({field, 3, 0});
            const Gdiplus::RectF after(fieldX + fieldW + scaleF(12), methodY,
                                       (float)cw - M - (fieldX + fieldW + scaleF(12)), fieldH);
            g.DrawString(toW(m.rating).c_str(), -1, &subFont, after, &leftMid, &dimBrush);
            g.DrawString(factors(m).c_str(), -1, &numFont, after, &rightMid, &faintBrush);
        }

        // "Titanium (Ore)" is the refinery's own spelling; the short form is
        // for the crowded line under a station, where the bracket is noise
        auto shortName = [](const std::string& s) {
            const size_t bracket = s.find(" (");
            return bracket == std::string::npos ? s : s.substr(0, bracket);
        };
        auto withSign = [](int v) {
            std::wstring out = (v > 0 ? L"+" : L"");
            return out + std::to_wstring(v);
        };
        auto yieldBrush = [&](int v) -> Gdiplus::Brush* {
            if (v > 0) return &goodBrush;
            if (v < 0) return &badBrush;
            return &dimBrush;
        };

        const float listTop = methodY + fieldH + scaleF(26);
        const float leftW = scaleF(300);

        // aUEC and hours, the way a work-order screen writes them
        auto money = [](float v) {
            std::wstringstream s;
            s << std::fixed << std::setprecision(0) << v;
            std::wstring d = s.str();
            for (int i = (int)d.size() - 3; i > 0; i -= 3) d.insert(i, L",");
            return d;
        };
        auto duration = [](float seconds) {
            std::wstringstream s;
            if (seconds < 90.0f) { s << (int)std::lround(seconds) << L" s"; return s.str(); }
            const int mins = (int)std::lround(seconds / 60.0f);
            if (mins < 90) { s << mins << L" min"; return s.str(); }
            const int hours = mins / 60;
            if (hours < 48) { s << hours << L" h " << (mins % 60) << L" min"; return s.str(); }
            s << (hours / 24) << L" d " << (hours % 24) << L" h";
            return s.str();
        };

        // ---- left: the hold -------------------------------------------------
        g.DrawString(L"CARGO", -1, &smallFont, Gdiplus::PointF(M, listTop), &faintBrush);
        if (!refineryPicked_.empty()) {
            Gdiplus::RectF clear(M + leftW - scaleF(50), listTop - scaleF(4), scaleF(50), scaleF(20));
            drawButton(g, clear, L"Clear", buttonFont, ButtonKind::Ghost, isHot(hoverRef_, clear),
                       scaleF(R_CONTROL));
            refHits_.push_back({clear, 2, 0});
        }

        float y = listTop + scaleF(22);
        const float rowH = scaleF(21);
        for (int m = 0; m < REFINERY_MATERIAL_COUNT; m++) {
            const bool on = refineryPicked(m);
            Gdiplus::RectF row(M, y, leftW, rowH);
            const bool hotRow = isHot(hoverRef_, row);
            // A material in the hold sits on a raised surface of its own, a
            // hair short of the row, so two in the hold one after the other
            // still read as two
            if (on) {
                fillRoundRect(g, Gdiplus::RectF(M, y + scaleF(0.5f), leftW, rowH - scaleF(1)),
                              scaleF(R_CONTROL), hotRow ? COL_HOVER : COL_CARD_HI);
            } else if (hotRow) {
                fillRoundRect(g, row, scaleF(R_CONTROL), COL_CARD_HI);
            }
            // The tick box: amber, and ticked, once the material is in the hold
            Gdiplus::RectF box(M + scaleF(6), y + rowH / 2 - scaleF(5.5f), scaleF(11), scaleF(11));
            if (on) {
                fillRoundRect(g, box, scaleF(3), COL_ACCENT);
                Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.6f));
                tick.SetStartCap(Gdiplus::LineCapRound);
                tick.SetEndCap(Gdiplus::LineCapRound);
                tick.SetLineJoin(Gdiplus::LineJoinRound);
                const Gdiplus::PointF mark[3] = {
                    Gdiplus::PointF(box.X + scaleF(2.6f), box.Y + scaleF(5.6f)),
                    Gdiplus::PointF(box.X + scaleF(4.7f), box.Y + scaleF(7.7f)),
                    Gdiplus::PointF(box.X + scaleF(8.4f), box.Y + scaleF(3.4f))};
                g.DrawLines(&tick, mark, 3);
            } else {
                fillRoundRect(g, box, scaleF(3), COL_CARD);
                strokeRoundRect(g, box, scaleF(3), hotRow ? COL_TEXT_FAINT : COL_BORDER);
            }
            g.DrawString(toW(REFINERY_MATERIALS[m]).c_str(), -1, &rowFont,
                         Gdiplus::PointF(M + scaleF(25), y + scaleF(2)), on ? &textBrush : &dimBrush);
            // What the best station in view pays for it - the reason to tick
            // one material over another when the hold leaves a choice
            int best = REFINERY_NONE;
            for (int s = 0; s < REFINERY_COUNT; s++) {
                if (refinerySystem_ != "ALL" &&
                    _stricmp(REFINERIES[s].system, refinerySystem_.c_str()) != 0) continue;
                const int v = refineryYield(s, m);
                if (v == REFINERY_NONE) continue;
                if (best == REFINERY_NONE || v > best) best = v;
            }
            Gdiplus::RectF at(M, y + scaleF(4), leftW - scaleF(6), rowH);
            if (on) {
                // How much of it. Two steppers with the figure between them -
                // no typing, because this gets read off a cargo screen with
                // one hand while the other is still on the stick.
                const float amount = refineryAmountOf(m);
                const float bw = scaleF(17);
                Gdiplus::RectF minus(M + leftW - scaleF(98), y + scaleF(2), bw, rowH - scaleF(4));
                Gdiplus::RectF plus(M + leftW - scaleF(22), y + scaleF(2), bw, rowH - scaleF(4));
                for (int k = 0; k < 2; k++) {
                    const Gdiplus::RectF& b = k ? plus : minus;
                    drawButton(g, b, k ? L"+" : L"−", buttonFont, ButtonKind::Secondary,
                               isHot(hoverRef_, b), b.Height / 2);
                    refHits_.push_back({b, k ? 5 : 4, m});
                }
                std::wstringstream amt;
                amt << std::fixed << std::setprecision(amount < 10.0f ? 2 : 1) << amount;
                Gdiplus::RectF box(M + leftW - scaleF(80), y + scaleF(3), scaleF(56), rowH);
                // the well the figure sits in when it is open to typing, as
                // tall as the steppers either side of it
                const Gdiplus::RectF well(box.X + scaleF(2), y + scaleF(2), box.Width - scaleF(4),
                                          rowH - scaleF(4));
                const bool typing = (refineryTyping_ == m);
                if (typing) {
                    // What has been typed so far, with a caret, and no unit -
                    // the field is plainly in another state than the rest
                    fillRoundRect(g, well, well.Height / 2, COL_BG);
                    strokeRoundRect(g, well, well.Height / 2, tint(COL_ACCENT, 200));
                    g.DrawString((refineryTypeBuf_ + L"_").c_str(), -1, &numFont, well,
                                 &centred, &accentBrush);
                } else {
                    // Hot as well as the steppers: the figure itself is the
                    // way in for an amount no ladder of steps reaches
                    if (isHot(hoverRef_, box)) {
                        fillRoundRect(g, well, well.Height / 2, COL_BG);
                        strokeRoundRect(g, well, well.Height / 2, tint(COL_TEXT, 40));
                    }
                    g.DrawString((amt.str() + L" SCU").c_str(), -1, &numFont, well, &centred,
                                 &accentBrush);
                }
                refHits_.push_back({box, 6, m});
            } else if (best == REFINERY_NONE) {
                g.DrawString(L"—", -1, &numFont, at, &rightAlign, &faintBrush);
            } else {
                g.DrawString((L"Best " + withSign(best)).c_str(), -1, &numFont, at, &rightAlign,
                             &faintBrush);
            }
            refHits_.push_back({row, 0, m});
            y += rowH;
        }

        // ---- right: the stations, best first ---------------------------------
        // On a card of their own - the answer to what is ticked on the left,
        // and as tall as the answer is. The gutter to it is the window's
        // margin, as in the Ore Finder.
        const float cardX = M + leftW + M;
        const float pad = scaleF(14);
        const float rx = cardX + pad;
        const float rw = (float)cw - M - pad - rx;

        // The whole hold put through one station with the chosen method:
        // what comes out, what it costs and how long it stands there.
        struct Row {
            int station;
            float yieldScu, cost, seconds;
            bool complete;        // every factor known, nothing assumed
            int level;            // its workload's surcharge step (RefineryShare); -1 never read
            long long observed;   // when that was read
        };
        std::vector<Row> rows;
        for (int s = 0; s < REFINERY_COUNT; s++) {
            if (refinerySystem_ != "ALL" &&
                _stricmp(REFINERIES[s].system, refinerySystem_.c_str()) != 0) continue;
            Row row{s, 0.0f, 0.0f, 0.0f, true, -1, 0};
            for (int m : refineryPicked_) {
                const float cscu = refineryAmountOf(m) * CSCU_PER_SCU;
                const RefiningResult r = refine(cscu, s, m, refineryMethod_);
                row.yieldScu += r.yield / CSCU_PER_SCU;
                row.cost += r.cost;
                // A work order runs its materials one after another
                row.seconds += r.seconds;
                if (!r.complete) row.complete = false;
            }
            const auto seen = refineryWorkloads_.find(REFINERIES[s].name);
            if (seen != refineryWorkloads_.end()) {
                row.level = RefineryShare::surchargeLevel(seen->second.capacity, seen->second.workload);
                row.observed = seen->second.observed;
            }
            rows.push_back(row);
        }
        if (refineryCheapest_) {
            // By price: the lowest surcharge first, by the workload as last
            // seen; then the fewest aUEC per SCU refined, or with nothing
            // ticked the newest reading. Never read comes last.
            const bool cargo = !refineryPicked_.empty();
            auto rank = [](const Row& r) {
                RefineryShare::PriceRank p;
                p.level = r.level;
                p.perScu = r.yieldScu > 0.0f ? (double)r.cost / r.yieldScu : 1e12;
                p.observed = r.observed;
                return p;
            };
            std::stable_sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
                return RefineryShare::cheaperFirst(rank(a), rank(b), cargo);
            });
        } else if (!refineryPicked_.empty()) {
            // By yield, the most refined first. With nothing in the hold
            // there is nothing to rank by, so the order the data comes in
            // stands - by system, then by name.
            std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
                if (std::abs(a.yieldScu - b.yieldScu) > 0.0005f) return a.yieldScu > b.yieldScu;
                return a.cost < b.cost;   // same yield, cheaper wins
            });
        }

        float ry = listTop + scaleF(22);
        const float srowH = scaleF(33);
        const int fit = (std::max)(0, (int)(((float)ch - scaleF(58) - ry) / srowH));
        // More stations than there is room for (all systems: 20 against 18)
        // and the wheel walks them; the line under the last row says so
        refineryScroll_ = std::clamp(refineryScroll_, 0, (std::max)(0, (int)rows.size() - fit));
        const int first = refineryScroll_;
        const int shown = (std::min)(fit, (int)rows.size() - first);
        const bool more = (int)rows.size() > fit;
        {
            const float cardTop = listTop - scaleF(12);
            const float cardBottom = ry + (float)shown * srowH + (more ? scaleF(16) : 0.0f) + scaleF(8);
            const Gdiplus::RectF card(cardX, cardTop, (float)cw - M - cardX, cardBottom - cardTop);
            fillRoundRect(g, card, scaleF(R_CARD), COL_CARD);
            cardLight(g, card, scaleF(R_CARD), scaleF(44));
            cardEdge(g, card, scaleF(R_CARD));
        }

        g.DrawString(refineryPicked_.empty() ? L"STATION YIELDS"
                                             : L"CARGO RESULT",
                     -1, &smallFont, Gdiplus::PointF(rx, listTop), &faintBrush);
        // At the card's right the order, by yield or by price, and before it
        // how many stations there are (the tabs say which system)
        float scopeRight = rx + rw;
        {
            Segment byYield, byPrice;
            byYield.text = L"Best yield";
            byYield.on = !refineryCheapest_;
            byPrice.text = L"Cheapest";
            byPrice.on = refineryCheapest_;
            const std::vector<Segment> order = {byYield, byPrice};
            const float sc = scaleF(1.0f), segPad = scaleF(10), segH = scaleF(20);
            const float segW = segmentedWidth(g, order, buttonFont, numFont, segPad, sc);
            // as tall as Clear across the window, and on its line
            const std::vector<Gdiplus::RectF> places = drawSegmented(
                g, rx + rw - segW, listTop - scaleF(4), segH, order, buttonFont, numFont, segPad, sc, hoverRef_);
            for (size_t k = 0; k < places.size(); k++) refHits_.push_back({places[k], 11, (int)k});
            scopeRight = rx + rw - segW - scaleF(10);
        }
        const std::wstring scope = std::to_wstring((int)rows.size()) + L" stations";
        Gdiplus::RectF scopeRect(rx, listTop + scaleF(1), (std::max)(0.0f, scopeRight - rx), scaleF(14));
        g.DrawString(scope.c_str(), -1, &subFont, scopeRect, &rightAlign, &faintBrush);

        for (int i = first; i < first + shown; i++) {
            const Row& row = rows[i];
            const Refinery& st = REFINERIES[row.station];
            Gdiplus::RectF band(rx - scaleF(8), ry, rw + scaleF(16), srowH);
            // The station the hold does best at is the answer the window is
            // for: a breath of amber under it, where its figure is amber too.
            // By price, the cheapest is the answer even with nothing ticked,
            // once its workload is known.
            const bool winner = (i == 0 && (!refineryPicked_.empty() || (refineryCheapest_ && row.level >= 0)));
            if (isHot(hoverRef_, band)) fillRoundRect(g, band, scaleF(R_CONTROL), COL_HOVER);
            else if (winner) fillRoundRect(g, band, scaleF(R_CONTROL), tint(COL_ACCENT, 16));

            g.DrawString(toW(st.name).c_str(), -1, &stationFont, Gdiplus::PointF(rx, ry + scaleF(1)), &textBrush);
            // ...and beside it its workload as last seen, by the player or by
            // other players: what the game's surcharge goes by
            const auto seen = refineryWorkloads_.find(st.name);
            if (seen != refineryWorkloads_.end() && (seen->second.capacity >= 0 || seen->second.workload >= 0)) {
                const RefineryWorkload& w = seen->second;
                const long long age = (std::max)(0LL, (long long)std::time(nullptr) - w.observed);
                const std::wstring when = age < 60      ? std::wstring(L"Just now")
                                          : age < 3600  ? std::to_wstring(age / 60) + L" min ago"
                                          : age < 86400 ? std::to_wstring(age / 3600) + L" h ago"
                                                        : std::to_wstring(age / 86400) + L" d ago";
                const std::wstring level = w.workload >= 0 ? toW(refineryWorkloadName(w.workload)) : L"";
                std::wstring words;
                if (w.capacity >= 0) words = std::to_wstring(w.capacity) + L" %";
                if (!level.empty()) words += (words.empty() ? L"" : L"  \u00B7  ") + level;
                const std::wstring ago = L"  \u00B7  " + when;
                // The workload in the colour of its step, however old the
                // reading - light green, moderate yellow, heavy orange,
                // extreme red; a capacity alone by the step it stands for,
                // as the order by price takes it. The age beside it grey,
                // fainter after two hours.
                const Gdiplus::Color tone = row.level == 0   ? COL_GREEN
                                            : row.level == 1 ? COL_YELLOW
                                            : row.level == 2 ? COL_ORANGE
                                            : row.level == 3 ? COL_RED
                                                             : COL_TEXT_DIM;
                Gdiplus::SolidBrush toneBrush(tone), agoBrush(age > 2 * 3600 ? COL_TEXT_FAINT : COL_TEXT_DIM);
                Gdiplus::RectF nameW;
                g.MeasureString(toW(st.name).c_str(), -1, &stationFont, Gdiplus::PointF(0, 0), &nameW);
                const float from = rx + nameW.Width + scaleF(8);
                const float to = rx + rw - (refineryPicked_.empty() ? scaleF(2) : scaleF(76));
                if (to - from > scaleF(40)) {
                    // Beside a long name the level and its age come first:
                    // the surcharge goes by the level, not by the figure
                    if (lineWidth(g, words + ago, subFont) > to - from && !level.empty()) words = level;
                    const Gdiplus::RectF box(from, ry + scaleF(1), to - from, scaleF(16));
                    g.DrawString(words.c_str(), -1, &subFont, box, &leftMid, &toneBrush);
                    // ...and the age where its letters end: GDI+ measures a
                    // line 3 % wider than it draws it, plus a sixth of an em
                    // on each side
                    Gdiplus::RectF drawn;
                    g.MeasureString(words.c_str(), -1, &subFont, Gdiplus::PointF(0, 0), &drawn);
                    const float em = subFont.GetSize();
                    const float after = from + (std::max)(0.0f, (drawn.Width - em / 3.0f) / 1.03f);
                    if (to - after > scaleF(12)) {
                        g.DrawString(ago.c_str(), -1, &subFont, Gdiplus::RectF(after, box.Y, to - after, box.Height),
                                     &leftMid, &agoBrush);
                    }
                }
            }

            // The line underneath: what the ticked materials come to here,
            // or - with nothing ticked - what this station is known for
            std::wstring sub;
            if (refineryPicked_.empty()) {
                std::vector<std::pair<int, int>> best;   // value, material
                for (int m = 0; m < REFINERY_MATERIAL_COUNT; m++) {
                    const int v = refineryYield(row.station, m);
                    if (v != REFINERY_NONE && v > 0) best.push_back({v, m});
                }
                std::sort(best.begin(), best.end(), [](const std::pair<int, int>& a,
                                                       const std::pair<int, int>& b) {
                    return a.first > b.first;
                });
                for (size_t k = 0; k < best.size() && k < 3; k++) {
                    if (k) sub += L"  ·  ";
                    sub += toW(shortName(REFINERY_MATERIALS[best[k].second])) + L" " +
                           withSign(best[k].first);
                }
                if (best.empty()) sub = L"No station above base yield";
            } else {
                // The bill and the wait. The yield itself is the big figure
                // on the right, because that is what the choice is about.
                // The bill is the work order's before the surcharge a busy
                // refinery adds.
                sub = money(row.cost) + L" aUEC" + (row.level >= 1 ? L" + surcharge" : L"") + L"   ·   " +
                      duration(row.seconds);
                if (!row.complete) {
                    // Eight of the twenty refineries have a published yield
                    // and nothing else. Saying so beats printing a cost that
                    // was assumed to be average.
                    sub += L"   ·   Yield only";
                }
            }
            g.DrawString(sub.c_str(), -1, &subFont, Gdiplus::PointF(rx, ry + scaleF(17)), &dimBrush);
            if (refinerySystem_ == "ALL") {
                Gdiplus::RectF sys(rx, ry + scaleF(17), rw - scaleF(2), scaleF(16));
                g.DrawString(toW(st.system).c_str(), -1, &subFont, sys, &rightAlign, &faintBrush);
            }

            if (!refineryPicked_.empty()) {
                std::wstringstream out;
                out << std::fixed << std::setprecision(row.yieldScu < 10.0f ? 2 : 1)
                    << row.yieldScu << L" SCU";
                Gdiplus::RectF at(rx, ry + scaleF(1), rw, srowH);
                Gdiplus::SolidBrush best(i == 0 ? COL_ACCENT : COL_TEXT);
                g.DrawString(out.str().c_str(), -1, &totalFont, at, &rightAlign, &best);
            }
            ry += srowH;
        }
        if (more) {
            // The way the Blueprints list says it
            std::wstring moreText = L"Showing " + std::to_wstring(first + 1) + L"\u2013" +
                                    std::to_wstring(first + shown) + L"  \u00B7  Scroll with mouse wheel";
            Gdiplus::RectF r(rx, ry, rw, scaleF(16));
            g.DrawString(moreText.c_str(), -1, &subFont, r, &rightAlign, &faintBrush);
        }

        // Footer. No rule over it: the hold's last row comes down to within
        // a few pixels of where one would run, and the card and the list end
        // the page well enough on their own.
        const float fy = (float)ch - scaleF(24);
        // Nine work orders at Levski, one per method, reproduce every yield
        // to the unit - the station modifier included, which is what proves
        // it applies at all. The bill and the clock are measured for one ore.
        g.DrawString(L"R / Esc: Close  ·  Yields verified against a real work order "
                     L" ·  Cost and time measured for aluminium, other ores scaled",
                     -1, &subFont, Gdiplus::PointF(M, fy), &faintBrush);
        Gdiplus::RectF fr(M, fy, (float)cw - 2 * M, scaleF(16));
        g.DrawString(L"Game data 4.10", -1, &subFont, fr, &rightAlign, &faintBrush);

        // The work orders' view takes everything under the tabs: the
        // calculator is drawn and then covered, its places to click with it
        if (refineryOrdersView_) {
            const float top = tabY + tabH + scaleF(1);
            g.FillRectangle(&bgBrush, 0.0f, top, (float)cw, (float)ch - top);
            refHits_.erase(std::remove_if(refHits_.begin(), refHits_.end(),
                                          [](const RefHit& h) { return h.kind != 1 && h.kind != 8 && h.kind != 10; }),
                           refHits_.end());
            paintRefineryOrders(g, cw, ch, top);
        }

        // ---- the method list, down over everything else ------------------
        // Name, the game's rating and the three factors per entry, the
        // chosen one marked; a soft shadow under the panel and light along
        // its top edge, the way the sheets have it, so it reads as lying on
        // top. Its hits go in last, and the click handler looks at them
        // first for as long as the list is down.
        hoverRef_ = hover;
        if (refineryMethodOpen_) {
            const float rowH = scaleF(26), pad = scaleF(6);
            const Gdiplus::RectF list(fieldX, methodY + fieldH + scaleF(6), (float)cw - M - fieldX,
                                      REFINING_METHOD_COUNT * rowH + 2 * pad);
            onPage.reset();                 // the page is done: `g` is not used past here
            drawOneToOne(window, *page, cw, ch);
            Gdiplus::Graphics& lg = window;
            glassPane(lg, list, scaleF(R_CARD), scaleF(12), frostBrush(frostOf(frostRef_, *page, cw, ch)));
            for (int i = 0; i < REFINING_METHOD_COUNT; i++) {
                const RefiningMethod& m = REFINING_METHODS[i];
                const Gdiplus::RectF row(list.X + pad, list.Y + pad + i * rowH, list.Width - 2 * pad, rowH);
                const bool on = (refineryMethod_ == i);
                if (isHot(hoverRef_, row)) fillRoundRect(lg, row, scaleF(R_CONTROL), COL_HOVER);
                if (on) selectionFrame(lg, row, scaleF(R_CONTROL));
                Gdiplus::RectF nameRect(row.X + scaleF(14), row.Y, scaleF(158), rowH);
                lg.DrawString(toW(m.name).c_str(), -1, &rowFont, nameRect, &leftMid,
                              on ? &accentBrush : &dimBrush);
                // the rating as far as the factors leave room for it, at least
                // as far as it always went
                const std::wstring facText = factors(m);
                const float rateX = row.X + scaleF(172);
                const float rateW = (std::max)(scaleF(252), row.GetRight() - scaleF(10) - lineWidth(lg, facText, numFont) -
                                                                scaleF(10) - rateX);
                Gdiplus::RectF rateRect(rateX, row.Y, rateW, rowH);
                lg.DrawString(toW(m.rating).c_str(), -1, &subFont, rateRect, &leftMid, &faintBrush);
                Gdiplus::RectF facRect(row.X, row.Y, row.Width - scaleF(10), rowH);
                lg.DrawString(facText.c_str(), -1, &numFont, facRect, &rightMid,
                              on ? &dimBrush : &faintBrush);
                refHits_.push_back({row, 7, i});
            }
        }
    }
    BitBlt(hdc, 0, 0, cw, ch, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

void MinerGUI::releaseKeepHotkey() {
    if (hwnd_ && keepHotkey_) UnregisterHotKey(hwnd_, HOTKEY_KEEP_RECORDING);
    keepHotkey_ = false;
    keepHotkeyWanted_ = false;   // ...and do not take it back on the next round
}

// Takes the system-wide keys, and keeps taking them until it works. Cheap
// enough to sit in the pump: two API calls every five seconds, and only
// while something is actually missing.
void MinerGUI::ensureHotkeys() {
    if (!hwnd_) return;
    const bool wantKeep = keepHotkeyWanted_;
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    const bool wantSession = static_cast<bool>(sessionRecordingCallback_);
    if (snapshotHotkey_ && keepHotkey_ == wantKeep && sessionHotkey_ == wantSession) return;
#else
    if (snapshotHotkey_ && keepHotkey_ == wantKeep) return;
#endif

    const auto now = std::chrono::steady_clock::now();
    if (lastHotkeyTry_.time_since_epoch().count() != 0 &&
        now - lastHotkeyTry_ < std::chrono::seconds(5)) return;
    lastHotkeyTry_ = now;

    if (!snapshotHotkey_) {
        snapshotHotkey_ = RegisterHotKey(hwnd_, HOTKEY_SNAPSHOT,
                                         MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'S') != 0;
        // Said once on each change, not every five seconds
        static bool complained = false;
        if (snapshotHotkey_ && complained) {
            std::cout << "[GUI] Ctrl+Alt+S is available again" << std::endl;
            complained = false;
        } else if (!snapshotHotkey_ && !complained) {
            std::cerr << "[GUI] Ctrl+Alt+S is taken by another program - "
                         "still asking" << std::endl;
            complained = true;
        }
    }
    if (wantKeep && !keepHotkey_) {
        keepHotkey_ = RegisterHotKey(hwnd_, HOTKEY_KEEP_RECORDING,
                                     MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'K') != 0;
    }
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
    if (wantSession && !sessionHotkey_) {
        sessionHotkey_ = RegisterHotKey(hwnd_, HOTKEY_SESSION_RECORDING,
                                        MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'R') != 0;
        static bool complained = false;
        if (sessionHotkey_ && complained) {
            std::cout << "[GUI] Ctrl+Alt+R is available again" << std::endl;
            complained = false;
        } else if (!sessionHotkey_ && !complained) {
            std::cerr << "[GUI] Ctrl+Alt+R is taken by another program - still asking" << std::endl;
            complained = true;
        }
    }
#endif
}

#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
void MinerGUI::setRecordingLabel(const std::wstring& label) {
    if (label == recLabel_) return;
    recLabel_ = label;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}
#endif

void MinerGUI::setRegionAuto(bool automatic) {
    regionAuto_ = automatic;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::setRegionValues(int x, int y, int w, int h) {
    // Nothing to type into - the numbers are drawn on the card
    regionX_ = x;
    regionY_ = y;
    regionW_ = w;
    regionH_ = h;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

// ---------------------------------------------------------------------------
// The update news: a window of its own, once, after the update. The rock
// view changes what the window is FOR, and a card that scrolls would bury
// it. The words on the left; on the right the rock view itself, drawn live
// with an example rather than a picture of it, so it shows what this build
// draws.
// ---------------------------------------------------------------------------
bool MinerGUI::createNews() {
    if (news_) return true;
    RECT desired = {0, 0, scale(NEWS_WIDTH), scale(NEWS_HEIGHT)};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRectExForDpi(&desired, style, FALSE, 0, dpi_);
    news_ = CreateWindowExW(0, L"BedrockNews", L"Bedrock 2.5", style, CW_USEDEFAULT, CW_USEDEFAULT,
                            desired.right - desired.left, desired.bottom - desired.top, hwnd_, nullptr,
                            hInstance_, nullptr);
    if (!news_) {
        std::cerr << "[GUI] news window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(news_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    return true;
}

void MinerGUI::showNews() { openNews(false); }

void MinerGUI::showThanks() { openNews(true); }

void MinerGUI::openNews(bool thanks, bool tour) {
    if (!news_ && !createNews()) return;
    newsVisible_ = true;
    newsThanks_ = thanks;
    newsTour_ = tour;
    newsPage_ = 0;   // the newest first
    tourPage_ = 0;
    SetWindowTextW(news_, tour ? L"Bedrock 3.0" : thanks ? L"Bedrock " BEDROCK_VERSION_W : L"Bedrock 2.5");
    if (headless_) {
        SetWindowPos(news_, HWND_BOTTOM, -32000, -30000, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    } else {
        // in the middle of the screen the main window is on
        MONITORINFO mi = {sizeof(mi)};
        RECT wr{};
        GetWindowRect(news_, &wr);
        if (GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi)) {
            const int w = wr.right - wr.left, h = wr.bottom - wr.top;
            SetWindowPos(news_, nullptr, mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2,
                         mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - h) / 2, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER);
        }
    }
    ShowWindow(news_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
    if (!headless_) SetForegroundWindow(news_);
    InvalidateRect(news_, nullptr, TRUE);
}

void MinerGUI::showNewsForShot() { showNews(); }

void MinerGUI::showThanksForShot() { showThanks(); }

void MinerGUI::newsPageForShot(int page) {
    newsPage_ = page;
    if (news_) InvalidateRect(news_, nullptr, TRUE);
}

// The 2.5 page's picture - a screenshot of a contract in the mobiGlas,
// carried in the exe as NEWS_2_5 - decoded once
Gdiplus::Bitmap* MinerGUI::newsPicture() { return carriedPicture("NEWS_2_5", newsShot_); }

// A picture the exe carries, decoded once. OpenCV decodes the JPEG or PNG
// and its rows are copied into a bitmap: the same on Windows and under the
// Linux build's GDI+ shim, which has no COM stream to hand GDI+ a picture in
// memory (<objbase.h> is not available there). A PNG's clear parts stay
// clear (the phone's corners), premultiplied as the bitmap wants them.
Gdiplus::Bitmap* MinerGUI::carriedPicture(const char* name, std::unique_ptr<Gdiplus::Bitmap>& kept) {
    if (kept) return kept.get();
    const unsigned char* data = nullptr;
    size_t size = 0;
    if (!embeddedResource(name, &data, &size) || !data || size == 0) return nullptr;
    const cv::Mat read = cv::imdecode(cv::Mat(1, (int)size, CV_8UC1, const_cast<unsigned char*>(data)),
                                      cv::IMREAD_UNCHANGED);
    if (read.empty() || read.depth() != CV_8U) return nullptr;
    cv::Mat bgra;
    if (read.channels() == 4) {
        bgra = read.clone();
        for (int y = 0; y < bgra.rows; y++) {
            cv::Vec4b* row = bgra.ptr<cv::Vec4b>(y);
            for (int x = 0; x < bgra.cols; x++) {
                for (int c = 0; c < 3; c++) row[x][c] = (uchar)((row[x][c] * row[x][3] + 127) / 255);
            }
        }
    } else if (read.channels() == 3) {
        cv::cvtColor(read, bgra, cv::COLOR_BGR2BGRA);   // opaque, so plain and premultiplied are one
    } else if (read.channels() == 1) {
        cv::cvtColor(read, bgra, cv::COLOR_GRAY2BGRA);
    } else {
        return nullptr;
    }
    auto picture = std::make_unique<Gdiplus::Bitmap>(bgra.cols, bgra.rows, PixelFormat32bppPARGB);
    Gdiplus::Rect all(0, 0, bgra.cols, bgra.rows);
    Gdiplus::BitmapData bits;
    if (picture->LockBits(&all, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB, &bits) != Gdiplus::Ok) {
        return nullptr;
    }
    for (int y = 0; y < bgra.rows; y++) {
        std::memcpy(static_cast<BYTE*>(bits.Scan0) + (ptrdiff_t)y * bits.Stride, bgra.ptr(y),
                    (size_t)bgra.cols * 4);
    }
    picture->UnlockBits(&bits);
    kept = std::move(picture);
    return kept.get();
}

// UEX's "Powered by UEX" lettering, carried in the exe as UEX_POWERED -
// white on clear, the badge's black plate taken out - and made the height it
// is drawn at with OpenCV's area filter: drawn eight times too big, GDI+ and
// the Linux build's painter would both blur or alias it. Its alpha is kept,
// premultiplied as the bitmap wants it, and faded on the way in: it credits
// the prices, it is not the window's title.
Gdiplus::Bitmap* MinerGUI::uexBadge(int height) {
    if (uexBadge_ && uexBadgeHeight_ == height) return uexBadge_.get();
    constexpr float FADE = 0.6f;
    const unsigned char* data = nullptr;
    size_t size = 0;
    if (height < 4 || !embeddedResource("UEX_POWERED", &data, &size) || !data || size == 0) return nullptr;
    cv::Mat badge = cv::imdecode(cv::Mat(1, (int)size, CV_8UC1, const_cast<unsigned char*>(data)),
                                 cv::IMREAD_UNCHANGED);
    if (badge.empty() || badge.type() != CV_8UC4) return nullptr;
    // premultiplied before the filter, so nothing of the clear ground's
    // colour is dragged into the letters' edges
    for (int y = 0; y < badge.rows; y++) {
        cv::Vec4b* row = badge.ptr<cv::Vec4b>(y);
        for (int x = 0; x < badge.cols; x++) {
            for (int c = 0; c < 3; c++) row[x][c] = (uchar)((row[x][c] * row[x][3] + 127) / 255);
        }
    }
    const int width = (int)std::lround((double)height * badge.cols / badge.rows);
    cv::Mat sized;
    cv::resize(badge, sized, cv::Size(width, height), 0, 0, cv::INTER_AREA);
    auto picture = std::make_unique<Gdiplus::Bitmap>(width, height, PixelFormat32bppPARGB);
    Gdiplus::Rect all(0, 0, width, height);
    Gdiplus::BitmapData bits;
    if (picture->LockBits(&all, Gdiplus::ImageLockModeWrite, PixelFormat32bppPARGB, &bits) != Gdiplus::Ok) {
        return nullptr;
    }
    for (int y = 0; y < height; y++) {
        const uchar* from = sized.ptr<uchar>(y);
        BYTE* to = static_cast<BYTE*>(bits.Scan0) + (ptrdiff_t)y * bits.Stride;
        // premultiplied: the fade is every channel alike
        for (int i = 0; i < width * 4; i++) to[i] = (BYTE)std::lround(from[i] * FADE);
    }
    picture->UnlockBits(&bits);
    uexBadge_ = std::move(picture);
    uexBadgeHeight_ = height;
    return uexBadge_.get();
}

void MinerGUI::hideNewsForShot() {
    if (!news_) return;
    newsVisible_ = false;
    newsThanks_ = false;   // put away for the picture, without the card after it
    ShowWindow(news_, SW_HIDE);
}

// The news window put away, however it was closed - and after 2.6.7's
// thank-you the "what's new" card: the thank-you is not the release notes,
// and what changed is still to be said
void MinerGUI::closeNews() {
    newsVisible_ = false;
    if (news_) ShowWindow(news_, SW_HIDE);
    if (newsThanks_) {
        newsThanks_ = false;
        showWhatsNew();
    }
}

void MinerGUI::paintNewsTo(HDC hdc) {
    if (news_) paintNews(hdc);
}

// The rock view with an example in it: a MOLE fitted the way one gets
// fitted, twelve metres from a tin rock whose figures are real - they are
// the ones off the scan panel in tests/scanpanel. 3.0's example is the ship
// that picture was taken from, a Prospector with its Helix I and the two
// modules it had on, and the rock ROCK_DEMO_DISTANCE off: past the 15 m the
// Helix I reaches with all its power, short of the 45 m where it reaches
// nothing. The window's own state is put aside while it draws and put back
// after; nothing is saved.
void MinerGUI::drawRockDemo(Gdiplus::Graphics& g, float x, float y, int width, int example, float bottom) {
    struct Kept {
        RockStats rock;
        MiningLoadout loadout;
        std::vector<MiningLoadout> heads;
        std::vector<char> firing;
        const MiningGadget* gadget;
        const MiningShip* ship;
        int headShown;
    } kept{rock_, loadout_, heads_, firing_, fittedGadget_, ship_, headShown_};

    MiningLoadout fit;
    fit.laser = laserById("thcn_helix_s1");
    fit.modules = {moduleById("passive_focus_mk3"), moduleById("passive_rieger_mk3")};
    if (example == 1) {
        ship_ = shipById("prospector");
        heads_ = {fit};
    } else {
        MiningLoadout wide;
        wide.laser = laserById("shin_hofstede_s2");
        MiningLoadout hard;
        hard.laser = laserById("thcn_helix_s2");
        hard.modules = {moduleById("active_surge")};
        ship_ = shipById("mole");
        heads_ = {fit, wide, hard};
    }
    firing_.assign(heads_.size(), 1);
    headShown_ = 0;
    loadout_ = fit;
    fittedGadget_ = nullptr;
    RockStats rock;
    rock.ore = "TIN (ORE)";
    rock.mass = 22593;
    rock.resistance = 0;
    rock.instability = 3.52f;
    rock.scu = 30.21f;
    rock.distance = example == 1 ? ROCK_DEMO_DISTANCE : 12.0f;
    rock_ = rock;
    // ...and without the parts of whatever rock the window has in view
    const RockContents keptContents = rockContents_;
    rockContents_ = RockContents();

    const Gdiplus::GraphicsState state = g.Save();
    // down to `bottom` where one is given (the tour's pane ends above its
    // buttons), else as far as the view runs
    g.SetClip(Gdiplus::RectF(x, y, (float)width, bottom > y ? bottom - y : 4000.0f));
    // the view draws itself where it sits in the main window; moved so the
    // card's top lands at y
    const float top = (float)scale(LY_SIGCARD) + belowContext();
    g.TranslateTransform(x, y - top);
    drawRockCard(g, width);
    const int below = drawRockOutput(g, width, scale(LY_RESULTS) + belowContext());
    drawRockAdvice(g, width, below);
    g.Restore(state);

    rock_ = kept.rock;
    rockContents_ = keptContents;
    loadout_ = kept.loadout;
    heads_ = kept.heads;
    firing_ = kept.firing;
    fittedGadget_ = kept.gadget;
    ship_ = kept.ship;
    headShown_ = kept.headShown;
    // the rows drawn here are not switches; the main window's own hit rects
    // come back with its next paint
    rockHeadHits_.clear();
    rockGadgetHits_.clear();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::paintNews(HDC hdc) {
    if (newsTour_) {
        paintTour(hdc);
        return;
    }
    RECT rc;
    GetClientRect(news_, &rc);
    const int cw = rc.right, ch = rc.bottom;
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        // Smoothed like the main window: the rock view drawn on the right
        // is the main window's own, rounded corners and all
        prepareGraphics(g);
        Gdiplus::SolidBrush bg(COL_BG);
        g.FillRectangle(&bg, 0, 0, cw, ch);

        Gdiplus::Font titleFont(&markFamily(), scaleF(30), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font subFont(&textFamily(), scaleF(13), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font leadFont(&textFamily(), scaleF(13), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font bodyFont(&textFamily(), scaleF(12), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font smallFont(&textFamily(), scaleF(10), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font buttonFont(&markFamily(), scaleF(12), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush textBrush(COL_TEXT);
        Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
        Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
        Gdiplus::SolidBrush accentBrush(COL_ACCENT);
        Gdiplus::StringFormat leftMid;
        leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

        // the words, on the left
        const float M = scaleF(30);
        const float textW = scaleF(newsThanks_ ? 490 : newsPage_ == 0 ? 400 : 420);
        float y = scaleF(24);
        const auto para = [&](const std::wstring& text, const Gdiplus::Font& font, Gdiplus::Brush& brush,
                              float after) {
            const Gdiplus::RectF box(M, y, textW, 3000.0f);
            Gdiplus::RectF measured;
            g.MeasureString(text.c_str(), -1, &font, box, &measured);
            g.DrawString(text.c_str(), -1, &font, box, nullptr, &brush);
            y += measured.Height + scaleF(after);
        };

        // The way out and the way between the pages, in the same place on
        // both - worked out first, because what stands on the right runs
        // down to them. A tab for each release, the newest first, the one on
        // show selected; the arrow keys turn the page as well.
        const float bw = scaleF(110), bh = scaleF(34);
        newsButton_ = Gdiplus::RectF(M, (float)ch - scaleF(30) - bh, bw, bh);
        if (newsThanks_) {
            // 2.6.7's thank-you is one page, and the way on is to what's new
            newsButton_.Width = scaleF(150);
            drawButton(g, newsButton_, L"See what\u2019s new", buttonFont, ButtonKind::Primary, false,
                       scaleF(R_CONTROL));
            newsTabs_[0] = newsTabs_[1] = Gdiplus::RectF();
        } else {
            // (No hover is followed in this window, so the buttons never light.)
            drawButton(g, newsButton_, L"OK", buttonFont, ButtonKind::Primary, false, scaleF(R_CONTROL));
            const wchar_t* tabNames[2] = {L"2.5", L"2.0"};
            float tx = newsButton_.GetRight() + scaleF(12);
            for (int i = 0; i < 2; i++) {
                newsTabs_[i] = Gdiplus::RectF(tx, newsButton_.Y, scaleF(56), bh);
                drawButton(g, newsTabs_[i], tabNames[i], buttonFont,
                           newsPage_ == i ? ButtonKind::Selected : ButtonKind::Secondary, false, scaleF(R_CONTROL));
                tx = newsTabs_[i].GetRight() + scaleF(6);
            }
            g.DrawString(L"Esc to close", -1, &smallFont,
                         Gdiplus::RectF(tx + scaleF(8), newsButton_.Y, M + textW - tx - scaleF(8), bh), &leftMid,
                         &faintBrush);
        }

        if (newsThanks_) {
            // 2.6.7: thank you, to everyone using Bedrock - a letter rather
            // than a list. On the right what it is about: the installs that
            // checked for an update in a week, mid-September (49 and 47) and
            // in the week before this release (104), by the site's own count.
            // A letter, to be read at leisure: a size up from the other pages
            Gdiplus::Font letterTitle(&markFamily(), scaleF(36), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::Font letterLead(&textFamily(), scaleF(16), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::Font letterFont(&textFamily(), scaleF(14), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            g.DrawString(L"Thank you!", -1, &letterTitle, Gdiplus::PointF(M - scaleF(2), y), &textBrush);
            y += scaleF(54);
            para(L"Bedrock " BEDROCK_VERSION_W L"  \u00B7  A message before the release notes", subFont, faintBrush,
                 22);
            para(L"More and more of you are using Bedrock.", letterLead, textBrush, 12);
            para(L"In mid-September, about 50 of you used it in a week. Last week it was more than 100. That "
                 L"means a lot to me \u2013 thank you for giving Bedrock a place next to your game.",
                 letterFont, dimBrush, 18);
            para(L"Thank you for every bug report, screenshot and idea you\u2019ve sent. A lot of what gets "
                 L"better in an update starts with one of them. This time it was andydsm\u2019s screenshots "
                 L"from the MOLE\u2019s turrets: small rocks there now show their SCU too.",
                 letterFont, dimBrush, 18);
            para(L"And to everyone who shares refinery workloads: thank you as well. Every reading you share "
                 L"helps another player find a refinery that isn\u2019t busy.",
                 letterFont, dimBrush, 18);
            para(L"Bedrock is free, and it stays free. If something reads wrong, please keep telling me "
                 L"\u2013 Ctrl+Alt+S in the game saves a snapshot of what Bedrock saw, and that\u2019s what "
                 L"makes it fixable.",
                 letterFont, dimBrush, 18);
            para(L"Good luck with the rocks, and see you out there!", letterFont, dimBrush, 14);
            para(L"\u2013 Ravaxx", letterLead, textBrush, 0);

            // Then and now, on a pane of glass like the other pages' pictures:
            // the figures standing on one line, the words under each, and
            // what the figures say along the bottom, level with the button
            const float top = scaleF(32);
            const float roomLeft = M + textW + scaleF(36);
            const Gdiplus::RectF pane(roomLeft, top, (float)cw - scaleF(30) - roomLeft,
                                      newsButton_.GetBottom() - top);
            refplanGlassPane(g, pane, scaleF(R_CARD), scaleF(14), COL_BG);
            Gdiplus::Font thenFont(&markFamily(), scaleF(56), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::Font nowFont(&markFamily(), scaleF(104), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::Font arrowFont(&textFamily(), scaleF(34), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::Font oneFont(&markFamily(), scaleF(20), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            // drawn at y, a line of a face stands on y + its ascent
            const auto ascent = [](const Gdiplus::Font& font, const Gdiplus::FontFamily& family) {
                return font.GetSize() * (float)family.GetCellAscent(Gdiplus::FontStyleRegular) /
                       (float)family.GetEmHeight(Gdiplus::FontStyleRegular);
            };
            Gdiplus::RectF thenW, arrowW, nowW;
            g.MeasureString(L"50", -1, &thenFont, Gdiplus::PointF(0, 0), &thenW);
            g.MeasureString(L"\u2192", -1, &arrowFont, Gdiplus::PointF(0, 0), &arrowW);
            g.MeasureString(L"100+", -1, &nowFont, Gdiplus::PointF(0, 0), &nowW);
            const float apart = scaleF(14);
            const float thenX = pane.X + (pane.Width - (thenW.Width + arrowW.Width + nowW.Width + 2 * apart)) / 2.0f;
            const float arrowX = thenX + thenW.Width + apart;
            const float nowX = arrowX + arrowW.Width + apart;
            // the figures, their words and the line under them, in the middle
            // of the pane above its caption - numerals are about seven tenths
            // of their face's size tall
            const float numeralH = scaleF(104) * 0.72f;
            const float groupH = numeralH + scaleF(16 + 20 + 44 + 28);
            const float baseline = pane.Y + (newsButton_.Y - pane.Y - groupH) / 2.0f + numeralH;
            g.DrawString(L"50", -1, &thenFont, Gdiplus::PointF(thenX, baseline - ascent(thenFont, markFamily())),
                         &dimBrush);
            const float thenMiddle = baseline - scaleF(56) * 0.36f;
            g.DrawString(L"\u2192", -1, &arrowFont, Gdiplus::PointF(arrowX, thenMiddle - arrowW.Height / 2.0f),
                         &faintBrush);
            g.DrawString(L"100+", -1, &nowFont, Gdiplus::PointF(nowX, baseline - ascent(nowFont, markFamily())),
                         &accentBrush);
            Gdiplus::StringFormat centredTop;
            centredTop.SetAlignment(Gdiplus::StringAlignmentCenter);
            const float wordsY = baseline + scaleF(16);
            const auto under = [&](const wchar_t* words, float centre, Gdiplus::Brush& brush) {
                g.DrawString(words, -1, &subFont, Gdiplus::RectF(centre - scaleF(110), wordsY, scaleF(220), scaleF(20)),
                             &centredTop, &brush);
            };
            under(L"One week, mid-September", thenX + thenW.Width / 2.0f, faintBrush);
            under(L"Last week", nowX + nowW.Width / 2.0f, dimBrush);
            g.DrawString(L"Thank you for being one of them.", -1, &oneFont,
                         Gdiplus::RectF(pane.X, wordsY + scaleF(20 + 44), pane.Width, scaleF(28)), &centredTop,
                         &textBrush);
            g.DrawString(L"Installations checking for updates per week", -1, &smallFont,
                         Gdiplus::RectF(pane.X + scaleF(16), newsButton_.Y, pane.Width - scaleF(32), bh), &leftMid,
                         &faintBrush);
        } else if (newsPage_ == 0) {
            // 2.5: Bedrock in the game's own contract texts. With a language pack
            // of one's own, moving its global.ini away is all it takes.
            {
                const Gdiplus::PointF at(M - scaleF(2), y);
                g.DrawString(L"Bedrock", -1, &titleFont, at, &textBrush);
                Gdiplus::RectF name;
                g.MeasureString(L"Bedrock", -1, &titleFont, at, &name);
                g.DrawString(L"2.5", -1, &titleFont, Gdiplus::PointF(at.X + name.Width, y), &accentBrush);
            }
            y += scaleF(44);
            para(L"Your blueprints in the game\u2019s contracts.", leadFont, textBrush, 16);
            para(L"Tick \u201CShow them in the game\u2019s contracts\u201D at the top of the Blueprints "
                 L"window. From the next game start, contracts that pay out blueprints "
                 L"show [BP] in their title, and the description lists every blueprint "
                 L"they can award. Blueprints you do not own yet are shown in blue.",
                 bodyFont, dimBrush, 16);
            para(L"How it works: Star Citizen reads its texts from a language file at startup. Bedrock "
                 L"writes that file - the game\u2019s own English text from your game files, with "
                 L"only these lists added - and updates it whenever you receive a new blueprint.",
                 bodyFont, dimBrush, 16);
            para(L"Limitation: the game reads only one language file. If you use a translation or another "
                 L"language pack, Bedrock leaves it untouched and the lists are not shown.",
                 bodyFont, dimBrush, 16);
            para(L"To use Bedrock\u2019s file instead, move the pack\u2019s global.ini out of StarCitizen\\LIVE\\data\\Localization\\english "
                 L"and keep it to restore later. "
                 L"Then tick the box. Unticking it removes Bedrock\u2019s file again.",
                 bodyFont, dimBrush, 16);
            para(L"Bedrock also has a new look: every window has been redesigned with cards and frosted glass.",
                 bodyFont, dimBrush, 16);

            // What it looks like where it is read: a picture of a contract in the
            // mobiGlas, on a pane of glass the way 2.0's rock view stands, and as
            // large as the room beside the words allows. It says what it shows
            // along the bottom, level with the buttons.
            if (Gdiplus::Bitmap* shot = newsPicture()) {
                const float pad = scaleF(14);
                const float top = scaleF(32);
                const float roomLeft = M + textW + scaleF(36);
                const float maxW = (float)cw - scaleF(30) - roomLeft - 2 * pad;
                const float maxH = newsButton_.Y - scaleF(10) - (top + pad);
                const float k = (std::min)(maxW / (float)shot->GetWidth(), maxH / (float)shot->GetHeight());
                const float w = (float)shot->GetWidth() * k, h = (float)shot->GetHeight() * k;
                const float x = (float)cw - scaleF(30) - pad - w;
                const Gdiplus::RectF pane(x - pad, top, w + 2 * pad, newsButton_.GetBottom() - top);
                refplanGlassPane(g, pane, scaleF(R_CARD), scaleF(14), COL_BG);
                g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
                g.DrawImage(shot, Gdiplus::RectF(x, top + pad, w, h));
                g.DrawString(L"In game: blueprints in blue are not owned yet.", -1, &smallFont,
                             Gdiplus::RectF(x, newsButton_.Y, w, bh), &leftMid, &faintBrush);
            }
        } else {
            // 2.0. The name in the ink of every title, the number that is the news
            // in amber. The measured width carries the padding of both ends, which
            // leaves about a space between the two.
            {
                const Gdiplus::PointF at(M - scaleF(2), y);
                g.DrawString(L"Bedrock", -1, &titleFont, at, &textBrush);
                Gdiplus::RectF name;
                g.MeasureString(L"Bedrock", -1, &titleFont, at, &name);
                g.DrawString(L"2.0", -1, &titleFont, Gdiplus::PointF(at.X + name.Width, y), &accentBrush);
            }
            y += scaleF(44);
            para(L"A major update, so a larger window for the release notes.", subFont, dimBrush, 18);

            para(L"Scanning is faster and more stable. The search for signature markers does "
                 L"the same work in a fifth of the time, so a scan takes about half as long "
                 L"as before. Readings are now verified: a signature must be read identically "
                 L"several times before it counts, and a rock's figures are read by two independent "
                 L"readers and only shown once they are stable over several scans.",
                 bodyFont, dimBrush, 16);

            para(L"The main addition: scan a rock, and Bedrock tells you whether it can be broken.", leadFont,
                 textBrush, 6);
            para(L"Solo or with a crew, with which laser head, at what laser power, whether a gadget "
                 L"is required or recommended, and what would break it if nothing on board can. The "
                 L"window switches to the rock automatically while the scan panel is open, and back "
                 L"to the signatures when it closes. The compact overlay shows the same result.",
                 bodyFont, dimBrush, 16);

            para(L"Set up your ship under EDIT SHIP first: its laser heads, their modules and the crafted "
                 L"bonus shown on the item. The result is only as accurate as the loadout data.",
                 bodyFont, dimBrush, 16);

            para(L"The calculation is calibrated against real rocks and comes close to the game. It "
                 L"is not perfect yet: treat the laser power as a starting point, not a guarantee.",
                 bodyFont, dimBrush, 16);

            para(L"Known issue: rock detection can take a moment, sometimes longer. "
                 L"A fix without cost to scanning speed is in progress.",
                 bodyFont, dimBrush, 16);

            // the rock view, on the right, with an example in it - on a pane of
            // glass of its own, lifted off the page by its shadow: a look into
            // the main window rather than more of this one. It runs from the
            // title's line down to the button's, and says what it shows along
            // the bottom, level with the words beside the button. It stands as
            // far off the view at the sides as at the top, so its rim and the
            // view's own cards read as one frame round the other rather than as
            // a doubled line.
            const int demoW = scale(WINDOW_WIDTH);
            const float demoX = (float)cw - (float)demoW - scaleF(30);
            const float demoY = scaleF(46);
            const Gdiplus::RectF pane(demoX - scaleF(4), demoY - scaleF(14), (float)demoW + scaleF(8),
                                      newsButton_.Y + bh - (demoY - scaleF(14)));
            refplanGlassPane(g, pane, scaleF(R_CARD), scaleF(14), COL_BG);
            drawRockDemo(g, demoX, demoY, demoW);
            g.DrawString(L"Example: MOLE, 12 m from a 22,593 kg tin deposit", -1, &smallFont,
                         Gdiplus::RectF(demoX + (float)scale(MARGIN), newsButton_.Y,
                                        (float)demoW - 2.0f * (float)scale(MARGIN), bh),
                         &leftMid, &faintBrush);
        }
    }
    BitBlt(hdc, 0, 0, cw, ch, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

LRESULT CALLBACK MinerGUI::NewsProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->handleNewsMessage(hwnd, uMsg, wParam, lParam);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

LRESULT MinerGUI::handleNewsMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintNews(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            InvalidateRect(hwnd, nullptr, TRUE);
            return 0;
        case WM_MOUSEMOVE:
            // the tour's buttons and dots light under the pointer: drawn
            // anew only when it comes onto one or leaves it
            if (newsTour_) {
                const POINT at = {(LONG)(short)LOWORD(lParam), (LONG)(short)HIWORD(lParam)};
                TRACKMOUSEEVENT leave = {sizeof(leave), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&leave);
                const bool changed = tourHitAt(at) != tourHitAt(hoverNews_);
                hoverNews_ = at;
                if (changed) InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_MOUSELEAVE:
            if (newsTour_) {
                const bool changed = tourHitAt(hoverNews_) >= 0;
                hoverNews_ = {-1, -1};
                if (changed) InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_LBUTTONDOWN: {
            const float px = (float)(short)LOWORD(lParam), py = (float)(short)HIWORD(lParam);
            if (newsTour_) {
                const int at = tourHitAt({(LONG)px, (LONG)py});
                if (at >= 0) pressTour(tourHits_[(size_t)at]);
                return 0;
            }
            if (newsButton_.Contains(px, py)) {
                closeNews();
                return 0;
            }
            for (int i = 0; i < 2; i++) {
                if (newsTabs_[i].Contains(px, py) && newsPage_ != i) {
                    newsPage_ = i;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        case WM_KEYDOWN:
            // the tour: the arrows turn its pages, Enter is Next - and Done
            // on the last page
            if (newsTour_) {
                if (wParam == VK_ESCAPE) {
                    closeNews();
                } else if (wParam == VK_LEFT || wParam == VK_PRIOR) {
                    turnTour(tourPage_ - 1);
                } else if (wParam == VK_RIGHT || wParam == VK_NEXT) {
                    turnTour(tourPage_ + 1);
                } else if (wParam == VK_RETURN) {
                    if (tourPage_ >= TOUR_PAGES - 1) closeNews();
                    else turnTour(tourPage_ + 1);
                } else {
                    break;
                }
                return 0;
            }
            if (wParam == VK_ESCAPE || (newsThanks_ && wParam == VK_RETURN)) {
                closeNews();
                return 0;
            }
            if (!newsThanks_ && (wParam == VK_LEFT || wParam == VK_RIGHT)) {
                const int to = (wParam == VK_LEFT) ? 0 : 1;
                if (to != newsPage_) {
                    newsPage_ = to;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            }
            break;
        case WM_CLOSE:
            closeNews();
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

// ---------------------------------------------------------------------------
// 3.0's tour, in the news window: six pages, each the words on the left and
// on the right what they are about - a picture of Bedrock's own, or the rock
// view itself, drawn live - on a pane of glass that stays put from page to
// page, saying what it shows along the bottom, level with the buttons. Back
// and Next turn the pages, as do the dots beside them and the arrow keys;
// the last page leads to the "what's new" card.
// ---------------------------------------------------------------------------
void MinerGUI::showTour() { openNews(false, true); }

void MinerGUI::showTourForShot() { showTour(); }

void MinerGUI::tourPageForShot(int page) { turnTour(page); }

void MinerGUI::turnTour(int page) {
    page = std::clamp(page, 0, TOUR_PAGES - 1);
    if (page == tourPage_) return;
    tourPage_ = page;
    if (news_) InvalidateRect(news_, nullptr, FALSE);
}

int MinerGUI::tourHitAt(POINT at) const {
    if (at.x < 0) return -1;
    for (size_t i = 0; i < tourHits_.size(); i++) {
        if (tourHits_[i].rect.Contains((float)at.x, (float)at.y)) return (int)i;
    }
    return -1;
}

void MinerGUI::pressTour(const TourHit& hit) {
    switch (hit.kind) {
        case 1:   // Back
        case 3:   // a page's dot
            turnTour(hit.page);
            break;
        case 2:   // Next, or Done on the last page
            if (tourPage_ >= TOUR_PAGES - 1) closeNews();
            else turnTour(tourPage_ + 1);
            break;
        case 4:   // every change, on the main window's card
            closeNews();
            showWhatsNew();
            break;
        default:
            break;
    }
}

void MinerGUI::paintTour(HDC hdc) {
    RECT rc;
    GetClientRect(news_, &rc);
    const int cw = rc.right, ch = rc.bottom;
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        // smoothed like the main window
        prepareGraphics(g);
        Gdiplus::SolidBrush bg(COL_BG);
        g.FillRectangle(&bg, 0, 0, cw, ch);
        drawTour(g, cw, ch);
    }
    BitBlt(hdc, 0, 0, cw, ch, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

void MinerGUI::drawTour(Gdiplus::Graphics& g, int cw, int ch) {
    tourHits_.clear();
    // The titles as on the other pages of this window; the words a size up
    // from them, as in the thank-you letter: a few lines a page, read at
    // leisure
    Gdiplus::Font titleFont(&markFamily(), scaleF(30), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font leadFont(&textFamily(), scaleF(16), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font bodyFont(&textFamily(), scaleF(14), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font itemFont(&markFamily(), scaleF(16), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(10), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(12), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush accentBrush(COL_ACCENT);
    Gdiplus::StringFormat leftMid;
    leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    const POINT hover = hoverNews_;
    const int page = tourPage_;
    const bool last = page == TOUR_PAGES - 1;

    // The way between the pages, in the same place on all of them - worked
    // out first, because what stands on the right runs down to it. Back is
    // there on the first page too, quiet, so Next never moves under the
    // pointer; Next is Done on the last page.
    const float M = scaleF(30);
    const float bw = scaleF(110), bh = scaleF(34);
    const float by = (float)ch - scaleF(30) - bh;
    const Gdiplus::RectF back(M, by, bw, bh);
    const Gdiplus::RectF next(back.GetRight() + scaleF(10), by, bw, bh);
    drawButton(g, back, L"Back", buttonFont, page > 0 ? ButtonKind::Secondary : ButtonKind::Ghost,
               page > 0 && isHot(hover, back), scaleF(R_CONTROL));
    if (page > 0) tourHits_.push_back({back, 1, page - 1});
    drawButton(g, next, last ? L"Done" : L"Next", buttonFont, ButtonKind::Primary, isHot(hover, next),
               scaleF(R_CONTROL));
    tourHits_.push_back({next, 2, page + 1});
    // a dot for each page, the one shown in amber; a dot is a way to its page
    float dx = next.GetRight() + scaleF(18);
    const float dotW = scaleF(16), dotD = scaleF(8);
    for (int i = 0; i < TOUR_PAGES; i++) {
        const Gdiplus::RectF spot(dx, by, dotW, bh);
        const bool on = i == page;
        Gdiplus::SolidBrush dot(on ? COL_ACCENT : isHot(hover, spot) ? COL_TEXT_DIM : COL_TEXT_FAINT);
        g.FillEllipse(&dot, spot.X + (dotW - dotD) / 2.0f, spot.Y + (bh - dotD) / 2.0f, dotD, dotD);
        if (!on) tourHits_.push_back({spot, 3, i});
        dx += dotW;
    }
    g.DrawString(L"Esc to close", -1, &smallFont, Gdiplus::RectF(dx + scaleF(14), by, scaleF(160), bh), &leftMid,
                 &faintBrush);

    // The words, on the left: the title - the first page's in two colours,
    // as 2.5's was - then the paragraphs
    const float textW = scaleF(420);
    float y = scaleF(24);
    const auto title = [&](const wchar_t* words) {
        const Gdiplus::PointF at(M - scaleF(2), y);
        if (page == 0) {
            g.DrawString(L"Bedrock", -1, &titleFont, at, &textBrush);
            Gdiplus::RectF name;
            g.MeasureString(L"Bedrock", -1, &titleFont, at, &name);
            g.DrawString(L"3.0", -1, &titleFont, Gdiplus::PointF(at.X + name.Width, y), &accentBrush);
        } else {
            g.DrawString(words, -1, &titleFont, at, &textBrush);
        }
        y += scaleF(48);
    };
    const auto para = [&](const wchar_t* text, const Gdiplus::Font& font, Gdiplus::Brush& brush, float after,
                          float width) {
        const Gdiplus::RectF box(M, y, width, 3000.0f);
        Gdiplus::RectF measured;
        g.MeasureString(text, -1, &font, box, &measured);
        g.DrawString(text, -1, &font, box, nullptr, &brush);
        y += measured.Height + scaleF(after);
    };

    // What the page is about, on the right: a pane of glass the same on
    // every page, from the title's line down to the buttons' foot, with its
    // caption along the bottom, level with the buttons
    const float roomLeft = M + textW + scaleF(36);
    const Gdiplus::RectF pane(roomLeft, scaleF(32), (float)cw - scaleF(30) - roomLeft, by + bh - scaleF(32));
    const float pad = scaleF(14);
    const auto caption = [&](const std::wstring& words) {
        g.DrawString(words.c_str(), -1, &smallFont,
                     Gdiplus::RectF(pane.X + pad + scaleF(2), by, pane.Width - 2 * pad, bh), &leftMid, &faintBrush);
    };
    // a picture of Bedrock's own, as large as the pane allows above its
    // caption - the whole pane where it has none - in its middle
    const auto picture = [&](const char* name, std::unique_ptr<Gdiplus::Bitmap>& kept, const wchar_t* words) {
        refplanGlassPane(g, pane, scaleF(R_CARD), scaleF(14), COL_BG);
        if (Gdiplus::Bitmap* shot = carriedPicture(name, kept)) {
            const float bottom = words && *words ? by - scaleF(10) : pane.GetBottom() - pad;
            const float maxW = pane.Width - 2 * pad, maxH = bottom - (pane.Y + pad);
            const float k = (std::min)(maxW / (float)shot->GetWidth(), maxH / (float)shot->GetHeight());
            const float w = (float)shot->GetWidth() * k, h = (float)shot->GetHeight() * k;
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            g.DrawImage(shot, Gdiplus::RectF(pane.X + (pane.Width - w) / 2.0f, pane.Y + pad + (maxH - h) / 2.0f, w, h));
        }
        if (words && *words) caption(words);
    };

    switch (page) {
        case 0:
            title(nullptr);
            para(L"A new main window.", leadFont, textBrush, 14, textW);
            para(L"Scan, Refinery, Ore Finder, Blueprints, Notes and your plugins are now in the sidebar on the "
                 L"left. Settings and the Datarunner are at the bottom.",
                 bodyFont, dimBrush, 14, textW);
            para(L"The scan page shows the best match first. Matches that can\u2019t occur at your location are "
                 L"folded into one line.",
                 bodyFont, dimBrush, 14, textW);
            picture("TOUR_MAIN", tourShots_[0], L"");
            break;
        case 1:
            title(L"Plugins");
            para(L"Bedrock now has plugins. Install them under Plugins in the sidebar.", bodyFont, dimBrush, 14,
                 textW);
            para(L"Wikelo shows Wikelo\u2019s trades, your inventory and your contracts.", bodyFont, dimBrush, 14,
                 textW);
            para(L"Blackbox backs up your keybinds, settings and characters, so you can restore them after a "
                 L"patch resets them.",
                 bodyFont, dimBrush, 14, textW);
            picture("TOUR_PLUGIN", tourShots_[1], L"");
            break;
        case 2:
            title(L"UEX Datarunner");
            para(L"Send commodity prices to UEX. At a terminal, Bedrock reads the price list when you hold it "
                 L"still or press Print Screen.",
                 bodyFont, dimBrush, 14, textW);
            para(L"You check every row before anything is sent. You need a datarunner account on UEX and your "
                 L"UEX key.",
                 bodyFont, dimBrush, 14, textW);
            picture("TOUR_DATARUNNER", tourShots_[2], L"");
            break;
        case 3:
            title(L"Phone or tablet");
            para(L"Playing on a single screen? Put the overlay or the whole Bedrock window on your phone or "
                 L"tablet, so nothing covers the game.",
                 bodyFont, dimBrush, 14, textW);
            para(L"There\u2019s no app to install. Turn it on in Settings, scan the QR code and it opens in the "
                 L"browser. Phone and PC need to be on the same network.",
                 bodyFont, dimBrush, 14, textW);
            para(L"View only shows it. With Control, a tap is a click and a long press is a right-click.",
                 bodyFont, dimBrush, 14, textW);
            picture("TOUR_PHONE", tourShots_[3], L"");
            break;
        default: {
            // The rest of 3.0, as the card names it: each a name and a line,
            // across the window - nothing beside them to look at
            title(L"Also in 3.0");
            const float wide = (float)cw - 2 * M;
            const auto item = [&](const wchar_t* name, const wchar_t* line) {
                para(name, itemFont, textBrush, 4, wide);
                para(line, bodyFont, dimBrush, 18, wide);
            };
            item(L"Fonts", L"One set of fonts and sizes in every window, easier to read.");
            item(L"Design", L"Fewer lines and frames, rounder corners.");
            item(L"Blueprints", L"The filters are tidied up into a clear grid.");
            item(L"Wording", L"Texts across the app were reworded, based on andydsm\u2019s suggestions. Thanks!");
            item(L"Long texts", L"Long texts wrap to a second line instead of being cut off.");
            item(L"Refinery and Ore Finder", L"The mouse wheel scrolls their lists.");
            item(L"Ice and silicon", L"Work orders are now read while they are being processed. Ice has UEX prices.");
            item(L"MOLE", L"A turret without a laser is no longer counted.");
            // ...and every change, on the card
            const wchar_t* all = L"See all changes";
            Gdiplus::RectF w;
            g.MeasureString(all, -1, &bodyFont, Gdiplus::PointF(0, 0), &w);
            const Gdiplus::RectF link(M, y + scaleF(4), lineWidth(g, all, bodyFont), w.Height);
            Gdiplus::SolidBrush linkBrush(isHot(hover, link) ? COL_ACCENT_HI : COL_ACCENT);
            g.DrawString(all, -1, &bodyFont, Gdiplus::PointF(link.X, link.Y), &linkBrush);
            tourHits_.push_back({link, 4, page});
            break;
        }
    }
}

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
    L"Legendary", L"Epic", L"Rare", L"Uncommon", L"Common",
    L"Highlight", L"Good", L"Caution", L"Bad", L"Target ores",
    L"Background", L"Text",
};
// What each one paints, under its name while it is on the sliders
const wchar_t* const COLOUR_USES[Colours::ROLE_COUNT] = {
    L"Rarity, and rock part quality 900 and above",
    L"Rarity, and rock part quality 800 to 899",
    L"Rarity, and rock part quality 700 to 799",
    L"Rarity, and rock part quality 600 to 699",
    L"Rarity, and rock part quality below 600",
    L"Key figures, selections, main buttons",
    L"Breakable, best match, complete",
    L"Only with help, slow, nearly full.",
    L"Cannot break, errors",
    L"Target ores, blinking, and the live indicator",
    L"All windows and the overlay. Kept dark for readability",
    L"Text and figures. Kept light enough to read on the background",
};
const wchar_t* const SET_NAMES[(int)Colours::Set::COUNT] = {
    L"Bedrock", L"Protanopia", L"Deuteranopia", L"Tritanopia", L"Own",
};
const wchar_t* const SET_USES[(int)Colours::Set::COUNT] = {
    L"Bedrock's default colours.",
    L"Red-weak vision: red appears darker and close to green. No colour "
    L"pair relies on red against green, and reds are lighter.",
    L"Green-weak vision, the most common type: red and green look alike. No colour pair relies on telling them apart.",
    L"Blue-weak vision: blue looks like green, and yellow like pink. No colour pair relies on telling those apart.",
    L"Your own colours. They are kept when another set is selected.",
};
const wchar_t* const VISION_NAMES[(int)Colours::Vision::COUNT] = {
    L"Normal vision", L"Protanopia", L"Deuteranopia", L"Tritanopia",
};
// ...and in a sentence
const wchar_t* const VISION_WORDS[(int)Colours::Vision::COUNT] = {
    L"", L"protanopia", L"deuteranopia", L"tritanopia",
};
// Under this (CIEDE2000) two small coloured words are hard to tell apart
// at a glance - the preview says so beneath it
constexpr double LOOK_ALIKE = 10.0;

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

// ---------------------------------------------------------------------------
// The phone or tablet: Bedrock in the browser of a device on the home network
// (PhoneServer). The overlay and the window are drawn for it by their own
// code, at the size they stand at on the device, whenever they have changed
// and a device is looking at them.
// ---------------------------------------------------------------------------

void MinerGUI::loadPhone() {
    std::ifstream in(AppPaths::file(PHONE_FILE));
    std::string line;
    while (in.is_open() && std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        const size_t eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        if (key == "on") {
            phoneOn_ = value == "1";
        } else if (key == "control") {
            phoneControl_ = value == "1";
        } else if (key == "token" && PhoneServer::tokenOk(value)) {
            phoneToken_ = value;
        } else if (key == "port") {
            const int port = std::atoi(value.c_str());
            if (port >= 1024 && port <= 65535) phonePort_ = port;
        }
    }
}

void MinerGUI::savePhone() const {
    std::ofstream out(AppPaths::file(PHONE_FILE), std::ios::trunc);
    if (!out.is_open()) return;
    out << "# Bedrock: the phone or tablet (Settings). The token is the part of the" << std::endl;
    out << "# address only a device shown the code knows, and the port the one it" << std::endl;
    out << "# had - both kept, so an address saved on the phone keeps working." << std::endl;
    out << "on=" << (phoneOn_ ? 1 : 0) << std::endl;
    out << "control=" << (phoneControl_ ? 1 : 0) << std::endl;
    if (!phoneToken_.empty()) out << "token=" << phoneToken_ << std::endl;
    out << "port=" << phonePort_ << std::endl;
}

bool MinerGUI::startPhone(bool loopbackOnly) {
    bool changed = false;
    if (!PhoneServer::tokenOk(phoneToken_)) {
        phoneToken_ = PhoneServer::newToken();
        changed = true;
    }
    if (!phone_) phone_ = std::make_unique<PhoneServer>();
    phoneError_.clear();
    phoneWatching_ = 0;
    const bool ok = phone_->start(phoneToken_, phonePort_, loopbackOnly);
    if (ok) {
        // a port further on, where the usual one was taken, is the one kept
        if (!loopbackOnly && phone_->port() != phonePort_) {
            phonePort_ = phone_->port();
            changed = true;
        }
        phoneLan_ = PhoneServer::lanAddress();
        phoneDirty_ = true;
        phone_->setControl(phoneControl_);
        // taps are looked for with every tick: more often, where there are
        // taps to take
        if (hwnd_) SetTimer(hwnd_, TIMER_PHONE, phoneControl_ ? 100 : 250, nullptr);
    } else {
        phoneError_ = phone_->error();
        if (hwnd_) KillTimer(hwnd_, TIMER_PHONE);
    }
    if (changed && !loopbackOnly) savePhone();
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
    return ok;
}

void MinerGUI::setPhoneMode(int mode) {
    phoneOn_ = mode > 0;
    phoneControl_ = mode == 2;
    if (phoneOn_) {
        // ...and on again where it had failed: perhaps the port is free now
        if (!phone_ || !phone_->running()) {
            startPhone();
        } else {
            phone_->setControl(phoneControl_);
            if (hwnd_) SetTimer(hwnd_, TIMER_PHONE, phoneControl_ ? 100 : 250, nullptr);
        }
    } else {
        if (phone_) phone_->stop();
        if (hwnd_) KillTimer(hwnd_, TIMER_PHONE);
        phoneError_.clear();
        phoneWatching_ = 0;
    }
    phoneCopied_ = false;
    savePhone();
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

// A new token, so every device that has the old address sees nothing more
void MinerGUI::newPhoneToken() {
    phoneToken_ = PhoneServer::newToken();
    phoneCopied_ = false;
    if (phoneOn_) startPhone();
    savePhone();
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

std::string MinerGUI::phoneAddress() const {
    if (!phone_ || !phone_->running()) return {};
    const bool shot = !phoneLanForShot_.empty();
    const std::string& lan = shot ? phoneLanForShot_ : phoneLan_;
    if (lan.empty()) return {};
    return "http://" + lan + ":" + std::to_string(shot ? phonePort_ : phone_->port()) + "/" + phoneToken_ + "/";
}

static std::string hexColour(const Gdiplus::Color& c) {
    char text[8];
    std::snprintf(text, sizeof(text), "#%02X%02X%02X", (unsigned)c.GetR(), (unsigned)c.GetG(), (unsigned)c.GetB());
    return text;
}

// Every quarter of a second while the phone is on, every tenth where it
// may be used: its taps taken, and the views a device is looking at drawn
// again, where the window has changed since they were
void MinerGUI::phoneTick() {
    if (!phone_ || !phone_->running()) return;
    const bool tapped = phoneTaps();
    const int watching = phone_->watching();
    if (watching != phoneWatching_) {
        phoneWatching_ = watching;
        if (settings_ && settingsVisible_) InvalidateRect(settings_, nullptr, FALSE);
    }
    // the page round the picture wears the window's colours
    phone_->setStatus("\"bg\":\"" + hexColour(COL_BG) + "\",\"card\":\"" + hexColour(COL_CARD) + "\",\"text\":\"" +
                      hexColour(COL_TEXT) + "\",\"dim\":\"" + hexColour(COL_TEXT_DIM) + "\",\"accent\":\"" +
                      hexColour(COL_ACCENT) + "\"");
    // On screen, the window is drawn whenever anything in it changes, and
    // that is when its pictures are drawn again - and every few seconds
    // anyway. Minimised it is not drawn at all, and says nothing of what
    // changed: its pictures are drawn twice a second.
    const auto now = std::chrono::steady_clock::now();
    const bool shown = IsWindowVisible(hwnd_) && !IsIconic(hwnd_);
    // (what a tap did is drawn at once)
    const bool due = tapped || (shown ? (phoneDirty_ || now - phoneDrawnAt_ > std::chrono::seconds(3))
                                      : now - phoneDrawnAt_ >= std::chrono::milliseconds(480));
    bool any = false, asShown = false;
    const PhoneServer::View views[2] = {PhoneServer::View::Overlay, PhoneServer::View::Window};
    for (int v = 0; v < 2; v++) {
        int pixels = 0;
        const bool wanted = phone_->wanted(views[v], &pixels);
        // ...and a view just asked for, or asked for at another width - a
        // phone turned on its side - at once
        const bool fresh = wanted && (!phoneWanted_[v] || pixels != phonePixels_[v]);
        phoneWanted_[v] = wanted;
        if (!wanted || !(due || fresh)) continue;
        phonePixels_[v] = pixels;
        if (phone_->publish(views[v], phonePicture(views[v], pixels))) {
            // ...and kept by its number, for the taps that come on it
            PhoneFrame sent = phoneDrawn_[v];
            sent.frame = phone_->frame(views[v]);
            phoneSent_[v].push_back(sent);
            if (phoneSent_[v].size() > 4) phoneSent_[v].erase(phoneSent_[v].begin());
        }
        any = true;
        if ((views[v] == PhoneServer::View::Overlay) == overlayMode_) asShown = true;
    }
    if (!any) return;
    if (due) {
        phoneDirty_ = false;
        phoneDrawnAt_ = now;
    }
    // A picture of what is on screen leaves the places the pointer finds
    // things at - lines, buttons, fields - where they were in the picture,
    // at the device's size. The window drawn again puts its own back, at
    // once, before a click can go looking for them.
    if (asShown && shown) {
        phoneRepainting_ = true;
        InvalidateRect(hwnd_, nullptr, FALSE);
        UpdateWindow(hwnd_);
        phoneRepainting_ = false;
    }
}

// The overlay or the window as they are drawn on screen, drawn again into a
// picture as wide as it stands on the device - so its letters are sharp
// there - by the same code, with the DPI made bigger for the while
PhoneServer::Picture MinerGUI::phonePicture(PhoneServer::View view, int devicePixels) {
    PhoneServer::Picture out;
    const bool overlay = view == PhoneServer::View::Overlay;
    // its size unscaled: the overlay's own width, the window's size as it
    // was last on screen
    const int baseW = overlay ? OVERLAY_WIDTH : (phoneWindowSize_.cx > 0 ? (int)phoneWindowSize_.cx : WINDOW_WIDTH);
    const int baseH = overlay ? overlayHeight() : (phoneWindowSize_.cy > 0 ? (int)phoneWindowSize_.cy : WINDOW_HEIGHT);
    // ...made as big as the device shows it: not smaller than on the PC,
    // and not past a few million pixels, which take long to draw and send
    const float most = (std::max)(1.0f, (std::min)(4.0f, std::sqrt(PHONE_MOST_PIXELS / ((float)baseW * (float)baseH))));
    const float k = std::clamp(devicePixels > 0 ? devicePixels / (float)baseW : 2.0f, 1.0f, most);

    const UINT keptDpi = dpi_;
    const int keptScale = uiScale_;
    const POINT keptHover = hoverMain_;
    const Gdiplus::RectF keptUpdateHit = updateHit_;
    const float keptWantW = fitWantW_, keptWantH = fitWantH_;
    dpi_ = (UINT)std::lround(96.0f * k);
    uiScale_ = 100;
    hoverMain_ = {-1, -1};   // nothing lit up under a pointer that is not there
    int w = 0, h = 0;
    if (overlay) {
        // as tall as what it shows, measured as the overlay measures itself
        w = scale(OVERLAY_WIDTH);
        fitWantW_ = fitWantH_ = 0.0f;
        {
            Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
            Gdiplus::Graphics m(&scratch);
            prepareGraphics(m);
            measuring_ = true;
            drawCompact(m, overlayMaxWidth(), overlayMaxHeight());
            measuring_ = false;
        }
        h = (std::max)(scale(overlayHeight()), (std::min)(overlayMaxHeight(), (int)std::ceil(fitWantH_)));
    } else {
        w = scale(baseW);
        h = scale(baseH);
    }
    PhoneFrame& drawn = phoneDrawn_[(int)view];
    drawn.frame = 0;
    drawn.k = dpi_ / 96.0f;
    drawn.width = w / drawn.k;
    drawn.height = h / drawn.k;
    {
        // (premultiplied, as GDI+ draws fastest into it - and the same as
        // straight where everything is opaque, as here)
        Gdiplus::Bitmap picture(w, h, PixelFormat32bppPARGB);
        {
            Gdiplus::Graphics g(&picture);
            prepareGraphics(g);
            // grey edges to the letters rather than ClearType's coloured
            // ones: the device's screen has pixels of its own, and turns
            g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
            Gdiplus::SolidBrush bg(COL_BG);
            g.FillRectangle(&bg, 0, 0, w, h);
            // (phonePainting_: what works at the PC only is left out)
            phonePainting_ = true;
            if (overlay) drawCompact(g, w, h);
            else paintWindowBody(g, w, h);   // the window as the scan's page
            phonePainting_ = false;
            drawPhoneButtons(g, overlay, w, h);
        }
        Gdiplus::BitmapData data{};
        Gdiplus::Rect all(0, 0, w, h);
        if (picture.LockBits(&all, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) == Gdiplus::Ok) {
            out.width = w;
            out.height = h;
            out.bgra.resize((size_t)w * (size_t)h * 4);
            for (int y = 0; y < h; y++) {
                memcpy(out.bgra.data() + (size_t)y * (size_t)w * 4,
                       static_cast<const uint8_t*>(data.Scan0) + (ptrdiff_t)y * data.Stride, (size_t)w * 4);
            }
            picture.UnlockBits(&data);
        }
    }
    dpi_ = keptDpi;
    uiScale_ = keptScale;
    hoverMain_ = keptHover;
    updateHit_ = keptUpdateHit;
    fitWantW_ = keptWantW;
    fitWantH_ = keptWantH;
    return out;
}

// The window's buttons are windows of their own, which a picture of the
// window does not have in it: drawn into it where they stand, as they draw
// themselves, and those only that are up
bool MinerGUI::phoneShowsButton(HWND b, bool overlay) const {
    if (!b) return false;
    // (Rows only for a rock's ores, as placeOreRowsButton has it)
    if (overlay) return b != btnOreRows_ || (rockInView_ && !rockContents_.parts.empty());
    // ...and in the window all four: the cards that hide them on the PC -
    // the first start's UEX offer, the Datarunner's - are not in the
    // phone's picture (paintWindowBody)
    return true;
}

// A phone's picture has the buttons as beside the rail - Live, Keys,
// Overlay and the ? - and no others: the gear, the jigsaw piece and the
// action row open windows on the PC
void MinerGUI::drawPhoneButtons(Gdiplus::Graphics& g, bool overlay, int cw, int ch) {
    for (const ButtonPlace& place : buttonPlaces(overlay, cw, ch, 1.0f, true)) {
        const HWND b = place.button;
        if (!phoneShowsButton(b, overlay)) continue;
        const wchar_t* words = nullptr;
        if (b == btnOverlay_) words = overlay ? L"Full" : L"Overlay";
        DRAWITEMSTRUCT item{};
        item.CtlType = ODT_BUTTON;
        item.CtlID = (UINT)GetDlgCtrlID(b);
        item.hwndItem = b;
        item.rcItem = {0, 0, place.rect.right - place.rect.left, place.rect.bottom - place.rect.top};
        const Gdiplus::GraphicsState plain = g.Save();
        g.TranslateTransform((float)place.rect.left, (float)place.rect.top);
        paintOwnerButton(g, &item, words, 1.0f);
        g.Restore(plain);
    }
}

bool MinerGUI::phoneTaps() {
    if (!phone_) return false;
    const std::vector<PhoneServer::Tap> taps = phone_->takeTaps();
    for (const PhoneServer::Tap& tap : taps) phoneTap(tap);
    if (taps.empty()) return false;
    // what they did, on screen and on the phone at once
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    phoneDirty_ = true;
    return true;
}

// The window laid out unseen at its own size - the size it has on screen,
// or had there last - so the places the pointer finds things at are its
// own: the last drawn may have been a picture for the phone, at the
// phone's size, or the overlay
void MinerGUI::phoneLayOutWindow(int& cw, int& ch) {
    RECT rc{};
    if (!overlayMode_ && GetClientRect(hwnd_, &rc) && rc.right > railWidth() && rc.bottom > 0) {
        cw = rc.right - railWidth();   // (the page's, right of the rail)
        ch = rc.bottom;
    } else {
        cw = scale(phoneWindowSize_.cx > 0 ? (int)phoneWindowSize_.cx : WINDOW_WIDTH);
        ch = scale(phoneWindowSize_.cy > 0 ? (int)phoneWindowSize_.cy : WINDOW_HEIGHT);
    }
    const POINT keptHover = hoverMain_;
    hoverMain_ = {-1, -1};
    {
        Gdiplus::Bitmap scratch(cw, ch, PixelFormat32bppPARGB);
        Gdiplus::Graphics g(&scratch);
        prepareGraphics(g);
        // ...laid out as the phone's picture has it
        phonePainting_ = true;
        paintWindowBody(g, cw, ch);
        phonePainting_ = false;
    }
    hoverMain_ = keptHover;
}

// A tap from the phone, as a click where it landed. On the picture it was
// on, it is in that picture's pixels: unscaled first, then at the window's
// own size. The window's buttons are windows of their own and are pressed
// as such - those the picture has: Live, Keys, Overlay and the ?, Full and
// Rows on the overlay. In the window, WM_LBUTTONDOWN takes it
// (phoneTapping_ leaves out there what works at the PC only).
void MinerGUI::phoneTap(const PhoneServer::Tap& tap) {
    if (!phoneControl_ || !hwnd_) return;
    const int v = (int)tap.view;
    const bool overlay = tap.view == PhoneServer::View::Overlay;
    PhoneFrame frame = phoneDrawn_[v];
    for (const PhoneFrame& sent : phoneSent_[v]) {
        if (sent.frame == tap.frame) frame = sent;
    }
    if (frame.k <= 0.0f) return;
    const float ux = tap.x / frame.k, uy = tap.y / frame.k;

    const UINT keptDpi = dpi_;
    const int keptScale = uiScale_;
    dpi_ = 96;   // (the places unscaled)
    uiScale_ = 100;
    const std::vector<ButtonPlace> places =
        buttonPlaces(overlay, (int)std::lround(frame.width), (int)std::lround(frame.height), 1.0f, true);
    dpi_ = keptDpi;
    uiScale_ = keptScale;
    for (const ButtonPlace& place : places) {
        const HWND b = place.button;
        if (ux < place.rect.left || ux >= place.rect.right || uy < place.rect.top || uy >= place.rect.bottom) continue;
        if (!phoneShowsButton(b, overlay)) continue;
        if (tap.right) return;
        if (b == btnLiveMode_ || b == btnOreRows_ || b == btnKeys_ || b == btnAbout_) {
            SendMessage(hwnd_, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(b), BN_CLICKED), (LPARAM)b);
        } else if (b == btnOverlay_) {
            // Full on the overlay, Overlay on the window: what it says, where
            // that is not so already
            if (overlay == overlayMode_) toggleOverlayMode();
        }
        return;
    }
    if (overlay) return;   // (nothing else in the overlay takes a click)
    // (the window's foot has an update strip where the overlay has its
    // chip, in the same place: the overlay's own back after)
    const Gdiplus::RectF keptUpdateHit = updateHit_;
    int cw = 0, ch = 0;
    phoneLayOutWindow(cw, ch);
    const float unit = dpi_ * uiScale_ / 9600.0f;
    const int x = std::clamp((int)std::lround(ux * unit), 0, (std::max)(0, cw - 1));
    const int y = std::clamp((int)std::lround(uy * unit), 0, (std::max)(0, ch - 1));
    phoneTapping_ = true;
    handleMessage(hwnd_, tap.right ? WM_RBUTTONDOWN : WM_LBUTTONDOWN, tap.right ? MK_RBUTTON : MK_LBUTTON,
                  MAKELPARAM(x, y));
    phoneTapping_ = false;
    if (overlayMode_) updateHit_ = keptUpdateHit;
}

void MinerGUI::phoneTapForShot(PhoneServer::View view, int x, int y, bool right) {
    PhoneServer::Tap tap;
    tap.view = view;
    tap.x = x;
    tap.y = y;
    tap.right = right;
    phoneTap(tap);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool MinerGUI::phoneSpotForShot(PhoneServer::View view, const std::string& what, int& x, int& y) {
    const PhoneFrame& frame = phoneDrawn_[(int)view];
    if (frame.k <= 0.0f) return false;
    const bool overlay = view == PhoneServer::View::Overlay;
    if (what == "live") {
        const UINT keptDpi = dpi_;
        const int keptScale = uiScale_;
        dpi_ = 96;
        uiScale_ = 100;
        const std::vector<ButtonPlace> places =
            buttonPlaces(overlay, (int)std::lround(frame.width), (int)std::lround(frame.height), 1.0f, true);
        dpi_ = keptDpi;
        uiScale_ = keptScale;
        for (const ButtonPlace& place : places) {
            if (place.button != btnLiveMode_) continue;
            x = (int)std::lround((place.rect.left + place.rect.right) / 2.0f * frame.k);
            y = (int)std::lround((place.rect.top + place.rect.bottom) / 2.0f * frame.k);
            return true;
        }
        return false;
    }
    if (what == "looking" && !overlay) {
        const Gdiplus::RectF keptUpdateHit = updateHit_;
        int cw = 0, ch = 0;
        phoneLayOutWindow(cw, ch);
        if (overlayMode_) updateHit_ = keptUpdateHit;
        if (lookingField_.Width <= 0) return false;
        const float unit = dpi_ * uiScale_ / 9600.0f;
        x = (int)std::lround((lookingField_.X + lookingField_.Width / 2) / unit * frame.k);
        y = (int)std::lround((lookingField_.Y + lookingField_.Height / 2) / unit * frame.k);
        return true;
    }
    return false;
}

bool MinerGUI::phoneForShot(const std::string& lanAddress) {
    phoneOn_ = true;
    phoneControl_ = true;
    phoneToken_ = "0123456789ab";
    phoneLanForShot_ = lanAddress;
    return startPhone(true);
}

void MinerGUI::phoneOffForShot() {
    phoneOn_ = false;
    phoneControl_ = false;
    if (phone_) phone_->stop();
    if (hwnd_) KillTimer(hwnd_, TIMER_PHONE);
    phoneLanForShot_.clear();
    phoneWatching_ = 0;
    if (settings_) InvalidateRect(settings_, nullptr, FALSE);
}

PhoneServer::Picture MinerGUI::phonePictureForShot(PhoneServer::View view, int devicePixels) {
    return phonePicture(view, devicePixels);
}

// A line of text onto the clipboard; true where it went there
static bool putOnClipboard(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    bool done = false;
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* p = GlobalLock(mem)) {
            memcpy(p, text.c_str(), bytes);
            GlobalUnlock(mem);
            done = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
            if (!done) GlobalFree(mem);
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
    return done;
}

// ---- the Feedback page ------------------------------------------------------
// A message for the developer, and who it is from: two fields the window
// paints itself. TextField.h holds what is typed, the caret and what is
// marked; here it is measured, drawn and given the keys and the pointer.
// Send hands both to the application (setFeedbackCallback), which answers
// with the service's status (feedbackAnswered). Nothing of it is written
// anywhere: what is typed stays until the app closes.

namespace {

// How wide a piece of a typed text is as it is drawn: from its first
// letter's left edge to its last one's right, a space at its end counted
float typedWidth(Gdiplus::Graphics& g, const Gdiplus::Font& font, const std::u32string& text, size_t from, size_t to) {
    to = (std::min)(to, text.size());
    if (to <= from) return 0.0f;
    const std::wstring part = Chars::toWide(text.substr(from, to - from));
    Gdiplus::StringFormat typed;
    typed.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    Gdiplus::RectF w;
    g.MeasureString(part.c_str(), (INT)part.size(), &font, Gdiplus::PointF(0, 0), &typed, &w);
    // (less GDI+'s room before and after a line, a sixth of the em each)
    return (std::max)(0.0f, w.Width - font.GetSize() / 3.0f);
}

// ...and as Windows lays it, which is what a field's lines are broken by:
// the Linux build measures at the font's advances, 3 % narrower (lineWidth),
// and its pictures are to break where Windows does
float typedRoom(float width) {
#ifdef _WIN32
    return width;
#else
    return width * 1.03f;
#endif
}

// The clipboard's text
std::u32string clipboardTyped(HWND owner) {
    std::wstring text;
    if (!OpenClipboard(owner)) return {};
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
            text = chars;
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return Chars::fromWide(text);
}

constexpr int FEEDBACK_ROWS = 12;   // the lines of a message its field shows

}  // namespace

void MinerGUI::setFeedback(bool available, int gameVersion, bool installSent) {
    if (fbAvailable_ == available && fbGame_ == gameVersion && fbInstallSent_ == installSent) return;
    fbAvailable_ = available;
    fbGame_ = gameVersion;
    fbInstallSent_ = installSent;
    if (!available && feedbackPage_) toScanPage();
    railRepaint();   // the rail has its entry, or has it no more
}

void MinerGUI::showFeedbackPage() {
    closeOtherSheets(feedbackPage_);   // the scan page's lists and cards go
    endPluginTyping(false);
    pluginPage_ = false;
    gearPage_ = false;   // (one page at a time)
    if (!feedbackPage_) {
        // a fresh look: the caret in the message, and what came of an
        // earlier one gone. What was typed and not sent is still there.
        fbTyping_ = 1;
        if (fbState_ == FeedbackState::Answered) fbState_ = FeedbackState::Idle;
        fbCaretOn_ = true;
        fbToCaret_ = true;
        fbDragging_ = false;
        fbClicks_ = 0;
        if (hwnd_ && !headless_) SetTimer(hwnd_, TIMER_FEEDBACK, GetCaretBlinkTime(), nullptr);
    }
    feedbackPage_ = true;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::leaveFeedbackPage() {
    if (!feedbackPage_) return;
    feedbackPage_ = false;
    const bool dragging = fbDragging_;
    fbDragging_ = false;
    if (!hwnd_) return;
    KillTimer(hwnd_, TIMER_FEEDBACK);
    if (dragging && GetCapture() == hwnd_) ReleaseCapture();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::feedbackAnswered(const Feedback::Result& result) {
    if (fbState_ != FeedbackState::Sending) return;
    fbState_ = FeedbackState::Answered;
    fbStatus_ = result.status;
    fbDebug_ = result.debug;
    fbDebugStatus_ = result.debugStatus;
    fbUpSent_ = fbUpTotal_ = 0;
    if (Feedback::outcome(result.status) == Feedback::Outcome::Sent) {
        // it went: the field is empty for the next one, the name stays
        fbText_.set(U"");
        fbScroll_ = 0.0f;
        if (fbTyping_ == 1) {
            fbCaretAtEnd_ = false;
            fbGoalX_ = -1.0f;
        }
    }
    fbCaretOn_ = true;
    if (hwnd_ && feedbackPage_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::feedbackProgress(std::int64_t sent, std::int64_t total) {
    if (fbState_ != FeedbackState::Sending) return;
    // drawn again only where what the page shows changes: whole MB
    const auto shown = [](std::int64_t s, std::int64_t t) {
        return t > 0 ? std::make_pair(Feedback::megabytes(s), Feedback::megabytes(t)) : std::make_pair(0, 0);
    };
    const bool changed = shown(sent, total) != shown(fbUpSent_, fbUpTotal_);
    fbUpSent_ = sent;
    fbUpTotal_ = total;
    if (changed && hwnd_ && feedbackPage_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::sendFeedback() {
    if (fbState_ == FeedbackState::Sending || !onFeedback_) return;
    const std::string text = Chars::toUtf8(fbText_.text()), name = Chars::toUtf8(fbName_.text());
    if (Feedback::fault(text, name) != Feedback::Fault::None) return;
    fbState_ = FeedbackState::Sending;
    fbStatus_ = 0;
    fbDebug_ = Feedback::DebugOutcome::None;
    fbDebugStatus_ = 0;
    fbUpSent_ = fbUpTotal_ = 0;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    onFeedback_(text, name, fbAttach_);   // (the answer may come at once)
}

void MinerGUI::feedbackForShot(const std::wstring& text, const std::wstring& name, int typing, int state, int status) {
    fbText_.set(Chars::fromWide(text));
    fbName_.set(Chars::fromWide(name));
    fbTyping_ = std::clamp(typing, 0, 2);
    fbState_ = state == 1 ? FeedbackState::Sending : state == 2 ? FeedbackState::Answered : FeedbackState::Idle;
    fbStatus_ = status;
    fbAttach_ = true;
    fbDebug_ = Feedback::DebugOutcome::None;
    fbDebugStatus_ = 0;
    fbUpSent_ = fbUpTotal_ = 0;
    fbCaretOn_ = true;
    fbCaretAtEnd_ = false;
    fbGoalX_ = -1.0f;
    fbScroll_ = 0.0f;
    fbNameScroll_ = 0.0f;
    fbToCaret_ = true;
    fbDragging_ = false;
    fbClicks_ = 0;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::feedbackDebugForShot(bool attach, Feedback::DebugOutcome debug, int debugStatus, std::int64_t sent,
                                    std::int64_t total) {
    fbAttach_ = attach;
    fbDebug_ = debug;
    fbDebugStatus_ = debugStatus;
    fbUpSent_ = sent;
    fbUpTotal_ = total;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

std::string MinerGUI::feedbackStateForShot() const {
    const auto shown = [](const std::u32string& text) {
        std::string out;
        for (char c : Chars::toUtf8(text)) {
            if (c == '\n') out += "\\n";
            else out += c;
        }
        return out;
    };
    const auto field = [&](const char* what, const TextField& f) {
        std::string out = std::string(what) + " \"" + shown(f.text()) + "\" caret " + std::to_string(f.caret());
        if (f.marked()) out += " marked " + std::to_string(f.markFrom()) + "-" + std::to_string(f.markTo());
        return out;
    };
    return "typing " + std::to_string(fbTyping_) + ", " + field("message", fbText_) + ", " + field("name", fbName_) +
           ", lines " + std::to_string(fbLines_.size()) + ", scroll " + std::to_string((int)std::lround(fbScroll_)) +
           ", state " + std::to_string((int)fbState_) + " status " + std::to_string(fbStatus_) + ", attach " +
           std::to_string((int)fbAttach_) + ", debug " + std::to_string((int)fbDebug_) + " status " +
           std::to_string(fbDebugStatus_) + ", upload " + std::to_string(fbUpSent_) + " of " + std::to_string(fbUpTotal_) +
           (feedbackPage_ ? "" : ", page not up");
}

// A line of typed text, top to top
float MinerGUI::feedbackPitch() const {
    return std::round(scaleF(17));
}

// Where a field's text stands: in from its edges - and in the message's
// field short of the bar that says how far down it is scrolled, there or
// not, so that the lines do not break anew when it comes
Gdiplus::RectF MinerGUI::feedbackInside(int field) const {
    if (field == 2) {
        return Gdiplus::RectF(fbNameRect_.X + scaleF(10), fbNameRect_.Y, fbNameRect_.Width - scaleF(20), fbNameRect_.Height);
    }
    return Gdiplus::RectF(fbTextRect_.X + scaleF(10), fbTextRect_.Y + scaleF(8), fbTextRect_.Width - scaleF(24),
                          FEEDBACK_ROWS * feedbackPitch());
}

const std::vector<TextLine>& MinerGUI::feedbackLines(Gdiplus::Graphics& g, const Gdiplus::Font& font, float room) {
    if (fbLinesOf_ != fbText_.changes() || fbLinesRoom_ != room || fbLinesSize_ != font.GetSize()) {
        const std::u32string& text = fbText_.text();
        fbLines_ = wrapLines(text, room, [&](size_t from, size_t to) { return typedRoom(typedWidth(g, font, text, from, to)); });
        fbLinesOf_ = fbText_.changes();
        fbLinesRoom_ = room;
        fbLinesSize_ = font.GetSize();
    }
    return fbLines_;
}

size_t MinerGUI::feedbackPlaceAt(Gdiplus::Graphics& g, int field, float px, float py, bool& atEnd) {
    atEnd = false;
    Gdiplus::Font font(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    const Gdiplus::RectF inside = feedbackInside(field);
    if (field == 2) {
        const std::u32string& text = fbName_.text();
        const TextLine all{0, text.size(), true};
        return placeAt(all, px - inside.X + fbNameScroll_,
                       [&](size_t from, size_t to) { return typedWidth(g, font, text, from, to); });
    }
    const std::u32string& text = fbText_.text();
    const std::vector<TextLine>& lines = feedbackLines(g, font, inside.Width);
    const float down = py - inside.Y + fbScroll_;
    const size_t k = down <= 0 ? 0 : (std::min)(lines.size() - 1, (size_t)(down / feedbackPitch()));
    const TextLine& line = lines[k];
    size_t at = placeAt(line, px - inside.X, [&](size_t from, size_t to) { return typedWidth(g, font, text, from, to); });
    // a line the field's width broke ends before the spaces it ends in -
    // and one broken inside a word keeps the caret at its own end
    if (!line.hard) {
        at = (std::min)(at, lineEnd(text, line));
        atEnd = at == line.to;
    }
    return at;
}

void MinerGUI::feedbackTouched(HWND hwnd, bool edited) {
    fbCaretOn_ = true;
    fbToCaret_ = true;
    // a message changed after its answer is a new one
    if (edited && fbState_ == FeedbackState::Answered) fbState_ = FeedbackState::Idle;
    if (!hwnd) return;
    // (the blink starts over: the caret shows while it is typed at)
    if (!headless_) SetTimer(hwnd, TIMER_FEEDBACK, GetCaretBlinkTime(), nullptr);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void MinerGUI::pressFeedback(HWND hwnd, float px, float py, bool shift) {
    const int field = fbTextRect_.Contains(px, py) ? 1 : fbNameRect_.Contains(px, py) ? 2 : 0;
    if (field == 0) {
        // Send, and the tick - not while a message is on its way, which
        // goes as it was sent; beside everything the caret stays where it
        // is, as it does beside a field of Windows' own
        if (fbSendRect_.Contains(px, py)) {
            sendFeedback();
        } else if (fbTickRect_.Contains(px, py) && fbState_ != FeedbackState::Sending) {
            fbAttach_ = !fbAttach_;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return;
    }
    Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&scratch);
    prepareGraphics(g);
    bool atEnd = false;
    const size_t at = feedbackPlaceAt(g, field, px, py, atEnd);
    // a second click on the spot marks the word, a third the paragraph
    const DWORD now = GetTickCount();
    const bool again = field == fbTyping_ && fbClicks_ > 0 && now - fbClickAt_ <= GetDoubleClickTime() &&
                       std::abs(px - (float)fbClickPlace_.x) <= scaleF(4) && std::abs(py - (float)fbClickPlace_.y) <= scaleF(4);
    fbClicks_ = again ? fbClicks_ + 1 : 1;
    fbClickAt_ = now;
    fbClickPlace_ = {(LONG)std::lround(px), (LONG)std::lround(py)};
    fbTyping_ = field;
    TextField& typed = feedbackField();
    if (fbClicks_ == 2) {
        typed.markWord(at);
    } else if (fbClicks_ >= 3) {
        const std::u32string& text = typed.text();
        const size_t before = at == 0 ? std::u32string::npos : text.rfind(U'\n', at - 1);
        const size_t after = text.find(U'\n', at);
        typed.moveTo(before == std::u32string::npos ? 0 : before + 1, false);
        typed.moveTo(after == std::u32string::npos ? text.size() : after, true);
    } else {
        typed.moveTo(at, shift);
    }
    fbCaretAtEnd_ = fbClicks_ == 1 && atEnd;
    fbGoalX_ = -1.0f;
    // the button held and the pointer moved marks from here
    fbDragging_ = fbClicks_ == 1;
    if (!headless_) {
        if (fbDragging_) SetCapture(hwnd);
        SetFocus(hwnd);   // the letters have to land here
    }
    feedbackTouched(hwnd, false);
}

void MinerGUI::dragFeedback(HWND hwnd, float px, float py) {
    if (fbTyping_ == 0) return;
    Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
    Gdiplus::Graphics g(&scratch);
    prepareGraphics(g);
    bool atEnd = false;
    // (past the field's top or bottom the place is on a line out of sight,
    // and the painting brings it in: the message scrolls under the pointer)
    const size_t at = feedbackPlaceAt(g, fbTyping_, px, py, atEnd);
    TextField& typed = feedbackField();
    if (at == typed.caret()) return;
    typed.moveTo(at, true);
    fbCaretAtEnd_ = atEnd;
    fbGoalX_ = -1.0f;
    feedbackTouched(hwnd, false);
}

void MinerGUI::wheelFeedback(HWND hwnd, int notches) {
    // three lines a notch; held to the message's length as it is drawn
    fbScroll_ = (std::max)(0.0f, fbScroll_ - (float)notches * 3.0f * feedbackPitch());
    fbToCaret_ = false;
    InvalidateRect(hwnd, nullptr, FALSE);
}

void MinerGUI::feedbackChar(HWND hwnd, WPARAM typedChar) {
    char32_t c = (char32_t)typedChar;
    // Windows sends a character beyond the Basic Multilingual Plane as its
    // two halves, one after the other
    if (c >= 0xD800 && c <= 0xDBFF) {
        fbHalf_ = c;
        return;
    }
    if (c >= 0xDC00 && c <= 0xDFFF) {
        if (fbHalf_ == 0) return;
        c = 0x10000 + ((fbHalf_ - 0xD800) << 10) + (c - 0xDC00);
    }
    fbHalf_ = 0;
    // Enter, Backspace, Tab and Esc are keys (feedbackKey), and Ctrl with a
    // letter comes as a control character as well: none of them is typed
    if (c < 0x20 || c == 0x7F) return;
    if (fbState_ == FeedbackState::Sending) return;   // on its way: it stays as it went
    if (!feedbackField().type(c)) return;
    fbCaretAtEnd_ = false;
    fbGoalX_ = -1.0f;
    feedbackTouched(hwnd, true);
}

bool MinerGUI::feedbackKey(HWND hwnd, WPARAM key) {
    const bool message = fbTyping_ != 2;
    TextField& typed = feedbackField();
    const bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    const bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0 && !alt;   // (AltGr is both, and types a character)
    const bool locked = fbState_ == FeedbackState::Sending;               // on its way: it stays as it went
    bool edited = false, moved = false, keepGoal = false;

    const auto copy = [&]() {
        if (!typed.marked()) return;
        std::wstring text = Chars::toWide(typed.markedText());
#ifdef _WIN32
        // (a line break on Windows' clipboard is CR LF)
        std::wstring lines;
        for (wchar_t ch : text) {
            if (ch == L'\n') lines += L'\r';
            lines += ch;
        }
        text.swap(lines);
#endif
        putOnClipboard(hwnd, text);
    };
    // The caret a number of lines up or down, at the place nearest to where
    // it stood across (the message only: a name is one line)
    const auto byLines = [&](int count, int toEdge) {
        Gdiplus::Bitmap scratch(1, 1, PixelFormat32bppPARGB);
        Gdiplus::Graphics g(&scratch);
        prepareGraphics(g);
        Gdiplus::Font font(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        const std::u32string& text = fbText_.text();
        const std::vector<TextLine>& lines = feedbackLines(g, font, feedbackInside(1).Width);
        const auto width = [&](size_t from, size_t to) { return typedWidth(g, font, text, from, to); };
        const size_t k = lineOfCaret(lines, fbText_.caret(), fbCaretAtEnd_);
        if (toEdge != 0) {
            // Home and End: the line's start, and its end before the spaces
            // a broken line ends in
            const size_t at = toEdge < 0 ? lines[k].from : lineEnd(text, lines[k]);
            fbText_.moveTo(at, shift);
            fbCaretAtEnd_ = toEdge > 0 && !lines[k].hard && at == lines[k].to;
            return;
        }
        const long long wanted = (long long)k + count;
        const size_t to = (size_t)std::clamp<long long>(wanted, 0, (long long)lines.size() - 1);
        if (to == k) return;
        if (fbGoalX_ < 0) fbGoalX_ = width(lines[k].from, fbText_.caret());
        size_t at = placeAt(lines[to], fbGoalX_, width);
        bool atEnd = false;
        if (!lines[to].hard) {
            at = (std::min)(at, lineEnd(text, lines[to]));
            atEnd = at == lines[to].to;
        }
        fbText_.moveTo(at, shift);
        fbCaretAtEnd_ = atEnd;
    };

    switch (key) {
        case VK_LEFT:
            typed.left(shift, ctrl);
            fbCaretAtEnd_ = false;
            moved = true;
            break;
        case VK_RIGHT:
            typed.right(shift, ctrl);
            fbCaretAtEnd_ = false;
            moved = true;
            break;
        case VK_UP:
        case VK_DOWN:
        case VK_PRIOR:
        case VK_NEXT:
            if (message) {
                const int page = FEEDBACK_ROWS - 1;
                byLines(key == VK_UP ? -1 : key == VK_DOWN ? 1 : key == VK_PRIOR ? -page : page, 0);
                keepGoal = true;
            }
            moved = true;
            break;
        case VK_HOME:
        case VK_END:
            if (ctrl || !message) {
                typed.moveTo(key == VK_HOME ? 0 : typed.text().size(), shift);
                fbCaretAtEnd_ = false;
            } else {
                byLines(0, key == VK_HOME ? -1 : 1);
            }
            moved = true;
            break;
        case VK_BACK:
            edited = !locked && typed.backspace(ctrl);
            break;
        case VK_DELETE:
            if (locked) break;
            if (shift && typed.marked()) copy();   // Shift+Del cuts
            edited = typed.erase(ctrl);
            break;
        case VK_RETURN:
            // a new line in the message; in the name it is no key
            edited = !locked && message && typed.type(U'\n');
            break;
        case VK_TAB:
            // from one field to the other, each caret where it was
            fbTyping_ = message ? 2 : 1;
            fbCaretAtEnd_ = false;
            moved = true;
            break;
        case VK_ESCAPE:
            // lets go of what is marked, and nothing else: the page stays
            if (typed.marked()) {
                typed.moveTo(typed.caret(), false);
                moved = true;
            }
            break;
        case VK_INSERT:
            if (ctrl) copy();
            else if (shift && !locked) edited = typed.put(clipboardTyped(hwnd));
            break;
        case 'A':
            if (ctrl) {
                typed.markAll();
                fbCaretAtEnd_ = false;
                moved = true;
            }
            break;
        case 'C':
            if (ctrl) copy();
            break;
        case 'X':
            if (ctrl && !locked) {
                copy();
                edited = typed.cut();
            }
            break;
        case 'V':
            if (ctrl && !locked) edited = typed.put(clipboardTyped(hwnd));
            break;
        case 'Z':
            if (ctrl && !locked) edited = shift ? typed.redo() : typed.undo();
            break;
        case 'Y':
            if (ctrl && !locked) edited = typed.redo();
            break;
        default:
            return false;
    }
    if (edited) fbCaretAtEnd_ = false;
    if (edited || moved) {
        if (!keepGoal) fbGoalX_ = -1.0f;
        feedbackTouched(hwnd, edited);
    }
    return true;
}

void MinerGUI::drawFeedbackPage(Gdiplus::Graphics& g, int cw, int ch) {
    Gdiplus::Font labelFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font textFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font smallFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font countFont(&numeralFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT);
    Gdiplus::SolidBrush dimBrush(COL_TEXT_DIM);
    Gdiplus::SolidBrush faintBrush(COL_TEXT_FAINT);
    Gdiplus::SolidBrush markBrush(tint(COL_ACCENT, 77));
    Gdiplus::StringFormat typedLine;   // (a typed space moves the caret on)
    typedLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    Gdiplus::StringFormat lines;       // a text fitLines broke: as it is
    Gdiplus::StringFormat centred;
    centred.SetAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centred.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat rightLine;
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

    const float px = scaleF(1.0f);
    const float M = (float)scale(MARGIN);
    const float cardX = M - scaleF(6), cardW = (float)cw - 2 * M + scaleF(12);
    const float left = M + scaleF(6), right = (float)cw - M - scaleF(6), wide = right - left;
    const float radius = scaleF(R_CONTROL);
    const float top = (float)scale(LY_CONTEXT);
    const float pitch = feedbackPitch();
    // how tall a text fitLines broke stands
    const auto heightOf = [&](const Fitted& fit, const Gdiplus::Font& font) {
        Gdiplus::RectF all;
        g.MeasureString(fit.text.c_str(), -1, &font, Gdiplus::RectF(0, 0, 100000.0f, 100000.0f), &all);
        return std::ceil(all.Height);
    };

    // ---- where everything goes: the card ends under its button
    fbTextRect_ = Gdiplus::RectF(left, top + scaleF(26), wide, FEEDBACK_ROWS * pitch + 2 * scaleF(8));
    const float nameLabelY = fbTextRect_.GetBottom() + scaleF(14);
    fbNameRect_ = Gdiplus::RectF(left, nameLabelY + scaleF(16), wide, scaleF(28));
    // the debug folder's tick under the name, as wide as its words: a quiet
    // button carrying its box, as Settings has for the rock scans
    const wchar_t* tickWords = L"Attach debug folder";
    const float boxS = scaleF(11), boxPad = scaleF(10);
    fbTickRect_ = Gdiplus::RectF(left, fbNameRect_.GetBottom() + scaleF(12),
                                 std::ceil(boxPad + boxS + scaleF(7) + lineWidth(g, tickWords, buttonFont) + boxPad),
                                 scaleF(28));
    // what goes along with a message, broken where its parts meet (a few
    // pixels short of the room: fitLines' note on 110 %) - its room the
    // line's with the debug folder, for Send to stay put when the tick changes
    const Fitted along = fitLines(g, toW(Feedback::sentWith(BEDROCK_VERSION, fbGame_, fbInstallSent_, fbAttach_)),
                                  smallFont, wide - scaleF(4));
    const Fitted alongMost = fitLines(g, toW(Feedback::sentWith(BEDROCK_VERSION, fbGame_, fbInstallSent_, true)),
                                      smallFont, wide - scaleF(4));
    const float alongY = fbTickRect_.GetBottom() + scaleF(12), alongH = heightOf(alongMost, smallFont);
    fbSendRect_ = Gdiplus::RectF(left, alongY + alongH + scaleF(12), scaleF(100), scaleF(30));
    const Gdiplus::RectF card(cardX, top, cardW, fbSendRect_.GetBottom() + scaleF(16) - top);
    mainscanCard(g, card, px);

    // ---- the message
    g.DrawString(L"MESSAGE", -1, &labelFont, Gdiplus::PointF(left, top + scaleF(10)), &faintBrush);
    {
        // how much of its room is taken, once most of it is
        const size_t count = fbText_.text().size();
        if (count * 10 >= Feedback::TEXT_MOST * 9) {
            const std::wstring taken = formatNumber((int)count) + L" / " + formatNumber((int)Feedback::TEXT_MOST);
            Gdiplus::SolidBrush countBrush(count >= Feedback::TEXT_MOST ? COL_YELLOW : COL_TEXT_FAINT);
            g.DrawString(taken.c_str(), -1, &countFont, Gdiplus::RectF(left, top + scaleF(9), wide, scaleF(15)), &rightLine,
                         &countBrush);
        }
    }
    const bool typing = feedbackTyping();
    const float pad = textFont.GetSize() / 6.0f;   // GDI+'s room before a line's first letter
    const float caretW = (std::max)(1.0f, std::floor(scaleF(1.5f)));
    const float caretH = std::round(scaleF(16));
    // the letters' middle below the top of their line (inkMiddle), for the
    // capitals to stand in the middle of a line and of a field
    const float inkAt = inkMiddle(L"H", textFamily(), Gdiplus::FontStyleRegular, scaleF(Type::BODY));
    const auto surface = [&](int which, const Gdiplus::RectF& r) {
        const bool has = fbTyping_ == which;
        fillRoundRect(g, r, radius, !has && isHot(hoverMain_, r) ? COL_HOVER : COL_CARD_HI);
        if (has) strokeRoundRect(g, r, radius, tint(COL_ACCENT, 220));
    };
    surface(1, fbTextRect_);
    {
        const Gdiplus::RectF inside = feedbackInside(1);
        const std::u32string& text = fbText_.text();
        const std::vector<TextLine>& rows = feedbackLines(g, textFont, inside.Width);
        const auto width = [&](size_t from, size_t to) { return typedWidth(g, textFont, text, from, to); };
        const float all = pitch * (float)rows.size();
        const float scrollMost = (std::max)(0.0f, all - inside.Height);
        const size_t caretRow = lineOfCaret(rows, fbText_.caret(), fbCaretAtEnd_);
        if (fbToCaret_ && fbTyping_ == 1) {
            // the caret's line into view
            const float rowTop = pitch * (float)caretRow;
            if (rowTop < fbScroll_) fbScroll_ = rowTop;
            if (rowTop + pitch > fbScroll_ + inside.Height) fbScroll_ = rowTop + pitch - inside.Height;
        }
        fbScroll_ = std::clamp(fbScroll_, 0.0f, scrollMost);
        const float textDy = std::round(pitch / 2 - inkAt);

        const Gdiplus::GraphicsState unclipped = g.Save();
        g.SetClip(Gdiplus::RectF(fbTextRect_.X, inside.Y, fbTextRect_.Width, inside.Height));
        if (text.empty()) {
            g.DrawString(L"What went wrong, or what is missing?", -1, &textFont,
                         Gdiplus::PointF(inside.X - pad, inside.Y + textDy), &faintBrush);
        }
        const size_t markFrom = fbText_.markFrom(), markTo = fbText_.markTo();
        for (size_t k = 0; k < rows.size(); k++) {
            const TextLine& row = rows[k];
            const float rowY = inside.Y - fbScroll_ + pitch * (float)k;
            if (rowY + pitch <= inside.Y || rowY >= inside.GetBottom()) continue;
            // what is marked of it - and a little more where the mark runs
            // on over the line's end, for a line break marked to show
            if (fbText_.marked() && markFrom <= row.to && markTo > row.from) {
                const size_t a = (std::max)(markFrom, row.from), b = (std::min)(markTo, row.to);
                const float x1 = std::round(inside.X + width(row.from, a));
                float x2 = std::round(inside.X + width(row.from, b));
                if (markTo > row.to && row.hard) x2 += scaleF(5);
                if (x2 > x1) g.FillRectangle(&markBrush, Gdiplus::RectF(x1, rowY, x2 - x1, pitch));
            }
            if (row.to > row.from) {
                const std::wstring shown = Chars::toWide(text.substr(row.from, row.to - row.from));
                g.DrawString(shown.c_str(), (INT)shown.size(), &textFont, Gdiplus::PointF(inside.X - pad, rowY + textDy),
                             &typedLine, &textBrush);
            }
            if (typing && fbTyping_ == 1 && fbCaretOn_ && k == caretRow) {
                const float x = inside.X + width(row.from, fbText_.caret());
                g.FillRectangle(&textBrush, Gdiplus::RectF(std::round(x), rowY + std::round((pitch - caretH) / 2),
                                                           caretW, caretH));
            }
        }
        g.Restore(unclipped);
        // how far down it is, where there is more of it than the field shows
        if (scrollMost > 0.5f) {
            const float barH = (std::max)(scaleF(18), inside.Height * inside.Height / all);
            const float barY = inside.Y + (inside.Height - barH) * (fbScroll_ / scrollMost);
            fillRoundRect(g, Gdiplus::RectF(fbTextRect_.GetRight() - scaleF(8), barY, scaleF(3), barH), scaleF(1.5f),
                          COL_TEXT_FAINT);
        }
    }

    // ---- the name
    g.DrawString(L"NAME  \u00B7  OPTIONAL", -1, &labelFont, Gdiplus::PointF(left, nameLabelY), &faintBrush);
    surface(2, fbNameRect_);
    {
        const Gdiplus::RectF inside = feedbackInside(2);
        const std::u32string& text = fbName_.text();
        const auto width = [&](size_t from, size_t to) { return typedWidth(g, textFont, text, from, to); };
        const float middle = fbNameRect_.Y + fbNameRect_.Height / 2;
        const float textTop = std::round(middle - inkAt);
        const float all = width(0, text.size());
        const float caretX = width(0, fbName_.caret());
        if (fbToCaret_ && fbTyping_ == 2) {
            // the caret into view, a name longer than its field moved under it
            if (caretX < fbNameScroll_) fbNameScroll_ = caretX;
            if (caretX > fbNameScroll_ + inside.Width) fbNameScroll_ = caretX - inside.Width;
        }
        fbNameScroll_ = std::clamp(fbNameScroll_, 0.0f, (std::max)(0.0f, all - inside.Width));
        const float x0 = inside.X - std::round(fbNameScroll_);

        const Gdiplus::GraphicsState unclipped = g.Save();
        g.SetClip(Gdiplus::RectF(inside.X - scaleF(2), fbNameRect_.Y, inside.Width + scaleF(4), fbNameRect_.Height));
        if (text.empty()) {
            g.DrawString(L"Discord or Spectrum name", -1, &textFont, Gdiplus::PointF(inside.X - pad, textTop), &faintBrush);
        }
        if (fbName_.marked()) {
            const float x1 = std::round(x0 + width(0, fbName_.markFrom())), x2 = std::round(x0 + width(0, fbName_.markTo()));
            g.FillRectangle(&markBrush, Gdiplus::RectF(x1, std::round(middle - pitch / 2), x2 - x1, pitch));
        }
        if (!text.empty()) {
            const std::wstring shown = Chars::toWide(text);
            g.DrawString(shown.c_str(), (INT)shown.size(), &textFont, Gdiplus::PointF(x0 - pad, textTop), &typedLine,
                         &textBrush);
        }
        if (typing && fbTyping_ == 2 && fbCaretOn_) {
            g.FillRectangle(&textBrush, Gdiplus::RectF(std::round(x0 + caretX), std::round(middle - caretH / 2),
                                                       caretW, caretH));
        }
        g.Restore(unclipped);
    }
    fbToCaret_ = false;

    // ---- the debug folder's tick: locked, as the fields are, while a
    // message is on its way
    {
        const bool hot = fbState_ != FeedbackState::Sending && isHot(hoverMain_, fbTickRect_);
        drawButton(g, fbTickRect_, L"", buttonFont, ButtonKind::Secondary, hot, radius);
        const Gdiplus::RectF box(fbTickRect_.X + boxPad, fbTickRect_.Y + (fbTickRect_.Height - boxS) / 2.0f, boxS, boxS);
        if (fbAttach_) {
            fillRoundRect(g, box, scaleF(2), COL_ACCENT);
            Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.8f));
            g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(5.5f), box.X + scaleF(4.5f), box.Y + scaleF(8));
            g.DrawLine(&tick, box.X + scaleF(4.5f), box.Y + scaleF(8), box.X + scaleF(8.5f), box.Y + scaleF(3));
        } else {
            strokeRoundRect(g, box, scaleF(2), hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
        }
        Gdiplus::StringFormat middleLeft;
        middleLeft.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        middleLeft.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        Gdiplus::SolidBrush ink(hot ? COL_TEXT : tint(COL_TEXT, 215));
        g.DrawString(tickWords, -1, &buttonFont,
                     Gdiplus::RectF(box.GetRight() + scaleF(7), fbTickRect_.Y, fbTickRect_.GetRight() - box.GetRight(),
                                    fbTickRect_.Height),
                     &middleLeft, &ink);
    }

    // ---- what goes along, Send, and what came of it
    g.DrawString(along.text.c_str(), -1, &smallFont, Gdiplus::RectF(left, alongY, wide, alongH), &lines, &dimBrush);
    const bool sending = fbState_ == FeedbackState::Sending;
    const bool ready = !sending &&
                       Feedback::fault(Chars::toUtf8(fbText_.text()), Chars::toUtf8(fbName_.text())) == Feedback::Fault::None;
    if (ready) {
        drawButton(g, fbSendRect_, L"Send", buttonFont, ButtonKind::Primary, isHot(hoverMain_, fbSendRect_), radius);
    } else {
        // nothing to send, or one on its way: its outline, as Edit ship
        // has without a ship
        strokeRoundRect(g, fbSendRect_, radius, COL_BORDER);
        g.DrawString(L"Send", -1, &buttonFont, fbSendRect_, &centred, &faintBrush);
    }
    std::wstring state;
    Gdiplus::Color stateInk = COL_TEXT_DIM;
    if (sending) {
        state = L"SENDING";
        // ...and once the debug folder goes up, how far it is
        if (fbUpTotal_ > 0) {
            state += L"  \u00B7  " + std::to_wstring(Feedback::megabytes(fbUpSent_)) + L" / " +
                     std::to_wstring(Feedback::megabytes(fbUpTotal_)) + L" MB";
        }
    } else if (fbState_ == FeedbackState::Answered) {
        // the message went and its debug folder did not: yellow, between
        // the green of all sent and the red of nothing
        const std::wstring folderNot = L"SENT - Debug folder not sent: ";
        switch (Feedback::shown(Feedback::outcome(fbStatus_), fbDebug_)) {
            case Feedback::Shown::Sent:
                state = L"SENT - Thank you";
                stateInk = COL_GREEN;
                break;
            case Feedback::Shown::DebugNoConnection:
                state = folderNot + L"no connection";
                stateInk = COL_YELLOW;
                break;
            case Feedback::Shown::DebugTooLarge:
                state = folderNot + L"too large";
                stateInk = COL_YELLOW;
                break;
            case Feedback::Shown::DebugFull:
                state = folderNot + L"the server is full";
                stateInk = COL_YELLOW;
                break;
            case Feedback::Shown::DebugTurnedDown:
                state = folderNot + L"turned down (" + std::to_wstring(fbDebugStatus_) + L")";
                stateInk = COL_YELLOW;
                break;
            case Feedback::Shown::DebugRefused:
                state = folderNot + L"refused";
                stateInk = COL_YELLOW;
                break;
            case Feedback::Shown::NoConnection:
                state = L"NOT SENT - No connection to Bedrock's server. Try again.";
                stateInk = COL_RED;
                break;
            case Feedback::Shown::Limited:
                state = L"NOT SENT - Too many messages. Try again later.";
                stateInk = COL_RED;
                break;
            case Feedback::Shown::Refused:
                state = L"NOT SENT - The server turned it down (" + std::to_wstring(fbStatus_) + L")";
                stateInk = COL_RED;
                break;
        }
    }
    if (!state.empty()) {
        // beside the button, on its middle; too long for one line there, the
        // state stands over what explains it
        const float stateX = fbSendRect_.GetRight() + scaleF(12), room = right - stateX;
        const Fitted fit = fitLines(g, state, textFont, room - scaleF(4), L" - ");
        const float stateH = heightOf(fit, textFont);
        Gdiplus::SolidBrush stateBrush(stateInk);
        g.DrawString(fit.text.c_str(), -1, &textFont,
                     Gdiplus::RectF(stateX, std::round(fbSendRect_.Y + (fbSendRect_.Height - stateH) / 2), room, stateH), &lines,
                     &stateBrush);
    }

    // ---- under the card: what to do first where Bedrock read something wrong
    const Fitted hint = fitLines(g, L"For a wrong reading, press Ctrl+Alt+S in the game first, then send with the debug "
                                    L"folder attached.",
                                 smallFont, wide - scaleF(4));
    // (its box reaches down to the page's foot rather than ending under the
    // last line: at 110 % the Linux build sets 12.1 px as 12, and the two
    // lines it measures come out a fraction short of Windows' two)
    const float hintY = card.GetBottom() + scaleF(12);
    g.DrawString(hint.text.c_str(), -1, &smallFont,
                 Gdiplus::RectF(left, hintY, wide, (std::max)(heightOf(hint, smallFont), (float)ch - hintY)), &lines,
                 &dimBrush);
}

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
    RECT desired = {0, 0, scale(SETTINGS_WIDTH), scale(SETTINGS_HEIGHT)};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU;
    AdjustWindowRectExForDpi(&desired, style, FALSE, 0, dpi_);
    settings_ = CreateWindowExW(0, L"BedrockSettings", L"Bedrock \u00B7 Settings", style, CW_USEDEFAULT, CW_USEDEFAULT,
                                desired.right - desired.left, desired.bottom - desired.top, hwnd_, nullptr, hInstance_,
                                nullptr);
    if (!settings_) {
        std::cerr << "[GUI] settings window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(settings_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    return true;
}

// Beside the main window where the screen has room - right, else left - so
// the window being recoloured stays in view
void MinerGUI::placeSettings() {
    if (headless_) {
        SetWindowPos(settings_, HWND_BOTTOM, -32000, -30000, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        return;
    }
    RECT main{}, mine{};
    GetWindowRect(hwnd_, &main);
    GetWindowRect(settings_, &mine);
    const int w = mine.right - mine.left, h = mine.bottom - mine.top;
    MONITORINFO mi = {sizeof(mi)};
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi)) return;
    int x = main.right + scale(8);
    if (x + w > mi.rcWork.right) x = main.left - w - scale(8);
    if (x < mi.rcWork.left) x = (int)mi.rcWork.right - w;
    x = (std::max)((int)mi.rcWork.left, x);
    int y = main.top;
    if (y + h > mi.rcWork.bottom) y = (int)mi.rcWork.bottom - h;
    y = (std::max)((int)mi.rcWork.top, y);
    SetWindowPos(settings_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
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
        placeSettings();
        ShowWindow(settings_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
        if (!headless_) {
            SetForegroundWindow(settings_);
            SetTimer(settings_, TIMER_SETTINGS_PULSE, 600, nullptr);
        }
        InvalidateRect(settings_, nullptr, TRUE);
    } else {
        endSettingsTyping(false);
        if (settingsDrag_ >= 0) {
            settingsDrag_ = -1;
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

void MinerGUI::paintSettingsTo(HDC hdc) {
    if (settings_) paintSettings(hdc);
}

// The overlay as it shows a rock, with made-up figures that bring every
// colour of it out: an ore looked for on its beat, a quality in each
// rarity's colour, the verdict. Drawn as drawCompactRock draws, at the
// overlay's text size; returns how tall that makes it.
float MinerGUI::drawOverlaySample(Gdiplus::Graphics& g, float width) {
    Gdiplus::Font massFont(&numeralFamily(), textF(26), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font lineFont(&textFamily(), textF(11), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font infoFont(&textFamily(), textF(10), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font labelFont(&textFamily(), textF(10), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font unitFont(&textFamily(), textF(7.5f), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(12), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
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
    drawButton(g, full, L"Full", buttonFont, ButtonKind::Secondary, false, scaleF(R_CONTROL));
    fillRoundRect(g, live, scaleF(R_CONTROL), tint(COL_GREEN, 34));
    strokeRoundRect(g, live, scaleF(R_CONTROL), tint(COL_GREEN, 170));
    {
        Gdiplus::SolidBrush ink(COL_GREEN);
        g.DrawString(L"Live on", -1, &buttonFont, live, &centred, &ink);
        Gdiplus::SolidBrush dot(settingsPulse_ ? COL_WANTED : tint(COL_WANTED, 110));
        g.FillEllipse(&dot, scaleF(5), scaleF(5), scaleF(5), scaleF(5));
    }
    const float buttonsLeft = live.X - scaleF(10);

    // the mass, big, and the ore after it
    const std::wstring mass = L"22,593";
    g.DrawString(mass.c_str(), -1, &massFont, Gdiplus::PointF(M + scaleF(4), scaleF(4)), &accentBrush);
    float x = M + scaleF(4) + widthOf(mass, massFont);
    g.DrawString(L"kg", -1, &infoFont, Gdiplus::RectF(x, scaleF(4) + textF(11), (std::max)(0.0f, buttonsLeft - x), textF(16)),
                 &oneLine, &faintBrush);
    x += widthOf(L"kg", infoFont);
    g.DrawString(L" \u00B7  QUANTAINIUM (RAW)", -1, &infoFont,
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
        put(L"RES", labelFont, faintBrush);
        put(L"18 %", infoFont, textBrush);
        fx += scaleF(10);
        put(L"INST", labelFont, faintBrush);
        put(L"2.40", infoFont, textBrush);
        fx += scaleF(10);
        put(L"41.20", infoFont, textBrush);
        put(L"SCU", labelFont, faintBrush);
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
            const float figureW = numberW + widthOf(L"SCU", unitFont) - scaleF(2);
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
            g.DrawString(L"SCU", -1, &unitFont,
                         Gdiplus::RectF(nx + numberW - scaleF(2), y + numberAsc - unitAsc, widthOf(L"SCU", unitFont) + scaleF(2),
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
    line(L"CAPABLE SOLO  \u00B7  RIGHT Helix II", lineFont, goodBrush);
    line(L"57\u201365 % laser power will hold charge steady", infoFont, textBrush);
    line(L"Without Surge approximately 92 %  \u00B7  Also capable - LEFT at 98 %", infoFont, faintBrush);
    // ...and the ship on the last line, the switch for the rows beside it
    y += scaleF(8);
    const Gdiplus::RectF rowsButton(width - M - scaleF(46), y - scaleF(4), scaleF(46), scaleF(22));
    drawButton(g, rowsButton, L"Rows", buttonFont, ButtonKind::Secondary, false, scaleF(R_CONTROL));
    {
        const float right = rowsButton.X - scaleF(4);
        float sx = M;
        g.DrawString(L"SHIP", -1, &labelFont, Gdiplus::RectF(sx, y, right - sx, textF(14)), &oneLine, &faintBrush);
        sx += widthOf(L"SHIP", labelFont) + scaleF(2);
        g.DrawString(L"Argo MOLE", -1, &infoFont, Gdiplus::RectF(sx, y, (std::max)(0.0f, right - sx), textF(14)), &oneLine,
                     &dimBrush);
        sx += widthOf(L"Argo MOLE", infoFont);
        g.DrawString(L"\u00B7  Helix I, Hofstede-S2, Helix II", -1, &infoFont,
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
    Gdiplus::Font headerFont(&textFamily(), scaleF(10), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font nameFont(&markFamily(), scaleF(14), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font infoFont(&textFamily(), scaleF(10), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font pctFont(&numeralFamily(), scaleF(15), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font badgeFont(&textFamily(), scaleF(8), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font wordFont(&textFamily(), scaleF(11), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font qualityFont(&numeralFamily(), scaleF(13), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font verdictFont(&textFamily(), scaleF(11), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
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
    g.DrawString(L"PROBABLE MATCHES", -1, &headerFont, Gdiplus::PointF(x0, y + scaleF(2)), &faintBrush);
    y += scaleF(26);

    // A signature of 7,110: three of the rare ores come near it
    const float rowH = scaleF(44), radius = scaleF(R_CONTROL);
    struct Match { const char* ore; const wchar_t* label; const wchar_t* info; float pct; };
    const Match matches[3] = {
        {"Taranite", L"Taranite  \u00D72", L"7,110  \u00B7  exact", 46.0f},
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
            const Gdiplus::RectF mark(markX, y + scaleF(8), widthOf(L"TARGET", badgeFont) + scaleF(10), scaleF(13));
            fillRoundRect(g, mark, mark.Height / 2, COL_WANTED);
            Gdiplus::SolidBrush ink(inkOn(COL_WANTED));
            g.DrawString(L"TARGET", -1, &badgeFont, mark, &centred, &ink);
        }
        // the second line: the value, how near, and the rarity in its colour
        g.DrawString(m.info, -1, &infoFont, Gdiplus::PointF(x0 + scaleF(30), y + scaleF(24)), &dimBrush);
        {
            Gdiplus::SolidBrush rarityBrush(rarity);
            const std::wstring words = L"  \u00B7  " + toW(rarityName(Rarity::Rare));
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
            std::wstring word = toW(rarityName(Rarity::Rare));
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
        g.DrawString(L"RARITY", -1, &headerFont, Gdiplus::PointF(x, y + scaleF(2)), &faintBrush);
        x += scaleF(70);
        const Rarity order[5] = {Rarity::Legendary, Rarity::Epic, Rarity::Rare, Rarity::Uncommon, Rarity::Common};
        for (Rarity r : order) {
            const std::wstring word = toW(rarityName(r));
            Gdiplus::SolidBrush brush(getRarityColor(r));
            g.DrawString(word.c_str(), -1, &wordFont, Gdiplus::PointF(x, y), &brush);
            x += widthOf(word, wordFont) + scaleF(12);
        }
        y += scaleF(22);
        x = x0;
        g.DrawString(L"QUALITY", -1, &headerFont, Gdiplus::PointF(x, y + scaleF(3)), &faintBrush);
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
    g.DrawString(L"BREAK ANALYSIS", -1, &headerFont, Gdiplus::PointF(x0, y), &faintBrush);
    y += scaleF(17);
    const struct { const wchar_t* words; Gdiplus::Color colour; } verdicts[3] = {
        {L"CAPABLE SOLO", COL_GREEN},
        {L"2 LASERS REQUIRED", COL_YELLOW},
        {L"LASER CANNOT BREAK DEPOSIT", COL_RED},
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

void MinerGUI::paintSettings(HDC hdc) {
    RECT rc;
    GetClientRect(settings_, &rc);
    const int cw = rc.right, ch = rc.bottom;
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

        Gdiplus::Font markFont(&markFamily(), scaleF(21), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font subFont(&textFamily(), scaleF(9), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font smallFont(&textFamily(), scaleF(10), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font chipFont(&markFamily(), scaleF(12), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font visionFont(&markFamily(), scaleF(11), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font rowFont(&textFamily(), scaleF(12), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font hexFont(&numeralFamily(), scaleF(11), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font nameFont(&markFamily(), scaleF(14), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font noteFont(&textFamily(), scaleF(10), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font labelFont(&textFamily(), scaleF(11), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font valueFont(&numeralFamily(), scaleF(12), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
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
        g.DrawString(L"Settings", -1, &markFont, Gdiplus::PointF(M + scaleF(14), (float)scale(8)), &textBrush);
        g.DrawString(L"Colours of all windows and the overlay, overlay display, "
                     L"and Bedrock on a phone  \u00B7  Changes apply immediately",
                     -1, &subFont, Gdiplus::PointF(M + scaleF(15), (float)scale(36)), &dimBrush);
        // The box that shares rock scans (RockScans), drawn as the Refinery
        // window draws its own: a quiet button carrying its tick, at the top
        // right. Only where the build can share.
        if (rockShareAvailable_) {
            const wchar_t* label = L"Share rock scans";
            Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::StringFormat leftMid;
            leftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            leftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            const float boxS = scaleF(11), pad = scaleF(10);
            const float bw = pad + boxS + scaleF(7) + widthOf(label, buttonFont) + pad;
            const Gdiplus::RectF b((float)cw - M - bw, (float)scale(14), bw, scaleF(28));
            const bool hot = isHot(hoverSettings_, b);
            drawButton(g, b, L"", buttonFont, ButtonKind::Secondary, hot, scaleF(R_CONTROL));
            const Gdiplus::RectF box(b.X + pad, b.Y + (b.Height - boxS) / 2.0f, boxS, boxS);
            if (rockShareOn_) {
                fillRoundRect(g, box, scaleF(2), COL_ACCENT);
                Gdiplus::Pen tick(COL_ACCENT_INK, scaleF(1.8f));
                g.DrawLine(&tick, box.X + scaleF(2.5f), box.Y + scaleF(5.5f), box.X + scaleF(4.5f), box.Y + scaleF(8));
                g.DrawLine(&tick, box.X + scaleF(4.5f), box.Y + scaleF(8), box.X + scaleF(8.5f), box.Y + scaleF(3));
            } else {
                strokeRoundRect(g, box, scaleF(2), hot ? COL_TEXT_DIM : COL_TEXT_FAINT);
            }
            Gdiplus::SolidBrush ink(hot ? COL_TEXT : tint(COL_TEXT, 215));
            g.DrawString(label, -1, &buttonFont, Gdiplus::RectF(box.GetRight() + scaleF(7), b.Y, b.GetRight() - box.GetRight(), b.Height),
                         &leftMid, &ink);
            settingsHits_.push_back({b, 9, 0});
        }

        const float leftX = M, leftW = scaleF(440);
        // ...and the phone's column at the right edge, PHONE_COLUMN wide
        const float phoneX = (float)cw - M - scaleF(PHONE_COLUMN);
        const float rightX = leftX + leftW + scaleF(20), rightW = phoneX - scaleF(20) - rightX;
        const auto card = [&](const Gdiplus::RectF& r) {
            fillRoundRect(g, r, scaleF(R_CARD), COL_CARD);
            cardLight(g, r, scaleF(R_CARD), scaleF(44));
            cardEdge(g, r, scaleF(R_CARD));
        };
        const float ix = leftX + scaleF(16), iw = leftW - scaleF(32);

        // A slider: its name, the track - a strip of what it would make, in
        // slices - the knob, and the figure. `paint` gives the colour along
        // the track; without it the track is plain and filled to the knob.
        const auto slider = [&](int which, const wchar_t* label, float sy, double at, const std::wstring& value,
                                const std::function<Gdiplus::Color(double)>& paint, const Gdiplus::Color& knob) {
            const float labelW = scaleF(80), valueW = scaleF(52);
            g.DrawString(label, -1, &labelFont, Gdiplus::PointF(ix, sy + scaleF(3)), &dimBrush);
            const Gdiplus::RectF track(ix + labelW, sy + scaleF(7), iw - labelW - valueW, scaleF(8));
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
            g.DrawString(value.c_str(), -1, &valueFont, Gdiplus::RectF(ix, sy + scaleF(2), iw, scaleF(18)), &rightAlign,
                         &textBrush);
            // what takes the click: the track and a little round it, so the
            // knob at either end is easy to catch
            settingsHits_.push_back({grab, 4, which});
        };

        // ---- the colours ----
        const float top = scaleF(60);
        card(Gdiplus::RectF(leftX, top, leftW, scaleF(468)));
        float y = top + scaleF(12);
        g.DrawString(L"COLOURS", -1, &smallFont, Gdiplus::PointF(ix, y), &faintBrush);
        g.DrawString(L"For colour blindness or personal preference", -1, &subFont, Gdiplus::RectF(ix, y + scaleF(1), iw, scaleF(14)),
                     &rightAlign, &faintBrush);
        y += scaleF(22);
        // the sets, a button each; Own once there is something of one's own
        {
            float x = ix;
            const int inUse = (int)colours_.set;
            for (int s = 0; s < (int)Colours::Set::COUNT; s++) {
                if (s == (int)Colours::Set::Own && !colours_.ownKept) continue;
                const Gdiplus::RectF chip(x, y, widthOf(SET_NAMES[s], chipFont) + scaleF(18), scaleF(26));
                drawButton(g, chip, SET_NAMES[s], chipFont, s == inUse ? ButtonKind::Selected : ButtonKind::Secondary,
                           isHot(hoverSettings_, chip), scaleF(R_CONTROL));
                settingsHits_.push_back({chip, 0, s});
                x += chip.Width + scaleF(6);
            }
            y += scaleF(34);
            g.DrawString(SET_USES[inUse], -1, &noteFont, Gdiplus::RectF(ix, y, iw, scaleF(30)), nullptr, &dimBrush);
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
                g.DrawString(COLOUR_NAMES[role], -1, &rowFont, Gdiplus::PointF(rx + scaleF(22), ry + scaleF(3)), &nameBrush);
                g.DrawString(toW(Colours::hex(scheme[role])).c_str(), -1, &hexFont,
                             Gdiplus::RectF(rx, ry + scaleF(5), rw - scaleF(14), scaleF(16)), &rightAlign, &faintBrush);
                settingsHits_.push_back({row, 1, role});
            };
            g.DrawString(L"RARITY", -1, &smallFont, Gdiplus::PointF(ix, y), &faintBrush);
            g.DrawString(L"MEANING", -1, &smallFont, Gdiplus::PointF(ix + colW, y), &faintBrush);
            y += scaleF(18);
            for (int i = 0; i < 5; i++) {
                colourRow(Colours::Legendary + i, ix, y + i * scaleF(26), colW);
                colourRow(Colours::Highlight + i, ix + colW, y + i * scaleF(26), colW);
            }
            y += 5 * scaleF(26) + scaleF(6);
            g.DrawString(L"WINDOW", -1, &smallFont, Gdiplus::PointF(ix, y), &faintBrush);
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
            g.DrawString(COLOUR_NAMES[role], -1, &nameFont, Gdiplus::PointF(ix + scaleF(38), y + scaleF(4)), &nameBrush);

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
                const std::wstring words = L"Bedrock's colour";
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
            g.DrawString(COLOUR_USES[role], -1, &noteFont, Gdiplus::RectF(ix, y, iw, scaleF(16)), nullptr, &dimBrush);
            y += scaleF(24);

            const Colours::Hsl hsl = settingsHsl_;
            double lo, hi;
            lightnessRange(role, lo, hi);
            // the hue's strip in full colour whatever the colour is now - a
            // grey's would be grey from end to end
            const double showS = (std::max)(hsl.s, 0.5), showL = std::clamp(hsl.l, 0.3, 0.75);
            wchar_t figure[32];
            std::swprintf(figure, 32, L"%d\u00B0", (int)std::lround(hsl.h) % 360);
            slider(SLIDE_HUE, L"Hue", y, hsl.h / 360.0, figure,
                   [&](double t) { return colourOf(Colours::fromHsl({t * 360.0, showS, showL})); }, c);
            y += scaleF(28);
            std::swprintf(figure, 32, L"%d %%", (int)std::lround(hsl.s * 100));
            slider(SLIDE_SATURATION, L"Saturation", y, hsl.s, figure,
                   [&](double t) { return colourOf(Colours::fromHsl({hsl.h, t, std::clamp(hsl.l, 0.2, 0.8)})); }, c);
            y += scaleF(28);
            std::swprintf(figure, 32, L"%d %%", (int)std::lround(hsl.l * 100));
            slider(SLIDE_LIGHTNESS, L"Lightness", y, (hsl.l - lo) / (std::max)(1e-6, hi - lo), figure,
                   [&](double t) { return colourOf(Colours::fromHsl({hsl.h, hsl.s, lo + t * (hi - lo)})); }, c);
        }

        // ---- the overlay ----
        {
            const float otop = top + scaleF(468) + scaleF(12);
            card(Gdiplus::RectF(leftX, otop, leftW, scaleF(128)));
            float oy = otop + scaleF(12);
            g.DrawString(L"OVERLAY", -1, &smallFont, Gdiplus::PointF(ix, oy), &faintBrush);
            g.DrawString(L"On the overlay: drag its corner, or use Ctrl + and Ctrl -", -1, &subFont,
                         Gdiplus::RectF(ix, oy + scaleF(1), iw, scaleF(14)), &rightAlign, &faintBrush);
            oy += scaleF(24);
            wchar_t figure[32];
            std::swprintf(figure, 32, L"%d %%", overlayOpacity_);
            slider(SLIDE_OPACITY, L"Opacity", oy,
                   (overlayOpacity_ - OVERLAY_OPACITY_MIN) / (double)(100 - OVERLAY_OPACITY_MIN), figure, nullptr, COL_TEXT);
            oy += scaleF(28);
            std::swprintf(figure, 32, L"%d %%", (int)std::lround(overlayText_ * 100));
            slider(SLIDE_TEXT, L"Text size", oy, (overlayText_ - OVERLAY_TEXT_MIN) / (OVERLAY_TEXT_MAX - OVERLAY_TEXT_MIN),
                   figure, nullptr, COL_TEXT);
            oy += scaleF(28);
            std::swprintf(figure, 32, L"%d %%", (int)std::lround(overlayZoom_ * 100));
            slider(SLIDE_SIZE, L"Size", oy, (overlayZoom_ - OVERLAY_ZOOM_MIN) / (OVERLAY_ZOOM_MAX - OVERLAY_ZOOM_MIN), figure,
                   nullptr, COL_TEXT);
        }
        g.DrawString(L"Esc to close", -1, &subFont, Gdiplus::PointF(ix, (float)ch - scaleF(22)), &faintBrush);

        // ---- the phone or tablet ----
        {
            const float pw = scaleF(PHONE_COLUMN);
            const float pbottom = top + scaleF(468) + scaleF(12) + scaleF(128);
            card(Gdiplus::RectF(phoneX, top, pw, pbottom - top));
            const float qx = phoneX + scaleF(16), qw = pw - scaleF(32);
            float py = top + scaleF(12);
            g.DrawString(L"PHONE OR TABLET", -1, &smallFont, Gdiplus::PointF(qx, py), &faintBrush);
            py += scaleF(22);
            // off, to look at, to use as well - picked as the colour sets are
            const int mode = phoneOn_ ? (phoneControl_ ? 2 : 1) : 0;
            {
                static const wchar_t* const MODES[3] = {L"Off", L"View", L"Control"};
                float x = qx;
                for (int v = 0; v < 3; v++) {
                    const Gdiplus::RectF chip(x, py, widthOf(MODES[v], chipFont) + scaleF(24), scaleF(26));
                    drawButton(g, chip, MODES[v], chipFont, v == mode ? ButtonKind::Selected : ButtonKind::Secondary,
                               isHot(hoverSettings_, chip), scaleF(R_CONTROL));
                    settingsHits_.push_back({chip, 6, v});
                    x += chip.Width + scaleF(6);
                }
            }
            py += scaleF(36);
            const wchar_t* modeWords[3] = {
                L"The overlay or the full window in the browser of a phone "
                L"or tablet on your network. No installation required.",
                L"The overlay or the full window in the browser of a phone or tablet "
                L"on your network. No installation required, view only.",
                L"The overlay or the full window in the browser of a phone or tablet on "
                L"your network. No installation required, a tap works like a click."};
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
                g.DrawString(L"Scan with the phone's camera. The phone must be on the same network as this PC.", -1,
                             &noteFont, Gdiplus::RectF(qx, py, qw, scaleF(30)), nullptr, &dimBrush);
                py += scaleF(34);
                g.DrawString(toW(address).c_str(), -1, &hexFont, Gdiplus::RectF(qx, py, qw, scaleF(32)), nullptr,
                             &textBrush);
                py += scaleF(36);
                // the address to send on, and a new one that shuts out
                // every device that has the old
                {
                    const wchar_t* copyWords = phoneCopied_ ? L"Copied" : L"Copy address";
                    const Gdiplus::RectF copy(qx, py, widthOf(copyWords, chipFont) + scaleF(18), scaleF(24));
                    drawButton(g, copy, copyWords, chipFont, ButtonKind::Secondary, isHot(hoverSettings_, copy),
                               scaleF(R_CONTROL));
                    settingsHits_.push_back({copy, 7, 0});
                    const wchar_t* newWords = L"New address";
                    const Gdiplus::RectF fresh(copy.X + copy.Width + scaleF(6), py,
                                               widthOf(newWords, chipFont) + scaleF(18), scaleF(24));
                    drawButton(g, fresh, newWords, chipFont, ButtonKind::Ghost, isHot(hoverSettings_, fresh),
                               scaleF(R_CONTROL));
                    settingsHits_.push_back({fresh, 8, 0});
                }
                py += scaleF(34);
                const int watching = phone_ ? phone_->watching() : 0;
                std::wstring who = watching == 0   ? L"No devices connected"
                                   : watching == 1 ? L"1 device connected"
                                                   : std::to_wstring(watching) + L" devices connected";
                Gdiplus::SolidBrush whoBrush(watching > 0 ? COL_GREEN : COL_TEXT_FAINT);
                g.DrawString(who.c_str(), -1, &labelFont, Gdiplus::PointF(qx, py), &whoBrush);
                if (phoneControl_) {
                    py += scaleF(24);
                    g.DrawString(L"Long press is a right click.", -1,
                                 &noteFont, Gdiplus::RectF(qx, py, qw, scaleF(30)), nullptr, &dimBrush);
                }
            } else if (phoneOn_) {
                // on, and no address to give: why not
                const std::wstring why = !phoneError_.empty()
                    ? L"Could not start: " + toW(phoneError_) + L""
                    : L"No network address reachable from a phone";
                Gdiplus::SolidBrush whyBrush(!phoneError_.empty() ? COL_RED : COL_YELLOW);
                g.DrawString(why.c_str(), -1, &noteFont, Gdiplus::RectF(qx, py, qw, scaleF(60)), nullptr, &whyBrush);
            } else {
                // off: where the code will be
                const Gdiplus::RectF where(qx, py, qw, qw);
                strokeRoundRect(g, where, scaleF(R_CONTROL), COL_BORDER);
                g.DrawString(L"When switched on, the code to scan\nwith the phone appears here.", -1, &noteFont, where, &centred,
                             &faintBrush);
            }
#ifdef _WIN32
            const std::wstring firewall =
                L"If Windows asks whether Bedrock may use the network, allow it for private networks.";
#else
            const std::wstring firewall = L"A firewall on this PC must allow incoming connections on port " +
                                          std::to_wstring(phone_ && phone_->running() ? phone_->port() : phonePort_) +
                                          L".";
#endif
            g.DrawString(firewall.c_str(), -1, &subFont, Gdiplus::RectF(qx, pbottom - scaleF(40), qw, scaleF(30)), nullptr,
                         &faintBrush);
        }

        // ---- the preview, and how it is seen ----
        {
            g.DrawString(L"PREVIEW", -1, &smallFont, Gdiplus::PointF(rightX, top + scaleF(4)), &faintBrush);
            float x = rightX + rightW;
            for (int v = (int)Colours::Vision::COUNT - 1; v >= 0; v--) {
                const float vw = widthOf(VISION_NAMES[v], visionFont) + scaleF(14);
                x -= vw;
                const Gdiplus::RectF chip(x, top, vw, scaleF(22));
                drawButton(g, chip, VISION_NAMES[v], visionFont, v == settingsVision_ ? ButtonKind::Selected : ButtonKind::Ghost,
                           isHot(hoverSettings_, chip), scaleF(R_CONTROL));
                settingsHits_.push_back({chip, 5, v});
                x -= scaleF(4);
            }
            g.DrawString(L"Seen with", -1, &subFont, Gdiplus::RectF(rightX, top + scaleF(5), x - rightX - scaleF(4), scaleF(14)),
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
                if (settingsVision_ > 0) words = L"With " + std::wstring(VISION_WORDS[settingsVision_]) + L", ";
                if (alike <= flat) {
                    words += std::wstring(COLOUR_NAMES[a]) + L" and " + COLOUR_NAMES[b] + L" look almost identical.";
                } else {
                    words += std::wstring(COLOUR_NAMES[plain]) + L" looks almost like plain text.";
                }
                if (settingsVision_ > 0 && (int)colours_.set != settingsVision_) {
                    words += L" The " + std::wstring(SET_NAMES[settingsVision_]) + L" set is designed for this.";
                }
                Gdiplus::SolidBrush cautionBrush(COL_YELLOW);
                g.DrawString(words.c_str(), -1, &noteFont,
                             Gdiplus::RectF(rightX, (float)ch - scaleF(30), rightW, scaleF(28)), nullptr, &cautionBrush);
            }
        }
    }
    BitBlt(hdc, 0, 0, cw, ch, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

LRESULT CALLBACK MinerGUI::SettingsProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->handleSettingsMessage(hwnd, uMsg, wParam, lParam);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

LRESULT MinerGUI::handleSettingsMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    // A slider let go of, or taken away mid-drag (Alt+Tab): what it is set
    // to is written, once
    const auto letGo = [&]() {
        const int was = settingsDrag_;
        settingsDrag_ = -1;
        if (was <= SLIDE_LIGHTNESS) saveColours();
        else if (!headless_) saveWindowPlace();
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
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            endSettingsTyping(false);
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
            return 0;
        }
        case WM_CHAR: {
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
            break;
        case WM_CLOSE:
            if (settingsVisible_) toggleSettings();
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

// ---------------------------------------------------------------------------
// Plugins (PluginHost.h): a window of their own. With no plugin open it
// lists them - those installed and those the server offers - and with one
// open it is that plugin's: the pieces it draws (Plugins::UiItem), laid out
// top to bottom in the app's own look. The list is made of the same pieces,
// so one routine draws both.
// ---------------------------------------------------------------------------

LRESULT CALLBACK MinerGUI::PluginsProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_guiInstance) return g_guiInstance->handlePluginsMessage(hwnd, uMsg, wParam, lParam);
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

bool MinerGUI::createPlugins() {
    if (plugins_) return true;
    RECT desired = {0, 0, scale(PLUGINS_WIDTH), scale(PLUGINS_HEIGHT)};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
    AdjustWindowRectExForDpi(&desired, style, FALSE, 0, dpi_);
    plugins_ = CreateWindowExW(0, L"BedrockPlugins", L"Bedrock \u00B7 Plugins", style, CW_USEDEFAULT, CW_USEDEFAULT,
                               desired.right - desired.left, desired.bottom - desired.top, hwnd_, nullptr, hInstance_,
                               nullptr);
    if (!plugins_) {
        std::cerr << "[GUI] plugins window failed: " << GetLastError() << std::endl;
        return false;
    }
    BOOL darkMode = TRUE;
    DwmSetWindowAttribute(plugins_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &darkMode, sizeof(darkMode));
    placePlugins();
    return true;
}

void MinerGUI::placePlugins() {
    if (headless_) {
        SetWindowPos(plugins_, HWND_BOTTOM, -32000, -29000, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        return;
    }
    // To the right of the main window, like the Blueprints, or to its left
    // where the screen ends
    RECT main, mine;
    GetWindowRect(hwnd_, &main);
    GetWindowRect(plugins_, &mine);
    const int w = mine.right - mine.left, h = mine.bottom - mine.top;
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfo(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    int x = main.right + scale(8);
    if (x + w > mi.rcWork.right) x = (std::max)((int)mi.rcWork.left, (int)main.left - w - scale(8));
    int y = main.top;
    if (y + h > mi.rcWork.bottom) y = (std::max)((int)mi.rcWork.top, (int)mi.rcWork.bottom - h);
    SetWindowPos(plugins_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void MinerGUI::togglePlugins() {
    if (!plugins_ && !createPlugins()) return;
    pluginsVisible_ = !pluginsVisible_;
    if (pluginsVisible_) {
        // the server's list, once per start: what it offers changes seldom
        if (!pluginsAsked_ && pluginAction_) {
            pluginsAsked_ = true;
            pluginAction_("", "refresh");
        }
        refreshPluginView(false);
        placePlugins();
        ShowWindow(plugins_, headless_ ? SW_SHOWNOACTIVATE : SW_SHOW);
        InvalidateRect(plugins_, nullptr, TRUE);
    } else {
        endPluginTyping(false);
        ShowWindow(plugins_, SW_HIDE);
    }
    if (btnPlugins_) InvalidateRect(btnPlugins_, nullptr, FALSE);   // the piece, amber while it is open
}

void MinerGUI::openPlugin(const std::string& id) {
    endPluginTyping(false);
    pluginShown_ = id;
    pluginScroll_ = 0;
    if (!pluginsVisible_) {
        togglePlugins();
    } else {
        refreshPluginView(false);
        if (plugins_) {
            if (!headless_) SetForegroundWindow(plugins_);
            InvalidateRect(plugins_, nullptr, TRUE);
        }
    }
}

// The main window's page of them, right of the rail: the list, or one
// plugin's own (`id`)
void MinerGUI::showPluginPage(const std::string& id) {
    closeOtherSheets(pluginPage_);   // the scan page's lists and cards go
    endPluginTyping(false);
    if (!(pluginPage_ && pluginShown_ == id)) pluginScroll_ = 0;
    pluginPage_ = true;
    gearPage_ = false;   // (one page at a time)
    leaveFeedbackPage();
    pluginShown_ = id;
    // the server's list, once per start, as the window of their own has it
    if (!pluginsAsked_ && pluginAction_) {
        pluginsAsked_ = true;
        pluginAction_("", "refresh");
    }
    refreshPluginView(false);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::setPlugins(std::vector<PluginEntry> list, const std::string& serverNote) {
    pluginList_ = std::move(list);
    pluginServerNote_ = serverNote;
    // a plugin open that is gone: back to the list
    if (!pluginShown_.empty() &&
        std::none_of(pluginList_.begin(), pluginList_.end(),
                     [&](const PluginEntry& e) { return e.id == pluginShown_ && e.installed; })) {
        pluginShown_.clear();
        pluginScroll_ = 0;
    }
    if (pluginsVisible_ || pluginPage_) {
        refreshPluginView(false);
        if (plugins_ && pluginsVisible_) InvalidateRect(plugins_, nullptr, FALSE);
    }
    railRepaint();   // the rail lists them
}

void MinerGUI::pluginChanged(const std::string& id) {
    if (!(pluginsVisible_ || pluginPage_) || id != pluginShown_) return;
    refreshPluginView(false);
    if (plugins_ && pluginsVisible_) InvalidateRect(plugins_, nullptr, FALSE);
    if (pluginPage_ && hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::setPluginNote(const std::string& id, const std::string& note) {
    pluginNote_ = note;
    pluginNoteId_ = id;
    pluginNoteAt_ = std::chrono::steady_clock::now();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool MinerGUI::pluginNoteShowing() const {
    return !pluginNote_.empty() && std::chrono::steady_clock::now() - pluginNoteAt_ < std::chrono::seconds(60);
}

void MinerGUI::pluginStateForShot(const std::string& id, const std::vector<std::string>& open,
                                  const std::map<std::string, int>& picks,
                                  const std::map<std::string, std::string>& typed) {
    Plugins::UiState& state = pluginUi_[id];
    state.open = std::set<std::string>(open.begin(), open.end());
    state.picks = picks;
    state.typed = typed;
    if (pluginShown_ == id) refreshPluginView(false);
    if (plugins_) InvalidateRect(plugins_, nullptr, TRUE);
    if (pluginPage_ && hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

// What the window shows anew: the list, or the plugin's own draw. A click
// is answered by the draw it happens in - the part of the window above the
// button is drawn before the plugin hears of it - so after one, the plugin
// draws a second time, and that is what shows.
void MinerGUI::refreshPluginView(bool twice) {
    if (pluginShown_.empty()) {
        pluginCurrent_.title = "Plugins";
        int installed = 0, offered = 0;
        for (const auto& e : pluginList_) {
            if (e.installed) installed++;
            else if (!e.offered.empty()) offered++;
        }
        pluginCurrent_.subtitle = (installed ? std::to_string(installed) + " installed" : std::string("None installed")) +
                                  (offered ? "  \u00B7  " + std::to_string(offered) + " available" : std::string());
        pluginCurrent_.items = pluginListPieces();
        return;
    }
    if (!pluginView_) return;
    Plugins::UiState& state = pluginUi_[pluginShown_];
    pluginCurrent_ = pluginView_(pluginShown_, state);
    if (twice) pluginCurrent_ = pluginView_(pluginShown_, state);
}

// The list, as pieces: a card for each plugin installed, then those the
// server has that are not
std::vector<Plugins::UiItem> MinerGUI::pluginListPieces() {
    using Plugins::UiItem;
    std::vector<UiItem> out;
    auto text = [&](const std::string& t, UiItem::Tone tone = UiItem::Tone::Plain) {
        UiItem i;
        i.kind = UiItem::Kind::Text;
        i.text = t;
        i.tone = tone;
        out.push_back(i);
    };
    auto heading = [&](const std::string& t) {
        UiItem i;
        i.kind = UiItem::Kind::Heading;
        i.text = t;
        out.push_back(i);
    };
    const bool armedFresh = std::chrono::steady_clock::now() - pluginRemoveAt_ < std::chrono::seconds(5);

    heading("INSTALLED");
    bool any = false;
    for (const auto& e : pluginList_) {
        if (!e.installed) continue;
        any = true;
        UiItem card;
        card.kind = UiItem::Kind::Card;
        card.id = "p:" + e.id;
        card.text = e.name;
        card.value = e.version + (e.description.empty() ? std::string() : "  \u00B7  " + e.description);
        card.open = true;
        const bool newer = !e.offered.empty() && Plugins::olderVersion(e.version, e.offered);
        if (!e.problem.empty()) {
            card.chip = e.problem.substr(0, e.problem.find(" - "));
            card.tone = UiItem::Tone::Bad;
        } else if (!e.error.empty()) {
            card.chip = "STOPPED";
            card.tone = UiItem::Tone::Bad;
        } else if (e.historyAll > 0) {
            card.chip = "READING LOGS";
            card.tone = UiItem::Tone::Warn;
        } else if (newer) {
            card.chip = "UPDATE " + e.offered;
            card.tone = UiItem::Tone::Warn;
        } else {
            card.chip = "RUNNING";
            card.tone = UiItem::Tone::Good;
        }
        out.push_back(card);
        if (!e.problem.empty()) {
            const size_t dash = e.problem.find(" - ");
            text(dash == std::string::npos ? e.problem : e.problem.substr(dash + 3), UiItem::Tone::Bad);
        } else if (!e.error.empty()) {
            text("Stopped by an error - " + e.error, UiItem::Tone::Bad);
        } else if (e.historyAll > 0) {
            UiItem bar;
            bar.kind = UiItem::Kind::Progress;
            bar.fraction = (double)e.historyDone / (double)e.historyAll;
            bar.text = "Reading older game logs  \u00B7  " + std::to_string(e.historyDone) + " of " +
                       std::to_string(e.historyAll);
            out.push_back(bar);
        }
        UiItem buttons;
        buttons.kind = UiItem::Kind::Buttons;
        auto button = [&](const std::string& id, const std::string& label, const std::string& kind) {
            buttons.optionIds.push_back(id);
            buttons.options.push_back(label);
            buttons.kinds.push_back(kind);
        };
        if (e.running) button("open:" + e.id, "Open", "primary");
        if (e.busy) {
            button("", "Installing...", "plain");
        } else if (newer && (e.offeredNeeds.empty() || !Plugins::olderVersion(BEDROCK_VERSION, e.offeredNeeds))) {
            button("install:" + e.id, "Update to " + e.offered, e.running ? "plain" : "primary");
        }
        if (!e.running && e.problem.empty()) button("restart:" + e.id, "Start again", "plain");
        const bool armed = pluginRemoveArmed_ == e.id && armedFresh;
        button("remove:" + e.id, armed ? "Click again to remove" : "Remove", "danger");
        out.push_back(buttons);
        UiItem end;
        end.kind = UiItem::Kind::CardEnd;
        out.push_back(end);
    }
    if (!any) text("No plugins installed", UiItem::Tone::Dim);

    heading("AVAILABLE");
    bool offeredAny = false;
    for (const auto& e : pluginList_) {
        if (e.installed || e.offered.empty()) continue;
        offeredAny = true;
        UiItem card;
        card.kind = UiItem::Kind::Card;
        card.id = "o:" + e.id;
        card.text = e.name;
        card.value = e.offered + (e.offeredText.empty() ? std::string() : "  \u00B7  " + e.offeredText);
        card.open = true;
        const bool tooNew = !e.offeredNeeds.empty() && Plugins::olderVersion(BEDROCK_VERSION, e.offeredNeeds);
        if (tooNew) {
            card.chip = "NEEDS BEDROCK " + e.offeredNeeds;
            card.tone = UiItem::Tone::Warn;
        }
        out.push_back(card);
        UiItem buttons;
        buttons.kind = UiItem::Kind::Buttons;
        if (e.busy) {
            buttons.optionIds.push_back("");
            buttons.options.push_back("Installing...");
            buttons.kinds.push_back("plain");
        } else if (!tooNew) {
            buttons.optionIds.push_back("install:" + e.id);
            buttons.options.push_back("Install");
            buttons.kinds.push_back("primary");
        } else {
            text("Update Bedrock to install it", UiItem::Tone::Dim);
        }
        if (!buttons.options.empty()) out.push_back(buttons);
        UiItem end;
        end.kind = UiItem::Kind::CardEnd;
        out.push_back(end);
    }
    if (!pluginServerNote_.empty()) {
        text(pluginServerNote_, UiItem::Tone::Dim);
    } else if (!offeredAny) {
        text("No other plugins available", UiItem::Tone::Dim);
    }
    UiItem again;
    again.kind = UiItem::Kind::Buttons;
    again.optionIds.push_back("refresh");
    again.options.push_back("Check again");
    again.kinds.push_back("plain");
    out.push_back(again);
    return out;
}

float MinerGUI::paintPluginPieces(Gdiplus::Graphics& g, const std::vector<Plugins::UiItem>& items, int cw, float top,
                                  bool draw, std::vector<float>& cardEnds, float stopBelow) {
    using Plugins::UiItem;
    Gdiplus::Font nameFont(&markFamily(), scaleF(Type::STRONG), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font headFont(&textFamily(), scaleF(Type::LABEL), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font bodyFont(&textFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font chipFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::Font numFont(&numeralFamily(), scaleF(Type::NUMBER), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
    Gdiplus::StringFormat centre;
    centre.SetAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    centre.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::StringFormat oneLine;
    oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::StringFormat rightLine;
    rightLine.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    rightLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    // ...and the same two broken into lines, for a title or a label that
    // does not fit on one: on a 480 px page a cut loses the end of a name
    Gdiplus::StringFormat lines;
    lines.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    lines.SetTrimming(Gdiplus::StringTrimmingNone);
    Gdiplus::StringFormat rightLines;
    rightLines.SetAlignment(Gdiplus::StringAlignmentFar);
    rightLines.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    rightLines.SetTrimming(Gdiplus::StringTrimmingNone);

    const float M = (float)scale(MARGIN);
    const float right = (float)cw - M;
    const float padX = scaleF(14);
    const float left = M + padX, edge = right - padX;
    // a colour for a tone, `plain` where it has none
    auto toneColour = [&](UiItem::Tone t, const Gdiplus::Color& plain) {
        switch (t) {
            case UiItem::Tone::Good: return COL_GREEN;
            case UiItem::Tone::Warn: return COL_YELLOW;
            case UiItem::Tone::Bad: return COL_RED;
            case UiItem::Tone::Dim: return COL_TEXT_FAINT;
            default: return plain;
        }
    };
    auto width = [&](const std::wstring& t, const Gdiplus::Font& f) {
        Gdiplus::RectF w;
        g.MeasureString(t.c_str(), -1, &f, Gdiplus::PointF(0, 0), &w);
        return w.Width;
    };
    // A text in lines `room` wide, broken where its parts meet (fitLines):
    // the measuring and the drawing both ask, so the rows, the card ends
    // and the scrolling agree
    auto fit = [&](const std::wstring& t, const Gdiplus::Font& f, float room) { return fitLines(g, t, f, room); };
    auto hit = [&](const Gdiplus::RectF& r, int kind, const std::string& id, int value) {
        if (draw) pluginHits_.push_back({r, kind, id, value});
    };
    float y = top;
    size_t card = 0;          // the cards met so far
    bool inOpen = false;      // inside an open card
    auto closeCard = [&]() {
        if (!inOpen) return;
        y += scaleF(8);
        if (!draw) {
            if (cardEnds.size() < card) cardEnds.resize(card, y);
            cardEnds[card - 1] = y;
        }
        y += scaleF(12);
        inOpen = false;
    };
    for (size_t n = 0; n < items.size(); n++) {
        const UiItem& it = items[n];
        // what lies below the pane is not drawn: the measuring knows its height
        if (draw && y > stopBelow) break;
        switch (it.kind) {
            case UiItem::Kind::Heading: {
                closeCard();
                if (y > top) y += scaleF(10);
                if (draw) {
                    const std::wstring t = toW(it.text);
                    g.DrawString(t.c_str(), -1, &headFont, Gdiplus::PointF(left, y), &faintBrush);
                }
                y += scaleF(28);
                break;
            }
            case UiItem::Kind::Text: {
                const std::wstring t = toW(it.text);
                Gdiplus::RectF box(left, y, edge - left, scaleF(2000)), measured;
                g.MeasureString(t.c_str(), -1, &bodyFont, box, nullptr, &measured);
                if (draw) {
                    Gdiplus::SolidBrush ink(toneColour(it.tone, COL_TEXT_DIM));
                    g.DrawString(t.c_str(), -1, &bodyFont, box, nullptr, &ink);
                }
                y += measured.Height + scaleF(6);
                break;
            }
            case UiItem::Kind::Tabs:
            case UiItem::Kind::Chips: {
                const bool tabs = it.kind == UiItem::Kind::Tabs;
                const Gdiplus::Font& font = tabs ? buttonFont : chipFont;
                const float h = scaleF(tabs ? 28 : 22);
                float x = left;
                for (size_t k = 0; k < it.options.size(); k++) {
                    const std::wstring label = toW(it.options[k]);
                    const float w = width(label, font) + scaleF(tabs ? 28 : 20);
                    if (x > left && x + w > edge) {
                        x = left;
                        y += h + scaleF(6);
                    }
                    const Gdiplus::RectF box(x, y, w, h);
                    if (draw) {
                        const bool hot = isHot(hoverPlugins_, box);
                        if ((int)k + 1 == it.picked) {
                            drawButton(g, box, label.c_str(), font, ButtonKind::Selected, hot,
                                       tabs ? scaleF(R_CONTROL) : h / 2.0f);
                        } else {
                            fillRoundRect(g, box, tabs ? scaleF(R_CONTROL) : h / 2.0f, hot ? COL_HOVER : COL_CARD_HI);
                            g.DrawString(label.c_str(), -1, &font, box, &centre, hot ? &textBrush : &dimBrush);
                        }
                    }
                    hit(box, 1, it.id, (int)k + 1);
                    x += w + scaleF(6);
                }
                y += h + scaleF(tabs ? 14 : 10);
                break;
            }
            case UiItem::Kind::Search: {
                const float h = scaleF(26);
                const Gdiplus::RectF box(left, y, (std::min)(scaleF(340), edge - left), h);
                const bool typing = pluginTyping_ == it.id && !pluginTypingNumber_;
                if (draw) {
                    const float round = h / 2.0f;
                    fillRoundRect(g, box, round,
                                  typing ? COL_CARD_HI : (isHot(hoverPlugins_, box) ? COL_HOVER : COL_CARD_HI));
                    if (typing) {
                        const float ring = scaleF(2);
                        strokeRoundRect(g, Gdiplus::RectF(box.X - ring, box.Y - ring, box.Width + 2 * ring, box.Height + 2 * ring),
                                        round + ring, tint(COL_ACCENT, 46), ring);
                        strokeRoundRect(g, box, round, tint(COL_ACCENT, 210));
                    }
                    {
                        Gdiplus::Pen lens(typing ? COL_ACCENT : COL_TEXT_FAINT, scaleF(1.4f));
                        lens.SetStartCap(Gdiplus::LineCapRound);
                        lens.SetEndCap(Gdiplus::LineCapRound);
                        const float r = scaleF(3.8f);
                        const float lx = box.X + scaleF(14), ly = box.Y + h / 2.0f - scaleF(1);
                        g.DrawEllipse(&lens, lx - r, ly - r, 2 * r, 2 * r);
                        const float rim = r * 0.72f;
                        g.DrawLine(&lens, lx + rim, ly + rim, lx + rim + scaleF(3), ly + rim + scaleF(3));
                    }
                    const Gdiplus::RectF typed(box.X + scaleF(24), box.Y, box.Width - scaleF(34), box.Height);
                    const std::wstring words = toW(it.text);
                    if (words.empty() && !typing) {
                        g.DrawString(toW(it.value).c_str(), -1, &subFont, typed, &oneLine, &faintBrush);
                    } else {
                        g.DrawString(words.c_str(), -1, &subFont, typed, &oneLine, &textBrush);
                    }
                    if (typing) {
                        float end = typed.X + scaleF(2);
                        if (!words.empty()) {
                            Gdiplus::StringFormat measure;
                            measure.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap |
                                                   Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
                            Gdiplus::RectF w;
                            g.MeasureString(words.c_str(), -1, &subFont, Gdiplus::RectF(0, 0, 4000, h), &measure, &w);
                            end = (std::min)(typed.X + w.Width, typed.GetRight());
                        }
                        Gdiplus::Pen caret(COL_ACCENT, scaleF(1.2f));
                        g.DrawLine(&caret, end, box.Y + scaleF(5), end, box.GetBottom() - scaleF(5));
                    }
                }
                hit(box, 6, it.id, 0);
                y += h + scaleF(12);
                break;
            }
            case UiItem::Kind::Card: {
                closeCard();
                card++;
                const bool open = it.open;
                // the chip at the right, then the title and the line under it
                // in what is left, each on more lines where it does not fit
                const std::wstring chipText = toW(it.chip);
                const float chipW = chipText.empty() ? 0.0f : width(chipText, chipFont) + scaleF(18);
                const float chipLeft = chipText.empty() ? edge : edge - chipW - scaleF(12);
                const Fitted title = fit(toW(it.text), nameFont, chipLeft - left);
                const Fitted sub = fit(toW(it.value), subFont, chipLeft - left);
                // ...and the note, a third line and fainter, where there is one
                // (in the subtitle's place where that is empty)
                const Fitted note = fit(toW(it.note), subFont, chipLeft - left);
                const float noteH = note.text.empty() ? 0.0f : (it.value.empty() ? 0.0f : scaleF(16)) + note.more;
                const float headH = scaleF(46) + title.more + sub.more + noteH;
                const Gdiplus::RectF head(M, y - scaleF(4), right - M, headH);
                if (draw) {
                    if (open) {
                        const float bottom = card <= cardEnds.size() ? cardEnds[card - 1] : y + headH;
                        const Gdiplus::RectF band(M, y - scaleF(4), right - M, bottom - (y - scaleF(4)));
                        dropShadow(g, band, scaleF(R_CARD), scaleF(10));
                        fillRoundRect(g, band, scaleF(R_CARD), COL_CARD);
                        cardLight(g, band, scaleF(R_CARD), scaleF(44));
                        if (pluginShown_.empty()) cardEdge(g, band, scaleF(R_CARD));
                        else strokeRoundRect(g, band, scaleF(R_CARD), tint(COL_ACCENT, 150));
                    } else if (isHot(hoverPlugins_, head)) {
                        fillRoundRect(g, head, scaleF(R_CONTROL), COL_CARD);
                    }
                    if (!chipText.empty()) {
                        const Gdiplus::RectF pill(edge - chipW, y + scaleF(5), chipW, scaleF(20));
                        const Gdiplus::Color colour = toneColour(it.tone, COL_ACCENT);
                        fillRoundRect(g, pill, pill.Height / 2.0f, tint(colour, 36));
                        Gdiplus::SolidBrush ink(colour);
                        g.DrawString(chipText.c_str(), -1, &chipFont, pill, &centre, &ink);
                    }
                    // a faint card, one that matters less, a step dimmer throughout
                    g.DrawString(title.text.c_str(), -1, &nameFont,
                                 Gdiplus::RectF(left, y, chipLeft - left, scaleF(22) + title.more),
                                 title.more > 0 ? &lines : &oneLine, it.faint ? &dimBrush : &textBrush);
                    const float subY = y + scaleF(21) + title.more;
                    if (!sub.text.empty()) {
                        g.DrawString(sub.text.c_str(), -1, &subFont,
                                     Gdiplus::RectF(left, subY, chipLeft - left, scaleF(16) + sub.more),
                                     sub.more > 0 ? &lines : &oneLine, it.faint ? &faintBrush : &dimBrush);
                    }
                    if (!note.text.empty()) {
                        const float noteY = sub.text.empty() ? subY : subY + scaleF(16) + sub.more;
                        g.DrawString(note.text.c_str(), -1, &subFont,
                                     Gdiplus::RectF(left, noteY, chipLeft - left, scaleF(16) + note.more),
                                     note.more > 0 ? &lines : &oneLine, &faintBrush);
                    }
                    // a fold mark at the left edge, where a plugin's card opens and shuts
                    if (!pluginShown_.empty()) {
                        Gdiplus::Pen mark(open ? COL_ACCENT : COL_TEXT_FAINT, scaleF(1.4f));
                        mark.SetStartCap(Gdiplus::LineCapRound);
                        mark.SetEndCap(Gdiplus::LineCapRound);
                        const float cx = M + scaleF(6), cy = y + scaleF(11);
                        if (open) {
                            g.DrawLine(&mark, cx - scaleF(3), cy - scaleF(1.5f), cx, cy + scaleF(1.5f));
                            g.DrawLine(&mark, cx, cy + scaleF(1.5f), cx + scaleF(3), cy - scaleF(1.5f));
                        } else {
                            g.DrawLine(&mark, cx - scaleF(1.5f), cy - scaleF(3), cx + scaleF(1.5f), cy);
                            g.DrawLine(&mark, cx + scaleF(1.5f), cy, cx - scaleF(1.5f), cy + scaleF(3));
                        }
                    }
                }
                if (!pluginShown_.empty()) hit(head, 2, it.id, 0);
                y += headH;
                if (open) {
                    inOpen = true;
                } else {
                    y += scaleF(4);
                }
                break;
            }
            case UiItem::Kind::CardEnd:
                closeCard();
                break;
            case UiItem::Kind::Row: {
                const std::wstring value = toW(it.value);
                const float vw = (std::min)(width(value, bodyFont) + scaleF(4), (edge - left) * 0.6f);
                const float labelW = edge - left - vw - scaleF(10);
                const Fitted label = fit(toW(it.text), bodyFont, labelW);
                const Fitted shown = fit(value, bodyFont, vw);
                const float h = scaleF(20) + (std::max)(label.more, shown.more);
                if (draw) {
                    g.DrawString(label.text.c_str(), -1, &bodyFont, Gdiplus::RectF(left, y, labelW, h),
                                 label.more > 0 ? &lines : &oneLine, &dimBrush);
                    Gdiplus::SolidBrush ink(toneColour(it.tone, COL_TEXT));
                    g.DrawString(shown.text.c_str(), -1, &bodyFont, Gdiplus::RectF(edge - vw, y, vw, h),
                                 shown.more > 0 ? &rightLines : &rightLine, &ink);
                }
                y += h;
                break;
            }
            case UiItem::Kind::Counter: {
                // the label beside the counter on as many lines as it takes,
                // the counter in the middle of them
                const float ctrlH = scaleF(26);
                const float bw = scaleF(26), vw = scaleF(64);
                const float minusX = edge - bw - scaleF(4) - vw - scaleF(4) - bw;
                const float labelW = minusX - left - scaleF(10);
                const Fitted label = fit(toW(it.text), bodyFont, labelW);
                const float h = ctrlH + label.more;
                const float cy = y + label.more / 2.0f;
                const Gdiplus::RectF plus(edge - bw, cy, bw, ctrlH);
                const Gdiplus::RectF value(plus.X - scaleF(4) - vw, cy, vw, ctrlH);
                const Gdiplus::RectF minus(value.X - scaleF(4) - bw, cy, bw, ctrlH);
                const bool typing = pluginTyping_ == it.id && pluginTypingNumber_;
                if (draw) {
                    Gdiplus::SolidBrush ink(toneColour(it.tone, COL_TEXT));
                    g.DrawString(label.text.c_str(), -1, &bodyFont, Gdiplus::RectF(left, y, labelW, h),
                                 label.more > 0 ? &lines : &oneLine, it.tone == UiItem::Tone::Plain ? &textBrush : &ink);
                    drawButton(g, minus, L"\u2212", buttonFont, ButtonKind::Secondary, isHot(hoverPlugins_, minus),
                               scaleF(R_CONTROL));
                    drawButton(g, plus, L"+", buttonFont, ButtonKind::Secondary, isHot(hoverPlugins_, plus),
                               scaleF(R_CONTROL));
                    fillRoundRect(g, value, scaleF(R_CONTROL), typing ? COL_CARD_HI : COL_BG);
                    strokeRoundRect(g, value, scaleF(R_CONTROL),
                                    typing ? tint(COL_ACCENT, 210)
                                           : isHot(hoverPlugins_, value) ? tint(COL_TEXT, 40) : COL_BORDER);
                    const std::wstring figure = typing ? pluginNumber_ : toW(it.value);
                    Gdiplus::SolidBrush figureInk(typing ? COL_ACCENT : toneColour(it.tone, COL_TEXT));
                    g.DrawString(figure.c_str(), -1, &numFont, value, &centre, &figureInk);
                }
                hit(minus, 4, it.id, -1);
                hit(plus, 4, it.id, 1);
                hit(value, 5, it.id, 0);
                y += h + scaleF(4);
                break;
            }
            case UiItem::Kind::Buttons: {
                if (it.options.empty()) break;
                const float h = scaleF(30);
                y += scaleF(4);
                float x = left;
                for (size_t k = 0; k < it.options.size(); k++) {
                    const std::wstring label = toW(it.options[k]);
                    const float w = (std::max)(scaleF(96), width(label, buttonFont) + scaleF(32));
                    if (x > left && x + w > edge) {
                        x = left;
                        y += h + scaleF(6);
                    }
                    const Gdiplus::RectF box(x, y, w, h);
                    const std::string& kind = k < it.kinds.size() ? it.kinds[k] : std::string();
                    const std::string& id = k < it.optionIds.size() ? it.optionIds[k] : std::string();
                    const ButtonKind look = kind == "primary" ? ButtonKind::Primary
                                            : kind == "danger" ? ButtonKind::Danger
                                                               : ButtonKind::Secondary;
                    if (draw) drawButton(g, box, label.c_str(), buttonFont, look, !id.empty() && isHot(hoverPlugins_, box),
                                         scaleF(R_CONTROL));
                    if (!id.empty()) hit(box, 3, id, 0);
                    x += w + scaleF(8);
                }
                y += h + scaleF(8);
                break;
            }
            case UiItem::Kind::Progress: {
                const Fitted words = fit(toW(it.text), subFont, edge - left);
                if (draw) {
                    if (!words.text.empty()) {
                        g.DrawString(words.text.c_str(), -1, &subFont, Gdiplus::RectF(left, y, edge - left, scaleF(16) + words.more),
                                     words.more > 0 ? &lines : &oneLine, &dimBrush);
                    }
                    const Gdiplus::RectF track(left, y + scaleF(19) + words.more, edge - left, scaleF(6));
                    fillRoundRect(g, track, track.Height / 2.0f, COL_CARD_HI);
                    if (it.fraction > 0) {
                        const Gdiplus::RectF done(track.X, track.Y, (std::max)(track.Height, (float)(track.Width * it.fraction)),
                                                  track.Height);
                        fillRoundRect(g, done, track.Height / 2.0f, toneColour(it.tone, COL_ACCENT));
                    }
                }
                y += scaleF(32) + words.more;
                break;
            }
            case UiItem::Kind::Gap:
                y += scaleF(10);
                break;
        }
    }
    closeCard();
    return y - top;
}

bool MinerGUI::copyText(const std::string& text) {
    // lines as Windows has them on the clipboard
    std::wstring w;
    for (wchar_t c : toW(text)) {
        if (c == L'\n') w += L'\r';
        if (c != L'\r') w += c;
    }
    return putOnClipboard(plugins_ ? plugins_ : hwnd_, w);
}

void MinerGUI::paintPluginsTo(HDC hdc) {
    if (plugins_) paintPlugins(hdc);
}

void MinerGUI::paintPlugins(HDC hdc) {
    RECT rc;
    GetClientRect(plugins_, &rc);
    const int cw = rc.right, ch = rc.bottom;
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBitmap = CreateCompatibleBitmap(hdc, cw, ch);
    HBITMAP oldBitmap = (HBITMAP)SelectObject(memDC, memBitmap);
    {
        Gdiplus::Graphics g(memDC);
        prepareGraphics(g);
        Gdiplus::SolidBrush bg(COL_BG);
        g.FillRectangle(&bg, 0, 0, cw, ch);
        paintPluginView(g, cw, ch, false);
    }
    BitBlt(hdc, 0, 0, cw, ch, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBitmap);
    DeleteObject(memBitmap);
    DeleteDC(memDC);
}

void MinerGUI::paintPluginView(Gdiplus::Graphics& g, int cw, int ch, bool page) {
    // the pointer as the pieces know it: the window's own, or the main
    // window's over its page (its pixels the page's, onPaint)
    const POINT keptHover = hoverPlugins_;
    if (page) hoverPlugins_ = hoverMain_;
    {
        pluginHits_.clear();

        Gdiplus::Font markFont(&markFamily(), scaleF(Type::TITLE), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font subFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font footFont(&textFamily(), scaleF(Type::SMALL), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::Font buttonFont(&markFamily(), scaleF(Type::BODY), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush textBrush(COL_TEXT), dimBrush(COL_TEXT_DIM), faintBrush(COL_TEXT_FAINT);
        Gdiplus::SolidBrush accentBrush(COL_ACCENT);
        Gdiplus::StringFormat oneLine;
        oneLine.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        oneLine.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        oneLine.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        const float M = (float)scale(MARGIN);
        const float right = (float)cw - M;

        // the title: the plugin's own, or the list's; a way back to the list
        // at the right while a plugin is open. On the main window's page
        // the title and its line are the window's header's, as the scan's
        // are, and the rail is the way back.
        float titleRight = right;
        float top = scaleF(68);
        float footY = (float)ch - scaleF(38);
        if (page) {
            top = scaleF(64);
            footY = (float)ch - scaleF(32);
        } else if (!pluginShown_.empty()) {
            const wchar_t* back = L"All plugins";
            Gdiplus::RectF w;
            g.MeasureString(back, -1, &buttonFont, Gdiplus::PointF(0, 0), &w);
            const Gdiplus::RectF box(right - w.Width - scaleF(28), scaleF(14), w.Width + scaleF(28), scaleF(28));
            drawButton(g, box, back, buttonFont, ButtonKind::Secondary, isHot(hoverPlugins_, box), scaleF(R_CONTROL));
            pluginHits_.push_back({box, 7, "", 0});
            titleRight = box.X - scaleF(12);
        }
        if (!page) {
            g.FillRectangle(&accentBrush, M, (float)scale(18), scaleF(8), scaleF(8));
            g.DrawString(toW(pluginCurrent_.title).c_str(), -1, &markFont,
                         Gdiplus::RectF(M + scaleF(14), (float)scale(6), titleRight - M - scaleF(14), scaleF(30)),
                         &oneLine, &textBrush);
            g.DrawString(toW(pluginCurrent_.subtitle).c_str(), -1, &subFont,
                         Gdiplus::RectF(M + scaleF(15), (float)scale(36), titleRight - M - scaleF(15), scaleF(16)),
                         &oneLine, &dimBrush);
        }

        // the pieces, in a pane that scrolls
        const float viewH = footY - scaleF(8) - top;
        std::vector<float> cardEnds;
        const float contentH = paintPluginPieces(g, pluginCurrent_.items, cw, 0.0f, false, cardEnds);
        pluginScroll_ = std::clamp(pluginScroll_, 0.0f, (std::max)(0.0f, contentH - viewH));
        for (float& e : cardEnds) e += top - pluginScroll_;
        {
            const Gdiplus::GraphicsState kept = g.Save();
            g.SetClip(Gdiplus::RectF(0, top - scaleF(6), (float)cw, viewH + scaleF(10)));
            paintPluginPieces(g, pluginCurrent_.items, cw, top - pluginScroll_, true, cardEnds, top + viewH + scaleF(10));
            g.Restore(kept);
        }
        // what is under the pane's edges cannot be clicked
        pluginHits_.erase(std::remove_if(pluginHits_.begin(), pluginHits_.end(),
                                         [&](const PluginHit& h) {
                                             return h.kind != 7 && (h.rect.GetBottom() < top || h.rect.Y > top + viewH);
                                         }),
                          pluginHits_.end());
        // a bar at the right where there is more than the pane holds
        if (contentH > viewH + 1.0f) {
            const float trackH = viewH;
            const float barH = (std::max)(scaleF(30), trackH * viewH / contentH);
            const float barY = top + (trackH - barH) * (pluginScroll_ / (contentH - viewH));
            fillRoundRect(g, Gdiplus::RectF(right + scaleF(5), barY, scaleF(4), barH), scaleF(2), tint(COL_TEXT, 50));
        }

        // the foot: what the plugin last said, or why it stopped, or how far
        // its older logs are read
        std::wstring foot;
        Gdiplus::SolidBrush* footBrush = &faintBrush;
        if (!pluginShown_.empty()) {
            for (const auto& e : pluginList_) {
                if (e.id != pluginShown_) continue;
                if (!e.error.empty()) {
                    foot = L"STOPPED - " + toW(e.error);
                    footBrush = nullptr;
                } else if (e.historyAll > 0) {
                    foot = L"Reading older game logs  \u00B7  " + std::to_wstring(e.historyDone) + L" of " +
                           std::to_wstring(e.historyAll);
                    footBrush = &dimBrush;
                } else if (pluginNoteShowing() && pluginNoteId_ == e.id) {
                    foot = toW(pluginNote_);
                    footBrush = &accentBrush;
                } else {
                    foot = toW(e.name + " " + e.version);
                }
            }
        }
        Gdiplus::SolidBrush redBrush(COL_RED);
        if (!foot.empty()) hairline(g, M, footY, right);
        g.DrawString(foot.c_str(), -1, &footFont, Gdiplus::RectF(M, footY + scaleF(8), right - M, scaleF(18)), &oneLine,
                     footBrush ? footBrush : &redBrush);
    }
    hoverPlugins_ = keptHover;
}

void MinerGUI::endPluginTyping(bool keep) {
    if (pluginTyping_.empty()) return;
    if (pluginTypingNumber_ && keep && !pluginShown_.empty()) {
        // the figure typed goes to the plugin with its next draw
        const std::string figures = fromW(pluginNumber_);
        if (!figures.empty()) pluginUi_[pluginShown_].numbers[pluginTyping_] = std::atoi(figures.c_str());
    }
    const bool number = pluginTypingNumber_;
    pluginTyping_.clear();
    pluginTypingNumber_ = false;
    pluginNumber_.clear();
    if (number && keep) refreshPluginView(true);
}

void MinerGUI::pluginClicked(const PluginHit& hit, HWND host) {
    const bool page = host == hwnd_;
    if (hit.kind == 7) {
        openPlugin("");
        return;
    }
    if (pluginShown_.empty()) {
        // the list: Bedrock's own buttons
        if (hit.kind != 3) return;
        const size_t colon = hit.id.find(':');
        const std::string action = hit.id.substr(0, colon);
        const std::string id = colon == std::string::npos ? std::string() : hit.id.substr(colon + 1);
        if (action == "open") {
            if (page) showPluginPage(id);
            else openPlugin(id);
            return;
        }
        if (action == "remove") {
            const auto now = std::chrono::steady_clock::now();
            if (pluginRemoveArmed_ != id || now - pluginRemoveAt_ > std::chrono::seconds(5)) {
                pluginRemoveArmed_ = id;
                pluginRemoveAt_ = now;
                refreshPluginView(false);
                return;
            }
            pluginRemoveArmed_.clear();
        }
        if (pluginAction_) pluginAction_(id, action);
        refreshPluginView(false);
        return;
    }
    Plugins::UiState& state = pluginUi_[pluginShown_];
    switch (hit.kind) {
        case 1:
            state.picks[hit.id] = hit.value;
            pluginScroll_ = 0;
            break;
        case 2:
            if (!state.open.erase(hit.id)) state.open.insert(hit.id);
            state.clicked = hit.id;
            break;
        case 3:
            state.clicked = hit.id;
            break;
        case 4:
            state.clicked = hit.id + (hit.value < 0 ? ":-" : ":+");
            break;
        case 5:
            pluginTyping_ = hit.id;
            pluginTypingNumber_ = true;
            pluginNumber_.clear();
            if (host) SetFocus(host);
            return;
        case 6:
            pluginTyping_ = hit.id;
            pluginTypingNumber_ = false;
            if (host) SetFocus(host);
            return;
        default:
            return;
    }
    refreshPluginView(true);
}

// a click anywhere takes the keys from the field that had them - a
// counter keeps the figure typed into it
void MinerGUI::pluginPress(HWND host, float px, float py) {
    const std::string typing = pluginTyping_;
    for (const auto& h : pluginHits_) {
        if (!h.rect.Contains(px, py)) continue;
        if (!(h.id == typing && (h.kind == 5 || h.kind == 6))) endPluginTyping(true);
        const PluginHit hit = h;   // the list is drawn anew under it
        pluginClicked(hit, host);
        InvalidateRect(host, nullptr, FALSE);
        return;
    }
    if (!typing.empty()) {
        endPluginTyping(true);
        InvalidateRect(host, nullptr, FALSE);
    }
}

bool MinerGUI::pluginChar(HWND host, wchar_t c) {
    if (pluginTyping_.empty() || pluginShown_.empty()) return false;
    if (pluginTypingNumber_) {
        if (c == VK_BACK) {
            if (!pluginNumber_.empty()) pluginNumber_.pop_back();
        } else if (c == VK_RETURN) {
            endPluginTyping(true);
        } else if (c >= L'0' && c <= L'9' && pluginNumber_.size() < 6) {
            pluginNumber_ += c;
        }
        InvalidateRect(host, nullptr, FALSE);
        return true;
    }
    std::string& typed = pluginUi_[pluginShown_].typed[pluginTyping_];
    std::wstring words = toW(typed);
    if (c == VK_BACK) {
        if (!words.empty()) words.pop_back();
    } else if (c == VK_RETURN) {
        endPluginTyping(false);
        InvalidateRect(host, nullptr, FALSE);
        return true;
    } else if (c >= L' ' && words.size() < 40) {
        words += c;
    } else {
        return true;
    }
    typed = fromW(words);
    pluginScroll_ = 0;
    refreshPluginView(false);
    InvalidateRect(host, nullptr, FALSE);
    return true;
}

bool MinerGUI::pluginKey(HWND host, WPARAM key) {
    if (key == VK_ESCAPE) {
        // Esc lets go of the field first, then empties a search, then
        // closes the window of their own (a page stays)
        if (!pluginTyping_.empty()) {
            const bool search = !pluginTypingNumber_;
            const std::string id = pluginTyping_;
            endPluginTyping(false);
            if (search && !pluginShown_.empty()) {
                pluginUi_[pluginShown_].typed[id].clear();
                refreshPluginView(false);
            }
            InvalidateRect(host, nullptr, FALSE);
            return true;
        }
        if (host != plugins_) return false;
        togglePlugins();
        return true;
    }
    if (!pluginTyping_.empty()) return false;
    if (key == VK_DOWN || key == VK_UP) {
        pluginScroll_ = (std::max)(0.0f, pluginScroll_ + (key == VK_DOWN ? 1.0f : -1.0f) * scaleF(56));
    } else if (key == VK_NEXT || key == VK_PRIOR) {
        RECT rc;
        GetClientRect(host, &rc);
        const float page = (float)rc.bottom - scaleF(140);
        pluginScroll_ = (std::max)(0.0f, pluginScroll_ + (key == VK_NEXT ? page : -page));
    } else if (key == VK_HOME) {
        pluginScroll_ = 0;
    } else {
        return false;
    }
    InvalidateRect(host, nullptr, FALSE);
    return true;
}

LRESULT MinerGUI::handlePluginsMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paintPlugins(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE:
            trackHover(hwnd, hoverPlugins_, lParam);
            return 0;
        case WM_MOUSELEAVE:
            clearHover(hwnd, hoverPlugins_);
            return 0;
        case WM_MOUSEWHEEL: {
            const int notches = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
            pluginScroll_ = (std::max)(0.0f, pluginScroll_ - (float)notches * scaleF(56));
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONDOWN:
            pluginPress(hwnd, (float)(short)LOWORD(lParam), (float)(short)HIWORD(lParam));
            return 0;
        case WM_CHAR:
            if (pluginChar(hwnd, (wchar_t)wParam)) return 0;
            break;
        case WM_KEYDOWN:
            if (pluginKey(hwnd, wParam)) return 0;
            break;
        case WM_CLOSE:
            togglePlugins();
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

}  // namespace SCMiner
