// The main window's core: making and closing it, its place and size,
// showing and hiding, the message loop and the message handler, and
// painting the page. Pages, cards and windows are in the other files of src/gui/.
#include "GuiInternal.h"
#include "Lang.h"
#include "WindowSize.h"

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

namespace {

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
#ifdef _WIN32
        if (windowsHotkey_) UnregisterHotKey(hwnd_, HOTKEY_WINDOWS);
#endif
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
    // ...the Wallet's (WalletWindow.cpp)...
    if (!registerWalletClass(hInstance_, wc)) return false;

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
    uiScale_ = defaultUiScale();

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
    loadWalletGoal();   // ...and what the Wallet is saving towards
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
    out << "overlay_in_captures=" << (overlayInCaptures_ ? 1 : 0) << std::endl;
    out << "overlay_clicks_through=" << (overlayClicksThrough_ ? 1 : 0) << std::endl;
    // ...and its strip's own place (none: beside the overlay)
    if (stripPlaced_) {
        out << "strip_left=" << stripPlace_.x << std::endl;
        out << "strip_top=" << stripPlace_.y << std::endl;
    }
    // ...and the side it was docked on by hand (none: the screen's half decides)
    if (stripKept_) out << "strip_side=" << OverlayStrip::sideWord(*stripKept_) << std::endl;
}

bool MinerGUI::keptWindowRect(RECT& normal) const {
    std::ifstream in(AppPaths::file(WINDOW_FILE));
    if (!in.is_open()) return false;
    int seen = 0;
    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const long value = std::strtol(line.c_str() + eq + 1, nullptr, 10);
        if (key == "left") { normal.left = value; seen |= 1; }
        else if (key == "top") { normal.top = value; seen |= 2; }
        else if (key == "right") { normal.right = value; seen |= 4; }
        else if (key == "bottom") { normal.bottom = value; seen |= 8; }
    }
    return seen == 15;
}

int MinerGUI::restoreWindowPlace() {
    std::ifstream in(AppPaths::file(WINDOW_FILE));
    if (!in.is_open()) return SW_SHOW;
    RECT normal = {0, 0, 0, 0};
    int overlaySeen = 0, stripSeen = 0;
    bool maximised = false;
    bool rail = false;
    POINT overlayAt = {}, stripAt = {};
    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (line.empty() || line[0] == '#' || eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const long value = std::strtol(line.c_str() + eq + 1, nullptr, 10);
        if (key == "maximised") maximised = value != 0;
        else if (key == "rail") rail = value != 0;
        else if (key == "overlay_left") { overlayAt.x = value; overlaySeen++; }
        else if (key == "overlay_top") { overlayAt.y = value; overlaySeen++; }
        else if (key == "overlay_rows") overlayOreRows_ = value != 0;
        else if (key == "overlay_zoom") overlayZoom_ = std::clamp(value / 100.0f, OVERLAY_ZOOM_MIN, OVERLAY_ZOOM_MAX);
        else if (key == "overlay_text") overlayText_ = std::clamp(value / 100.0f, OVERLAY_TEXT_MIN, OVERLAY_TEXT_MAX);
        else if (key == "overlay_opacity") overlayOpacity_ = std::clamp((int)value, OVERLAY_OPACITY_MIN, 100);
        else if (key == "overlay_in_captures") overlayInCaptures_ = value != 0;
        else if (key == "overlay_clicks_through") overlayClicksThrough_ = value != 0;
        else if (key == "strip_left") { stripAt.x = value; stripSeen++; }
        else if (key == "strip_top") { stripAt.y = value; stripSeen++; }
        else if (key == "strip_side") stripKept_ = OverlayStrip::sideNamed(line.substr(eq + 1));
    }
    // the overlay's place is checked against the screens when it opens
    if (overlaySeen == 2) {
        overlayPlace_ = overlayAt;
        overlayPlaceKnown_ = true;
    }
    // ...and so is its strip's (restoreStripPlace)
    if (stripSeen == 2) {
        stripPlace_ = stripAt;
        stripPlaced_ = true;
    }
    if (!keptWindowRect(normal) || normal.right - normal.left < 100 || normal.bottom - normal.top < 100) {
        return SW_SHOW;
    }
    // A window kept before the rail was there: as much wider as the rail,
    // so the page keeps the width it had
    if (!rail) normal.right += scale(RAIL_W);

    if (!keptScreen(normal)) return SW_SHOW;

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
#ifdef _WIN32
    ensureWindowsHotkey();
#endif
    if (overlayMode_) updateClickThrough();   // the game's pointer and the window in front say nothing of a change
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
#ifdef _WIN32
        if (msg.message == WM_HOTKEY && msg.wParam == HOTKEY_WINDOWS) {
            windowsInFront();
            continue;
        }
#endif
#if defined(BEDROCK_DEV_TOOLS) && defined(_WIN32)
        if (msg.message == WM_HOTKEY && msg.wParam == HOTKEY_SESSION_RECORDING) {
            if (sessionRecordingCallback_) sessionRecordingCallback_();
            continue;
        }
#endif
        // A key held down in another program when Bedrock got the keys - the game's F, held for its pointer while the
        // strip is clicked - is that program's (HeldKeys.h)
        if (!heldKeys_.ours(msg.message, msg.wParam, msg.lParam)) continue;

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
        // The Feedback page's two fields likewise, and the Community page's
        // post form - and while one of them has the caret, a key that goes
        // to one of the window's own buttons (Live, clicked in the middle of
        // a sentence, has the focus then) is the field's as well: the caret
        // says where the letters go, and Q is not to quit the app with a
        // message half written.
        if ((feedbackTyping() || crewTyping()) && msg.hwnd != hwnd_ &&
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
                                 (pluginPageUp() && !pluginTyping_.empty()) || feedbackTyping() || crewTyping() ||
                                 walletGoalTyping()) &&
            msg.hwnd == hwnd_ &&
            (msg.message == WM_KEYDOWN || msg.message == WM_KEYUP ||
             msg.message == WM_CHAR || msg.message == WM_SYSKEYDOWN);

        // Window-level hotkeys (skip when typing into an edit control)

        if (!typingHere && msg.message == WM_KEYDOWN &&
            shortcutsTake(msg.hwnd, hwnd_)) {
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
                                  ((settingsTyping_ || passphraseTyping_) && msg.hwnd == settings_);

            if (!inEdit && !inAmount) {
                if (singleScanKey(msg.wParam, (GetKeyState(VK_CONTROL) & 0x8000) != 0)) {
                    if (scanRequestedCallback_) scanRequestedCallback_();
                    continue;
                }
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
#ifdef _WIN32
                    // The windows key, here a key of the main window's: the desktop's is held only while the game
                    // is in front, so the tools' fields keep their Delete
                    case WINDOWS_KEY:
                        windowsInFront();
                        continue;
#endif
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
                            else setUiScale(defaultUiScale());
                            continue;
                        }
                        break;
                    case VK_DOWN:
                    case VK_UP:
                    case VK_NEXT:
                    case VK_PRIOR:
                    case VK_HOME:
                    case VK_END:
                        // The keys that mean the same as the wheel, while a
                        // card that scrolls is up; they do their usual work
                        // otherwise
                        if (whatsNewOpen_) {
                            scrollWhatsNew(cardScrollStep(msg.wParam, whatsNewView_, whatsNewContent_));
                            continue;
                        }
                        if (keysOpen_) {
                            scrollKeys((int)cardScrollStep(msg.wParam, (float)keysViewH_, (float)keysListH_));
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
                        // ...and the Wallet page's open thing shown: a change's panel, KIND or SPLIT, or
                        // the Summary's BY ACTIVITY row (walletEscCloses)
                        if (closeWalletShown()) continue;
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

// GetParent gives a child window's parent and a popup's owner - not the owner of an overlapped window, which each
// tool window is
bool MinerGUI::shortcutsTake(HWND target, HWND mainWindow) {
    return target == mainWindow || GetParent(target) == mainWindow;
}

// From 2.6.5 on the card listed S while only an attached console's S scanned: the window's callback was set and never
// called (22 Dec 2026)
bool MinerGUI::singleScanKey(WPARAM key, bool ctrlDown) {
    return key == 'S' && !ctrlDown;
}

bool MinerGUI::isOpen() const {
    return isOpen_;
}

// The overlay is kept out of screen captures only with "Show in screen
// captures" off, and then only while the scan runs: with live mode off
// Bedrock captures nothing it could see itself in, and a window kept out
// shows in Virtual Desktop's stream as "Protected content blocked". Left in,
// it is blacked out of Bedrock's own picture like its other windows
// (ScreenCapture's ownWindows): the scan does not read its figures back, and
// the game under it goes unread. Set with the setting and the scan, never per
// look. What keeping it out costs the compositor has not been measured.
const bool MinerGUI::OVERLAY_IN_CAPTURES_DEFAULT = true;

bool MinerGUI::keptOutOfCaptures(bool overlayMode, bool scanning, bool inCaptures) {
    return overlayMode && scanning && !inCaptures;
}

void MinerGUI::keepOutOfCaptures() {
#ifdef _WIN32
    const DWORD affinity =
        keptOutOfCaptures(overlayMode_, liveModeActive_, overlayInCaptures_) ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE;
    if (hwnd_) SetWindowDisplayAffinity(hwnd_, affinity);
    if (strip_) SetWindowDisplayAffinity(strip_, affinity);   // ...and its strip, which was part of it
#endif
}

void MinerGUI::setLiveModeActive(bool active) {
    liveModeActive_ = active;
    keepOutOfCaptures();
    SetWindowTextW(btnLiveMode_, active ? tr(L"Live on") : tr(L"Live off"));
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
            if (railMove((short)HIWORD(lParam))) return 0;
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
            // the button held down in a field of the Feedback page or the
            // post form: what the pointer passes is marked
            if (fbDragging_) {
                dragFeedback(hwnd, (float)((short)LOWORD(lParam) - railWidth()), (float)(short)HIWORD(lParam));
                return 0;
            }
            if (crewDragging_) {
                dragCrewForm(hwnd, (float)((short)LOWORD(lParam) - railWidth()), (float)(short)HIWORD(lParam));
                return 0;
            }
            trackHover(hwnd, hoverMain_, lParam);
            break;
        case WM_LBUTTONUP:
            if (railRelease()) return 0;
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
            if (crewDragging_) {
                crewDragging_ = false;
                if (GetCapture() == hwnd) ReleaseCapture();
                return 0;
            }
            break;
        case WM_CAPTURECHANGED:
            railCancel();   // (taken away - by another window, Esc - the item goes back)
            fbDragging_ = false;
            crewDragging_ = false;
            if (moduleScrollDrag_) {
                moduleScrollDrag_ = false;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            if (gripDragging_) {
                // the size it was left at, kept; the fit takes its height on
                gripDragging_ = false;
                settleOverlayStrip();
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
            // ...and over a field of the post form
            if (crewTyping() && LOWORD(lParam) == HTCLIENT) {
                POINT at = {};
                GetCursorPos(&at);
                ScreenToClient(hwnd, &at);
                const float px = (float)(at.x - railWidth()), py = (float)at.y;
                // (the link form's code, where the link form is up)
                if (linkForm_ ? linkCodeRect_.Contains(px, py)
                              : crewDragging_ || crewNameRect_.Contains(px, py) || crewTextRect_.Contains(px, py) ||
                                    crewTitleRect_.Contains(px, py)) {
                    SetCursor(LoadCursor(nullptr, IDC_IBEAM));
                    return TRUE;
                }
            }
            break;
        // The Feedback page's caret shows while the window has the keys, and
        // the post form's
        case WM_SETFOCUS:
        case WM_KILLFOCUS:
            if (feedbackPage_ && !headless_) {
                fbCaretOn_ = uMsg == WM_SETFOCUS;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            if (crewFormUp() && !headless_) {
                crewCaretOn_ = uMsg == WM_SETFOCUS;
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
            // ...and the Community page's post form, in its field with the caret
            if (crewTyping()) {
                crewChar(hwnd, wParam);
                return 0;
            }
            // ...and the Wallet goal's picker, in its field (WalletGoalCard.cpp)
            if (walletGoalTyping()) {
                walletGoalChar(hwnd, (wchar_t)wParam);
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
            // ...and the post form's: Esc closes the form, never Bedrock
            if (crewTyping()) {
                crewKey(hwnd, wParam);
                return 0;
            }
            // ...and the Wallet goal's picker: Esc closes it, Enter sets what was typed for
            if (walletGoalTyping() && walletGoalKey(hwnd, wParam)) return 0;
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
            // one a notch. Elsewhere the wheel reads the what's-new or the
            // keys card, or scrolls the Datarunner's card, a plugin's page,
            // the Gear page's list.
            if (loadoutOpen_ && modulePicker_ >= 0) {
                moduleListScroll_ -= GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
                if (moduleListScroll_ < 0) moduleListScroll_ = 0;
                if (moduleListScroll_ > moduleListMax_) moduleListScroll_ = moduleListMax_;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (whatsNewOpen_ || keysOpen_) {
                const float by = -GET_WHEEL_DELTA_WPARAM(wParam) / (float)WHEEL_DELTA * scaleF(56);
                if (whatsNewOpen_) scrollWhatsNew(by);
                else scrollKeys((int)std::lround(by));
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
            // ...and on the Wallet page what is under its balance
            if (walletPageUp() && !(keysOpen_ || aboutOpen_ || backupOpen_ || uexWelcome_.step)) {
                scrollWallet(GET_WHEEL_DELTA_WPARAM(wParam));
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            // ...and on the Community page its crews - or under its Feedback
            // tab a message longer than its field
            if (communityPageUp() && !(keysOpen_ || aboutOpen_ || backupOpen_ || uexWelcome_.step)) {
                if (feedbackPageUp()) wheelFeedback(hwnd, GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA);
                else wheelCommunity(hwnd, GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA);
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
                    // a tool or a plugin: held, to be dragged elsewhere or
                    // clicked when let go (RailDrag.cpp); the foot's at once
                    if (railPress(cx, cy)) return 0;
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
                    drListShot_ = 0;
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
            // The Wallet page: a session picked, back to this one, Settings
            if (walletPageUp() && !phoneTapping_) {
                pressWallet(hwnd, px, py);
                return 0;
            }
            // The Community page: Join and its tabs - and under its Feedback
            // tab the Feedback page's fields and Send
            if (communityPageUp() && !phoneTapping_) {
                if (!pressCommunity(hwnd, px, py, (wParam & MK_SHIFT) != 0) && feedbackPageUp()) {
                    pressFeedback(hwnd, px, py, (wParam & MK_SHIFT) != 0);
                }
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
                // the picture the line is about, where it is about one; else,
                // where the one on the card cannot go, the first that can -
                // the card shows its visit, its Send sends all of it
                // (Datarunner::visitToSend)
                bool about = false;
                for (size_t i = 0; i < datarunner_.shots.size(); i++) {
                    if (datarunner_.shots[i]->id == datarunnerHitShot_) {
                        drIndex_ = (int)i;
                        about = true;
                    }
                }
                if (!about && !datarunnerReady((size_t)(std::max)(drIndex_, 0))) {
                    for (size_t i = 0; i < datarunner_.shots.size(); i++) {
                        if (datarunnerReady(i)) {
                            drIndex_ = (int)i;
                            break;
                        }
                    }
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
            frontChanged(wParam != 0);
            break;

        case WM_MOUSEACTIVATE:
            // With the game in front a click on the overlay - on the strip, under the game's pointer - leaves the game
            // in front (OverlayStrip::pointerTakesStrip), as the window it brings up does (bringUpOverGame)
            if (overlayMode_ && inFront() == OverlayStrip::Front::Game) return MA_NOACTIVATE;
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
                    // ...and over the game nothing drags it (OverlayStrip::dragsOverlay)
                    return OverlayStrip::dragsOverlay(inFront()) ? HTCAPTION : HTCLIENT;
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
                settleOverlayStrip();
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
            if (wParam == TIMER_CREWS) {
                crewsTick();
                return 0;
            }
            if (wParam == TIMER_CREW_COPIED) {
                // "Copied" was said long enough: the button's words again
                KillTimer(hwnd, TIMER_CREW_COPIED);
                crewCopied_ = 0;
                crewCopiedId_.clear();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wParam == TIMER_WALLET_COPIED) {
                walletCopiedEnd();   // ...and the Wallet's SPLIT panel's (WalletSplitPanel.cpp)
                return 0;
            }
            if (wParam == TIMER_CREW_CARET) {
                // the post form's caret, as the Feedback page's below
                if (!crewFormUp()) {
                    KillTimer(hwnd, TIMER_CREW_CARET);
                } else if (crewTyping() && GetFocus() == hwnd) {
                    crewCaretOn_ = !crewCaretOn_;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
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

        case WM_MOVE:
            if (overlayMode_) placeStripWindow();   // the strip's window beside the card goes with it
            break;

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
            const RECT to = overlayMode_ ? overlayAtNewDpi(*suggested) : *suggested;
            SetWindowPos(hwnd, nullptr, to.left, to.top, to.right - to.left, to.bottom - to.top,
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
            drawOverlayFrame(g, lw, lh);
            g.Restore(plain);
            // the strip's window shows what the card does - the windows open, the Refinery's count, Bedrock in front
            if (strip_) InvalidateRect(strip_, nullptr, FALSE);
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
        // ...or the Community page, the Feedback page under its second tab
        if (communityPageUp()) {
            drawHeader(b, cw, true);
            drawCommunityPage(b, cw, ch);
            return;
        }
        // ...or the Wallet page
        if (walletPageUp()) {
            drawHeader(b, cw, true);
            drawWalletPage(b, cw, ch);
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
        if (pluginPageUp() || communityPageUp() || walletPageUp()) return;   // (the scan page's own)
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
    const bool lists = !pluginPageUp() && !communityPageUp() && !walletPageUp() &&
                       (lookingOpen_ || shipPickerOpen_ || placePickerOpen_);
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
    uiScale_ = std::clamp(percent, WindowSize::MIN, WindowSize::MAX);
    if (uiScale_ == was) return;
    createFonts();          // the control font is measured in scaled pixels too
    resizeForScale();
    if (uiScaleCallback_) uiScaleCallback_(uiScale_);
}

int MinerGUI::defaultUiScale() const {
    const HMONITOR screen = hwnd_ ? MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST) : startScreen();
    MONITORINFO mi = {sizeof(mi)};
    const int height = (screen && GetMonitorInfoW(screen, &mi)) ? (int)(mi.rcMonitor.bottom - mi.rcMonitor.top)
                                                               : GetSystemMetrics(SM_CYSCREEN);
    return WindowSize::defaultFor(GetDpiForSystem(), height);
}

// The screen the main window opens on: where it was last closed, while that
// screen is there - else the main screen
HMONITOR MinerGUI::startScreen() const {
    RECT kept{};
    if (keptWindowRect(kept)) {
        if (HMONITOR screen = keptScreen(kept)) return screen;
    }
    return MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
}

// The screen a kept place is on, or none. Only a screen that is still there
// counts: a monitor switched off, a headset session over, a desk rearranged -
// and a window put back where it was would open where nobody can reach it.
// What has to be on a screen is the top edge, because that is what a window
// is dragged by.
HMONITOR MinerGUI::keptScreen(const RECT& normal) {
    RECT work = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    RECT onScreen = normal;
    OffsetRect(&onScreen, work.left, work.top);
    const POINT grip = {(onScreen.left + onScreen.right) / 2, onScreen.top + 12};
    return MonitorFromPoint(grip, MONITOR_DEFAULTTONULL);
}

void MinerGUI::stepUiScale(int direction) {
    // (from a figure the Settings' slider set between two notches, too)
    setUiScale(WindowSize::nextNotch(uiScale_, direction));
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
    resize(hwnd_, overlayMode_ ? overlayZoomed(OVERLAY_WIDTH + (int)OverlayStrip::WIDTH) : WINDOW_WIDTH + RAIL_W,
           overlayMode_ ? overlayZoomed(overlayHeight()) : WINDOW_HEIGHT);
    resize(notes_, NOTES_WIDTH, NOTES_HEIGHT);
    // ...and every tool window that exists, the Settings among them, where
    // the zoom is set as well
    refitToolPages();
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

}  // namespace SCMiner
