// The phone's Wallet and plugin views: the Wallet page and a plugin's page as
// the window draws them, into the phone's picture, and a tap or a swipe on
// them taken as there. Each keeps its own tab, session looked at and scroll,
// so the phone leaves the PC's page as it is. What works at the PC alone -
// typing into a plugin's field, the Settings - is left out.
#include "GuiInternal.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace SCMiner {

void MinerGUI::phonePageSwap(int which) {
    if (which == 1) {
        std::swap(walletTab_, phonePage_.walletTab);
        std::swap(walletPick_, phonePage_.walletPick);
        std::swap(walletScroll_, phonePage_.walletScroll);
        std::swap(walletPeriod_, phonePage_.walletPeriod);
        std::swap(walletActivityOpen_, phonePage_.walletActivity);
        std::swap(walletHits_, phonePage_.walletHits);
    } else {
        std::swap(pluginShown_, phonePage_.plugin);
        std::swap(pluginScroll_, phonePage_.pluginScroll);
        std::swap(pluginCurrent_, phonePage_.pluginCurrent);
        std::swap(pluginHits_, phonePage_.pluginHits);
        std::swap(pluginTyping_, phonePage_.pluginTyping);
    }
    phonePageUp_ = phonePageUp_ == which ? 0 : which;
}

// The plugins on the rail - installed, running, their Show box ticked -
// as the page's buttons have them: "plugins":[{"id":..,"name":..},..]
std::string MinerGUI::phonePlugins() const {
    std::string out = "\"plugins\":[";
    bool first = true;
    for (const PluginEntry& e : pluginList_) {
        if (!e.installed || !e.running || !e.shown) continue;
        if (!first) out += ",";
        first = false;
        out += "{\"id\":" + PhoneServer::jsonString(e.id) + ",\"name\":" + PhoneServer::jsonString(e.name) + "}";
    }
    return out + "]";
}

void MinerGUI::phonePageTap(PhoneServer::View view, float ux, float uy, float scroll) {
    const int which = view == PhoneServer::View::Wallet ? 1 : 2;
    if (which == 2 && phonePage_.plugin.empty()) return;
    // laid out unseen at the window's own size, as phoneLayOutWindow does
    // the scan page's
    RECT rc{};
    int cw = 0, ch = 0;
    if (!overlayMode_ && GetClientRect(hwnd_, &rc) && rc.right > railWidth() && rc.bottom > 0) {
        cw = rc.right - railWidth();
        ch = rc.bottom;
    } else {
        cw = scale(phoneWindowSize_.cx > 0 ? (int)phoneWindowSize_.cx : WINDOW_WIDTH);
        ch = scale(phoneWindowSize_.cy > 0 ? (int)phoneWindowSize_.cy : WINDOW_HEIGHT);
    }
    const float unit = dpi_ * uiScale_ / 9600.0f;
    phonePageSwap(which);
    if (which == 2) refreshPluginView(false);
    if (scroll != 0.0f) {
        // (held to the page's length when it is drawn)
        float& by = which == 1 ? walletScroll_ : pluginScroll_;
        by = (std::max)(0.0f, by + scroll * unit);
    } else {
        const POINT keptHover = hoverMain_;
        hoverMain_ = {-1, -1};
        {
            Gdiplus::Bitmap scratch(cw, ch, PixelFormat32bppPARGB);
            Gdiplus::Graphics g(&scratch);
            prepareGraphics(g);
            phonePainting_ = true;
            paintWindowBody(g, cw, ch);
            phonePainting_ = false;
        }
        hoverMain_ = keptHover;
        const float x = std::clamp(ux * unit, 0.0f, (float)cw - 1), y = std::clamp(uy * unit, 0.0f, (float)ch - 1);
        phoneTapping_ = true;
        if (which == 1) {
            pressWallet(hwnd_, x, y);
        } else {
            // a search field or a figure's field wants the keys, which are the PC's
            bool typing = false;
            for (const PluginHit& h : pluginHits_) {
                if (h.rect.Contains(x, y)) typing = h.kind == 5 || h.kind == 6;
                if (h.rect.Contains(x, y)) break;
            }
            if (!typing) pluginPress(hwnd_, x, y);
        }
        phoneTapping_ = false;
    }
    phonePageSwap(which);
    // the PC's page drawn anew where it shows the same plugin, its state changed
    if (which == 2 && pluginPage_ && pluginShown_ == phonePage_.plugin) refreshPluginView(false);
    phoneDirty_ = true;
}

// (phonePicture draws the view at the picture's own size: its hits are in
// the picture's pixels)
bool MinerGUI::walletSpotForShot(int kind, int value, int& x, int& y) {
    if (phoneDrawn_[(int)PhoneServer::View::Wallet].k <= 0.0f) return false;
    for (const WalletHit& h : phonePage_.walletHits) {
        if (h.kind != kind || h.value != value) continue;
        x = (int)std::lround(h.rect.X + h.rect.Width / 2);
        y = (int)std::lround(h.rect.Y + h.rect.Height / 2);
        return true;
    }
    return false;
}

}  // namespace SCMiner
