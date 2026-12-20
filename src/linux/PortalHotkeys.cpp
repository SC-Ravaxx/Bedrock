// PortalHotkeys (see PortalHotkeys.h): the GlobalShortcuts portal's session
// on a thread of its own - the application ID and its desktop entry, the
// keys bound, the presses - and, at the end, the shim's side of it: the keys
// RegisterHotKey takes handed over, a press handed back as WM_HOTKEY. The
// helpers up to the BEDROCK_WITH_PORTAL line need no desktop.
#ifdef BEDROCK_WITH_PORTAL
#include "PortalBus.h"
#endif

#include "PortalHotkeys.h"

#include "Win32ShimInternal.h"   // MOD_ and VK_, postMessage

#include <QCoreApplication>
#include <QMetaObject>

#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

namespace SCMiner {

// ---- the parts without a desktop ----

namespace {

// The words the desktop shows beside each of Bedrock's keys, and the ids it
// keeps them under
struct Known {
    unsigned modifiers;   // the MOD_ flags, without MOD_NOREPEAT
    unsigned vk;
    const char* id;
    const char* description;
};
const Known kKnown[] = {
    {MOD_CONTROL | MOD_ALT, 'S', "snapshot", "Bug report snapshot"},
    {MOD_CONTROL | MOD_ALT, 'K', "keep-recording", "Keep the last minutes of the scan recording"},
    {0, VK_INSERT, "windows", "Open windows in front of the game, again back to it"},
};

const Known* known(const PortalHotkeys::Key& key) {
    const unsigned modifiers = key.modifiers & ~(unsigned)MOD_NOREPEAT;
    for (const Known& k : kKnown)
        if (k.modifiers == modifiers && k.vk == key.vk) return &k;
    return nullptr;
}

// The first line of an entry Bedrock wrote: that one it may write again
// (the AppImage moved), never one of the player's own
const char* const kOwnLine = "# Written by Bedrock for its system-wide keys on Wayland";

}  // namespace

const char* PortalHotkeys::appId() { return "io.github.sc_ravaxx.Bedrock"; }

std::string PortalHotkeys::trigger(unsigned modifiers, unsigned vk) {
    // the key by its xkb name, as X11Hotkeys.cpp grabs it
    std::string key;
    if (vk >= 'A' && vk <= 'Z') key = std::string(1, (char)('a' + (vk - 'A')));
    else if (vk >= '0' && vk <= '9') key = std::string(1, (char)vk);
    else if (vk >= VK_F1 && vk <= VK_F12) key = "F" + std::to_string(vk - VK_F1 + 1);
    else {
        switch (vk) {
            case VK_SPACE: key = "space"; break;
            case VK_RETURN: key = "Return"; break;
            case VK_ESCAPE: key = "Escape"; break;
            case VK_SNAPSHOT: key = "Print"; break;
            case VK_PAUSE: key = "Pause"; break;
            case VK_INSERT: key = "Insert"; break;
            default: return {};
        }
    }
    std::string out;
    if (modifiers & MOD_CONTROL) out += "CTRL+";
    if (modifiers & MOD_ALT) out += "ALT+";
    if (modifiers & MOD_SHIFT) out += "SHIFT+";
    if (modifiers & MOD_WIN) out += "LOGO+";
    return out + key;
}

std::string PortalHotkeys::shortcutId(const Key& key) {
    if (const Known* k = known(key)) return k->id;
    const std::string named = trigger(key.modifiers, key.vk);
    if (named.empty()) return "key-" + std::to_string(key.id);
    std::string id = "key-";
    for (char c : named) id += c == '+' ? '-' : (char)std::tolower((unsigned char)c);
    return id;
}

std::string PortalHotkeys::description(const Key& key) {
    if (const Known* k = known(key)) return k->description;
    return "Bedrock " + trigger(key.modifiers, key.vk);
}

std::string PortalHotkeys::execArgument(const std::string& path) {
    if (path.empty() || path.find_first_of("\r\n") != std::string::npos) return {};
    // a per cent sign would start a field code
    std::string arg;
    for (char c : path) {
        if (c == '%') arg += "%%";
        else arg += c;
    }
    if (arg.find_first_of(" \t\"'\\<>~|&;$*?#()`") == std::string::npos) return arg;
    // Quoted: ", ` and $ take a backslash, a backslash takes one more - and
    // the file's own string rule doubles each of those backslashes again
    std::string quoted = "\"";
    for (char c : arg) {
        if (c == '\\') quoted += "\\\\\\\\";
        else if (c == '"' || c == '`' || c == '$') quoted += std::string("\\\\") + c;
        else quoted += c;
    }
    return quoted + "\"";
}

std::string PortalHotkeys::desktopEntry(const std::string& program) {
    const std::string exec = execArgument(program);
    if (exec.empty()) return {};
    std::string out = kOwnLine;
    out += "\n[Desktop Entry]\n";
    out += "Type=Application\n";
    out += "Name=Bedrock\n";
    out += "Comment=Mining companion for Star Citizen\n";
    out += "Exec=" + exec + "\n";
    out += "Terminal=false\n";
    out += "NoDisplay=true\n";
    return out;
}

bool PortalHotkeys::ownEntry(const std::string& text) { return text.rfind(kOwnLine, 0) == 0; }

std::filesystem::path PortalHotkeys::desktopEntryFile(const char* dataHome, const char* home) {
    const std::string file = std::string(appId()) + ".desktop";
    // the base directory spec: an XDG_DATA_HOME that is not absolute counts
    // as not set
    if (dataHome && *dataHome == '/') return std::filesystem::path(dataHome) / "applications" / file;
    if (home && *home) return std::filesystem::path(home) / ".local" / "share" / "applications" / file;
    return {};
}

#ifndef BEDROCK_WITH_PORTAL

// Built without libdbus' headers: no portal, the keys stay X11's
struct PortalHotkeys::Impl {};

PortalHotkeys::PortalHotkeys(std::function<void(int)>) : impl_(std::make_unique<Impl>()) {}
PortalHotkeys::~PortalHotkeys() = default;
void PortalHotkeys::want(const Key&) {}
void PortalHotkeys::drop(int) {}
void PortalHotkeys::start() {}

#else

namespace {

using Clock = std::chrono::steady_clock;
using portal_bus::Options;
using portal_bus::resultsOf;

const char* const kShortcuts = "org.freedesktop.portal.GlobalShortcuts";
// The desktop's dialog: as long as the player takes
constexpr auto kAnswerWithin = std::chrono::minutes(10);
// The window takes its keys one after another: bound once they rest
constexpr auto kSettle = std::chrono::milliseconds(500);
// A portal that went away and came back is asked again after this
constexpr auto kAgainAfter = std::chrono::seconds(3);

// The program the entry starts: the AppImage when Bedrock runs from one,
// else this binary
std::string program() {
    if (const char* image = std::getenv("APPIMAGE"); image && *image) return image;
    std::error_code ec;
    const auto self = std::filesystem::read_symlink("/proc/self/exe", ec);
    return ec ? std::string() : self.string();
}

// The hidden desktop entry the portal looks the application ID up by:
// written unless it is there already, or is the player's own. True when it
// wrote one.
bool writeEntry() {
    namespace fs = std::filesystem;
    const fs::path file = PortalHotkeys::desktopEntryFile(std::getenv("XDG_DATA_HOME"), std::getenv("HOME"));
    const std::string text = PortalHotkeys::desktopEntry(program());
    if (file.empty() || text.empty()) return false;
    std::error_code ec;
    if (fs::exists(file, ec)) {
        std::ifstream in(file, std::ios::binary);
        std::stringstream had;
        had << in.rdbuf();
        if (had.str() == text || !PortalHotkeys::ownEntry(had.str())) return false;
    }
    fs::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();
    if (!out) {
        std::cout << "[hotkeys] could not write " << file.string() << std::endl;
        return false;
    }
    std::cout << "[hotkeys] wrote " << file.string() << std::endl;
    return true;
}

// What the desktop bound, one line each: the id and the keys it gave it
void reportBound(DBusMessageIter results) {
    DBusMessageIter list, entry;
    if (!portal_bus::lookup(results, "shortcuts", &list) ||
        dbus_message_iter_get_arg_type(&list) != DBUS_TYPE_ARRAY) {
        std::cout << "[hotkeys] the desktop bound the keys" << std::endl;
        return;
    }
    dbus_message_iter_recurse(&list, &entry);
    for (; dbus_message_iter_get_arg_type(&entry) == DBUS_TYPE_STRUCT; dbus_message_iter_next(&entry)) {
        DBusMessageIter field;
        dbus_message_iter_recurse(&entry, &field);
        if (dbus_message_iter_get_arg_type(&field) != DBUS_TYPE_STRING) continue;
        const char* id = nullptr;
        dbus_message_iter_get_basic(&field, &id);
        dbus_message_iter_next(&field);
        const std::string keys = portal_bus::stringIn(field, "trigger_description");
        std::cout << "[hotkeys] " << (id ? id : "?") << ": " << (keys.empty() ? "no key" : keys) << std::endl;
    }
}

}  // namespace

struct PortalHotkeys::Impl {
    std::function<void(int)> pressed;

    std::mutex lock;                  // what follows, up to the worker
    std::condition_variable wake;
    std::vector<Key> keys;
    unsigned changes = 0;             // counts every change of `keys`
    Clock::time_point changedAt{};
    bool started = false;

    std::thread worker;
    std::atomic<bool> stopping{false};

    // How a session ended: the keys changed, the portal is to be asked
    // again, or not at all any more (refused, failed, closed)
    enum class End { Changed, Again, GiveUp };

    void changed() {
        changes++;
        changedAt = Clock::now();
        wake.notify_all();
    }
    // Waits `d`; false when the program is ending
    bool rest(Clock::duration d) {
        std::unique_lock<std::mutex> g(lock);
        wake.wait_for(g, d, [this] { return stopping.load(); });
        return !stopping;
    }
    void run();
    End session(const std::vector<Key>& now, unsigned made);
    std::unique_ptr<portal_bus::Portal> connectAsBedrock(std::string& why);
};

void PortalHotkeys::Impl::run() {
    unsigned made = 0;   // the change the last session was made for
    for (;;) {
        std::vector<Key> now;
        {
            std::unique_lock<std::mutex> g(lock);
            wake.wait(g, [&] { return stopping || changes != made; });
            while (!stopping && Clock::now() - changedAt < kSettle) wake.wait_for(g, kSettle);
            if (stopping) return;
            now = keys;
            made = changes;
        }
        if (now.empty()) continue;
        const End end = session(now, made);
        if (end == End::GiveUp) return;
        if (end == End::Again) {
            if (!rest(kAgainAfter)) return;
            made = 0;   // a new session for the same keys
        }
    }
}

// A connection the portal knows as Bedrock. Outside a sandbox the portal
// takes a program's application ID only with a desktop entry of that name.
// Without one it may still know it by the menu entry it was started from,
// or, older than 1.19, need no ID at all.
std::unique_ptr<portal_bus::Portal> PortalHotkeys::Impl::connectAsBedrock(std::string& why) {
    const bool wrote = writeEntry();
    std::string refused;
    // An entry written a moment ago may not be known to the portal yet: it
    // notices a new file at once, a folder that was missing within seconds
    for (const int wait : {0, 1, 2, 3}) {
        if (wait && (!wrote || !rest(std::chrono::seconds(wait)))) break;
        auto p = std::make_unique<portal_bus::Portal>(kShortcuts);
        if (!p->connect(why)) return nullptr;
        if (p->registerApp(PortalHotkeys::appId(), refused)) return p;
    }
    if (stopping) return nullptr;
    std::cout << "[hotkeys] the desktop took no application ID (" << refused << ")" << std::endl;
    // a refused registration leaves its connection unfit: a fresh one
    auto p = std::make_unique<portal_bus::Portal>(kShortcuts);
    if (!p->connect(why)) return nullptr;
    return p;
}

PortalHotkeys::Impl::End PortalHotkeys::Impl::session(const std::vector<Key>& now, unsigned made) {
    std::string why;
    auto p = connectAsBedrock(why);
    if (!p) {
        if (!stopping) std::cout << "[hotkeys] no desktop portal: " << why << std::endl;
        return End::GiveUp;
    }
    if (!p->property("version", why)) {
        std::cout << "[hotkeys] the desktop has no global shortcuts portal (" << why << ")" << std::endl;
        return End::GiveUp;
    }
    why.clear();
    int code = p->createSession(stopping, why);
    if (code != 0) {
        if (!stopping) {
            std::cout << "[hotkeys] the desktop opened no session for the keys"
                      << (why.empty() ? " (answer " + std::to_string(code) + ")" : ": " + why) << std::endl;
        }
        return End::GiveUp;
    }

    // The presses, and the portal itself going and coming back: its
    // sessions go with it
    DBusConnection* bus = p->bus();
    const std::string activated = "type='signal',interface='" + std::string(kShortcuts) + "',member='Activated'";
    const std::string owner =
        "type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus',member='NameOwnerChanged',"
        "arg0='org.freedesktop.portal.Desktop'";
    dbus_bus_add_match(bus, activated.c_str(), nullptr);
    dbus_bus_add_match(bus, owner.c_str(), nullptr);

    // The desktop's dialog lets the player take the keys or change them
    DBusMessage* answer = nullptr;
    code = p->request("BindShortcuts", [&](DBusMessageIter* args, const std::string& token) {
        const char* session = p->session().c_str();
        dbus_message_iter_append_basic(args, DBUS_TYPE_OBJECT_PATH, &session);
        DBusMessageIter list;
        dbus_message_iter_open_container(args, DBUS_TYPE_ARRAY, "(sa{sv})", &list);
        for (const Key& key : now) {
            const std::string id = shortcutId(key), keys = trigger(key.modifiers, key.vk);
            DBusMessageIter entry;
            dbus_message_iter_open_container(&list, DBUS_TYPE_STRUCT, nullptr, &entry);
            const char* name = id.c_str();
            dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &name);
            Options o(&entry);
            o.addString("description", description(key));
            if (!keys.empty()) o.addString("preferred_trigger", keys);
            o.close();
            dbus_message_iter_close_container(&list, &entry);
        }
        dbus_message_iter_close_container(args, &list);
        const char* parent = "";
        dbus_message_iter_append_basic(args, DBUS_TYPE_STRING, &parent);
        Options o(args);
        o.addString("handle_token", token);
        o.close();
    }, stopping, kAnswerWithin, &answer, why);
    if (code != 0) {
        if (answer) dbus_message_unref(answer);
        p->closeSession();
        if (stopping) return End::GiveUp;
        if (code == 1) std::cout << "[hotkeys] the player bound no keys" << std::endl;
        else std::cout << "[hotkeys] binding the keys failed: " << (why.empty() ? "BindShortcuts" : why) << std::endl;
        return End::GiveUp;
    }
    DBusMessageIter results;
    if (resultsOf(answer, &results)) reportBound(results);
    dbus_message_unref(answer);

    End end = End::GiveUp;
    bool over = false;
    while (!stopping && !over) {
        while (DBusMessage* m = dbus_connection_pop_message(bus)) {
            if (p->closes(m)) {
                std::cout << "[hotkeys] the desktop ended the keys' session" << std::endl;
                over = true;
            } else if (dbus_message_is_signal(m, kShortcuts, "Activated")) {
                const char* session = nullptr;
                const char* id = nullptr;
                if (dbus_message_get_args(m, nullptr, DBUS_TYPE_OBJECT_PATH, &session, DBUS_TYPE_STRING, &id,
                                          DBUS_TYPE_INVALID) &&
                    session && id && p->session() == session) {
                    for (const Key& key : now)
                        if (shortcutId(key) == id) pressed(key.id);
                }
            } else if (dbus_message_is_signal(m, "org.freedesktop.DBus", "NameOwnerChanged")) {
                const char* name = nullptr;
                const char* before = nullptr;
                const char* after = nullptr;
                if (dbus_message_get_args(m, nullptr, DBUS_TYPE_STRING, &name, DBUS_TYPE_STRING, &before,
                                          DBUS_TYPE_STRING, &after, DBUS_TYPE_INVALID) &&
                    after && *after) {
                    std::cout << "[hotkeys] the desktop portal restarted - binding the keys again" << std::endl;
                    end = End::Again;
                    over = true;
                }
            }
            dbus_message_unref(m);
        }
        if (over) break;
        {
            std::lock_guard<std::mutex> g(lock);
            if (changes != made) {
                end = End::Changed;
                break;
            }
        }
        if (!dbus_connection_read_write(bus, 200)) {
            std::cout << "[hotkeys] the D-Bus session bus went away" << std::endl;
            break;
        }
    }
    p->closeSession();
    return stopping ? End::GiveUp : end;
}

PortalHotkeys::PortalHotkeys(std::function<void(int)> pressed) : impl_(std::make_unique<Impl>()) {
    impl_->pressed = std::move(pressed);
}

PortalHotkeys::~PortalHotkeys() {
    {
        std::lock_guard<std::mutex> g(impl_->lock);
        impl_->stopping = true;
        impl_->wake.notify_all();
    }
    if (impl_->worker.joinable()) impl_->worker.join();
}

void PortalHotkeys::want(const Key& key) {
    std::lock_guard<std::mutex> g(impl_->lock);
    for (Key& k : impl_->keys) {
        if (k.id != key.id) continue;
        if (k.modifiers == key.modifiers && k.vk == key.vk) return;
        k = key;
        impl_->changed();
        return;
    }
    impl_->keys.push_back(key);
    impl_->changed();
}

void PortalHotkeys::drop(int id) {
    std::lock_guard<std::mutex> g(impl_->lock);
    if (std::erase_if(impl_->keys, [id](const Key& k) { return k.id == id; })) impl_->changed();
}

void PortalHotkeys::start() {
    std::lock_guard<std::mutex> g(impl_->lock);
    if (impl_->started) return;
    impl_->started = true;
    std::cout << "[hotkeys] asking the desktop for the system-wide keys" << std::endl;
    impl_->worker = std::thread([impl = impl_.get()] { impl->run(); });
}

#endif  // BEDROCK_WITH_PORTAL

}  // namespace SCMiner

// ---- the shim's side ----

namespace bedrock_shim {

namespace {

struct Wanted {
    UINT modifiers;
    UINT vk;
};

// RegisterHotKey's keys as the portal has them, for the message a press
// becomes; the GUI's thread alone
std::map<int, Wanted>& wanted() {
    static std::map<int, Wanted> keys;
    return keys;
}

SCMiner::PortalHotkeys& portalKeys() {
    static SCMiner::PortalHotkeys keys([](int id) {
        // on the portal's thread: the press goes over to the GUI's
        QCoreApplication* app = QCoreApplication::instance();
        if (!app) return;
        QMetaObject::invokeMethod(app, [id] {
            const auto it = wanted().find(id);
            if (it == wanted().end()) return;   // given up in the meantime
            postMessage(nullptr, WM_HOTKEY, (WPARAM)id, MAKELPARAM(it->second.modifiers & 0xFF, it->second.vk));
        }, Qt::QueuedConnection);
    });
    return keys;
}

}  // namespace

void wantPortalHotkey(int id, UINT modifiers, UINT vk) {
    wanted()[id] = {modifiers, vk};
    portalKeys().want({id, modifiers, vk});
}

void dropPortalHotkey(int id) {
    wanted().erase(id);
    portalKeys().drop(id);
}

void startHotkeyPortal() { portalKeys().start(); }

}  // namespace bedrock_shim
