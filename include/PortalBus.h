#pragma once
// What the two users of the desktop's portal share - the screen cast
// (PortalCapture.cpp) and the system-wide keys (src/linux/PortalHotkeys.cpp):
// a private connection to the session bus, the a{sv} options every call
// takes, requests with the Response signal each is answered with, and a
// session. Only in builds with libdbus' headers (BEDROCK_WITH_PORTAL).

#include <dbus/dbus.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>

namespace SCMiner {
namespace portal_bus {

using Clock = std::chrono::steady_clock;

// libdbus' error as text, the error freed
std::string takeError(DBusError& e);

// The a{sv} of options. Named adders, not overloads: a string literal would
// pick the bool one.
class Options {
public:
    explicit Options(DBusMessageIter* args);
    void addString(const char* key, const std::string& value);
    void addUint(const char* key, uint32_t value);
    void addBool(const char* key, bool value);
    void close();

private:
    void entry(const char* key, int type, const char* signature, const void* value);
    DBusMessageIter* args_;
    DBusMessageIter dict_;
};

// Steps into the variant under `key` in the a{sv} `dict` stands on
bool lookup(DBusMessageIter dict, const char* key, DBusMessageIter* value);
// The string (or object path) under `key`, empty without one
std::string stringIn(DBusMessageIter dict, const char* key);
// The results a{sv} of a Response signal (u response, a{sv} results)
bool resultsOf(DBusMessage* answer, DBusMessageIter* results);

// One conversation with one of the portal's interfaces
class Portal {
public:
    explicit Portal(const char* iface) : iface_(iface) {}
    ~Portal();
    Portal(const Portal&) = delete;
    Portal& operator=(const Portal&) = delete;

    // A private connection to the session bus, for this thread alone
    bool connect(std::string& error);
    DBusConnection* bus() const { return bus_; }

    // Tells the portal which program this connection is
    // (org.freedesktop.host.portal.Registry, xdg-desktop-portal 1.19 and
    // later): before any other call, and only with a desktop entry named
    // `appId`.desktop - without one the portal refuses, and the connection
    // is best not used further
    bool registerApp(const std::string& appId, std::string& error);

    // A property of the interface, 0 when there is none - then `error` says why
    uint32_t property(const char* name, std::string& error);

    // One request: the call, then the Response signal on the request's path.
    // `fill` appends the call's arguments and is handed the request's
    // handle_token. Returns the response - 0 done, 1 cancelled by the player,
    // 2 failed - with the signal in `answer` (the caller unrefs it); -1 when
    // no answer came (stopping, `within` over, the bus gone), `error` saying
    // why.
    int request(const char* method, const std::function<void(DBusMessageIter*, const std::string&)>& fill,
                const std::atomic<bool>& stopping, Clock::duration within, DBusMessage** answer,
                std::string& error);

    // CreateSession: the session's path kept and its Closed signal watched.
    // The response as request() gives it.
    int createSession(const std::atomic<bool>& stopping, std::string& error);
    const std::string& session() const { return session_; }
    // Whether `message` is the desktop closing the session; it is gone then
    bool closes(DBusMessage* message);
    // Ends the session, if there is one
    void closeSession();

private:
    const char* iface_;
    DBusConnection* bus_ = nullptr;
    std::string sender_;
    std::string session_;
    int requests_ = 0;
};

}  // namespace portal_bus
}  // namespace SCMiner
