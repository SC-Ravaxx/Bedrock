// The desktop portal's conversation, shared by the screen cast and the
// system-wide keys (see PortalBus.h): the bus, options, requests and their
// Response signal, a session and its end. Only with BEDROCK_WITH_PORTAL.
#ifdef BEDROCK_WITH_PORTAL
#include "PortalBus.h"

#include "PortalCapture.h"   // requestPath

#include <cstring>
#include <unistd.h>

namespace SCMiner {
namespace portal_bus {

namespace {
const char* const kDesktop = "org.freedesktop.portal.Desktop";
const char* const kDesktopPath = "/org/freedesktop/portal/desktop";
const char* const kRequest = "org.freedesktop.portal.Request";
const char* const kSession = "org.freedesktop.portal.Session";

std::string responseRule(const std::string& path) {
    return "type='signal',interface='" + std::string(kRequest) + "',member='Response',path='" + path + "'";
}
}  // namespace

std::string takeError(DBusError& e) {
    std::string text = e.message ? e.message : "unknown D-Bus error";
    dbus_error_free(&e);
    return text;
}

Options::Options(DBusMessageIter* args) : args_(args) {
    dbus_message_iter_open_container(args_, DBUS_TYPE_ARRAY, "{sv}", &dict_);
}

void Options::addString(const char* key, const std::string& value) {
    const char* s = value.c_str();
    entry(key, DBUS_TYPE_STRING, DBUS_TYPE_STRING_AS_STRING, &s);
}

void Options::addUint(const char* key, uint32_t value) {
    entry(key, DBUS_TYPE_UINT32, DBUS_TYPE_UINT32_AS_STRING, &value);
}

void Options::addBool(const char* key, bool value) {
    const dbus_bool_t b = value ? TRUE : FALSE;
    entry(key, DBUS_TYPE_BOOLEAN, DBUS_TYPE_BOOLEAN_AS_STRING, &b);
}

void Options::close() { dbus_message_iter_close_container(args_, &dict_); }

void Options::entry(const char* key, int type, const char* signature, const void* value) {
    DBusMessageIter entry, variant;
    dbus_message_iter_open_container(&dict_, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, signature, &variant);
    dbus_message_iter_append_basic(&variant, type, value);
    dbus_message_iter_close_container(&entry, &variant);
    dbus_message_iter_close_container(&dict_, &entry);
}

bool lookup(DBusMessageIter dict, const char* key, DBusMessageIter* value) {
    if (dbus_message_iter_get_arg_type(&dict) != DBUS_TYPE_ARRAY) return false;
    DBusMessageIter entries;
    dbus_message_iter_recurse(&dict, &entries);
    for (; dbus_message_iter_get_arg_type(&entries) == DBUS_TYPE_DICT_ENTRY; dbus_message_iter_next(&entries)) {
        DBusMessageIter entry;
        dbus_message_iter_recurse(&entries, &entry);
        if (dbus_message_iter_get_arg_type(&entry) != DBUS_TYPE_STRING) continue;
        const char* name = nullptr;
        dbus_message_iter_get_basic(&entry, &name);
        if (!name || std::strcmp(name, key) != 0) continue;
        dbus_message_iter_next(&entry);
        if (dbus_message_iter_get_arg_type(&entry) != DBUS_TYPE_VARIANT) return false;
        dbus_message_iter_recurse(&entry, value);
        return true;
    }
    return false;
}

std::string stringIn(DBusMessageIter dict, const char* key) {
    DBusMessageIter v;
    if (!lookup(dict, key, &v)) return {};
    const int type = dbus_message_iter_get_arg_type(&v);
    if (type != DBUS_TYPE_STRING && type != DBUS_TYPE_OBJECT_PATH) return {};
    const char* s = nullptr;
    dbus_message_iter_get_basic(&v, &s);
    return s ? s : "";
}

bool resultsOf(DBusMessage* answer, DBusMessageIter* results) {
    if (!dbus_message_iter_init(answer, results)) return false;
    return dbus_message_iter_next(results) && dbus_message_iter_get_arg_type(results) == DBUS_TYPE_ARRAY;
}

Portal::~Portal() {
    if (!bus_) return;
    dbus_connection_close(bus_);
    dbus_connection_unref(bus_);
}

bool Portal::connect(std::string& error) {
    dbus_threads_init_default();
    DBusError e;
    dbus_error_init(&e);
    bus_ = dbus_bus_get_private(DBUS_BUS_SESSION, &e);
    if (!bus_) {
        error = "no D-Bus session bus: " + takeError(e);
        return false;
    }
    // libdbus ends the whole program when the bus goes, unless told not to
    dbus_connection_set_exit_on_disconnect(bus_, FALSE);
    const char* unique = dbus_bus_get_unique_name(bus_);
    sender_ = unique ? unique : "";
    return true;
}

bool Portal::registerApp(const std::string& appId, std::string& error) {
    DBusMessage* call = dbus_message_new_method_call(kDesktop, kDesktopPath, "org.freedesktop.host.portal.Registry",
                                                     "Register");
    DBusMessageIter args;
    dbus_message_iter_init_append(call, &args);
    const char* id = appId.c_str();
    dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &id);
    Options(&args).close();
    DBusError e;
    dbus_error_init(&e);
    DBusMessage* reply = dbus_connection_send_with_reply_and_block(bus_, call, 5000, &e);
    dbus_message_unref(call);
    if (!reply) {
        error = takeError(e);
        return false;
    }
    dbus_message_unref(reply);
    return true;
}

uint32_t Portal::property(const char* name, std::string& error) {
    DBusMessage* call = dbus_message_new_method_call(kDesktop, kDesktopPath, "org.freedesktop.DBus.Properties", "Get");
    dbus_message_append_args(call, DBUS_TYPE_STRING, &iface_, DBUS_TYPE_STRING, &name, DBUS_TYPE_INVALID);
    DBusError e;
    dbus_error_init(&e);
    DBusMessage* reply = dbus_connection_send_with_reply_and_block(bus_, call, 5000, &e);
    dbus_message_unref(call);
    if (!reply) {
        error = takeError(e);
        return 0;
    }
    uint32_t value = 0;
    DBusMessageIter it, v;
    if (dbus_message_iter_init(reply, &it) && dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_VARIANT) {
        dbus_message_iter_recurse(&it, &v);
        if (dbus_message_iter_get_arg_type(&v) == DBUS_TYPE_UINT32) dbus_message_iter_get_basic(&v, &value);
    }
    dbus_message_unref(reply);
    return value;
}

int Portal::request(const char* method, const std::function<void(DBusMessageIter*, const std::string&)>& fill,
                    const std::atomic<bool>& stopping, Clock::duration within, DBusMessage** answer,
                    std::string& error) {
    const std::string token = "bedrock" + std::to_string(getpid()) + "_" + std::to_string(++requests_);
    std::string path = PortalCapture::requestPath(sender_, token);
    // watched before the call: the answer may come before the reply
    std::string rule = responseRule(path);
    DBusError e;
    dbus_error_init(&e);
    dbus_bus_add_match(bus_, rule.c_str(), &e);
    if (dbus_error_is_set(&e)) {
        error = std::string(method) + ": " + takeError(e);
        return -1;
    }

    DBusMessage* call = dbus_message_new_method_call(kDesktop, kDesktopPath, iface_, method);
    DBusMessageIter args;
    dbus_message_iter_init_append(call, &args);
    fill(&args, token);
    DBusMessage* reply = dbus_connection_send_with_reply_and_block(bus_, call, 30000, &e);
    dbus_message_unref(call);
    if (!reply) {
        error = std::string(method) + ": " + takeError(e);
        dbus_bus_remove_match(bus_, rule.c_str(), nullptr);
        return -1;
    }
    // A portal older than handle_token answers on a path of its own
    const char* handle = nullptr;
    if (dbus_message_get_args(reply, nullptr, DBUS_TYPE_OBJECT_PATH, &handle, DBUS_TYPE_INVALID) && handle &&
        path != handle) {
        dbus_bus_remove_match(bus_, rule.c_str(), nullptr);
        path = handle;
        rule = responseRule(path);
        dbus_bus_add_match(bus_, rule.c_str(), nullptr);
    }
    dbus_message_unref(reply);

    int code = -1;
    const auto until = Clock::now() + within;
    while (code < 0 && !stopping) {
        while (DBusMessage* m = dbus_connection_pop_message(bus_)) {
            const char* at = dbus_message_get_path(m);
            if (code < 0 && dbus_message_is_signal(m, kRequest, "Response") && at && path == at) {
                DBusMessageIter it;
                uint32_t response = 2;
                if (dbus_message_iter_init(m, &it) && dbus_message_iter_get_arg_type(&it) == DBUS_TYPE_UINT32) {
                    dbus_message_iter_get_basic(&it, &response);
                }
                code = (int)response;
                *answer = m;
                continue;
            }
            closes(m);
            dbus_message_unref(m);
        }
        if (code >= 0) break;
        if (Clock::now() > until) {
            error = std::string(method) + ": no answer from the desktop";
            break;
        }
        if (!dbus_connection_read_write(bus_, 100)) {
            error = "the D-Bus session bus went away";
            break;
        }
    }
    dbus_bus_remove_match(bus_, rule.c_str(), nullptr);
    return code;
}

int Portal::createSession(const std::atomic<bool>& stopping, std::string& error) {
    const std::string sessionToken = "bedrock" + std::to_string(getpid()) + "_" + std::to_string(++requests_);
    DBusMessage* answer = nullptr;
    const int code = request("CreateSession", [&](DBusMessageIter* args, const std::string& token) {
        Options o(args);
        o.addString("handle_token", token);
        o.addString("session_handle_token", sessionToken);
        o.close();
    }, stopping, std::chrono::seconds(30), &answer, error);
    DBusMessageIter results;
    if (code == 0 && resultsOf(answer, &results)) session_ = stringIn(results, "session_handle");
    if (answer) dbus_message_unref(answer);
    if (code != 0) return code;
    if (session_.empty()) {
        error = "CreateSession: no session";
        return 2;
    }
    const std::string rule = "type='signal',interface='" + std::string(kSession) + "',member='Closed',path='" +
                             session_ + "'";
    dbus_bus_add_match(bus_, rule.c_str(), nullptr);
    return 0;
}

bool Portal::closes(DBusMessage* message) {
    const char* at = dbus_message_get_path(message);
    if (session_.empty() || !dbus_message_is_signal(message, kSession, "Closed") || !at || session_ != at) {
        return false;
    }
    session_.clear();   // nothing left to close
    return true;
}

void Portal::closeSession() {
    if (session_.empty() || !bus_) return;
    DBusMessage* call = dbus_message_new_method_call(kDesktop, session_.c_str(), kSession, "Close");
    dbus_connection_send(bus_, call, nullptr);
    dbus_connection_flush(bus_);
    dbus_message_unref(call);
    session_.clear();
}

}  // namespace portal_bus
}  // namespace SCMiner

#endif  // BEDROCK_WITH_PORTAL
