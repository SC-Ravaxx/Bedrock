// System-wide hotkeys on X11: what RegisterHotKey means on Windows.
//
// Ctrl+Alt+S and Ctrl+Alt+K have to reach Bedrock from inside the game -
// the one moment anyone knows the last minute is worth keeping is while
// looking at the game. On X11 that is a key grab on the root window: the
// server hands the key to the grabbing client whoever has the focus. The
// game under Wine or Proton is an X11 client on a Wayland desktop too
// (XWayland), and a grab from another XWayland client reaches it there as
// well; it does not reach native Wayland windows - for a game there the keys
// go through the desktop's portal (PortalHotkeys.cpp).
//
// With Qt on X11 the grab goes on Qt's own connection, and a native event
// filter sees the key before Qt does. With Qt on Wayland itself it goes on a
// connection of its own to XWayland, read whenever that has something. Either
// way the key becomes the WM_HOTKEY message MinerGUI's pump already expects.
// xcb on both, not Xlib: Xlib's error handler is the whole program's
// (LinuxCapture counts its own errors with it), and a combination another
// program holds comes back as an error.
#include "Win32ShimInternal.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QSocketNotifier>
#include <QtGui/qguiapplication_platform.h>

#include <cstdlib>
#include <iostream>
#include <vector>

#include <X11/keysym.h>
#include <xcb/xcb.h>

namespace {

struct Grab {
    int id;
    xcb_keycode_t keycode;
    uint16_t mods;
    UINT modifiers;   // the MOD_ flags, for the message
    UINT vk;
};

// NumLock and CapsLock must not stand in the way: one grab per combination
const uint16_t kIgnored[] = {0, XCB_MOD_MASK_LOCK, XCB_MOD_MASK_2, XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2};

std::vector<Grab>& grabs() {
    static std::vector<Grab> list;
    return list;
}

// A key a grab brought in, on either connection: the message, as on Windows
bool deliver(xcb_keycode_t keycode, uint16_t state) {
    state &= ~(XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2);
    for (const Grab& g : grabs()) {
        if (g.keycode == keycode && g.mods == state) {
            bedrock_shim::postMessage(nullptr, WM_HOTKEY, (WPARAM)g.id, MAKELPARAM(g.modifiers & 0xFF, g.vk));
            return true;
        }
    }
    return false;
}

bool deliverIfKey(const xcb_generic_event_t* event) {
    if ((event->response_type & ~0x80) != XCB_KEY_PRESS) return false;
    const auto* key = reinterpret_cast<const xcb_key_press_event_t*>(event);
    return deliver(key->detail, key->state);
}

class HotkeyFilter : public QAbstractNativeEventFilter {
public:
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr*) override {
        if (type != "xcb_generic_event_t") return false;
        return deliverIfKey(static_cast<xcb_generic_event_t*>(message));
    }
};

// A connection and the root window the keys are grabbed on
struct Connection {
    xcb_connection_t* c = nullptr;
    xcb_window_t root = 0;
};

xcb_window_t rootOf(xcb_connection_t* c, int screen) {
    xcb_screen_iterator_t it = xcb_setup_roots_iterator(xcb_get_setup(c));
    for (int i = 0; i < screen && it.rem > 1; i++) xcb_screen_next(&it);
    return it.rem ? it.data->root : 0;
}

// Qt's own connection, Qt running on X11. The screen is the one DISPLAY
// names, as Qt took it.
Connection qtsConnection() {
    static const Connection qts = [] {
        auto* x11 = qApp->nativeInterface<QNativeInterface::QX11Application>();
        if (!x11 || !x11->connection()) return Connection{};
        QCoreApplication::instance()->installNativeEventFilter(new HotkeyFilter());
        char* host = nullptr;
        int display = 0, screen = 0;
        if (xcb_parse_display(nullptr, &host, &display, &screen)) std::free(host);
        return Connection{x11->connection(), rootOf(x11->connection(), screen)};
    }();
    return qts;
}

// A connection of our own to XWayland, Qt running on Wayland itself: read
// on the GUI's thread whenever its socket has something
Connection ownConnection() {
    static const Connection own = [] {
        int screen = 0;
        xcb_connection_t* c = xcb_connect(nullptr, &screen);
        if (!c || xcb_connection_has_error(c)) {
            if (c) xcb_disconnect(c);
            std::cout << "[hotkeys] no XWayland to take the keys from" << std::endl;
            return Connection{};
        }
        auto* notifier = new QSocketNotifier(xcb_get_file_descriptor(c), QSocketNotifier::Read, qApp);
        QObject::connect(notifier, &QSocketNotifier::activated, notifier, [c, notifier] {
            while (xcb_generic_event_t* event = xcb_poll_for_event(c)) {
                deliverIfKey(event);
                std::free(event);
            }
            if (xcb_connection_has_error(c)) notifier->setEnabled(false);   // XWayland is gone
        });
        return Connection{c, rootOf(c, screen)};
    }();
    return own;
}

// Where the grabs go: Qt's connection on X11, our own to XWayland with Qt on
// Wayland, nowhere offscreen
Connection keysConnection() {
    const QString platform = QGuiApplication::platformName();
    if (platform == QLatin1String("xcb")) return qtsConnection();
    const char* display = std::getenv("DISPLAY");
    if (platform.startsWith(QLatin1String("wayland")) && display && *display) return ownConnection();
    return {};
}

xcb_keysym_t keysymFor(UINT vk) {
    if (vk >= 'A' && vk <= 'Z') return XK_a + (vk - 'A');
    if (vk >= '0' && vk <= '9') return XK_0 + (vk - '0');
    if (vk >= VK_F1 && vk <= VK_F12) return XK_F1 + (vk - VK_F1);
    switch (vk) {
        case VK_SPACE: return XK_space;
        case VK_RETURN: return XK_Return;
        case VK_ESCAPE: return XK_Escape;
        case VK_SNAPSHOT: return XK_Print;
        case VK_PAUSE: return XK_Pause;
        default: return 0;
    }
}

// The key that types `sym`, 0 for none - looked for column by column, as
// Xlib's XKeysymToKeycode does
xcb_keycode_t keycodeOf(xcb_connection_t* c, xcb_keysym_t sym) {
    const xcb_setup_t* setup = xcb_get_setup(c);
    const xcb_keycode_t first = setup->min_keycode;
    const auto count = (uint8_t)(setup->max_keycode - first + 1);
    xcb_get_keyboard_mapping_reply_t* map =
        xcb_get_keyboard_mapping_reply(c, xcb_get_keyboard_mapping(c, first, count), nullptr);
    if (!map) return 0;
    const xcb_keysym_t* syms = xcb_get_keyboard_mapping_keysyms(map);
    const int length = xcb_get_keyboard_mapping_keysyms_length(map);
    const int per = map->keysyms_per_keycode;
    xcb_keycode_t found = 0;
    for (int column = 0; column < per && !found; column++)
        for (int code = 0; code * per + column < length && !found; code++)
            if (syms[code * per + column] == sym) found = (xcb_keycode_t)(first + code);
    std::free(map);
    return found;
}

}  // namespace

namespace bedrock_shim {

X11Root qtX11Root() {
    const Connection x = qtsConnection();
    return {x.c, x.root};
}

bool grabGlobalHotkey(int id, UINT modifiers, UINT vk) {
    const Connection x = keysConnection();
    if (!x.c || !x.root) return false;
    const xcb_keysym_t sym = keysymFor(vk);
    if (!sym) return false;
    const xcb_keycode_t keycode = keycodeOf(x.c, sym);
    if (!keycode) return false;
    uint16_t mods = 0;
    if (modifiers & MOD_CONTROL) mods |= XCB_MOD_MASK_CONTROL;
    if (modifiers & MOD_ALT) mods |= XCB_MOD_MASK_1;
    if (modifiers & MOD_SHIFT) mods |= XCB_MOD_MASK_SHIFT;
    if (modifiers & MOD_WIN) mods |= XCB_MOD_MASK_4;
    ungrabGlobalHotkey(id);
    // Checked, so that a combination another program holds is an answer
    // here rather than an error in Qt's event stream
    bool taken = true;
    for (uint16_t ignored : kIgnored) {
        const xcb_void_cookie_t cookie = xcb_grab_key_checked(x.c, 0, x.root, mods | ignored, keycode,
                                                              XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC);
        if (xcb_generic_error_t* error = xcb_request_check(x.c, cookie)) {
            std::free(error);
        } else if (ignored == 0) {
            taken = false;
        }
    }
    grabs().push_back({id, keycode, mods, modifiers, vk});
    return !taken;
}

void ungrabGlobalHotkey(int id) {
    const Connection x = keysConnection();
    if (!x.c) return;
    auto& list = grabs();
    for (auto it = list.begin(); it != list.end();) {
        if (it->id != id) {
            ++it;
            continue;
        }
        for (uint16_t ignored : kIgnored) xcb_ungrab_key(x.c, it->keycode, x.root, it->mods | ignored);
        it = list.erase(it);
    }
    xcb_flush(x.c);
}

}  // namespace bedrock_shim
