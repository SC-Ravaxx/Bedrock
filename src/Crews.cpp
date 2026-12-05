// Crews (Crews.h): the post's body and its faults, the Discord name and the
// text as they go, what goes along with them, the answers of the service
// read strictly, what came of a request, the player's own crew as listed,
// the words a crew is shown with, the PC's time zone and the handle off a
// line of Game.log, and the list as the page shows it. Nothing here sends
// anything.
#include "Crews.h"

#include "GameLogLine.h"
#include "MiniJson.h"
#include "TextField.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace SCMiner {
namespace Crews {

namespace {

const char* const DOT = "  \xC2\xB7  ";   // "  ·  ": what parts of a line are put together with

bool isLowerHex(const std::string& s, size_t length) {
    if (s.size() != length) return false;
    for (char c : s) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

// A control character, as the service refuses one in a line: C0, DEL, C1
bool isControl(char32_t c) {
    return c < 0x20 || (c >= 0x7F && c <= 0x9F);
}

// One line without a control character, `most` characters at most
bool oneLine(const std::string& text, size_t most) {
    const std::u32string all = Chars::fromUtf8(text);
    if (all.size() > most) return false;
    for (char32_t c : all) {
        if (isControl(c) || c == 0x2028 || c == 0x2029) return false;
    }
    return true;
}

// A value as it goes in a post's line: one line, its ends trimmed, and ""
// where it is longer than its room
std::string lineOrNone(const std::string& value, size_t most) {
    const std::u32string plain = Chars::trimmed(Chars::plain(Chars::fromUtf8(value), false));
    return plain.size() <= most ? Chars::toUtf8(plain) : std::string();
}

bool channelFits(const std::string& channel) {
    if (channel.size() > 20) return false;
    for (char c : channel) {
        if (!((c >= 'A' && c <= 'Z') || c == '-')) return false;
    }
    return true;
}

// A JSON number that is a whole number within a long long's safe range
bool wholeNumber(const JsonValue* v, long long least, long long most, long long& out) {
    if (!v || v->kind != JsonValue::Kind::Number) return false;
    const double d = v->number;
    if (!std::isfinite(d) || d != std::floor(d) || d < (double)least || d > (double)most) return false;
    out = (long long)d;
    return true;
}

bool textMember(const JsonValue& object, const char* key, std::string& out) {
    const JsonValue* v = object.find(key);
    if (!v || v->kind != JsonValue::Kind::String) return false;
    out = v->text;
    return true;
}

// A crew's name and voice link as the list gives them: "" where a service
// from before them lists none; false where one is not a text or out of form
// (a name of 3 to 32 characters on one line, a voice link voiceFits takes)
bool nameAndVoice(const JsonValue& v, std::string& name, std::string& voice) {
    name.clear();
    voice.clear();
    if (const JsonValue* given = v.find("name")) {
        if (given->kind != JsonValue::Kind::String) return false;
        name = given->text;
        if (!name.empty() && (!oneLine(name, NAME_MOST) || characters(name) < NAME_LEAST)) return false;
    }
    if (const JsonValue* given = v.find("voice")) {
        if (given->kind != JsonValue::Kind::String) return false;
        voice = given->text;
        if (!voice.empty() && !voiceFits(voice)) return false;
    }
    return true;
}

bool parsed(const std::string& json, JsonValue& out) {
    std::string why;
    return parseJson(json, out, why) && out.kind == JsonValue::Kind::Object;
}

bool saysOk(const JsonValue& answer) {
    const JsonValue* ok = answer.find("ok");
    return ok && ok->kind == JsonValue::Kind::Bool && ok->boolean;
}

// One crew of the list, as the contract has it; false where it does not keep to it
bool crewOf(const JsonValue& v, Crew& out) {
    if (v.kind != JsonValue::Kind::Object) return false;
    long long tz = 0;
    constexpr long long LATEST = 1LL << 52;   // (where a double still holds every second)
    if (!textMember(v, "id", out.id) || !idFits(out.id)) return false;
    if (!textMember(v, "handle", out.handle) || !handleFits(out.handle)) return false;
    if (!textMember(v, "discord", out.discord) || !discordFits(out.discord)) return false;
    if (!textMember(v, "text", out.text) || !oneLine(out.text, TEXT_MOST) || characters(out.text) == 0) return false;
    if (!textMember(v, "ship", out.ship) || !oneLine(out.ship, SHIP_MOST)) return false;
    if (!textMember(v, "place", out.place) || !oneLine(out.place, PLACE_MOST)) return false;
    if (!wholeNumber(v.find("tz"), ZONE_WEST_MOST, ZONE_EAST_MOST, tz)) return false;
    out.tz = (int)tz;
    if (!textMember(v, "channel", out.channel) || !channelFits(out.channel)) return false;
    if (!wholeNumber(v.find("posted"), 1, LATEST, out.posted)) return false;
    if (!wholeNumber(v.find("ends"), out.posted, LATEST, out.ends)) return false;
    // its link and rep, where the service lists them (CONTRACT_link.md)
    if (!DiscordLink::crewLink(v, out.linked, out.rep, out.test)) return false;
    // its name and voice link, where it lists them (CONTRACT_voice.md)
    if (!nameAndVoice(v, out.name, out.voice)) return false;
    return true;
}

// Whether `c` counts towards a word for the link check's word boundaries:
// a letter, a figure or the underscore - and, `beyondAscii`, any character
// beyond ASCII, which errs on the side of no link (see hasLink)
bool wordish(char32_t c, bool beyondAscii = true) {
    return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || (c >= U'0' && c <= U'9') || c == U'_' ||
           (beyondAscii && c >= 0x80);
}

bool domainish(char32_t c) {
    return (c >= U'a' && c <= U'z') || (c >= U'0' && c <= U'9') || c == U'-';
}

bool startsWith(const std::u32string& s, size_t at, const char* word) {
    for (size_t k = 0; word[k]; k++) {
        if (at + k >= s.size() || s[at + k] != (char32_t)(unsigned char)word[k]) return false;
    }
    return true;
}

bool holds(const std::u32string& s, const char* word) {
    for (size_t at = 0; at < s.size(); at++) {
        if (startsWith(s, at, word)) return true;
    }
    return false;
}

}  // namespace

// ---- the handle off the game ------------------------------------------------

bool handleFits(const std::string& handle) {
    if (handle.size() < 3 || handle.size() > 60) return false;
    for (char c : handle) {
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return false;
    }
    return true;
}

std::string handleIn(std::string_view line) {
    // 4.x's login line
    static constexpr std::string_view LOGIN = "User Login Success - Handle[";
    if (const size_t at = line.find(LOGIN); at != std::string_view::npos) {
        const size_t from = at + LOGIN.size();
        const size_t to = line.find(']', from);
        if (to == std::string_view::npos) return "";
        const std::string handle(line.substr(from, to - from));
        return handleFits(handle) ? handle : std::string();
    }
    // the account's character at login, which 4.x writes too and 5.0 alone;
    // its state left aside (STATE_UNSPECIFIED on the first login after a wipe)
    static constexpr std::string_view CHARACTER = "<AccountLoginCharacterStatus_Character> Character: ";
    static constexpr std::string_view NAME = " - name ";
    static constexpr std::string_view STATE = " - state ";
    const size_t at = line.find(CHARACTER);
    if (at == std::string_view::npos) return "";
    const size_t name = line.find(NAME, at + CHARACTER.size());
    if (name == std::string_view::npos) return "";
    const size_t from = name + NAME.size();
    const size_t to = line.find(STATE, from);
    if (to == std::string_view::npos) return "";
    const std::string handle(line.substr(from, to - from));
    return handleFits(handle) ? handle : std::string();
}

// ---- what is typed ------------------------------------------------------------

std::string discordName(const std::string& typed) {
    std::string name = Chars::toUtf8(Chars::trimmed(Chars::plain(Chars::fromUtf8(typed), false)));
    if (!name.empty() && name[0] == '@') name.erase(0, 1);
    for (char& c : name) {
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    }
    return name;
}

bool discordFits(const std::string& name) {
    if (name.size() < 2 || name.size() > 32 || name.find("..") != std::string::npos) return false;
    for (char c : name) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.')) return false;
    }
    return true;
}

std::string crewText(const std::string& typed) {
    return Chars::toUtf8(Chars::trimmed(Chars::plain(Chars::fromUtf8(typed), false)));
}

size_t characters(const std::string& text) {
    return Chars::fromUtf8(text).size();
}

namespace {

// hasLink and mayHoldLink: a character beyond ASCII next to a word like a
// domain one of the word's letters (`beyondAsciiInWords`), or not
bool linkIn(const std::string& text, bool beyondAsciiInWords) {
    // in lower case: the service looks case aside
    std::u32string s = Chars::fromUtf8(text);
    for (char32_t& c : s) {
        if (c >= U'A' && c <= U'Z') c = c - U'A' + U'a';
    }
    if (holds(s, "http://") || holds(s, "https://") || holds(s, "www.")) return true;
    for (const char* invite : {"discord.gg", "discord.com", "discord.io", "discord.me", "discordapp.gg",
                               "discordapp.com", "discordapp.io", "discordapp.me"}) {
        if (holds(s, invite)) return true;
    }
    // a word like a domain: \b[a-z0-9-]+\.(com|net|...)\b - at each point,
    // a run of [a-z0-9-] before it that begins on a word's edge somewhere,
    // and one of the endings after it, ending on a word's edge
    static const char* const ENDINGS[] = {"com", "net", "org", "gg", "io", "me", "tv", "xyz", "ru", "de", "co", "uk",
                                          "ly", "app", "link", "site", "shop", "store"};
    const auto edgeAt = [&](size_t at) {   // \b before s[at]
        const bool before = at > 0 && wordish(s[at - 1], beyondAsciiInWords);
        const bool after = at < s.size() && wordish(s[at], beyondAsciiInWords);
        return before != after;
    };
    for (size_t dot = 1; dot + 1 < s.size(); dot++) {
        if (s[dot] != U'.') continue;
        bool ending = false;
        for (const char* e : ENDINGS) {
            if (startsWith(s, dot + 1, e) && edgeAt(dot + 1 + std::char_traits<char>::length(e))) ending = true;
        }
        if (!ending) continue;
        for (size_t from = dot; from > 0 && domainish(s[from - 1]); from--) {
            if (edgeAt(from - 1)) return true;
        }
    }
    return false;
}

}  // namespace

bool hasLink(const std::string& text) {
    return linkIn(text, true);
}

bool mayHoldLink(const std::string& text) {
    return linkIn(text, false);
}

std::string crewName(const std::string& typed) {
    return crewText(typed);
}

bool voiceFits(const std::string& link) {
    static constexpr std::string_view INVITE = "https://discord.gg/";
    const size_t code = link.size() - (std::min)(link.size(), INVITE.size());
    if (link.compare(0, INVITE.size(), INVITE) != 0 || code < 2 || code > 32) return false;
    for (size_t k = INVITE.size(); k < link.size(); k++) {
        const char c = link[k];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
    }
    return true;
}

Fault fault(const std::string& handle, const std::string& typedDiscord, const std::string& typedName,
            const std::string& typedText) {
    if (!handleFits(handle)) return Fault::NoHandle;
    const std::string discord = discordName(typedDiscord);
    if (discord.empty()) return Fault::NoDiscord;
    if (!discordFits(discord)) return Fault::DiscordForm;
    const std::string name = crewName(typedName);
    const size_t named = characters(name);
    if (named == 0) return Fault::NoName;
    if (named < NAME_LEAST || named > NAME_MOST) return Fault::NameLength;
    if (hasLink(name)) return Fault::NameLink;
    const std::string text = crewText(typedText);
    const size_t length = characters(text);
    if (length == 0) return Fault::TextEmpty;
    if (length > TEXT_MOST) return Fault::TextTooLong;
    if (hasLink(text)) return Fault::Link;
    return Fault::None;
}

Crew along(const std::string& ship, const std::string& place, int tz, const std::string& channel) {
    Crew out;
    out.ship = lineOrNone(ship, SHIP_MOST);
    out.place = lineOrNone(place, PLACE_MOST);
    out.tz = tz >= ZONE_WEST_MOST && tz <= ZONE_EAST_MOST ? tz : 0;
    out.channel = channelFits(channel) ? channel : std::string();
    return out;
}

std::string body(const std::string& handle, const std::string& typedDiscord, const std::string& typedName,
                 const std::string& typedText, const std::string& ship, const std::string& place, int tz,
                 const std::string& channel, const std::string& bedrockVersion) {
    if (fault(handle, typedDiscord, typedName, typedText) != Fault::None) return "";
    const Crew with = along(ship, place, tz, channel);
    std::string out = "{\"handle\":" + jsonText(handle);
    out += ",\"discord\":" + jsonText(discordName(typedDiscord));
    out += ",\"name\":" + jsonText(crewName(typedName));
    out += ",\"text\":" + jsonText(crewText(typedText));
    out += ",\"ship\":" + jsonText(with.ship);
    out += ",\"place\":" + jsonText(with.place);
    out += ",\"tz\":" + std::to_string(with.tz);
    out += ",\"channel\":" + jsonText(with.channel);
    out += ",\"version\":" + jsonText(bedrockVersion);
    out += "}";
    return out.size() <= BODY_MOST ? out : std::string();
}

// ---- what the service answers -------------------------------------------------

List list(const std::string& json) {
    List out;
    JsonValue answer;
    if (!parsed(json, answer) || !saysOk(answer)) return out;
    const JsonValue* crews = answer.find("crews");
    if (!crews || crews->kind != JsonValue::Kind::Array) return out;
    if (!wholeNumber(answer.find("generated"), 1, 1LL << 52, out.generated)) return out;
    out.read = true;
    for (const JsonValue& item : crews->items) {
        Crew crew;
        if (out.crews.size() < LIST_MOST && crewOf(item, crew)) out.crews.push_back(std::move(crew));
        else out.skipped++;
    }
    return out;
}

Posted posted(const std::string& json) {
    Posted out;
    JsonValue answer;
    if (!parsed(json, answer) || !saysOk(answer)) return out;
    Posted got;
    if (!textMember(answer, "id", got.id) || !idFits(got.id)) return out;
    if (!textMember(answer, "token", got.token) || !isLowerHex(got.token, 32)) return out;
    if (!wholeNumber(answer.find("ends"), 1, 1LL << 52, got.ends)) return out;
    got.read = true;
    return got;
}

long long endsOf(const std::string& json) {
    JsonValue answer;
    long long ends = 0;
    if (!parsed(json, answer) || !saysOk(answer)) return 0;
    return wholeNumber(answer.find("ends"), 1, 1LL << 52, ends) ? ends : 0;
}

std::string codeOf(const std::string& json) {
    JsonValue answer;
    if (!parsed(json, answer)) return "";
    return answer.textOr("code");
}

Outcome outcome(int status, const std::string& code) {
    if (status >= 200 && status < 300) return Outcome::Done;
    if (status <= 0 || status >= 500) return Outcome::NoConnection;
    if (status == 429) return Outcome::Limited;
    if (status == 404 && code == "gone") return Outcome::Gone;
    if (status == 403 && code == "token") return Outcome::NotYours;
    if (status == 409 && code == "most") return Outcome::AtMost;
    if (status == 409 && code == "own") return Outcome::Own;
    return Outcome::Refused;
}

PostRefusal postRefusal(Outcome outcome, const std::string& code) {
    if (outcome == Outcome::NoConnection) return PostRefusal::NoConnection;
    if (outcome == Outcome::Limited) return PostRefusal::Limited;
    if (outcome != Outcome::Refused) return PostRefusal::Other;
    // the fields a player typed, which they can put right
    if (code == "link") return PostRefusal::Link;
    if (code == "words") return PostRefusal::Words;
    if (code == "discord") return PostRefusal::Discord;
    if (code == "text") return PostRefusal::Text;
    if (code == "name") return PostRefusal::Name;
    return PostRefusal::Other;
}

bool idFits(const std::string& id) {
    return isLowerHex(id, 16);
}

std::string path(const std::string& id, const char* what) {
    if (!idFits(id)) return "";
    return "/v1/crews/" + id + "/" + what;
}

std::string tokenHeader(const std::string& token) {
    return "X-Bedrock-Crew: " + token;
}

// ---- the player's own crew, and the list as the page shows it -------------------

Crew listedAs(const std::string& handle, const std::string& typedDiscord, const std::string& typedName,
              const std::string& typedText, const Crew& along, const Posted& answer) {
    Crew out = along;
    out.id = answer.id;
    out.handle = handle;
    out.discord = discordName(typedDiscord);
    out.name = crewName(typedName);
    out.text = crewText(typedText);
    out.ends = answer.ends;
    out.posted = answer.ends - HOURS * 3600LL;
    return out;
}

bool extendable(const Crew& own) {
    return own.ends < own.posted + MOST_HOURS * 3600LL;
}

std::vector<Crew> others(const std::vector<Crew>& listed, const std::set<std::string>& off,
                         const std::string& ownId) {
    std::vector<Crew> out;
    for (const Crew& crew : listed) {
        if (off.count(crew.id) || (!ownId.empty() && crew.id == ownId)) continue;
        out.push_back(crew);
    }
    return out;
}

void went(Crew& own, std::set<std::string>& off) {
    if (!own.id.empty()) off.insert(own.id);
    own = Crew{};
}

// ---- the words a crew is shown with ---------------------------------------------

std::string zoneWords(int minutesEast) {
    if (minutesEast == 0) return "UTC";
    const int whole = minutesEast < 0 ? -minutesEast : minutesEast;
    // the minus sign (U+2212), not the hyphen
    std::string out = minutesEast < 0 ? "UTC\xE2\x88\x92" : "UTC+";
    out += std::to_string(whole / 60);
    if (whole % 60) {
        char minutes[8];
        std::snprintf(minutes, sizeof minutes, ":%02d", whole % 60);
        out += minutes;
    }
    return out;
}

namespace {

// "2 h 52 min", "3 h", "4 min" of whole minutes
std::string hoursAndMinutes(long long minutes) {
    const long long h = minutes / 60, m = minutes % 60;
    if (h == 0) return std::to_string(m) + " min";
    return std::to_string(h) + " h" + (m ? " " + std::to_string(m) + " min" : std::string());
}

}  // namespace

std::string agoWords(long long seconds) {
    if (seconds < 60) return "just now";
    return hoursAndMinutes(seconds / 60) + " ago";
}

std::string endsWords(long long seconds) {
    if (seconds <= 0) return "ended";
    return "ends in " + hoursAndMinutes((seconds + 59) / 60);
}

std::string metaLine(const Crew& crew) {
    std::string out;
    const auto part = [&](const std::string& words) {
        if (words.empty()) return;
        if (!out.empty()) out += DOT;
        out += words;
    };
    part(crew.ship);
    part(crew.place);
    part(zoneWords(crew.tz));
    if (crew.channel != "LIVE") part(crew.channel);
    return out;
}

// ---- the PC's time zone ---------------------------------------------------------

int minutesBetween(const std::tm& local, const std::tm& utc) {
    const auto secondsOf = [](const std::tm& t) {
        return GameLogLine::daysFromCivil(t.tm_year + 1900, (unsigned)(t.tm_mon + 1), (unsigned)t.tm_mday) * 86400 +
               (long long)t.tm_hour * 3600 + (long long)t.tm_min * 60 + t.tm_sec;
    };
    const long long seconds = secondsOf(local) - secondsOf(utc);
    return (int)std::llround((double)seconds / 60.0);
}

int utcOffsetMinutes(std::time_t at) {
    std::tm local{}, utc{};
#ifdef _WIN32
    if (localtime_s(&local, &at) != 0 || gmtime_s(&utc, &at) != 0) return 0;
#else
    if (!localtime_r(&at, &local) || !gmtime_r(&at, &utc)) return 0;
#endif
    return minutesBetween(local, utc);
}

// ---- where the requests go -----------------------------------------------------

std::string communityAddress(const char* devSwitch, const std::string& built, const std::string& refinery) {
    if (devSwitch) return devSwitch;
    return built.empty() ? refinery : built;
}

Shown shownWith(const std::string& community, const std::string& refinery) {
    Shown out;
    out.page = !community.empty();
    out.feedback = !refinery.empty();
    return out;
}

std::vector<std::string> headers(std::vector<std::string> install, bool test) {
    if (test) install.push_back(TEST_HEADER);
    return install;
}

}  // namespace Crews
}  // namespace SCMiner
