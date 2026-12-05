// DiscordLink (DiscordLink.h): the code as it goes and the link's post, the
// service's answers read strictly - a link made, a handle's link with its
// rep and newest reasons, a crew's link in the list - and the words the rep
// is shown with. Nothing here sends anything.
#include "DiscordLink.h"

#include "Crews.h"
#include "MiniJson.h"
#include "TextField.h"

#include <cmath>
#include <cstring>

namespace SCMiner {
namespace DiscordLink {

namespace {

constexpr long long LATEST = 1LL << 52;      // (where a double still holds every second)
const char* const MINUS = "\xE2\x88\x92";    // U+2212, the minus sign

bool objectIn(const std::string& json, JsonValue& out) {
    std::string why;
    return parseJson(json, out, why) && out.kind == JsonValue::Kind::Object;
}

bool saysOk(const JsonValue& answer) {
    const JsonValue* ok = answer.find("ok");
    return ok && ok->kind == JsonValue::Kind::Bool && ok->boolean;
}

// A member that is a whole number from `least` to `most`
bool whole(const JsonValue* v, long long least, long long most, long long& out) {
    if (!v || v->kind != JsonValue::Kind::Number) return false;
    const double d = v->number;
    if (!std::isfinite(d) || d != std::floor(d) || d < (double)least || d > (double)most) return false;
    out = (long long)d;
    return true;
}

bool textOf(const JsonValue& object, const char* key, std::string& out) {
    const JsonValue* v = object.find(key);
    if (!v || v->kind != JsonValue::Kind::String) return false;
    out = v->text;
    return true;
}

// {"plus": n, "minus": n}: both whole, neither below 0
bool repOf(const JsonValue* v, Rep& out) {
    if (!v || v->kind != JsonValue::Kind::Object) return false;
    Rep rep;
    if (!whole(v->find("plus"), 0, LATEST, rep.plus) || !whole(v->find("minus"), 0, LATEST, rep.minus)) return false;
    out = rep;
    return true;
}

// One line of `least` to `most` characters, without a control character
bool lineOf(const std::string& text, size_t least, size_t most) {
    const std::u32string all = Chars::fromUtf8(text);
    if (all.size() < least || all.size() > most) return false;
    for (char32_t c : all) {
        if (c < 0x20 || (c >= 0x7F && c <= 0x9F) || c == 0x2028 || c == 0x2029) return false;
    }
    return true;
}

bool reasonOf(const JsonValue& v, Reason& out) {
    if (v.kind != JsonValue::Kind::Object) return false;
    long long value = 0;
    if (!whole(v.find("value"), -1, 1, value) || value == 0) return false;
    out.value = (int)value;
    if (!textOf(v, "reason", out.reason) || !lineOf(out.reason, REASON_LEAST, REASON_MOST)) return false;
    if (!textOf(v, "giver", out.giver) || !lineOf(out.giver, 1, GIVER_MOST)) return false;
    return whole(v.find("at"), 1, LATEST, out.at);
}

// An optional true or false: false where it is missing, and no answer
// where it is something else
bool flagOf(const JsonValue& object, const char* key, bool& out) {
    const JsonValue* v = object.find(key);
    out = false;
    if (!v) return true;
    if (v->kind != JsonValue::Kind::Bool) return false;
    out = v->boolean;
    return true;
}

}  // namespace

// ---- what is typed ------------------------------------------------------------

std::string code(const std::string& typed) {
    std::string out;
    for (char32_t c : Chars::fromUtf8(typed)) {
        if (Chars::isSpace(c) || c == U'-') continue;
        if (c >= U'a' && c <= U'z') c = c - U'a' + U'A';
        // (a letter of the alphabet is ASCII: anything else spoils the code)
        if (c >= 0x80 || !std::strchr(CODE_LETTERS, (int)c) || c == 0) return "";
        out += (char)c;
    }
    return out.size() == CODE_LENGTH ? out : std::string();
}

std::string body(const std::string& typedCode, const std::string& handle, const std::string& bedrockVersion) {
    const std::string sent = code(typedCode);
    if (sent.empty() || !Crews::handleFits(handle)) return "";
    std::string out = "{\"code\":" + jsonText(sent);
    out += ",\"handle\":" + jsonText(handle);
    out += ",\"version\":" + jsonText(bedrockVersion);
    out += "}";
    return out.size() <= BODY_MOST ? out : std::string();
}

std::string statePath(const std::string& handle) {
    // (the handle's form - A-Z a-z 0-9 _ - - needs no escaping in a path)
    return Crews::handleFits(handle) ? std::string(LINK_PATH) + "/" + handle : std::string();
}

// ---- what the service answers -------------------------------------------------

Outcome outcome(int status, const std::string& code) {
    if (status >= 200 && status < 300) return Outcome::Linked;
    if (status <= 0 || status >= 500) return Outcome::NoConnection;
    if (status == 429) return Outcome::Limited;
    if (status == 404 && code == "code") return Outcome::BadCode;
    if (status == 409 && code == "taken") return Outcome::Taken;
    return Outcome::Refused;
}

Linked linked(const std::string& json) {
    Linked out;
    JsonValue answer;
    if (!objectIn(json, answer) || !saysOk(answer)) return out;
    Linked got;
    if (!textOf(answer, "handle", got.handle) || !Crews::handleFits(got.handle)) return out;
    if (!textOf(answer, "discord", got.discord) || !Crews::discordFits(got.discord)) return out;
    if (!repOf(answer.find("rep"), got.rep)) return out;
    got.read = true;
    return got;
}

Sent sent(int status, const std::string& json) {
    Sent out;
    out.status = status;
    out.code = Crews::codeOf(json);
    out.outcome = outcome(status, out.code);
    if (out.outcome == Outcome::Linked) {
        out.link = linked(json);
        if (!out.link.read) out.outcome = Outcome::NoConnection;   // an answer not of the service's form
    }
    return out;
}

State state(const std::string& json) {
    State out;
    JsonValue answer;
    if (!objectIn(json, answer) || !saysOk(answer)) return out;
    const JsonValue* linkedMember = answer.find("linked");
    if (!linkedMember || linkedMember->kind != JsonValue::Kind::Bool) return out;
    if (!linkedMember->boolean) {
        out.read = true;
        return out;
    }
    State got;
    got.linked = true;
    if (!textOf(answer, "handle", got.handle) || !Crews::handleFits(got.handle)) return out;
    if (!textOf(answer, "discord", got.discord) || !Crews::discordFits(got.discord)) return out;
    if (!whole(answer.find("since"), 1, LATEST, got.since)) return out;
    if (!repOf(answer.find("rep"), got.rep)) return out;
    const JsonValue* recent = answer.find("recent");
    if (!recent || recent->kind != JsonValue::Kind::Array) return out;
    for (const JsonValue& item : recent->items) {
        Reason reason;
        if (got.recent.size() < RECENT_MOST && reasonOf(item, reason)) got.recent.push_back(std::move(reason));
    }
    got.read = true;
    return got;
}

bool crewLink(const JsonValue& crew, bool& linked, Rep& rep, bool& test) {
    linked = false;
    rep = Rep{};
    test = false;
    if (!flagOf(crew, "linked", linked) || !flagOf(crew, "test", test)) return false;
    const JsonValue* given = crew.find("rep");
    return !given || repOf(given, rep);
}

// ---- the words ------------------------------------------------------------------

bool repShown(const Rep& rep) {
    return rep.plus > 0 || rep.minus > 0;
}

std::string plusWords(const Rep& rep) {
    return rep.plus > 0 ? "+" + std::to_string(rep.plus) : std::string();
}

std::string minusWords(const Rep& rep) {
    return rep.minus > 0 ? MINUS + std::to_string(rep.minus) : std::string();
}

std::string repWords(const Rep& rep) {
    const std::string plus = plusWords(rep), minus = minusWords(rep);
    if (plus.empty()) return minus;
    return minus.empty() ? plus : plus + " " + minus;
}

std::string valueWords(int value) {
    return value < 0 ? std::string(MINUS) + "1" : std::string("+1");
}

std::string ageWords(long long seconds) {
    if (seconds < 24 * 3600LL) return Crews::agoWords(seconds);
    const long long days = seconds / (24 * 3600LL);
    return std::to_string(days) + (days == 1 ? " day ago" : " days ago");
}

std::string handleKey(const std::string& handle) {
    std::string key = handle;
    for (char& c : key) {
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    }
    return key;
}

bool sameHandle(const std::string& a, const std::string& b) {
    return handleKey(a) == handleKey(b);
}

}  // namespace DiscordLink
}  // namespace SCMiner
