#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace SCMiner {

// A JSON value - just enough of a reader for the answers Bedrock takes in
// from the web (UEX's prices and terminals). Strings come out as UTF-8.
struct JsonValue {
    enum class Kind { Null, Bool, Number, String, Array, Object };
    Kind kind = Kind::Null;
    bool boolean = false;
    double number = 0;
    std::string text;
    std::vector<JsonValue> items;                              // an array's
    std::vector<std::pair<std::string, JsonValue>> members;    // an object's, in order

    // An object's member by name; nullptr where there is none or this is no object
    const JsonValue* find(const std::string& key) const;
    // ...its number, or `fallback` where it is missing, null or no number
    double numberOr(const std::string& key, double fallback = 0) const;
    // ...its text, or `fallback` where it is missing, null or no string
    std::string textOr(const std::string& key, const std::string& fallback = "") const;
};

// False, and `why`, for anything that is not one JSON value with nothing but
// white space around it
bool parseJson(const std::string& text, JsonValue& out, std::string& why);

// A service's answer read strictly (the crews, the Discord link): one JSON
// object with nothing around it...
bool parseObject(const std::string& json, JsonValue& out);
// ...that says "ok": true - a real true, not 1 or "true"
bool answerOk(const JsonValue& answer);
// A member that is a whole number from `least` to `most`; false where it is
// missing, no number (the string "7" too), a fraction, not finite or outside
bool wholeMember(const JsonValue* v, long long least, long long most, long long& out);
// A member that is a string; false where it is missing or of another kind
bool textMember(const JsonValue& object, const char* key, std::string& out);
// The most a whole member is asked to hold: a double still holds every whole
// number up to here
constexpr long long JSON_WHOLE_MOST = 1LL << 52;

// A UTF-8 text as a JSON string, quotes and all: the quote and the backslash
// escaped, a line break, CR and tab by name, any other byte below 0x20 as
// \u00xx; everything else as it stands - JSON is UTF-8
std::string jsonText(std::string_view text);
// ...the same, put on the end of `out`
void appendJsonText(std::string& out, std::string_view text);

}  // namespace SCMiner
