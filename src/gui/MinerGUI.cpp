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

#define TIMER_SETTINGS_PULSE 13 // the settings' preview, blinking as the overlay does
#define TIMER_PHONE        14   // the phone's pictures, drawn again where the window changed

#define TIMER_FEEDBACK     16   // the Feedback page's caret, blinking

namespace {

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
