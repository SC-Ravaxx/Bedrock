// The phone or tablet: Bedrock in the browser of a device on the home
// network (PhoneServer) - its pictures of the overlay and the window, and taps.
#include "GuiInternal.h"
#include "Lang.h"
#include "WholeFile.h"

namespace SCMiner {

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
    std::ostringstream out;
    out << "# Bedrock: the phone or tablet (Settings). The token is the part of the" << std::endl;
    out << "# address only a device shown the code knows, and the port the one it" << std::endl;
    out << "# had - both kept, so an address saved on the phone keeps working." << std::endl;
    out << "on=" << (phoneOn_ ? 1 : 0) << std::endl;
    out << "control=" << (phoneControl_ ? 1 : 0) << std::endl;
    if (!phoneToken_.empty()) out << "token=" << phoneToken_ << std::endl;
    out << "port=" << phonePort_ << std::endl;
    if (!WholeFile::write(AppPaths::file(PHONE_FILE), WholeFile::textMode(out.str()))) {
        std::cerr << "[GUI] could not save " << PHONE_FILE << std::endl;
    }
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
                      hexColour(COL_ACCENT) + "\"," + phonePlugins());
    // ...and the plugin its plugin view asks for, where it is one on the rail
    {
        std::string asked = phone_->plugin();
        bool onRail = false;
        for (const PluginEntry& e : pluginList_) onRail |= e.id == asked && e.installed && e.running && e.shown;
        if (!onRail) asked.clear();
        if (asked != phonePage_.plugin) {
            phonePage_.plugin = asked;
            phonePage_.pluginScroll = 0.0f;
            phonePage_.pluginCurrent = {};
            phonePage_.pluginHits.clear();
        }
    }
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
    const PhoneServer::View views[PhoneServer::VIEW_COUNT] = {PhoneServer::View::Overlay, PhoneServer::View::Window,
                                                              PhoneServer::View::Wallet, PhoneServer::View::Plugin};
    for (int v = 0; v < PhoneServer::VIEW_COUNT; v++) {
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
        if (views[v] == PhoneServer::View::Overlay ? overlayMode_ : !overlayMode_) asShown = true;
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

// The plugins' pages open (pluginPagesOpen): the window's, and the one the
// phone's plugin view shows (phonePage_, set above from the plugin a page
// last asked for) while a page still asks for that view. The server keeps
// that plugin after the page has gone; the view it forgets once no page has
// asked for it for three seconds, or the page has asked for another since.
std::vector<std::string> MinerGUI::pluginPagesOpen(const std::string& window, const PhoneServer* phone,
                                                   const std::string& phonePlugin) {
    std::vector<std::string> open;
    if (!window.empty()) open.push_back(window);
    if (phone && phone->running() && phone->wanted(PhoneServer::View::Plugin) && !phonePlugin.empty() &&
        phonePlugin != window) {
        open.push_back(phonePlugin);
    }
    return open;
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
            if (overlay) {
                drawCompact(g, w, h);
            } else if (phonePageView(view) && (view == PhoneServer::View::Wallet || !phonePage_.plugin.empty())) {
                // the Wallet's page or a plugin's, as the phone has them (PhonePages.cpp)
                const int which = view == PhoneServer::View::Wallet ? 1 : 2;
                phonePageSwap(which);
                if (which == 2) refreshPluginView(false);
                paintWindowBody(g, w, h);
                phonePageSwap(which);
            } else {
                paintWindowBody(g, w, h);   // the window as the scan's page
            }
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
        if (b == btnOverlay_) words = overlay ? tr(L"Full") : tr(L"Overlay");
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
    if (tap.scroll != 0) {
        // a swipe: the Wallet's page or a plugin's scrolled, nothing pressed
        if (phonePageView(tap.view)) phonePageTap(tap.view, 0.0f, 0.0f, tap.scroll / frame.k);
        return;
    }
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
    // the Wallet's page or a plugin's: a tap or a swipe there (PhonePages.cpp)
    if (phonePageView(tap.view)) {
        if (!tap.right) phonePageTap(tap.view, ux, uy, tap.scroll / frame.k);
        return;
    }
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

}  // namespace SCMiner
