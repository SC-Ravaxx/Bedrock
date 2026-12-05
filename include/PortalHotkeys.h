#pragma once
// The system-wide keys through the desktop's GlobalShortcuts portal, for a
// game on the Wayland desktop itself. A key grab (src/linux/X11Hotkeys.cpp)
// only sees keys while an X11 window has the focus; while a native Wayland
// window has it, only the desktop hands keys on - and only to a program it
// knows by an application ID, one that names a desktop entry.
//
// Asked for once the screen-cast portal shares the game (ScreenCapture), so
// a player whose game X11 sees is never asked. The desktop lets the player
// confirm the keys the first time. The conversation runs on a thread of its
// own; a key pressed comes back through `pressed`, on that thread.

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace SCMiner {

class PortalHotkeys {
public:
    // A key as RegisterHotKey takes it: its id, the MOD_ flags, the virtual key
    struct Key {
        int id = 0;
        unsigned modifiers = 0;
        unsigned vk = 0;
    };

    explicit PortalHotkeys(std::function<void(int id)> pressed);
    ~PortalHotkeys();
    PortalHotkeys(const PortalHotkeys&) = delete;
    PortalHotkeys& operator=(const PortalHotkeys&) = delete;

    // The keys wanted. Once started, a change is bound after a short pause,
    // in a new session: the desktop binds a session's keys only once.
    void want(const Key& key);
    void drop(int id);
    // From now on the keys go through the desktop, until the program ends
    void start();

    // ---- the parts without a desktop, public for the self-test ----

    // The application ID the desktop knows Bedrock by
    static const char* appId();
    // A key as the shortcuts spec writes a trigger ("CTRL+ALT+s"), empty
    // for a key it has no name for
    static std::string trigger(unsigned modifiers, unsigned vk);
    // The shortcut's id with the desktop, and the words it shows beside it
    static std::string shortcutId(const Key& key);
    static std::string description(const Key& key);
    // The hidden desktop entry for appId() that starts `program`; empty for
    // a path no Exec line can carry
    static std::string desktopEntry(const std::string& program);
    // `path` as one argument of a desktop entry's Exec line
    static std::string execArgument(const std::string& path);
    // Whether `text` is an entry Bedrock wrote (and may write again)
    static bool ownEntry(const std::string& text);
    // Where the entry goes: $XDG_DATA_HOME/applications, else
    // ~/.local/share/applications; empty with neither
    static std::filesystem::path desktopEntryFile(const char* dataHome, const char* home);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace SCMiner
